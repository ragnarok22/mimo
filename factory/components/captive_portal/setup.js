const $ = (id) => document.getElementById(id);
const strings = {
  en: {
    hello: "Hi, I’m Mimo",
    intro: "Choose the 2.4 GHz Wi-Fi network for Mimo.",
    netLabel: "Your Wi-Fi",
    other: "Other network",
    list: "Choose from list",
    manual: "Network name",
    passwordLabel: "Wi-Fi password",
    show: "Show",
    hide: "Hide",
    connect: "Connect to Wi-Fi",
    note: "Your password goes directly to Mimo over its temporary Wi-Fi network.",
    demo: "Preview only · Sample networks and passwords",
    scan: "Looking for networks…",
    bad: "Check the network name and password, then try again.",
    offline: "Reconnect to Mimo’s network and reload this page.",
    joining: "Connecting…",
    handoff: "Check Mimo’s screen",
    after:
      "When Wi-Fi connects, return your phone to your home network. Open Home Assistant → Settings → Devices & services and add the discovered ESPHome device.",
    choose: "Choose a simulated voice provider.",
    hermes: "Simulate Hermes",
    add: "Simulate Home Assistant",
    ready: "Now tap my face",
    ask: "Try asking “What time is it?”",
    again: "Restart preview",
    invalid: "Use a network name up to 32 bytes and a password of 8 to 63 bytes.",
  },
  es: {
    hello: "Hola, soy Mimo",
    intro: "Elige la red Wi-Fi de 2,4 GHz para Mimo.",
    netLabel: "Tu red Wi-Fi",
    other: "Otra red",
    list: "Ver redes",
    manual: "Nombre de la red",
    passwordLabel: "Contraseña del Wi-Fi",
    show: "Mostrar",
    hide: "Ocultar",
    connect: "Conectar al Wi-Fi",
    note: "La contraseña se envía directamente a Mimo por su red Wi-Fi temporal.",
    demo: "Simulación · Redes y contraseñas de prueba",
    scan: "Buscando redes…",
    bad: "Revisa el nombre de la red y la contraseña e inténtalo de nuevo.",
    offline: "Vuelve a conectarte a la red de Mimo y recarga esta página.",
    joining: "Conectando…",
    handoff: "Mira la pantalla de Mimo",
    after:
      "Cuando se conecte, vuelve a la red de casa en tu móvil. Abre Home Assistant → Ajustes → Dispositivos y servicios y añade el dispositivo ESPHome detectado.",
    choose: "Elige un proveedor de voz simulado.",
    hermes: "Simular Hermes",
    add: "Simular Home Assistant",
    ready: "Ahora toca mi cara",
    ask: "Prueba a preguntarme «¿Qué hora es?»",
    again: "Reiniciar simulación",
    invalid: "Usa un nombre de red de hasta 32 bytes y una contraseña de 8 a 63 bytes.",
  },
};
let lang = navigator.language.startsWith("es") ? "es" : "en",
  manual = false,
  selected = null;
let preview = false,
  phase = "form",
  loaded = false,
  timer,
  errorKey = "";
