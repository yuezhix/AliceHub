// AliceHub desktop front end. Talks to the C core through hub(method, params)
// (a promise) and receives events through window.hubEvent(name, data).
"use strict";

/* ---- small helpers -------------------------------------------------------- */
const $ = (sel, root = document) => root.querySelector(sel);
const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));

function esc(value) {
  return String(value ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}

function h(html) {
  const tpl = document.createElement("template");
  tpl.innerHTML = html.trim();
  return tpl.content.firstElementChild;
}

function bytes(n) {
  if (!(n >= 0)) return "—";
  const units = ["B", "KB", "MB", "GB", "TB"];
  let i = 0;
  while (n >= 1024 && i < units.length - 1) { n /= 1024; ++i; }
  return (i === 0 ? n : n.toFixed(n >= 100 ? 0 : 1)) + " " + units[i];
}

function debounce(fn, ms) {
  let timer = 0;
  return (...args) => { clearTimeout(timer); timer = setTimeout(() => fn(...args), ms); };
}

function monogram(title, key) {
  let hash = 0;
  for (const c of String(key || title)) hash = (hash * 31 + c.charCodeAt(0)) >>> 0;
  const hue = (hash * 137) % 360;
  const letter = esc((String(title).trim()[0] || "?").toUpperCase());
  return `<div class="monogram" style="--mg1:hsl(${hue} 45% 46%);--mg2:hsl(${(hue + 40) % 360} 40% 22%)">${letter}</div>`;
}

async function call(method, params) {
  try {
    return await hub(method, params || {});
  } catch (error) {
    const message = typeof error === "string" ? error : (error && error.message) || t("Operation failed.");
    throw new Error(message);
  }
}

/* Runs a call and shows its error as a toast; returns undefined on failure. */
async function attempt(method, params) {
  try {
    return await call(method, params);
  } catch (error) {
    toast(error.message, "bad");
    return undefined;
  }
}

/* ---- app state ------------------------------------------------------------- */
const state = {
  info: {},
  settings: {},
  library: { games: [], engines: [], sort: "name" },
  libraryLoaded: false,
  selected: null,
  progress: [],
  online: null,
  onlineTask: null,
  gameRunning: false,
  route: { name: "library" },
  history: [],
  forward: [],
  prefs: {},
  view: "grid",
  libQuery: "",
  libEngine: "",
  onlineQuery: "",
  onlineFilter: "all",
  onlineSelected: null,
};

const art = new Map();          // key -> data URL | null
const artWaiters = new Map();   // key -> Promise
let artActive = 0;
const artQueue = [];

function loadArt(key, method, params) {
  if (art.has(key)) return Promise.resolve(art.get(key));
  if (artWaiters.has(key)) return artWaiters.get(key);
  const promise = new Promise(resolve => artQueue.push({ key, method, params, resolve }));
  artWaiters.set(key, promise);
  pumpArt();
  return promise;
}

function pumpArt() {
  while (artActive < 4 && artQueue.length) {
    const job = artQueue.shift();
    ++artActive;
    call(job.method, job.params).catch(() => null).then(url => {
      art.set(job.key, url || null);
      artWaiters.delete(job.key);
      --artActive;
      job.resolve(url || null);
      pumpArt();
    });
  }
}

/* Fills every [data-art] element under root once its picture arrives. */
function hydrateArt(root) {
  for (const el of $$("[data-art]", root)) {
    const key = el.dataset.art;
    const [kind, id] = [key.slice(0, key.indexOf(":")), key.slice(key.indexOf(":") + 1)];
    const method = kind === "online" ? "online.art" : "library.art";
    const params = kind === "online" ? { id } : { instance: id };
    const apply = url => {
      if (url && el.isConnected) {
        el.innerHTML = `<img alt="" draggable="false" src="${url}">`;
        if (el.dataset.backdrop) $(el.dataset.backdrop)?.style.setProperty("background-image", `url("${url}")`);
      }
    };
    if (art.has(key)) apply(art.get(key));
    else loadArt(key, method, params).then(apply);
  }
}

function artBox(kind, id, title) {
  const key = `${kind}:${id}`;
  const url = art.get(key);
  return url ? `<img alt="" draggable="false" src="${url}">` : monogram(title, id);
}

/* ---- overlays: toasts, dialogs, menus --------------------------------------- */
function toast(message, tone = "") {
  if (!message) return;
  const iconName = tone === "bad" ? "warn" : tone === "good" ? "check" : "info";
  const el = h(`<div class="toast ${tone}">${icon(iconName)}<div>${esc(message)}</div></div>`);
  $("#toasts").append(el);
  setTimeout(() => { el.style.transition = "opacity .25s"; el.style.opacity = "0"; }, tone === "bad" ? 5200 : 3200);
  setTimeout(() => el.remove(), tone === "bad" ? 5500 : 3500);
}

let openDialogs = 0;

/* buttons: [{label, value, kind: primary|danger, cancel}] -> Promise(value). */
function dialog({ title, body = "", html = "", buttons, wide = false, input = null, onOpen = null }) {
  return new Promise(resolve => {
    const back = h(`<div class="backdrop-dim"><div class="dialog ${wide ? "wide" : ""}" role="dialog" aria-modal="true">
      <h3>${esc(title)}</h3>
      <div class="body">${html || esc(body)}</div>
      ${input ? `<input class="text" type="text" maxlength="${input.max || 120}" value="${esc(input.value || "")}" spellcheck="false">` : ""}
      <div class="buttons"></div></div></div>`);
    const list = buttons || [{ label: t("OK"), value: true, kind: "primary" }];
    const box = $(".buttons", back);
    const field = $("input.text", back);
    const close = value => {
      back.remove();
      --openDialogs;
      document.removeEventListener("keydown", onKey, true);
      resolve(input && value !== undefined && value !== null && value !== false ? { value, text: field.value.trim() } : value);
    };
    for (const b of list) {
      const btn = h(`<button class="btn ${b.kind || ""}">${esc(b.label)}</button>`);
      btn.onclick = () => close(b.value);
      box.append(btn);
    }
    const cancelValue = (list.find(b => b.cancel) || { value: null }).value;
    const onKey = e => {
      if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); close(cancelValue); }
      else if (e.key === "Enter" && !(e.target instanceof HTMLButtonElement)) {
        const primary = list.find(b => b.kind === "primary" || b.kind === "danger");
        if (primary) { e.preventDefault(); e.stopPropagation(); close(primary.value); }
      }
    };
    back.addEventListener("mousedown", e => { if (e.target === back) close(cancelValue); });
    document.addEventListener("keydown", onKey, true);
    ++openDialogs;
    $("#overlay-root").append(back);
    if (field) { field.focus(); field.select(); }
    else (box.querySelector(".primary, .danger") || box.lastElementChild)?.focus();
    if (onOpen) onOpen(back, close);
  });
}

function confirmDialog(title, body, okLabel, danger = false) {
  return dialog({
    title, body,
    buttons: [
      { label: t("Cancel"), value: false, cancel: true },
      { label: okLabel || t("Continue"), value: true, kind: danger ? "danger" : "primary" },
    ],
  });
}

function closeMenu() {
  $(".menu")?.remove();
}

/* items: [{label, icon, run, danger, disabled} | "-"] */
function showMenu(x, y, items) {
  closeMenu();
  const menu = h(`<div class="menu" role="menu"></div>`);
  for (const item of items) {
    if (item === "-") { menu.append(h("<hr>")); continue; }
    const b = h(`<button role="menuitem" class="${item.danger ? "danger" : ""}" ${item.disabled ? "disabled" : ""}>${item.icon ? icon(item.icon) : ""}<span>${esc(item.label)}</span></button>`);
    b.onclick = () => { closeMenu(); item.run(); };
    menu.append(b);
  }
  $("#overlay-root").append(menu);
  const r = menu.getBoundingClientRect();
  menu.style.left = Math.min(x, innerWidth - r.width - 8) + "px";
  menu.style.top = Math.min(y, innerHeight - r.height - 8) + "px";
  menu.querySelector("button")?.focus();
}

document.addEventListener("mousedown", e => { if (!e.target.closest(".menu")) closeMenu(); }, true);
window.addEventListener("blur", closeMenu);
window.addEventListener("resize", closeMenu);

/* ---- navigation -------------------------------------------------------------- */
const NAV = [
  { id: "library", icon: "library", label: "Library", key: "1" },
  { id: "online", icon: "cloud", label: "Online download", key: "2" },
  { id: "import", icon: "import", label: "Import games", key: "3" },
  { id: "tasks", icon: "tasks", label: "Tasks", key: "4" },
];

function renderNav() {
  const active = state.route.name === "game" ? "library" : state.route.name;
  const running = state.progress.filter(p => p.state === "active").length;
  $("#nav").innerHTML = NAV.map(n => `<button class="nav-item ${active === n.id ? "active" : ""}" data-nav="${n.id}" title="${esc(t(n.label))} (Ctrl+${n.key})">
      ${icon(n.icon, 20)}<span class="label">${esc(t(n.label))}</span>
      ${n.id === "tasks" && running ? `<span class="count">${running}</span>` : ""}</button>`).join("");
  $("#nav-bottom").innerHTML = `<button class="nav-item ${active === "settings" ? "active" : ""}" data-nav="settings" title="${esc(t("Settings"))} (Ctrl+,)">
      ${icon("settings", 20)}<span class="label">${esc(t("Settings"))}</span></button>`;
  for (const b of $$("[data-nav]")) b.onclick = () => go({ name: b.dataset.nav });
  renderTaskMini();
}

function renderTaskMini() {
  const active = state.progress.filter(p => p.state === "active");
  const box = $("#task-mini");
  if (!active.length || state.route.name === "tasks") { box.innerHTML = ""; return; }
  const p = active[0];
  const pct = p.permille > 0 ? p.permille / 10 : 0;
  box.innerHTML = `<div class="task-mini" title="${esc(p.detail)}">
    <div class="t">${esc(p.title)}${active.length > 1 ? ` · +${active.length - 1}` : ""}</div>
    <div class="bar ${pct ? "" : "indeterminate"}"><i style="width:${pct}%"></i></div></div>`;
  box.firstElementChild.onclick = () => go({ name: "tasks" });
}

function sameRoute(a, b) {
  return JSON.stringify(a) === JSON.stringify(b);
}

function go(route, { replace = false, back = false } = {}) {
  closeMenu();
  if (!replace && !sameRoute(route, state.route)) {
    if (!back) { state.history.push(state.route); state.forward = []; }
    if (state.history.length > 50) state.history.shift();
  }
  state.route = route;
  renderNav();
  render();
  $("#content").scrollTop = 0;
}

function goBack() {
  if (!state.history.length) return;
  state.forward.push(state.route);
  go(state.history.pop(), { back: true });
}

function goForward() {
  if (!state.forward.length) return;
  const next = state.forward.pop();
  state.history.push(state.route);
  go(next, { back: true });
}

let renderToken = 0;

function render() {
  const token = ++renderToken;
  const views = { library: viewLibrary, game: viewGame, online: viewOnline, import: viewImport, tasks: viewTasks, settings: viewSettings };
  (views[state.route.name] || viewLibrary)(token);
}

