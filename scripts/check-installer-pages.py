"""Check the staged or downloaded Pages site as a crawler, without JavaScript."""

import json
import struct
import sys
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urljoin
from xml.etree import ElementTree

SITE = "https://ragnarok22.github.io/mimo/"
URLS = {"en": SITE, "es": SITE + "es/"}


class Page(HTMLParser):
    def __init__(self, source):
        super().__init__()
        self.meta = {}
        self.alternates = {}
        self.text = {}
        self.field = None
        self.feed(source)
        self.close()

    def handle_starttag(self, tag, attrs):
        fields = dict(attrs)
        if tag == "html":
            self.lang = fields["lang"]
        if tag == "meta" and "content" in fields:
            key = fields.get("property") or fields.get("name")
            if key:
                assert key not in self.meta, f"Duplicate {key}"
                self.meta[key] = fields["content"]
        if tag == "link" and fields["rel"] == "canonical":
            self.canonical = fields["href"]
        if tag == "link" and fields["rel"] == "alternate":
            self.alternates[fields["hreflang"]] = fields["href"]
        if tag == "a" and fields.get("id") == "lang":
            self.switch = fields["href"]
        if tag in ("title", "h1") or fields.get("type") == "application/ld+json":
            self.field = tag

    def handle_data(self, data):
        if self.field:
            self.text[self.field] = self.text.get(self.field, "") + data

    def handle_endtag(self, tag):
        if tag == self.field:
            self.field = None


def check_site(root):
    sitemap = ElementTree.parse(root / "sitemap.xml")
    assert {loc.text for loc in sitemap.findall(".//{*}loc")} == set(URLS.values())
    image = (root / "mimo-social.png").read_bytes()
    assert image.startswith(b"\x89PNG\r\n\x1a\n")
    width, height = struct.unpack_from(">II", image, 16)
    assert (width, height) == (1280, 640)
    assert (root / "favicon.svg").is_file()
    for lang, url in URLS.items():
        html = (root / url.removeprefix(SITE) / "index.html").read_text(encoding="utf-8")
        assert "{{" not in html and "ESP32-S3-Touch-AMOLED-1.75C" in html
        page = Page(html)
        meta = page.meta
        schema = json.loads(page.text["script"])
        other = "es" if lang == "en" else "en"
        assert page.lang == lang == schema["inLanguage"]
        assert page.canonical == url == meta["og:url"] == schema["url"]
        assert page.alternates == {**URLS, "x-default": SITE}
        assert urljoin(url, page.switch) == URLS[other]
        assert meta["og:locale"].startswith(lang + "_")
        assert meta["og:locale:alternate"].startswith(other + "_")
        assert "Mimo" in page.text["h1"] and "Home Assistant" in page.text["title"]
        assert "ESP32-S3-Touch-AMOLED-1.75C" in meta["description"]
        assert "noindex" not in meta["robots"] and "max-image-preview:large" in meta["robots"]
        assert schema["@type"] == "WebApplication" and meta["og:type"] == "website"
        assert page.text["title"] == meta["og:title"] == meta["twitter:title"] == schema["name"]
        assert meta["description"] == meta["og:description"] == meta["twitter:description"] == schema["description"]
        assert meta["twitter:card"] == "summary_large_image"
        assert meta["og:image"] == meta["twitter:image"] == schema["image"] == SITE + "mimo-social.png"
        assert meta["og:image:type"] == "image/png"
        assert (int(meta["og:image:width"]), int(meta["og:image:height"])) == (width, height)
        assert meta["og:image:alt"] == meta["twitter:image:alt"] and meta["og:image:alt"].strip()
        print(f"Verified {url} · {page.text['title']}")


if __name__ == "__main__":
    check_site(Path(sys.argv[1]))