const t = (key) => strings[lang][key];
const put = (id, value) => ($(id).textContent = value);
const headers = { "X-Mimo-Setup": "1" };
const mock = (key) => fetch("/" + key, { method: "POST", headers });
function render() {
  document.documentElement.lang = lang;
  put("language", lang === "es" ? "English" : "Español");
  for (const id of ["hello", "intro", "netLabel", "passwordLabel", "connect", "note", "demo"]) put(id, t(id));
  put("manualToggle", t(manual ? "list" : "other"));
  $("manual").placeholder = t("manual");
  put("visibility", t($("password").type === "password" ? "show" : "hide"));
  $("manual").hidden = !manual;
  $("networks").hidden = manual;
  $("security").hidden = !manual && selected?.locked === false;
  $("password").required = !$("security").hidden && !manual;
  $("password").readOnly = preview;
  $("demo").hidden = !preview;
  $("note").hidden = preview;
  $("error").hidden = !errorKey;
  put("error", errorKey ? t(errorKey) : "");
  $("form").hidden = phase !== "form";
  $("next").hidden = phase === "form";
  $("hello").hidden = $("intro").hidden = phase !== "form";
  $("connect").disabled = !loaded || !(manual ? $("manual").value : selected);
  put("nextTitle", t(phase === "ready" ? "ready" : phase === "joining" ? "joining" : "handoff"));
  put("nextText", t(phase === "ready" ? "ask" : preview ? "choose" : "after"));
  $("device").hidden = phase === "ready";
  $("previewTap").hidden = !preview || phase === "joining";
  $("previewHermes").hidden = !preview || phase !== "handoff";
  put("previewHermes", t("hermes"));
  put("previewTap", t(phase === "ready" ? "again" : "add"));
}
function selectNetwork(item, element) {
  selected = item;
  errorKey = "";
  for (const row of $("networks").children)
    row.setAttribute("aria-pressed", row === element ? "true" : "false");
  $("password").value = preview && item.locked ? "demo-only" : "";
  $("password").type = "password";
  render();
}
function list(items) {
  const root = $("networks");
  root.replaceChildren();
  for (const item of items) {
    const row = document.createElement("button");
    row.type = "button";
    row.className = "row";
    row.setAttribute("aria-pressed", "false");
    row.innerHTML =
      '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 8q10-8 20 0M5.5 12q6.5-5 13 0M9 16q3-2.5 6 0M12 20h.01"/></svg><span></span>';
    row.querySelector("span").textContent = item.ssid;
    if (item.locked)
      row.insertAdjacentHTML(
        "beforeend",
        '<svg class="lock" viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="10" width="14" height="11" rx="3"/><path d="M8 10V7a4 4 0 0 1 8 0v3"/></svg>',
      );
    row.onclick = () => selectNetwork(item, row);
    root.appendChild(row);
  }
}
async function load() {
  try {
    const response = await fetch("/networks", { cache: "no-store" });
    if (!response.ok) throw Error();
    const data = await response.json();
    if (!loaded) {
      loaded = true;
      preview = !!data.preview;
      put("device", data.device);
      if (data.status === "retry") errorKey = "bad";
      if (data.status === "joining") phase = "joining";
    }
    if (data.status === "retry" && phase === "joining") {
      phase = "form";
      errorKey = "bad";
      $("password").value = "";
    }
    if (!selected && data.networks.length) list(data.networks);
    if (!selected && !data.networks.length) put("networks", t("scan"));
    render();
    if (phase === "joining" || (!data.networks.length && !selected && !manual))
      timer = setTimeout(load, 1700);
  } catch {
    if (phase === "joining") phase = "handoff";
    else errorKey = "offline";
    render();
  }
}
$("language").onclick = () => {
  lang = lang === "es" ? "en" : "es";
  render();
};
$("visibility").onclick = () => {
  $("password").type = $("password").type === "password" ? "text" : "password";
  render();
};
$("manualToggle").onclick = () => {
  manual = !manual;
  errorKey = "";
  $("password").type = "password";
  $("password").value = preview ? "demo-only" : "";
  render();
  if (manual) $("manual").focus();
  else if (!selected) {
    clearTimeout(timer);
    load();
  }
};
$("manual").oninput = render;
async function pairPreview(key) {
  if (phase === "ready") {
    await mock("r");
    location.reload();
    return;
  }
  await mock(key);
  phase = "ready";
  render();
}
$("previewTap").onclick = () => pairPreview("a");
$("previewHermes").onclick = () => pairPreview("h");
$("form").onsubmit = async (event) => {
  event.preventDefault();
  if (!loaded || phase !== "form") return;
  const ssid = manual ? $("manual").value : selected?.ssid;
  const password = $("security").hidden ? "" : $("password").value;
  const length = (s) => new TextEncoder().encode(s).length;
  if (!ssid || length(ssid) > 32 || (password && (length(password) < 8 || length(password) > 63))) {
    errorKey = "invalid";
    render();
    return;
  }
  clearTimeout(timer);
  phase = "joining";
  errorKey = "";
  render();
  try {
    if (preview) {
      await mock("j");
      await new Promise((resolve) => setTimeout(resolve, 1200));
      await mock("w");
      phase = "handoff";
      render();
      return;
    }
    const reply = await fetch("/join", {
      method: "POST",
      headers,
      body: new URLSearchParams({ ssid, password }),
    });
    if (!reply.ok) {
      errorKey = "bad";
      phase = "form";
      render();
      return;
    }
    $("password").value = "";
    timer = setTimeout(load, 1600);
  } catch {
    phase = "handoff";
    render();
  }
};
render();
load();