function setToolbar(html) {
  $("#toolbar").innerHTML = html;
}

/* Only the latest render may touch the page after an await. */
const stale = token => token !== renderToken;

/* ---- library ------------------------------------------------------------------- */
async function loadLibrary() {
  const data = await attempt("library.list");
  if (!data) return;
  state.library = data;
  state.libraryLoaded = true;
  if (state.selected && !data.games.some(g => g.instance === state.selected)) state.selected = null;
  for (const key of Array.from(art.keys())) if (key.startsWith("game:")) art.delete(key);
}

function findGame(instance) {
  return state.library.games.find(g => g.instance === instance);
}

function gameSubtitle(game) {
  return game.title !== game.name ? `${game.engineLabel} · ${game.name}` : game.engineLabel;
}

function filteredGames() {
  const q = state.libQuery.trim().toLowerCase();
  return state.library.games.filter(g =>
    (!state.libEngine || g.engine === state.libEngine) &&
    (!q || [g.title, g.name, g.gameId, g.engineLabel].some(s => String(s).toLowerCase().includes(q))));
}

async function viewLibrary(token) {
  if (!state.libraryLoaded) await loadLibrary();
  if (stale(token)) return;
  const usedEngines = state.library.engines.filter(e => state.library.games.some(g => g.engine === e.id));
  setToolbar(`<h1>${esc(t("Library"))}</h1>
    <div class="grow"></div>
    <label class="field search">${icon("search")}<input id="lib-search" type="search" placeholder="${esc(t("Search games"))}" value="${esc(state.libQuery)}" spellcheck="false"><kbd>Ctrl F</kbd></label>
    <select class="select" id="lib-engine" title="${esc(t("Engine"))}">
      <option value="">${esc(t("All engines"))}</option>
      ${usedEngines.map(e => `<option value="${esc(e.id)}" ${state.libEngine === e.id ? "selected" : ""}>${esc(e.label)}</option>`).join("")}
    </select>
    <select class="select" id="lib-sort" title="${esc(t("Sort"))}">
      <option value="name" ${state.library.sort === "name" ? "selected" : ""}>${esc(t("Sort by name"))}</option>
      <option value="engine" ${state.library.sort === "engine" ? "selected" : ""}>${esc(t("Sort by engine"))}</option>
    </select>
    <div class="segmented icons">
      <button data-view="grid" class="${state.view === "grid" ? "on" : ""}" title="${esc(t("Grid"))}">${icon("grid", 16)}</button>
      <button data-view="list" class="${state.view === "list" ? "on" : ""}" title="${esc(t("List"))}">${icon("list", 16)}</button>
    </div>
    <button class="btn icon-only ghost" id="lib-refresh" title="${esc(t("Rescan library"))} (F5)">${icon("refresh")}</button>
    <button class="btn primary" id="lib-import">${icon("import")}${esc(t("Add game"))}</button>`);
  const search = $("#lib-search");
  search.oninput = debounce(() => { state.libQuery = search.value; drawLibrary(); }, 80);
  $("#lib-engine").onchange = e => { state.libEngine = e.target.value; drawLibrary(); };
  $("#lib-sort").onchange = async e => {
    if (await attempt("settings.set", { sort: e.target.value })) { await loadLibrary(); drawLibrary(); }
  };
  for (const b of $$("[data-view]")) b.onclick = () => {
    state.view = b.dataset.view;
    setPref("view", state.view);
    $$("[data-view]").forEach(x => x.classList.toggle("on", x === b));
    drawLibrary();
  };
  $("#lib-refresh").onclick = rescan;
  $("#lib-import").onclick = e => {
    const r = e.currentTarget.getBoundingClientRect();
    showMenu(r.left, r.bottom + 6, [
      { label: t("Import a game folder…"), icon: "folder", run: () => pickAndImport(0) },
      { label: t("Import an archive or disc image…"), icon: "disk", run: () => pickAndImport(1) },
      "-",
      { label: t("Browse online downloads"), icon: "cloud", run: () => go({ name: "online" }) },
    ]);
  };
  drawLibrary();
}

async function rescan() {
  const ok = await attempt("library.refresh");
  if (ok === undefined) return;
  await loadLibrary();
  if (state.route.name === "library") drawLibrary();
  toast(t("Library rescanned."), "good");
}

function drawLibrary() {
  const content = $("#content");
  const games = filteredGames();
  const total = state.library.games.length;
  if (!total) {
    content.innerHTML = `<div class="page"><div class="empty">${icon("library")}
      <h2>${esc(t("Your library is empty"))}</h2>
      <p>${esc(t("Import a game you own from a folder, archive or disc image, or download one of the free games online."))}</p>
      <div class="row"><button class="btn primary" data-act="import">${icon("import")}${esc(t("Import games"))}</button>
      <button class="btn" data-act="online">${icon("cloud")}${esc(t("Online download"))}</button>
      <button class="btn ghost" data-act="folder">${icon("folder")}${esc(t("Open games folder"))}</button></div></div></div>`;
    $("[data-act=import]").onclick = () => go({ name: "import" });
    $("[data-act=online]").onclick = () => go({ name: "online" });
    $("[data-act=folder]").onclick = () => attempt("library.openFolder", {});
    return;
  }
  const count = games.length === total ? tf("{n} games", { n: total }) : tf("{n} of {total} games", { n: games.length, total });
  let body;
  if (!games.length) {
    body = `<div class="empty">${icon("search")}<h2>${esc(t("No matching games"))}</h2><p>${esc(t("Try another search or engine."))}</p></div>`;
  } else if (state.view === "list") {
    body = `<table class="table"><thead><tr><th style="width:56px"></th><th>${esc(t("Title"))}</th><th>${esc(t("Engine"))}</th><th>${esc(t("Folder"))}</th><th style="width:60px"></th></tr></thead><tbody>
      ${games.map(g => `<tr class="rowsel ${state.selected === g.instance ? "selected" : ""}" data-game="${esc(g.instance)}" tabindex="0">
        <td><div class="thumb" data-art="game:${esc(g.instance)}">${artBox("game", g.instance, g.title)}</div></td>
        <td><div style="font-weight:500">${esc(g.title)}</div></td>
        <td>${esc(g.engineLabel)}</td>
        <td class="hint mono">${esc(g.name)}</td>
        <td><button class="btn small primary icon-only" data-play="${esc(g.instance)}" title="${esc(t("Play"))}">${icon("play", 15)}</button></td></tr>`).join("")}
      </tbody></table>`;
  } else {
    body = `<div class="grid">${games.map(g => `<div class="tile ${state.selected === g.instance ? "selected" : ""}" data-game="${esc(g.instance)}" tabindex="0" title="${esc(g.title)}">
        <div class="art" data-art="game:${esc(g.instance)}">${artBox("game", g.instance, g.title)}</div>
        <button class="play" data-play="${esc(g.instance)}" title="${esc(t("Play"))} (Enter)" tabindex="-1">${icon("play")}</button>
        <div class="name">${esc(g.title)}</div><div class="sub">${esc(g.engineLabel)}</div></div>`).join("")}</div>`;
  }
  content.innerHTML = `<div class="page"><div class="lib-bar"><span class="count">${esc(count)}</span></div>${body}</div>`;
  hydrateArt(content);
  for (const el of $$("[data-game]", content)) {
    const id = el.dataset.game;
    el.onclick = e => { if (!e.target.closest("[data-play]")) selectGame(id, el); };
    el.ondblclick = e => { if (!e.target.closest("[data-play]")) openGame(id); };
    el.oncontextmenu = e => { e.preventDefault(); selectGame(id, el); gameMenu(id, e.clientX, e.clientY); };
    el.onfocus = () => selectGame(id, el);
  }
  for (const b of $$("[data-play]", content)) b.onclick = e => { e.stopPropagation(); launch(b.dataset.play); };
}

function selectGame(id, el) {
  state.selected = id;
  for (const x of $$("[data-game]")) x.classList.toggle("selected", x.dataset.game === id);
  if (el && document.activeElement !== el) el.focus({ preventScroll: true });
  el?.scrollIntoView({ block: "nearest" });
}

function openGame(instance, tab = "overview") {
  go({ name: "game", instance, tab });
}

function gameMenu(instance, x, y) {
  const game = findGame(instance);
  if (!game) return;
  showMenu(x, y, [
    { label: t("Play"), icon: "play", run: () => launch(instance) },
    { label: t("Details"), icon: "info", run: () => openGame(instance) },
    "-",
    { label: t("Saves"), icon: "save", run: () => openGame(instance, "saves") },
    { label: t("Full-CG save"), icon: "image", run: () => openGame(instance, "fullcg") },
    { label: t("Mods & patches"), icon: "puzzle", run: () => openGame(instance, "mods") },
    "-",
    { label: t("Open game folder"), icon: "folder", run: () => attempt("game.openFolder", { instance, which: "game" }) },
    { label: t("Open save folder"), icon: "folder", run: () => attempt("game.openFolder", { instance, which: "save" }) },
    "-",
    { label: t("Make a copy…"), icon: "copy", run: () => copyGame(instance) },
    { label: t("Delete…"), icon: "trash", danger: true, run: () => deleteGame(instance) },
  ]);
}

async function launch(instance) {
  const game = findGame(instance);
  if (!game || state.gameRunning) return;
  showRunning(game);
  try {
    await call("game.launch", { instance });
  } catch (error) {
    dialog({ title: t("The game could not start"), body: error.message });
  } finally {
    hideRunning();
  }
}

function showRunning(game) {
  state.gameRunning = true;
  $(".running-game")?.remove();
  document.body.append(h(`<div class="running-game"><div class="spinner"></div>
    <div style="font-size:18px;color:var(--ink)">${esc(tf("{title} is running", { title: game.title }))}</div>
    <div class="hint">${esc(t("AliceHub comes back when you quit the game."))}</div></div>`));
}

function hideRunning() {
  state.gameRunning = false;
  $(".running-game")?.remove();
}

async function copyGame(instance) {
  const game = findGame(instance);
  if (!game) return;
  const suggestion = await attempt("instance.suggest", { instance });
  if (suggestion === undefined) return;
  const answer = await dialog({
    title: t("Make a copy"),
    body: t("A separate copy has its own saves, mods and settings. Name the new folder:"),
    input: { value: suggestion, max: 80 },
    buttons: [{ label: t("Cancel"), value: false, cancel: true }, { label: t("Copy"), value: true, kind: "primary" }],
  });
  if (!answer || !answer.text) return;
  if (await attempt("instance.copy", { instance, name: answer.text })) toast(t("Copying… see Tasks for progress."));
}

async function deleteGame(instance) {
  const game = findGame(instance);
  if (!game) return;
  const choice = await dialog({
    title: tf("Delete {title}?", { title: game.title }),
    body: t("The game files are removed from AliceHub-data. You can keep the saves so a reinstall picks them up again."),
    buttons: [
      { label: t("Cancel"), value: null, cancel: true },
      { label: t("Delete game and saves"), value: "all", kind: "danger" },
      { label: t("Delete game, keep saves"), value: "game", kind: "primary" },
    ],
  });
  if (!choice) return;
  if (await attempt("instance.delete", { instance, saves: choice === "all" })) {
    toast(t("Deleting…"));
    if (state.route.name === "game") go({ name: "library" }, { replace: true });
  }
}

