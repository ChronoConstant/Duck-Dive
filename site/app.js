// Duck-Dive setup site. Talks to the backend in backend/src/index.js.
const API = "/api";  // the Worker is routed at /api/* on the same domain as this site
const MAX_SPOTS = 3;
const COMPASS = "N NNE NE ENE E ESE SE SSE S SSW SW WSW W WNW NW NNW".split(" ");

const $ = (s) => document.querySelector(s);
// Demo mode (?demo, or pairing code SURF-0000): walk through setup without a display.
// Pairing and saving are simulated in this browser tab only; nothing reaches the backend.
const DEMO_CODE = "0000";
const DEMO_DEVICE = { device_id: "DEMO", owner_key: "demo", demo: true };
const demoParam = new URLSearchParams(location.search).has("demo");
const state = {
  device: demoParam ? null : JSON.parse(localStorage.getItem("duckdive.device") || "null"),
  spots: [], allSpots: [], demo: demoParam,
};

function enterDemo() {
  state.demo = true;
  document.body.classList.add("demo");
  $("#demo-banner").hidden = false;
}
if (state.demo) enterDemo();

// ---------- steps ----------
function show(id) {
  const order = ["step-install", "step-wifi", "step-pair", "step-spots"];
  const idx = order.indexOf(id);
  order.forEach((s, i) => {
    const el = document.getElementById(s);
    el.classList.toggle("done", i < idx);
    el.classList.toggle("locked", i > idx);
  });
  document.getElementById(id).scrollIntoView({ behavior: "smooth", block: "start" });
  if (id === "step-spots") initMap();
}
document.querySelectorAll("[data-goto]").forEach((el) =>
  el.addEventListener("click", (e) => { e.preventDefault(); show(el.dataset.goto); }));

document.querySelectorAll("input[name=model]").forEach((r) =>
  r.addEventListener("change", () => { $("#installer").manifest = `firmware/manifest-${r.value}.json`; }));

// ---------- api ----------
async function api(path, opts = {}) {
  if (state.demo) {
    const fake = demoApi(path, opts);
    if (fake) return fake;
  }
  const headers = { "Content-Type": "application/json" };
  if (state.device) headers.Authorization = `Bearer ${state.device.owner_key}`;
  const r = await fetch(API + path, { ...opts, headers });
  const body = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(body.error || `Something went wrong (${r.status})`);
  return body;
}

// Simulated owner/device endpoints for demo mode; lookups (/spots, /tide-station) stay real.
function demoApi(path, opts) {
  const key = "duckdive.demo.spots";
  if (path === "/pair") return { ...DEMO_DEVICE };
  if (path.startsWith("/devices/")) {
    if ((opts.method || "GET") === "PUT") {
      sessionStorage.setItem(key, JSON.stringify(JSON.parse(opts.body).spots));
      return { ok: true };
    }
    return { device_id: DEMO_DEVICE.device_id, spots: JSON.parse(sessionStorage.getItem(key) || "null") };
  }
  return null;
}

// ---------- pairing ----------
$("#pair-form").addEventListener("submit", async (e) => {
  e.preventDefault();
  const msg = $("#pair-msg");
  msg.className = "msg"; msg.textContent = "Pairing...";
  try {
    if ($("#pair-code").value.replace(/\D/g, "") === DEMO_CODE) enterDemo();
    const res = await api("/pair", { method: "POST", body: JSON.stringify({ code: $("#pair-code").value }) });
    state.device = res;
    if (!state.demo) localStorage.setItem("duckdive.device", JSON.stringify(res));
    msg.className = "msg ok"; msg.textContent = "Paired!";
    show("step-spots");
  } catch (err) {
    msg.className = "msg err"; msg.textContent = err.message;
  }
});

