"""Home Assistant authentication, read-only discovery and same-origin audio downloads."""

import asyncio
import contextlib
from dataclasses import dataclass, field

import aiohttp
from yarl import URL

MAX_AUDIO = 16 * 1024 * 1024


class VoiceError(Exception):
    """A diagnostic safe to display, without transcripts, server URLs or secrets."""


@dataclass(frozen=True)
class Config:
    url: URL
    token: str = field(repr=False)
    pipeline: str = ""

    def __post_init__(self):
        if (
            self.url.scheme not in {"http", "https"}
            or not self.url.host
            or self.url.user is not None
            or self.url.password is not None
            or self.url.path != "/"
            or self.url.query_string
            or self.url.fragment
        ):
            raise ValueError("Use a Home Assistant base URL")
        if not self.token:
            raise ValueError("Missing Home Assistant token")


async def reject_redirect(*_):
    # Do not send the authentication message to a redirected WebSocket.
    raise VoiceError("Use the final Home Assistant URL, without redirects.")


async def speech_chunks(session, base, path):
    url = base.join(URL(path))
    if (
        url.origin() != base.origin()
        or url.user is not None
        or url.password is not None
        or not url.path.startswith("/api/tts_proxy/")
    ):
        raise VoiceError("Unexpected Assist audio URL. Check the Home Assistant URL.")
    # HA's TTS proxy provides a short-lived URL. No Authorization header is needed.
    async with session.get(url, allow_redirects=False) as response:
        if response.status != 200:
            raise VoiceError(f"Could not fetch speech (HTTP {response.status}).")
        size = 0
        if (response.content_length or 0) > MAX_AUDIO:
            raise VoiceError("Speech exceeds the 16 MiB desktop limit.")
        async for chunk in response.content.iter_chunked(16384):
            size += len(chunk)
            if size > MAX_AUDIO:
                raise VoiceError("Speech exceeds the 16 MiB desktop limit.")
            yield chunk
        if not size:
            raise VoiceError("Empty speech response.")


async def download(session, base, path):
    """Compatibility helper for callers that need the complete recording."""
    return b"".join([chunk async for chunk in speech_chunks(session, base, path)])


@contextlib.asynccontextmanager
async def connection(config):
    trace = aiohttp.TraceConfig()
    trace.on_request_redirect.append(reject_redirect)
    timeout = aiohttp.ClientTimeout(total=40, sock_connect=8)
    async with (
        aiohttp.ClientSession(timeout=timeout, trace_configs=[trace]) as session,
        session.ws_connect(config.url / "api/websocket", heartbeat=20) as ws,
    ):
        async with asyncio.timeout(10):
            if (await ws.receive_json()).get("type") != "auth_required":
                raise VoiceError("Unexpected Home Assistant handshake.")
            await ws.send_json({"type": "auth", "access_token": config.token})
            if (await ws.receive_json()).get("type") != "auth_ok":
                raise VoiceError("Authentication failed. Check the Home Assistant token.")
        yield session, ws


async def list_pipelines(config):
    """Read Assist settings without subscribing, opening audio or running an intent."""
    try:
        async with asyncio.timeout(15), connection(config) as (_, ws):
            await ws.send_json({"id": 1, "type": "assist_pipeline/pipeline/list"})
            reply = await ws.receive_json()
            if reply.get("type") != "result" or reply.get("id") != 1 or not reply.get("success"):
                raise VoiceError("Home Assistant refused to list Assist pipelines. Check access.")
            result = reply["result"]
            pipelines = result["pipelines"]
            if not isinstance(pipelines, list) or not all(
                isinstance(item, dict)
                and isinstance(item.get("id"), str)
                and isinstance(item.get("name"), str)
                for item in pipelines
            ):
                raise VoiceError("Unexpected Assist pipeline list.")
            return result["preferred_pipeline"], pipelines
    except (
        aiohttp.ClientError,
        OSError,
        ValueError,
        TypeError,
        AttributeError,
        KeyError,
    ) as exc:
        raise VoiceError(f"Cannot inspect Assist pipelines ({type(exc).__name__}).") from None