/* ---- game page --------------------------------------------------------------- */
const GAME_TABS = [
  { id: "overview", label: "Overview", icon: "info" },
  { id: "saves", label: "Saves", icon: "save", action: "saves.manager" },
  { id: "fullcg", label: "Full-CG save", icon: "image", action: "fullcg" },
  { id: "mods", label: "Mods & patches", icon: "puzzle", action: "mods.categories" },
  { id: "editor", label: "Save editor", icon: "edit", action: "save-editor.menu" },
  { id: "controller", label: "Controller", icon: "gamepad", action: "controller.profile" },
];

async function viewGame(token) {
  const { instance } = state.route;
  if (!state.libraryLoaded) await loadLibrary();
  if (stale(token)) return;
  const game = findGame(instance);
  if (!game) { go({ name: "library" }, { replace: true }); return; }
  setToolbar(`<button class="btn icon-only ghost" id="back" title="${esc(t("Back"))} (Alt+←)">${icon("back")}</button>
    <div class="crumbs"><a id="crumb-lib">${esc(t("Library"))}</a><span class="sep">${icon("chevron", 14)}</span><h1>${esc(game.title)}</h1></div>
    <div class="grow"></div>`);
  $("#back").onclick = () => state.history.length ? goBack() : go({ name: "library" });
  $("#crumb-lib").onclick = () => go({ name: "library" });

  const details = await attempt("game.details", { instance });
  if (stale(token)) return;
  if (!details) { $("#content").innerHTML = ""; return; }
  const tabs = GAME_TABS.filter(tab => !tab.action || details.actions.includes(tab.action));
  const tab = tabs.some(x => x.id === state.route.tab) ? state.route.tab : "overview";
  const content = $("#content");
  content.innerHTML = `<div class="hero"><div class="backdrop" id="hero-backdrop"></div><div class="shade"></div>
      <div class="inner"><div class="cover" data-art="game:${esc(instance)}" data-backdrop="#hero-backdrop">${artBox("game", instance, game.title)}</div>
      <div class="grow"><h2 class="selectable">${esc(game.title)}</h2>
        <div class="meta"><span class="badge primary">${esc(game.engineLabel)}</span><span class="hint mono">${esc(game.name)}</span></div>
        <div class="actions"><button class="btn primary big" id="g-play">${icon("play", 20)}${esc(t("Play"))}</button>
          <button class="btn" id="g-folder">${icon("folder")}${esc(t("Game folder"))}</button>
          <button class="btn icon-only" id="g-more" title="${esc(t("More"))}">${icon("more")}</button></div></div></div></div>
    <div class="tabs">${tabs.map(x => `<button data-tab="${x.id}" class="${x.id === tab ? "on" : ""}">${icon(x.icon, 16)}${esc(t(x.label))}</button>`).join("")}</div>
    <div class="tab-body" id="tab-body"></div>`;
  const cached = art.get(`game:${instance}`);
  if (cached) $("#hero-backdrop").style.backgroundImage = `url("${cached}")`;
  hydrateArt(content);
  $("#g-play").onclick = () => launch(instance);
  $("#g-folder").onclick = () => attempt("game.openFolder", { instance, which: "game" });
  $("#g-more").onclick = e => {
    const r = e.currentTarget.getBoundingClientRect();
    showMenu(r.left, r.bottom + 6, [
      { label: t("Open save folder"), icon: "folder", run: () => attempt("game.openFolder", { instance, which: "save" }) },
      ...(details.hasManual ? [{ label: t("Open manual"), icon: "book", run: () => attempt("support.manual", { instance }) }] : []),
      "-",
      { label: t("Make a copy…"), icon: "copy", run: () => copyGame(instance) },
      { label: t("Delete…"), icon: "trash", danger: true, run: () => deleteGame(instance) },
    ]);
  };
  for (const b of $$("[data-tab]", content)) b.onclick = () => {
    state.route = { ...state.route, tab: b.dataset.tab };
    $$("[data-tab]", content).forEach(x => x.classList.toggle("on", x === b));
    drawGameTab(game, details, b.dataset.tab, token);
  };
  drawGameTab(game, details, tab, token);
}

function pathRow(label, path, onOpen) {
  if (!path) return "";
  const id = "p" + Math.random().toString(36).slice(2, 8);
  setTimeout(() => { const b = document.getElementById(id); if (b) b.onclick = onOpen; });
  return `<div class="k">${esc(label)}</div><div class="path"><code title="${esc(path)}">${esc(path)}</code>
    <button class="btn small" id="${id}">${icon("folder", 15)}${esc(t("Open"))}</button></div>`;
}

function drawGameTab(game, details, tab, token) {
  const body = $("#tab-body");
  const views = { overview: tabOverview, saves: tabSaves, fullcg: tabFullCg, mods: tabMods, editor: tabEditor, controller: tabController };
  body.innerHTML = `<div class="row" style="padding:30px 0"><div class="spinner"></div></div>`;
  (views[tab] || tabOverview)(body, game, details, token);
}

function tabOverview(body, game, d) {
  const instance = game.instance;
  body.innerHTML = `<div class="section-title">${esc(t("Information"))}</div>
    <div class="card card-pad"><div class="kv">
      <div class="k">${esc(t("Engine"))}</div><div>${esc(game.engineLabel)}</div>
      <div class="k">${esc(t("Game ID"))}</div><div class="mono selectable">${esc(game.gameId)}</div>
      ${pathRow(t("Game files"), d.gamePath, () => attempt("game.openFolder", { instance, which: "game" }))}
      ${pathRow(t("Saves"), d.savePath, () => attempt("game.openFolder", { instance, which: "save" }))}
    </div></div>
    ${d.bootEntries.length > 1 || d.supportsEncoding ? `<div class="section-title">${esc(t("Launch options"))}</div>
    <div class="card rows">
      ${d.bootEntries.length > 1 ? `<div class="item"><div class="text"><div class="title">${esc(t("Start file"))}</div>
        <div class="desc">${esc(t("Which .ain the engine starts. Only change this for games that ship several."))}</div></div>
        <select class="select" id="o-boot"><option value="">${esc(t("Automatic"))}</option>
        ${d.bootEntries.map(n => `<option ${n === d.bootEntry ? "selected" : ""}>${esc(n)}</option>`).join("")}</select></div>` : ""}
      ${d.supportsEncoding ? `<div class="item"><div class="text"><div class="title">${esc(t("Text encoding"))}</div>
        <div class="desc">${esc(t("Use a Chinese encoding for translated releases that show garbled text."))}</div></div>
        <select class="select" id="o-enc">${d.encodings.map((n, i) => `<option value="${i}" ${i === d.encoding ? "selected" : ""}>${esc(t(n))}</option>`).join("")}</select></div>` : ""}
    </div>` : ""}
    <div class="section-title">${esc(t("Manage"))}</div>
    <div class="op-grid">
      ${d.hasManual ? opCard("manual", "book", t("Manual"), t("Open the game's original manual in your browser.")) : ""}
      ${d.actions.includes("instances.copy") ? opCard("copy", "copy", t("Make a copy"), t("Keep a second install with its own saves and mods.")) : ""}
      ${d.actions.includes("instances.delete") ? opCard("delete", "trash", t("Delete game"), t("Remove the game files, optionally keeping saves.")) : ""}
    </div>`;
  $("#o-boot") && ($("#o-boot").onchange = async e => {
    if (await attempt("game.setBoot", { instance, entry: e.target.value })) toast(t("Saved."), "good");
  });
  $("#o-enc") && ($("#o-enc").onchange = async e => {
    if (await attempt("game.setEncoding", { instance, encoding: Number(e.target.value) })) toast(t("Saved."), "good");
  });
  $("[data-op=manual]", body) && ($("[data-op=manual]", body).onclick = () => attempt("support.manual", { instance }));
  $("[data-op=copy]", body) && ($("[data-op=copy]", body).onclick = () => copyGame(instance));
  $("[data-op=delete]", body) && ($("[data-op=delete]", body).onclick = () => deleteGame(instance));
}

function opCard(id, iconName, title, desc, disabled = false) {
  return `<button class="op" data-op="${esc(id)}" ${disabled ? "disabled" : ""}>${icon(iconName)}<div><div class="title">${esc(title)}</div><div class="desc">${esc(desc)}</div></div></button>`;
}

const SAVE_OPS = {
  prepare: ["Create import and sync folders", "Make the Import and Sync folders so you can drop saves in.", "folder"],
  import: ["Import saves", "Merge saves from the Import folder. Current saves are backed up first.", "download"],
  export: ["Export saves", "Copy the current saves to the SaveData folder.", "external"],
  "export-pc": ["Export for the PC release", "Write saves the original Windows release can load.", "external"],
  backup: ["Back up now", "Store a copy of all saves in Backups.", "save"],
  restore: ["Restore latest backup", "Replace the current saves with the newest backup.", "refresh"],
  sync: ["Sync both ways", "Copy files that exist on only one side; different files are left alone.", "refresh"],
  pull: ["Pull from Sync", "Use the Sync folder's copies for matching files.", "download"],
  push: ["Push to Sync", "Write the current saves over matching files in Sync.", "external"],
};

async function tabSaves(body, game, d, token) {
  const instance = game.instance;
  const info = await attempt("saves.info", { instance });
  if (stale(token) || !info) return;
  const ops = info.ops.filter(op => SAVE_OPS[op.id]);
  body.innerHTML = `${info.running ? `<div class="notice" style="margin-bottom:16px">${icon("info")}<div class="grow">${esc(t("A save operation is running."))}</div><button class="btn small" id="s-cancel">${esc(t("Cancel"))}</button></div>` : ""}
    <div class="card card-pad"><div class="kv">
      ${pathRow(t("Current saves"), info.savePath, () => attempt("game.openFolder", { instance, which: "save" }))}
      ${pathRow(t("Save manager folder"), info.managerPath, () => attempt("saves.open", { instance, folder: "" }))}
    </div></div>
    <div class="section-title">${esc(t("Save manager"))}</div>
    <div class="op-grid">${ops.map(op => opCard(op.id, SAVE_OPS[op.id][2], t(SAVE_OPS[op.id][0]), t(SAVE_OPS[op.id][1]), info.running)).join("")}</div>
    <p class="hint" style="margin-top:16px">${esc(t("To bring saves from another device, put them in the Import folder and choose Import saves."))}</p>`;
  $("#s-cancel") && ($("#s-cancel").onclick = () => attempt("saves.cancel"));
  for (const op of ops) {
    $(`[data-op="${op.id}"]`, body).onclick = async () => {
      if (op.confirm && !(await confirmDialog(t(SAVE_OPS[op.id][0]), t(SAVE_OPS[op.id][1])))) return;
      if (await attempt("saves.run", { instance, op: op.id })) {
        if (op.folder && (op.id === "prepare" || op.id === "export" || op.id === "export-pc")) pendingOpen.set("saves", { instance, folder: op.folder });
        tabSaves(body, game, d, token);
      }
    };
  }
}