// ---------- map + spot list ----------
let map, layer;
function initMap() {
  if (map) return;
  map = L.map("map").setView([37.8, -122.6], 9);
  L.tileLayer("https://tile.openstreetmap.org/{z}/{x}/{y}.png", {
    maxZoom: 17, attribution: "© OpenStreetMap",
  }).addTo(map);
  layer = L.layerGroup().addTo(map);
  map.on("moveend", drawMarkers);

  api("/spots").then((data) => {
    state.allSpots = Array.isArray(data) ? data : data.spots || [];
    drawMarkers();
  }).catch(() => {
    $("#save-msg").className = "msg err";
    $("#save-msg").textContent = "Couldn't load the spot list. Please refresh the page.";
  });

  if (state.device) {
    api(`/devices/${state.device.device_id}`).then((d) => {
      (d.spots || []).forEach((s) => state.spots.push(s));
      renderChosen();
    }).catch(() => {});
  }
}

function drawMarkers() {
  layer.clearLayers();
  const b = map.getBounds().pad(0.5);
  state.allSpots.filter((s) => b.contains([s.lat, s.lon])).slice(0, 400).forEach((s) => {
    L.circleMarker([s.lat, s.lon], { radius: 6, color: "#2a52a0", fillColor: "#f2d23c", fillOpacity: 1, weight: 2 })
      .bindTooltip(s.name).on("click", (e) => { L.DomEvent.stopPropagation(e); addSpot(fromDirectory(s)); })
      .addTo(layer);
  });
}

function fromDirectory(s) {
  return { name: s.name, lat: s.lat, lon: s.lon, openswells_id: s.id };
}

$("#search").addEventListener("input", () => {
  const q = $("#search").value.trim().toLowerCase();
  const ul = $("#results");
  ul.innerHTML = "";
  if (q.length < 2) return;
  state.allSpots.filter((s) => `${s.name} ${s.region || ""}`.toLowerCase().includes(q)).slice(0, 12).forEach((s) => {
    const li = document.createElement("li");
    li.textContent = s.region ? `${s.name} · ${s.region}` : s.name;
    li.onclick = () => { map.setView([s.lat, s.lon], 12); addSpot(fromDirectory(s)); ul.innerHTML = ""; $("#search").value = ""; };
    ul.appendChild(li);
  });
});

async function addSpot(s) {
  if (state.spots.length >= MAX_SPOTS) {
    $("#save-msg").className = "msg err";
    $("#save-msg").textContent = `You can pick up to ${MAX_SPOTS} spots. Remove one first.`;
    return;
  }
  const spot = { facing: 270, facing_src: "pending", ...s };
  state.spots.push(spot);
  renderChosen();
  await Promise.all([
    api(`/tide-station?lat=${spot.lat}&lon=${spot.lon}`).then(({ station }) => {
      if (station) { spot.tide_station = station.id; spot.tide_name = shortName(station.name); spot.tide_full = station.name; }
    }).catch(() => { /* tides are optional */ }),
    lookupFacing(spot).then(({ facing }) => {
      if (spot.facing_src !== "pending") return; // user already set it by hand
      if (facing == null) { spot.facing_src = "unknown"; return; }
      spot.facing = facing; spot.facing_src = "auto";
    }).catch(() => { if (spot.facing_src === "pending") spot.facing_src = "unknown"; }),
  ]);
  renderChosen();
}

// Coastline lookups go one at a time (the public map servers refuse
// parallel requests) and retry a couple of times if they're busy.
let facingQueue = Promise.resolve();
function lookupFacing(spot) {
  const run = async () => {
    for (let attempt = 0; ; attempt++) {
      if (!state.spots.includes(spot)) return { facing: null }; // removed meanwhile
      try {
        return await api(`/facing?lat=${spot.lat}&lon=${spot.lon}`);
      } catch (e) {
        if (attempt >= 2) throw e;
        await new Promise((r) => setTimeout(r, 2500 * (attempt + 1)));
      }
    }
  };
  const p = facingQueue.then(run, run);
  facingQueue = p.catch(() => {});
  return p;
}