const pendingOpen = new Map();

const FULLCG_TEXT = {
  editor: "This game can unlock every CG and scene from the Save editor tab. No download needed.",
  ingame: "Start the game and use F1 > Live modifiers to unlock everything.",
  menu: "Start the game and use F1 > Unlock all CG & replays.",
  gallery: "AliceHub can open this game's complete gallery directly.",
  none: "This game has no built-in unlock. Find a full-CG save on the web, put it in the import folder, then import it.",
};

async function tabFullCg(body, game, d, token) {
  const instance = game.instance;
  const info = await attempt("fullcg.info", { instance });
  if (stale(token) || !info) return;
  body.innerHTML = `<div class="notice ${info.builtin === "none" ? "" : ""}">${icon(info.builtin === "none" ? "info" : "sparkle")}<div>${esc(t(FULLCG_TEXT[info.builtin] || FULLCG_TEXT.none))}</div></div>
    ${info.builtin === "editor" ? `<div class="row" style="margin-top:14px"><button class="btn primary" id="f-editor">${icon("edit")}${esc(t("Open save editor"))}</button></div>` : ""}
    ${info.builtin === "gallery" ? `<div class="card rows" style="margin-top:16px"><div class="item"><div class="text"><div class="title">${esc(t("Unlock the full gallery"))}</div>
      <div class="desc">${esc(t("Takes effect next time the game starts. Your saves are not changed."))}</div></div>
      <label class="switch"><input type="checkbox" id="f-gallery" ${info.galleryOn ? "checked" : ""}><span></span></label></div></div>` : ""}
    <div class="section-title">${esc(t("Import a full-CG save"))}</div>
    <div class="op-grid">
      ${opCard("search-zh", "search", t("Search the web (Chinese)"), t("Opens a web search for this game's full-CG save."))}
      ${opCard("search-ja", "globe", t("Search the web (Japanese)"), t("Japanese sites often have saves for newer titles."))}
      ${opCard("open", "folder", t("Open import folder"), t("Put the downloaded save files here."))}
      ${opCard("import", "download", t("Import saves"), t("Merge the files from the import folder. Current saves are backed up first."))}
    </div>
    <p class="hint" style="margin-top:16px">${esc(t("Only use saves from sources you trust. AliceHub never downloads saves by itself."))}</p>`;
  $("#f-editor") && ($("#f-editor").onclick = () => $(`[data-tab=editor]`)?.click());
  $("#f-gallery") && ($("#f-gallery").onchange = async e => {
    const on = await attempt("fullcg.gallery", { instance, on: e.target.checked });
    if (on === undefined) e.target.checked = !e.target.checked; else toast(on ? t("Gallery unlocked.") : t("Gallery unlock removed."), "good");
  });
  $("[data-op=search-zh]", body).onclick = () => attempt("fullcg.search", { instance, japanese: false });
  $("[data-op=search-ja]", body).onclick = () => attempt("fullcg.search", { instance, japanese: true });
  $("[data-op=open]", body).onclick = () => attempt("fullcg.openImport", { instance });
  $("[data-op=import]", body).onclick = async () => {
    if (!(await confirmDialog(t("Import saves"), t("Merge the files from the import folder. Current saves are backed up first.")))) return;
    if (await attempt("saves.run", { instance, op: "import" })) toast(t("Importing saves…"));
  };
}

const MOD_TEXT = {
  archive: ["Game data", "Replace or repair the game's data archives."],
  translation: ["Translation", "Install a Chinese or English translation patch."],
  uncensored: ["Uncensor patch", "Install a patch that restores uncensored images."],
};

async function tabMods(body, game, d, token) {
  const instance = game.instance;
  const s = await attempt("mods.state", { instance });
  if (stale(token) || !s) return;
  body.innerHTML = `${s.running ? `<div class="notice" style="margin-bottom:16px">${icon("info")}<div class="grow">${esc(t("A mod operation is running. See Tasks for progress."))}</div><button class="btn small" id="m-cancel">${esc(t("Cancel"))}</button></div>` : ""}
    ${!s.online ? `<div class="notice warn" style="margin-bottom:16px">${icon("warn")}<div class="grow">${esc(t("Online download is off, so only local archives can be installed."))}</div><button class="btn small" id="m-online">${esc(t("Settings"))}</button></div>` : ""}
    <div class="card rows">${s.categories.map(c => `<div class="item">${icon(c.kind === "translation" ? "globe" : c.kind === "archive" ? "disk" : "image")}
      <div class="text"><div class="title">${esc(c.label || t(MOD_TEXT[c.kind]?.[0] || c.kind))}
        ${c.installed ? `<span class="badge good" style="margin-left:8px">${esc(c.version ? tf("Installed {v}", { v: c.version }) : t("Installed"))}</span>` : ""}
        ${!c.stateOk ? `<span class="badge bad" style="margin-left:8px">${esc(t("State unreadable"))}</span>` : ""}</div>
        <div class="desc">${esc(t(MOD_TEXT[c.kind]?.[1] || ""))}</div></div>
      <button class="btn small" data-browse="${c.kind}" ${s.running || !s.online ? "disabled" : ""}>${icon("cloud", 15)}${esc(t("Browse online"))}</button>
      <button class="btn small" data-local="${c.kind}" ${s.running ? "disabled" : ""}>${icon("disk", 15)}${esc(t("From file…"))}</button>
      ${c.installed ? `<button class="btn small danger" data-remove="${c.kind}" ${s.running ? "disabled" : ""}>${esc(t("Remove"))}</button>` : ""}
      </div>`).join("") || `<div class="item"><div class="text hint">${esc(t("This game has no mods or patches."))}</div></div>`}</div>`;
  const refresh = () => tabMods(body, game, d, token);
  $("#m-cancel") && ($("#m-cancel").onclick = async () => { await attempt("mods.cancel"); refresh(); });
  $("#m-online") && ($("#m-online").onclick = () => go({ name: "settings", cat: "online" }));
  for (const b of $$("[data-browse]", body)) b.onclick = async () => {
    if (await attempt("mods.browse", { instance, kind: b.dataset.browse })) {
      modsBrowse = { instance, kind: b.dataset.browse };
      toast(t("Loading the release list…"));
      refresh();
    }
  };
  for (const b of $$("[data-local]", body)) b.onclick = async () => {
    const path = await attempt("app.pick", { kind: 1, title: t("Choose a mod archive") });
    if (!path) return;
    if (await attempt("mods.install", { instance, kind: b.dataset.local, archive: path })) { toast(t("Installing… see Tasks for progress.")); refresh(); }
  };
  for (const b of $$("[data-remove]", body)) b.onclick = async () => {
    if (!(await confirmDialog(t("Remove this mod?"), t("The original game files are restored."), t("Remove"), true))) return;
    if (await attempt("mods.remove", { instance, kind: b.dataset.remove })) refresh();
  };
}

let modsBrowse = null;

async function showReleases(instance, kind) {
  const rows = await attempt("mods.releases", { kind });
  if (!rows) return;
  if (!rows.length) { dialog({ title: t("No releases"), body: t("No release is available for this game yet.") }); return; }
  const html = `<table class="table"><thead><tr><th>${esc(t("Version"))}</th><th>${esc(t("Name"))}</th><th>${esc(t("Size"))}</th><th></th></tr></thead><tbody>
    ${rows.map(r => `<tr><td>${esc(r.version)}${r.patch ? ` <span class="badge">${esc(t("Patch"))}</span>` : ""}<div class="hint">${esc(r.group)}</div></td>
      <td class="selectable" style="overflow-wrap:anywhere">${esc(r.name)}</td><td style="white-space:nowrap">${esc(bytes(r.size))}</td>
      <td><button class="btn small primary" data-rel="${r.index}">${esc(t("Install"))}</button></td></tr>`).join("")}</tbody></table>`;
  dialog({
    title: t("Choose a release"), html, wide: true,
    buttons: [{ label: t("Close"), value: null, cancel: true }],
    onOpen: (root, close) => {
      for (const b of $$("[data-rel]", root)) b.onclick = async () => {
        if (await attempt("mods.install", { instance, kind, index: Number(b.dataset.rel) })) {
          close(null);
          toast(t("Installing… see Tasks for progress."));
          if (state.route.name === "game") render();
        }
      };
    },
  });
}

async function tabEditor(body, game, d, token) {
  const s = await attempt("editor.open", { instance: game.instance });
  if (stale(token) || !s) return;
  drawEditor(body, game, s, token);
}

let editorBody = null;

function drawEditor(body, game, s, token) {
  editorBody = { body, game, token };
  if (s.busy) {
    body.innerHTML = `<div class="row" style="padding:30px 0"><div class="spinner"></div><span>${esc(s.job || t("Working…"))}</span></div>`;
    return;
  }
  if (!s.supported) {
    body.innerHTML = `<div class="empty">${icon("edit")}<h2>${esc(t("Save editing is not available for this game"))}</h2></div>`;
    return;
  }
  const slots = s.slots || [];
  const fields = s.fields || [];
  body.innerHTML = `<div style="display:flex;gap:20px;align-items:flex-start">
    <div class="card" style="width:250px;flex:none;overflow:hidden"><div class="rows">
      ${s.global !== undefined ? `<div class="item clickable" data-slot="-1" style="min-height:44px;padding:10px 14px">${icon("globe", 18)}<div class="text"><div class="title">${esc(t("System data"))}</div><div class="desc">${esc(t("Unlocks, gallery and global flags"))}</div></div></div>` : ""}
      ${slots.map((p, i) => `<div class="item clickable" data-slot="${i}" style="min-height:44px;padding:10px 14px">${icon("save", 18)}<div class="text"><div class="title ellipsis">${esc(p.split(/[\\/]/).pop())}</div></div></div>`).join("")}
      ${!slots.length && s.scanOk ? `<div class="item"><div class="text hint">${esc(t("No saves found. Play the game once and save."))}</div></div>` : ""}
    </div></div>
    <div class="grow">
      ${s.loaded ? `<div class="row wrap" style="margin-bottom:14px">
          <div class="hint grow">${esc(s.global ? t("Editing system data") : t("Editing the selected save"))}</div>
          ${s.editBackup ? `<button class="btn small" data-job="restore-edit">${icon("refresh", 15)}${esc(t("Undo last edit"))}</button>` : ""}
        </div>
        ${(s.presets || []).length ? `<div class="row wrap" style="margin-bottom:16px">${s.presets.map((p, i) => `<button class="btn" data-preset="${i}">${icon("sparkle", 16)}${esc(p)}</button>`).join("")}</div>` : ""}
        <div class="fields">${fields.map(f => editorField(f)).join("")}</div>
        <div class="row" style="margin-top:16px;justify-content:flex-end"><button class="btn primary" id="e-apply" disabled>${esc(t("Save changes"))}</button></div>`
      : `<div class="empty" style="padding:40px">${icon("edit")}<p>${esc(t("Choose a save on the left to edit it."))}</p></div>`}
      <div class="section-title">${esc(t("Full unlock"))}</div>
      <div class="op-grid">
        ${opCard("install-unlock", "sparkle", t("Install full unlock"), t("Unlock every CG and scene. Saves are backed up first."))}
        ${s.unlockBackup ? opCard("restore-unlock", "refresh", t("Undo full unlock"), t("Restore the saves from before the unlock.")) : ""}
      </div>
    </div></div>`;
  const changes = {};
  const apply = $("#e-apply", body);
  for (const el of $$("[data-slot]", body)) el.onclick = async () => {
    const next = await attempt("editor.select", { slot: Number(el.dataset.slot) });
    if (next) drawEditor(body, game, next, token);
  };
  for (const input of $$("[data-key]", body)) {
    const f = fields.find(x => x.key === input.dataset.key);
    const onChange = () => {
      let value = input.type === "checkbox" ? (input.checked ? 1 : 0) : Number(input.value);
      const wrap = input.closest(".f");
      if (!Number.isFinite(value) || value < f.min || value > f.max) { wrap.style.borderColor = "var(--bad)"; delete changes[f.key]; }
      else if (value === f.value) { wrap.classList.remove("changed"); wrap.style.borderColor = ""; delete changes[f.key]; }
      else { wrap.classList.add("changed"); wrap.style.borderColor = ""; changes[f.key] = value; }
      if (apply) apply.disabled = !Object.keys(changes).length;
    };
    input.oninput = onChange;
    input.onchange = onChange;
  }
  for (const b of $$("[data-bulk]", body)) b.onclick = () => {
    const f = fields.find(x => x.key === b.dataset.bulk);
    changes[f.key] = f.max;
    b.closest(".f").classList.add("changed");
    if (apply) apply.disabled = false;
  };
  apply && (apply.onclick = async () => {
    const risky = fields.filter(f => f.highRisk && f.key in changes);
    if (risky.length && !(await confirmDialog(t("Apply risky changes?"), t("Some values can break story progress. A backup is kept so you can undo.")))) return;
    const next = await attempt("editor.apply", { changes });
    if (next) { toast(t("Saved."), "good"); drawEditor(body, game, next, token); }
  });
  for (const b of $$("[data-preset]", body)) b.onclick = async () => {
    if (!(await confirmDialog(b.textContent.trim(), t("Apply this preset to the selected save? A backup is kept so you can undo.")))) return;
    const next = await attempt("editor.apply", { preset: Number(b.dataset.preset) });
    if (next) { toast(t("Saved."), "good"); drawEditor(body, game, next, token); }
  };
  for (const b of $$("[data-job], [data-op]", body)) b.onclick = async () => {
    const job = b.dataset.job || b.dataset.op;
    const text = { "install-unlock": t("Install the full unlock? Saves are backed up first."), "restore-unlock": t("Restore the saves from before the unlock?"), "restore-edit": t("Undo the last edit?") };
    if (!(await confirmDialog(t("Save editor"), text[job] || ""))) return;
    const next = await attempt("editor.job", { job });
    if (next) drawEditor(body, game, next, token);
  };
}

function editorField(f) {
  const risk = f.highRisk ? ` <span class="badge note">${esc(t("Risky"))}</span>` : "";
  if (f.type === "flag")
    return `<div class="f"><label>${esc(f.label)}${risk}</label><label class="switch"><input type="checkbox" data-key="${esc(f.key)}" ${f.value ? "checked" : ""}><span></span></label></div>`;
  if (f.type === "bulk")
    return `<div class="f"><label>${esc(f.label)}${risk}</label><button class="btn small" data-bulk="${esc(f.key)}">${esc(t("Set all"))}</button></div>`;
  return `<div class="f"><label>${esc(f.label)}${risk}<div class="hint">${esc(f.min)} – ${esc(f.max)}</div></label>
    <input class="text" type="number" data-key="${esc(f.key)}" min="${f.min}" max="${f.max}" step="${f.type === "decimal" ? "any" : "1"}" value="${esc(f.value ?? "")}"></div>`;
}

async function tabController(body, game, d, token) {
  drawController(body, game ? game.instance : null, token);
}

async function drawController(body, instance, token) {
  const params = instance ? { instance } : {};
  const c = await attempt("controller.get", params);
  if ((token && stale(token)) || !c) return;
  const names = c.buttons;
  const usable = names.length - 1;  // the last name is "Unbound"
  const scopeText = { defaults: t("Using the default layout."), global: t("Using your global layout."), game: t("This game has its own layout."), unreadable: t("The saved layout could not be read; defaults are used.") };
  body.innerHTML = `<div class="notice" style="margin-bottom:16px">${icon("gamepad")}<div class="grow">${esc(scopeText[c.scope] || "")}
      ${instance ? ` ${esc(t("Changes here only affect this game."))}` : ` ${esc(t("Games without their own layout use this one."))}`}</div>
      <button class="btn small" id="c-reset">${esc(instance ? t("Use global layout") : t("Reset to defaults"))}</button></div>
    <div class="card"><table class="table"><thead><tr><th>${esc(t("Controller button"))}</th><th>${esc(t("Acts as"))}</th></tr></thead><tbody>
      ${names.slice(0, usable).map((n, i) => `<tr><td>${esc(t(n))}</td><td><select class="select" data-btn="${i}">
        ${names.map((m, j) => `<option value="${j}" ${c.binding[i] === j ? "selected" : ""}>${esc(t(m))}</option>`).join("")}</select></td></tr>`).join("")}
    </tbody></table></div>`;
  for (const s of $$("[data-btn]", body)) s.onchange = async () => {
    if (await attempt("controller.set", { ...params, button: Number(s.dataset.btn), to: Number(s.value) })) drawController(body, instance, token);
  };
  $("#c-reset", body).onclick = async () => {
    if (await attempt("controller.reset", params)) { toast(t("Saved."), "good"); drawController(body, instance, token); }
  };
}

/* ---- online ------------------------------------------------------------------------ */
const LANG_LABEL = { ja: "Japanese text", zh: "Chinese text", "zh-jp": "Chinese text (JP glyphs)", en: "English text" };

function onlineTitle(g) {
  return state.info.language === "zh" && g.titleZh ? g.titleZh : g.title;
}

function langBadge(g) {
  if (g.lang === "ja" && g.cnPatch) return `<span class="badge note">${esc(t("Japanese text · CN patch in Mods"))}</span>`;
  const tone = g.lang === "zh" || g.lang === "zh-jp" ? "good" : "";
  return `<span class="badge ${tone}">${esc(t(LANG_LABEL[g.lang] || g.lang))}</span>`;
}

async function loadOnline() {
  const data = await attempt("online.catalog");
  if (data) state.online = data;
  return data;
}

async function viewOnline(token) {
  setToolbar(`<h1>${esc(t("Online download"))}</h1><div class="grow"></div>`);
  $("#content").innerHTML = "";
  await loadOnline();
  if (stale(token) || !state.online) return;
  if (!state.online.consent) { drawOnlineConsent(); return; }
  setToolbar(`<h1>${esc(t("Online download"))}</h1>
    <div class="segmented" id="on-filter">
      ${[["all", "All"], ["zh", "Has Chinese"], ["nozh", "No Chinese"]].map(([id, l]) => `<button data-f="${id}" class="${state.onlineFilter === id ? "on" : ""}">${esc(t(l))}</button>`).join("")}
    </div>
    <div class="grow"></div>
    <label class="field search wide">${icon("search")}<input id="on-search" type="search" placeholder="${esc(t("Search titles (Chinese, Japanese or English)"))}" value="${esc(state.onlineQuery)}" spellcheck="false"><kbd>Ctrl F</kbd></label>`);
  const search = $("#on-search");
  search.oninput = debounce(() => { state.onlineQuery = search.value; drawOnlineList(); }, 80);
  for (const b of $$("[data-f]")) b.onclick = () => {
    state.onlineFilter = b.dataset.f;
    $$("[data-f]").forEach(x => x.classList.toggle("on", x === b));
    drawOnlineList();
  };
  $("#content").innerHTML = `<div class="split"><div class="list" id="on-list"></div><aside class="drawer" id="on-drawer" hidden></aside></div>`;
  drawOnlineList();
  if (state.onlineSelected) selectOnline(state.onlineSelected);
}

function drawOnlineConsent() {
  $("#content").innerHTML = `<div class="page narrow"><div class="empty">${icon("cloud")}
    <h2>${esc(t("Download free games"))}</h2>
    <p>${esc(t("AliceSoft released many of its older games for free. AliceHub can download and install them for you."))}</p>
    <p class="hint">${esc(t("Downloads come from the publisher's distribution servers. Read the terms before you turn this on."))}</p>
    <div class="row"><button class="btn primary" id="on-enable">${icon("check")}${esc(t("Agree and turn on"))}</button>
      <button class="btn" id="on-terms">${icon("external")}${esc(t("Read the terms"))}</button></div></div></div>`;
  $("#on-terms").onclick = () => attempt("app.openUrl", { url: TERMS_URL });
  $("#on-enable").onclick = async () => {
    if (await attempt("online.setConsent", { enabled: true })) render();
  };
}

const TERMS_URL = "https://github.com/TomorrowX6/AliceHub/blob/main/docs/online-download-terms.md";

function onlineGames() {
  const q = state.onlineQuery.trim().toLowerCase();
  return state.online.games.filter(g => {
    const zh = g.lang === "zh" || g.lang === "zh-jp";
    if (state.onlineFilter === "zh" && !zh) return false;
    if (state.onlineFilter === "nozh" && zh) return false;
    return !q || [g.title, g.titleZh, g.titleJa, g.id].some(s => s && s.toLowerCase().includes(q));
  });
}

function drawOnlineList() {
  const list = $("#on-list");
  if (!list) return;
  const games = onlineGames();
  list.innerHTML = `<div class="page">
    ${!state.online.recoveryOk ? `<div class="notice bad" style="margin-bottom:16px">${icon("warn")}<div>${esc(t("An earlier download could not be cleaned up. Open Tasks to retry or clear it."))}</div></div>` : ""}
    <div class="lib-bar"><span class="count">${esc(tf("{n} games", { n: games.length }))}</span></div>
    ${games.length ? `<div class="grid" style="--tile:150px">${games.map(g => `<div class="tile ${state.onlineSelected === g.id ? "selected" : ""}" data-online="${esc(g.id)}" tabindex="0">
      <div class="art" data-art="online:${esc(g.id)}">${artBox("online", g.id, onlineTitle(g))}</div>
      <div class="name">${esc(onlineTitle(g))}</div>
      <div class="row wrap" style="gap:6px;margin-top:6px">${langBadge(g)}${g.installed ? `<span class="badge primary">${icon("check", 12)}${esc(t("Installed"))}</span>` : ""}</div></div>`).join("")}</div>`
    : `<div class="empty">${icon("search")}<h2>${esc(t("No matching games"))}</h2></div>`}</div>`;
  hydrateArt(list);
  for (const el of $$("[data-online]", list)) {
    el.onclick = () => selectOnline(el.dataset.online);
    el.onkeydown = e => { if (e.key === "Enter") selectOnline(el.dataset.online); };
  }
}