// The display's tide label holds 11 characters, so tidy NOAA's station name.
function shortName(n) {
  let t = n.replace(/\(.*?\)/g, "").replace(/,.*$/, "").replace(/\s+/g, " ").trim();
  if (t === t.toUpperCase()) t = t.toLowerCase();
  t = t.replace(/\b\w/g, (c) => c.toUpperCase());
  if (t.length <= 11) return t;
  t = t.replace(/^San Francisco\b/, "SF").replace(/\bPoint\b/g, "Pt").replace(/\bFort\b/g, "Ft")
       .replace(/\bSaint\b/g, "St").replace(/\bHarbor\b/g, "Hbr").replace(/\bEntrance\b/g, "Ent");
  return t.length <= 11 ? t : t.slice(0, 11).trim();
}

function renderChosen() {
  const box = $("#chosen");
  box.innerHTML = "";
  state.spots.forEach((s, i) => {
    const el = document.createElement("div");
    el.className = "spot";
    el.innerHTML = `
      <div class="top"><input type="text" maxlength="23"><button class="remove" title="Remove">Remove</button></div>
      <div class="facing"><div class="compass"><i></i></div>
        <span class="fv"></span><button class="link adjust" type="button">Adjust</button></div>
      <div class="facing-adjust" hidden><input type="range" min="0" max="359" step="1"></div>
      <div class="muted tide"></div>`;
    const name = el.querySelector("input[type=text]");
    name.value = s.name;
    name.oninput = () => (s.name = name.value);
    const range = el.querySelector("input[type=range]");
    const needle = el.querySelector(".compass i");
    const fv = el.querySelector(".fv");
    const adjust = el.querySelector(".facing-adjust");
    const setFacing = (deg) => {
      s.facing = +deg;
      needle.style.transform = `rotate(${deg}deg)`;
      const dir = `${COMPASS[Math.round(deg / 22.5) % 16]} (${deg}°)`;
      fv.textContent = {
        pending: "Working out which way the beach faces...",
        auto: `Beach faces ${dir}, from the coastline`,
        unknown: `Couldn't find the coastline here. Set which way the beach faces (now ${dir}).`,
        manual: `Beach faces ${dir}, set by you`,
        saved: `Beach faces ${dir}`,
      }[s.facing_src || "saved"];
    };
    range.value = s.facing;
    range.oninput = () => { s.facing_src = "manual"; setFacing(range.value); };
    el.querySelector(".adjust").onclick = () => (adjust.hidden = !adjust.hidden);
    if (s.facing_src === "unknown") adjust.hidden = false;
    setFacing(s.facing);
    el.querySelector(".tide").textContent = s.tide_station
      ? `Tides from NOAA station ${s.tide_full || s.tide_name || s.tide_station}`
      : "Looking up the nearest tide station...";
    el.querySelector(".remove").onclick = () => { state.spots.splice(i, 1); renderChosen(); };
    box.appendChild(el);
  });
  $("#save").disabled = state.spots.length === 0 || !state.device;
}

$("#save").addEventListener("click", async () => {
  const msg = $("#save-msg");
  msg.className = "msg"; msg.textContent = "Saving...";
  try {
    await api(`/devices/${state.device.device_id}/spots`, { method: "PUT", body: JSON.stringify({ spots: state.spots }) });
    msg.className = "msg ok";
    msg.textContent = state.demo
      ? "Saved (demo). With a real display, it would pick these spots up on its next refresh."
      : "Saved! Your display picks this up on its next refresh. Press the green button on top to update now.";
  } catch (err) {
    msg.className = "msg err"; msg.textContent = err.message;
  }
});

// Returning visitors who already paired go straight to their spots.
// /#setup starts at the Wi-Fi step (the display came with the software already installed).
// /#pair starts at the code step: the printed setup card's QR code (scanned once the display
// shows its SURF code) and the display's own Wi-Fi page link there.
const startStep = { "#setup": "step-wifi", "#pair": "step-pair" }[location.hash];
show(state.device ? "step-spots" : startStep || "step-install");