let previewTimer = 0;

async function selectOnline(id) {
  const g = state.online?.games.find(x => x.id === id);
  const drawer = $("#on-drawer");
  if (!g || !drawer) return;
  state.onlineSelected = id;
  $$("[data-online]").forEach(x => x.classList.toggle("selected", x.dataset.online === id));
  drawer.hidden = false;
  const titles = [[t("Chinese title"), g.titleZh], [t("Japanese title"), g.titleJa], [t("English title"), g.title]].filter(([, v]) => v);
  drawer.innerHTML = `<button class="btn icon-only ghost close" id="d-close" title="${esc(t("Close"))} (Esc)">${icon("close")}</button>
    <div class="head"><div class="thumb" data-art="online:${esc(g.id)}">${artBox("online", g.id, onlineTitle(g))}</div>
      <div class="grow"><h3 class="selectable">${esc(onlineTitle(g))}</h3><div class="row wrap" style="gap:6px">${langBadge(g)}</div></div></div>
    <div class="body">
      <div class="kv" style="grid-template-columns:90px 1fr">${titles.map(([k, v]) => `<div class="k">${esc(k)}</div><div class="selectable">${esc(v)}</div>`).join("")}</div>
      <div id="d-plan"></div>
    </div>`;
  hydrateArt(drawer);
  $("#d-close").onclick = closeOnlineDrawer;
  drawPlan(g);
}

function closeOnlineDrawer() {
  state.onlineSelected = null;
  clearTimeout(previewTimer);
  const drawer = $("#on-drawer");
  if (drawer) drawer.hidden = true;
  $$("[data-online]").forEach(x => x.classList.remove("selected"));
}

async function drawPlan(g) {
  const box = $("#d-plan");
  if (!box) return;
  const task = state.onlineTask;
  if (g.installed) {
    const game = state.library.games.find(x => x.gameId === g.id || x.name === g.id);
    box.innerHTML = `<div class="notice">${icon("check")}<div>${esc(t("This game is in your library."))}</div></div>
      ${game ? `<div class="row" style="margin-top:14px"><button class="btn primary" id="d-play">${icon("play")}${esc(t("Play"))}</button><button class="btn" id="d-open">${esc(t("Details"))}</button></div>` : ""}`;
    if (game) { $("#d-play").onclick = () => launch(game.instance); $("#d-open").onclick = () => openGame(game.instance); }
    return;
  }
  if (task && task.id === g.id && task.state !== "idle" && task.state !== "completed" && task.state !== "canceled") {
    box.innerHTML = `<div class="notice">${icon("download")}<div class="grow">${esc(t("This game is downloading."))}</div><button class="btn small" id="d-tasks">${esc(t("Open Tasks"))}</button></div>`;
    $("#d-tasks").onclick = () => go({ name: "tasks" });
    return;
  }
  box.innerHTML = `<div class="row"><div class="spinner"></div><span class="hint">${esc(t("Checking download size…"))}</span></div>`;
  clearTimeout(previewTimer);
  let p;
  try {
    p = await call("online.inspect", { id: g.id });
  } catch (error) {
    if (state.onlineSelected === g.id) box.innerHTML = `<div class="notice bad">${icon("warn")}<div>${esc(error.message)}</div></div>`;
    return;
  }
  const poll = async () => {
    if (state.onlineSelected !== g.id || !$("#d-plan")) return;
    if (!p.ready) {
      previewTimer = setTimeout(async () => { p = await call("online.preview", { id: g.id }).catch(() => p); poll(); }, 400);
      return;
    }
    if (!p.okay) {
      box.innerHTML = `<div class="notice bad">${icon("warn")}<div class="grow">${esc(p.error || t("Could not reach the download server."))}</div></div>
        <div class="row" style="margin-top:12px"><button class="btn" id="d-retry">${icon("refresh")}${esc(t("Try again"))}</button></div>`;
      $("#d-retry").onclick = () => drawPlan(g);
      return;
    }
    const plan = p.plan;
    const need = plan.downloadBytes + plan.stageBytes;
    const lowSpace = plan.availableBytes > 0 && need > plan.availableBytes;
    box.innerHTML = `<div class="card card-pad"><div class="kv" style="grid-template-columns:110px 1fr">
        <div class="k">${esc(t("Engine"))}</div><div>${esc(plan.engineLabel)}</div>
        <div class="k">${esc(t("Folder"))}</div><div class="mono">${esc(plan.folder)}</div>
        <div class="k">${esc(t("Download"))}</div><div>${esc(bytes(plan.downloadBytes))}</div>
        <div class="k">${esc(t("Disk space"))}</div><div>${esc(tf("{need} needed · {free} free", { need: bytes(need), free: bytes(plan.availableBytes) }))}</div>
      </div></div>
      ${plan.conflict ? `<div class="notice warn" style="margin-top:12px">${icon("warn")}<div>${esc(t("A different game already uses this folder. Rename or delete it first."))}</div></div>` : ""}
      ${lowSpace ? `<div class="notice warn" style="margin-top:12px">${icon("warn")}<div>${esc(t("There may not be enough free space."))}</div></div>` : ""}
      <div class="row" style="margin-top:16px"><button class="btn primary big" id="d-install" ${plan.conflict ? "disabled" : ""}>${icon("download", 20)}${esc(t("Download and install"))}</button></div>
      <p class="hint">${esc(t("The download keeps going while you use the rest of AliceHub, and can be paused in Tasks."))}</p>`;
    $("#d-install").onclick = async () => {
      if (await attempt("online.install", { id: g.id })) {
        toast(tf("Downloading {title}…", { title: onlineTitle(g) }));
        state.onlineTask = await attempt("online.task") || state.onlineTask;
        drawPlan(g);
      }
    };
  };
  poll();
}

/* ---- import ---------------------------------------------------------------------------- */
async function pickAndImport(kind) {
  const path = await attempt("app.pick", { kind, title: kind ? t("Choose a game archive or disc image") : t("Choose a game folder") });
  if (!path) return;
  if (await attempt("import.start", { path })) {
    toast(t("Importing… see Tasks for progress."));
    if (state.route.name === "import") render();
  }
}

async function viewImport(token) {
  setToolbar(`<h1>${esc(t("Import games"))}</h1><div class="grow"></div>`);
  if (!state.libraryLoaded) await loadLibrary();
  if (stale(token)) return;
  const importing = state.progress.find(p => p.id === "local-import.copy" && p.state === "active");
  $("#content").innerHTML = `<div class="page narrow">
    <p class="hint" style="margin-top:0">${esc(t("AliceHub copies the game into its own data folder, so the original can stay where it is."))}</p>
    ${importing ? `<div class="card task" style="margin-bottom:18px"><div class="spinner"></div><div class="grow"><div style="font-weight:600">${esc(importing.title)}</div><div class="hint">${esc(importing.detail)}</div></div><button class="btn" id="i-cancel">${esc(t("Cancel"))}</button></div>` : ""}
    <div class="op-grid" style="grid-template-columns:1fr 1fr">
      <button class="op" id="i-folder" style="padding:22px" ${importing ? "disabled" : ""}>${icon("folder")}<div><div class="title">${esc(t("Import a game folder"))}</div>
        <div class="desc">${esc(t("A folder with the installed game, for example one with System40.exe or .ald files."))}</div></div></button>
      <button class="op" id="i-archive" style="padding:22px" ${importing ? "disabled" : ""}>${icon("disk")}<div><div class="title">${esc(t("Import an archive or disc image"))}</div>
        <div class="desc">${esc(t("ZIP, ISO, MDF or a PC-98 floppy image (FDI, HDI, HDM)."))}</div></div></button>
    </div>
    <div class="section-title">${esc(t("Or copy games in yourself"))}</div>
    <div class="card rows">${state.library.engines.map(e => `<div class="item"><div class="text"><div class="title">${esc(e.label)}</div>
        <div class="desc mono ellipsis" title="${esc(e.folder || "")}">${esc(e.folder || "")}</div></div>
        <button class="btn small" data-engine="${esc(e.id)}">${icon("folder", 15)}${esc(t("Open"))}</button></div>`).join("")}</div>
    <p class="hint">${esc(t("Put each game in its own folder inside the engine's folder, then rescan the library (F5)."))}</p></div>`;
  $("#i-folder").onclick = () => pickAndImport(0);
  $("#i-archive").onclick = () => pickAndImport(1);
  $("#i-cancel") && ($("#i-cancel").onclick = () => attempt("import.cancel"));
  for (const b of $$("[data-engine]")) b.onclick = () => attempt("library.openFolder", { engine: b.dataset.engine });
}

/* ---- tasks -------------------------------------------------------------------------------- */
function cancelFor(id) {
  if (id === "local-import.copy") return () => attempt("import.cancel");
  if (id === "saves.operation") return () => attempt("saves.cancel");
  if (id === "mods.overlay") return () => attempt("mods.cancel");
  if (id === "online.install") return () => onlineAction("cancel");
  return null;
}

async function onlineAction(action) {
  const task = await attempt("online.taskAction", { action });
  if (task) state.onlineTask = task;
  if (state.route.name === "tasks") drawTasks();
}

async function viewTasks(token) {
  setToolbar(`<h1>${esc(t("Tasks"))}</h1><div class="grow"></div>`);
  const [list, task] = await Promise.all([attempt("progress.list"), attempt("online.task")]);
  if (stale(token)) return;
  if (list) state.progress = list;
  if (task) state.onlineTask = task;
  renderNav();
  drawTasks();
}

function drawTasks() {
  if (state.route.name !== "tasks") return;
  const items = state.progress;
  const task = state.onlineTask;
  const content = $("#content");
  if (!items.length) {
    content.innerHTML = `<div class="page narrow"><div class="empty">${icon("tasks")}<h2>${esc(t("Nothing running"))}</h2>
      <p>${esc(t("Downloads, imports and save operations show up here."))}</p></div></div>`;
    return;
  }
  content.innerHTML = `<div class="page narrow"><div class="card">${items.map(p => {
    const pct = p.permille > 0 ? Math.min(100, p.permille / 10) : 0;
    const cls = p.state === "failed" ? "failed" : p.state === "done" ? "done" : pct ? "" : "indeterminate";
    const online = p.id === "online.install" && task;
    const buttons = [];
    if (p.state === "active") {
      if (online && task.state === "active" && !task.clearing) buttons.push(`<button class="btn small" data-oa="pause">${icon("pause", 15)}${esc(t("Pause"))}</button>`);
      if (cancelFor(p.id) && !(online && task.clearing)) buttons.push(`<button class="btn small" data-cancel="${esc(p.id)}">${esc(t("Cancel"))}</button>`);
    } else {
      if (online && (task.state === "paused" || task.state === "failed")) {
        if (task.canRetry) buttons.push(`<button class="btn small primary" data-oa="retry">${icon("refresh", 15)}${esc(t(task.state === "paused" ? "Resume" : "Retry"))}</button>`);
        buttons.push(`<button class="btn small danger" data-oa="clear">${esc(t("Delete download"))}</button>`);
      } else {
        buttons.push(`<button class="btn small ghost icon-only" data-dismiss="${esc(p.id)}" title="${esc(t("Dismiss"))}">${icon("close", 15)}</button>`);
      }
    }
    const status = p.state === "failed" ? `<span class="badge bad">${esc(t("Failed"))}</span>` : p.state === "done" ? `<span class="badge good">${esc(t("Done"))}</span>`
      : online && task.state === "paused" ? `<span class="badge note">${esc(t("Paused"))}</span>` : pct ? `<span class="hint">${pct.toFixed(1)}%</span>` : "";
    return `<div class="task"><div class="grow"><div class="row"><div style="font-weight:600" class="grow ellipsis">${esc(p.title)}</div>${status}</div>
      ${p.state === "active" || pct ? `<div class="bar ${cls}"><i style="width:${p.state === "done" ? 100 : pct}%"></i></div>` : ""}
      <div class="hint selectable" style="overflow-wrap:anywhere">${esc(p.detail)}</div></div>${buttons.join("")}</div>`;
  }).join("")}</div></div>`;
  for (const b of $$("[data-oa]", content)) b.onclick = () => onlineAction(b.dataset.oa);
  for (const b of $$("[data-cancel]", content)) b.onclick = () => cancelFor(b.dataset.cancel)?.();
  for (const b of $$("[data-dismiss]", content)) b.onclick = async () => {
    if (b.dataset.dismiss === "online.install" && task && task.state !== "active") await onlineAction("dismiss");
    else await attempt("progress.dismiss", { id: b.dataset.dismiss });
    const list = await attempt("progress.list");
    if (list) { state.progress = list; renderNav(); drawTasks(); }
  };
}

/* ---- settings ------------------------------------------------------------------------------- */
const SETTING_CATS = [
  { id: "general", label: "General", icon: "settings" },
  { id: "online", label: "Online", icon: "cloud" },
  { id: "controller", label: "Controller", icon: "gamepad" },
  { id: "storage", label: "Storage", icon: "disk" },
  { id: "about", label: "Help & about", icon: "info" },
];

async function viewSettings(token) {
  setToolbar(`<h1>${esc(t("Settings"))}</h1><div class="grow"></div>`);
  const s = await attempt("settings.get");
  if (stale(token) || !s) return;
  state.settings = s;
  const cat = SETTING_CATS.some(c => c.id === state.route.cat) ? state.route.cat : "general";
  $("#content").innerHTML = `<div class="settings"><nav class="cats">${SETTING_CATS.map(c => `<button data-cat="${c.id}" class="${c.id === cat ? "on" : ""}">${icon(c.icon, 18)}${esc(t(c.label))}</button>`).join("")}</nav>
    <div class="panel" id="set-panel"></div></div>`;
  for (const b of $$("[data-cat]")) b.onclick = () => {
    state.route = { name: "settings", cat: b.dataset.cat };
    $$("[data-cat]").forEach(x => x.classList.toggle("on", x === b));
    drawSettings(b.dataset.cat, token);
  };
  drawSettings(cat, token);
}

function settingRow(title, desc, control) {
  return `<div class="item"><div class="text"><div class="title">${esc(title)}</div>${desc ? `<div class="desc">${esc(desc)}</div>` : ""}</div>${control}</div>`;
}

function toggle(id, on) {
  return `<label class="switch"><input type="checkbox" id="${id}" ${on ? "checked" : ""}><span></span></label>`;
}

async function saveSetting(params) {
  const s = await attempt("settings.set", params);
  if (s) state.settings = s;
  return s;
}

async function drawSettings(cat, token) {
  const panel = $("#set-panel");
  const s = state.settings;
  const theme = state.prefs.theme || "dark";
  if (cat === "general") {
    panel.innerHTML = `<div class="page"><h2>${esc(t("General"))}</h2><div class="section-title"></div>
      <div class="card rows">
        ${settingRow(t("Language"), t("Language of AliceHub and the in-game F1 menu."), `<select class="select" id="s-lang"><option value="zh" ${s.language === "zh" ? "selected" : ""}>简体中文</option><option value="en" ${s.language === "en" ? "selected" : ""}>English</option></select>`)}
        ${settingRow(t("Theme"), "", `<div class="segmented" id="s-theme"><button data-theme="dark" class="${theme === "dark" ? "on" : ""}">${esc(t("Dark"))}</button><button data-theme="light" class="${theme === "light" ? "on" : ""}">${esc(t("Light"))}</button></div>`)}
        ${settingRow(t("Library order"), "", `<select class="select" id="s-sort"><option value="name" ${s.sort === "name" ? "selected" : ""}>${esc(t("Sort by name"))}</option><option value="engine" ${s.sort === "engine" ? "selected" : ""}>${esc(t("Sort by engine"))}</option></select>`)}
        ${settingRow(t("Full screen"), t("Also F11."), toggle("s-full", s.fullscreen))}
      </div>
      <div class="section-title">${esc(t("Games"))}</div>
      <div class="card rows">
        ${settingRow(t("Game text font"), t("The font games use for text. The system font follows your Windows font settings."), `<select class="select" id="s-font"><option value="0" ${!s.fontMode ? "selected" : ""}>${esc(t("System font"))}</option><option value="1" ${s.fontMode ? "selected" : ""}>${esc(t("Bundled fonts"))}</option></select>`)}
      </div></div>`;
    $("#s-lang").onchange = async e => {
      if (await saveSetting({ language: e.target.value })) {
        state.info.language = e.target.value;
        setLanguage(e.target.value);
        state.libraryLoaded = false;
        renderNav();
        render();
      }
    };
    for (const b of $$("[data-theme]", panel)) b.onclick = () => {
      setPref("theme", b.dataset.theme);
      applyTheme();
      $$("[data-theme]", panel).forEach(x => x.classList.toggle("on", x === b));
    };
    $("#s-sort").onchange = async e => { if (await saveSetting({ sort: e.target.value })) state.libraryLoaded = false; };
    $("#s-full").onchange = async e => { await attempt("app.fullscreen", { on: e.target.checked }); };
    $("#s-font").onchange = async e => { if (await saveSetting({ fontMode: Number(e.target.value) })) toast(t("Saved."), "good"); };
  } else if (cat === "online") {
    panel.innerHTML = `<div class="page"><h2>${esc(t("Online"))}</h2><div class="section-title"></div>
      <div class="card rows">
        ${settingRow(t("Online download"), t("Download the free games and mods from their official sources."), toggle("s-online", s.online))}
        ${settingRow(t("Check for updates"), s.updateTag ? tf("A new version is available: {tag}", { tag: s.updateTag }) : t("Look for a new AliceHub release when it starts."), toggle("s-update", s.updateCheck))}
        <div class="item clickable" id="s-terms"><div class="text"><div class="title">${esc(t("Online download terms"))}</div></div>${icon("external")}</div>
        ${s.updateTag ? `<div class="item clickable" id="s-release"><div class="text"><div class="title">${esc(t("Open the release page"))}</div></div>${icon("external")}</div>` : ""}
      </div></div>`;
    $("#s-online").onchange = async e => {
      const ok = await attempt("online.setConsent", { enabled: e.target.checked });
      if (ok === undefined) e.target.checked = !e.target.checked;
      else { state.settings.online = e.target.checked; state.online = null; }
    };
    $("#s-update").onchange = e => saveSetting({ updateCheck: e.target.checked });
    $("#s-terms").onclick = () => attempt("app.openUrl", { url: TERMS_URL });
    $("#s-release") && ($("#s-release").onclick = () => attempt("app.openUrl", { url: "https://github.com/TomorrowX6/AliceHub/releases/latest" }));
  } else if (cat === "controller") {
    panel.innerHTML = `<div class="page"><h2>${esc(t("Controller"))}</h2><p class="hint">${esc(t("Map controller buttons for all games. Each game can override this on its Controller tab."))}</p><div id="s-ctrl"></div></div>`;
    drawController($("#s-ctrl"), null, token);
  } else if (cat === "storage") {
    panel.innerHTML = `<div class="page"><h2>${esc(t("Storage"))}</h2><div class="section-title"></div><div id="s-store"><div class="row"><div class="spinner"></div><span class="hint">${esc(t("Measuring…"))}</span></div></div></div>`;
    const info = await attempt("storage.info");
    if (stale(token) || !info || !$("#s-store")) return;
    drawStorage(info);
  } else {
    panel.innerHTML = `<div class="page"><h2>${esc(t("Help & about"))}</h2><div class="section-title"></div>
      <div class="card card-pad row" style="gap:16px"><img src="${$(".brand-logo").src}" alt="" style="width:56px;height:56px;border-radius:50%">
        <div class="grow"><div style="font-size:18px;font-weight:600">AliceHub</div><div class="hint">${esc(tf("Version {v}", { v: state.info.version }))}</div></div>
        <button class="btn" id="s-gh">${icon("external")}GitHub</button></div>
      <div class="section-title">${esc(t("Troubleshooting"))}</div>
      <div class="card rows">
        <div class="item clickable" id="s-log">${icon("list")}<div class="text"><div class="title">${esc(t("View error log"))}</div><div class="desc">${esc(t("Recent launch and install errors."))}</div></div>${icon("chevron")}</div>
        <div class="item clickable" id="s-export">${icon("external")}<div class="text"><div class="title">${esc(t("Export error report"))}</div><div class="desc">${esc(t("Write a report file you can attach to a bug report."))}</div></div>${icon("chevron")}</div>
        <div class="item clickable" id="s-data">${icon("folder")}<div class="text"><div class="title">${esc(t("Open data folder"))}</div><div class="desc mono">${esc(s.root)}</div></div>${icon("chevron")}</div>
      </div>
      <div class="section-title">${esc(t("Keyboard shortcuts"))}</div>
      <div class="card card-pad"><div class="kv" style="grid-template-columns:170px 1fr">
        ${[["Ctrl+1 … 4", "Switch pages"], ["Ctrl+F", "Search"], ["Enter", "Play the selected game"], ["Arrow keys", "Move the selection"], ["F5", "Rescan library"], ["F11", "Full screen"], ["Alt+←", "Back"], ["Ctrl+,", "Settings"]]
          .map(([k, v]) => `<div><kbd class="key">${esc(k)}</kbd></div><div>${esc(t(v))}</div>`).join("")}
      </div></div>
      <div class="section-title">${esc(t("Open-source licenses"))}</div>
      <div class="card rows" id="s-lic"></div></div>`;
    $("#s-gh").onclick = () => attempt("app.openUrl", { url: "https://github.com/TomorrowX6/AliceHub" });
    $("#s-log").onclick = async () => {
      const log = await attempt("support.log");
      if (log === undefined) return;
      dialog({ title: t("Error log"), html: log ? `<pre class="mono">${esc(log)}</pre>` : esc(t("No errors recorded.")), wide: !!log });
    };
    $("#s-export").onclick = async () => {
      const path = await attempt("support.export");
      if (path) dialog({ title: t("Report exported"), body: path, buttons: [{ label: t("Close"), value: false, cancel: true }, { label: t("Open folder"), value: true, kind: "primary" }] })
        .then(open => open && attempt("app.openData"));
    };
    $("#s-data").onclick = () => attempt("app.openData");
    const names = await attempt("support.licenses");
    if (stale(token) || !names || !$("#s-lic")) return;
    $("#s-lic").innerHTML = names.map(n => `<div class="item clickable" data-lic="${esc(n)}" style="min-height:44px;padding:10px 18px"><div class="text">${esc(n.replace(/\.txt$/i, ""))}</div>${icon("chevron")}</div>`).join("")
      || `<div class="item"><div class="text hint">—</div></div>`;
    for (const el of $$("[data-lic]")) el.onclick = async () => {
      const text = await attempt("support.license", { name: el.dataset.lic });
      if (text !== undefined) dialog({ title: el.dataset.lic, html: `<pre class="mono">${esc(text)}</pre>`, wide: true });
    };
  }
}

function drawStorage(info) {
  const box = $("#s-store");
  const used = info.capacity > 0 ? 100 - (info.free / info.capacity) * 100 : 0;
  box.innerHTML = `<div class="stat-grid">
      ${[["Games", info.games], ["Saves", info.saves], ["Cache", info.cache], ["Free space", info.free]].map(([k, v]) => `<div class="card stat"><div class="hint">${esc(t(k))}</div><div class="v">${esc(info.sizesOk || k === "Free space" ? bytes(v) : "—")}</div></div>`).join("")}
    </div>
    ${info.volumeOk ? `<div style="margin-top:16px"><div class="bar" style="height:8px"><i style="width:${used}%"></i></div><div class="hint" style="margin-top:6px">${esc(tf("{free} free of {total}", { free: bytes(info.free), total: bytes(info.capacity) }))}</div></div>` : ""}
    <div class="card rows" style="margin-top:20px">
      ${settingRow(t("Clear cache"), t("Removes downloaded installers and temporary files. Games and saves are kept."), `<button class="btn" id="s-clear" ${info.cache > 0 ? "" : "disabled"}>${esc(t("Clear"))}</button>`)}
      <div class="item clickable" id="s-open">${icon("folder")}<div class="text"><div class="title">${esc(t("Open data folder"))}</div><div class="desc mono">${esc(state.settings.root)}</div></div>${icon("chevron")}</div>
    </div>`;
  $("#s-clear").onclick = async () => {
    if (!(await confirmDialog(t("Clear cache"), t("Removes downloaded installers and temporary files. Games and saves are kept."), t("Clear")))) return;
    const next = await attempt("storage.info", { clear: true });
    if (next) { toast(next.cleared ? t("Cache cleared.") : t("Nothing to clear."), "good"); drawStorage(next); }
  };
  $("#s-open").onclick = () => attempt("app.openData");
}

/* ---- events from the core --------------------------------------------------------------------- */
const refreshLibrary = debounce(async () => {
  await loadLibrary();
  if (state.route.name === "library") drawLibrary();
  if (state.route.name === "online" && state.online) { await loadOnline(); drawOnlineList(); }
}, 120);

const handlers = {
  library() { refreshLibrary(); },
  progress(list) {
    const importing = p => p.some(x => x.id === "local-import.copy" && x.state === "active");
    const was = importing(state.progress);
    state.progress = list || [];
    if (state.route.name === "import" && was !== importing(state.progress)) render();
    renderNav();
    if (state.route.name === "tasks") drawTasks();
  },
  online(task) {
    const before = state.onlineTask;
    state.onlineTask = task;
    if (state.route.name === "tasks") drawTasks();
    if (task && task.state === "completed" && (!before || before.state !== "completed")) refreshLibrary();
    if (state.route.name === "online" && state.onlineSelected) {
      const g = state.online?.games.find(x => x.id === state.onlineSelected);
      if (g && task && task.id === g.id && (!before || before.state !== task.state)) drawPlan(g);
    }
  },
  job(j) {
    if (!j) return;
    if (j.kind === "import") {
      if (j.ok && j.game) {
        toast(tf("{title} was added to your library.", { title: j.game.title }), "good");
        loadLibrary().then(() => openGame(j.game.instance));
      } else if (j.canceled) toast(t("Import canceled"));
      else dialog({ title: t("Import failed"), body: j.detail });
      if (state.route.name === "import") render();
      return;
    }
    if (j.kind === "mods" && j.op === "browse") {
      if (j.ok && modsBrowse && modsBrowse.instance === j.instance) showReleases(j.instance, modsBrowse.kind);
      else if (!j.ok && !j.canceled) dialog({ title: t("Could not load releases"), body: j.detail });
      modsBrowse = null;
    } else if (j.kind === "editor") {
      if (editorBody && editorBody.body.isConnected)
        attempt("editor.state").then(s => s && drawEditor(editorBody.body, editorBody.game, s, editorBody.token));
      if (j.detail) toast(j.detail, j.ok ? "good" : "bad");
      return;
    } else if (j.ok) {
      if (j.detail) toast(j.detail, "good");
    } else if (!j.canceled) {
      dialog({ title: t("Operation failed"), body: j.detail });
    }
    if (j.kind === "saves" && j.ok && pendingOpen.has("saves")) {
      const p = pendingOpen.get("saves");
      pendingOpen.delete("saves");
      if (p.instance === j.instance) attempt("saves.open", p);
    }
    if (j.kind === "copy" || j.kind === "delete") refreshLibrary();
    if (state.route.name === "game" && state.route.instance === j.instance && ["saves", "mods"].includes(state.route.tab)) render();
  },
  toast(d) { if (d) toast(d.message); },
  dialog(d) { if (d) dialog({ title: d.title, body: d.detail }); },
  game(d) {
    if (d && !d.running) hideRunning();
  },
  screen() { /* core modules ask for follow-up screens; the page already shows them */ },
};

window.hubEvent = (name, data) => {
  try { handlers[name]?.(data); } catch (error) { console.error(error); }
};

/* ---- keyboard ------------------------------------------------------------------------------------- */
function moveSelection(dx, dy) {
  const tiles = $$("#content [data-game]");
  if (!tiles.length) return;
  let index = tiles.findIndex(el => el.dataset.game === state.selected);
  if (index < 0) { selectGame(tiles[0].dataset.game, tiles[0]); return; }
  let columns = 1;
  if (state.view === "grid") {
    const top = tiles[0].offsetTop;
    columns = tiles.findIndex(el => el.offsetTop !== top);
    if (columns < 0) columns = tiles.length;
  }
  index = Math.max(0, Math.min(tiles.length - 1, index + dx + dy * columns));
  selectGame(tiles[index].dataset.game, tiles[index]);
}

document.addEventListener("keydown", e => {
  if (openDialogs || state.gameRunning) return;
  const typing = e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement || e.target instanceof HTMLTextAreaElement;
  const mod = e.ctrlKey || e.metaKey;
  if (e.key === "Escape") {
    if ($(".menu")) { closeMenu(); return; }
    if (typing && e.target.type === "search" && e.target.value) { e.target.value = ""; e.target.dispatchEvent(new Event("input")); return; }
    if (state.route.name === "online" && state.onlineSelected) { closeOnlineDrawer(); return; }
    if (state.route.name === "game") { goBack(); return; }
  }
  if (mod && e.key >= "1" && e.key <= "4") { e.preventDefault(); go({ name: NAV[Number(e.key) - 1].id }); return; }
  if (mod && e.key === ",") { e.preventDefault(); go({ name: "settings" }); return; }
  if (mod && (e.key === "f" || e.key === "F")) {
    e.preventDefault();
    const field = $("#toolbar input[type=search]");
    if (field) { field.focus(); field.select(); }
    return;
  }
  if (e.key === "F11") { e.preventDefault(); attempt("app.fullscreen", {}); return; }
  if (e.key === "F5") { e.preventDefault(); if (state.route.name === "library") rescan(); else render(); return; }
  if (e.altKey && e.key === "ArrowLeft") { e.preventDefault(); goBack(); return; }
  if (e.altKey && e.key === "ArrowRight") { e.preventDefault(); goForward(); return; }
  if (mod && (e.key === "r" || e.key === "p" || e.key === "s" || e.key === "u")) { e.preventDefault(); return; }
  if (typing) {
    if (e.key === "ArrowDown" && e.target.id === "lib-search") { e.preventDefault(); moveSelection(0, 0); }
    return;
  }
  if (state.route.name === "library") {
    const arrows = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] };
    if (arrows[e.key]) { e.preventDefault(); moveSelection(...arrows[e.key]); return; }
    if (e.key === "Enter" && state.selected) { e.preventDefault(); e.shiftKey ? openGame(state.selected) : launch(state.selected); return; }
    if (e.key === "Delete" && state.selected) { e.preventDefault(); deleteGame(state.selected); return; }
    if ((e.key === "ContextMenu" || (e.shiftKey && e.key === "F10")) && state.selected) {
      e.preventDefault();
      const el = $(`[data-game="${CSS.escape(state.selected)}"]`);
      const r = el?.getBoundingClientRect();
      if (r) gameMenu(state.selected, r.left + 20, r.top + 20);
      return;
    }
    if (e.key.length === 1 && !mod && !e.altKey && /\S/.test(e.key)) {
      const field = $("#lib-search");
      if (field) { field.focus(); }
    }
  }
});

// Mouse back / forward buttons.
document.addEventListener("mouseup", e => {
  if (e.button === 3) { e.preventDefault(); goBack(); }
  if (e.button === 4) { e.preventDefault(); goForward(); }
});

document.addEventListener("contextmenu", e => {
  if (!(e.target instanceof HTMLInputElement) && !e.target.closest(".selectable")) e.preventDefault();
});
document.addEventListener("dragover", e => e.preventDefault());
document.addEventListener("drop", e => e.preventDefault());

/* ---- start -------------------------------------------------------------------------------------- */
function applyTheme() {
  document.documentElement.dataset.theme = state.prefs.theme === "light" ? "light" : "dark";
}

/* Page preferences live in the core: the page's own storage is not kept on
 * every host. */
function setPref(key, value) {
  state.prefs[key] = value;
  call("prefs.set", { key, value }).catch(() => {});
}

async function start() {
  state.prefs = (await attempt("prefs.get")) || {};
  state.view = state.prefs.view === "list" ? "list" : "grid";
  applyTheme();
  const info = await attempt("app.info");
  state.info = info || {};
  setLanguage(state.info.language || "zh");
  if (state.info.fontFamily) {
    document.documentElement.style.setProperty("--font", `"${state.info.fontFamily.replace(/"/g, "")}", ${getComputedStyle(document.documentElement).getPropertyValue("--font")}`);
  }
  document.documentElement.dataset.platform = state.info.platform || "";
  renderNav();
  render();
  const [list, task] = await Promise.all([attempt("progress.list"), attempt("online.task")]);
  if (list) { state.progress = list; renderNav(); }
  if (task) state.onlineTask = task;
  if (window.__hubReady) window.__hubReady();
}

if (!window.hub) {
  // Opened in a normal browser without the host: nothing to talk to.
  window.hub = () => Promise.reject("AliceHub core is not available.");
}
start();
