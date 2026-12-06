// Offline test of the Worker: mocks fetch (OSRM) and the Cache API, no Cloudflare account needed.
// Run: node test.mjs
import assert from "node:assert/strict";
import worker, { haversineKm, sunElevation } from "./src/index.js";

const store = new Map();
globalThis.caches = {
  default: {
    match: async (req) => store.get(req.url)?.clone(),
    put: async (req, res) => void store.set(req.url, res),
  },
};
const ctx = { waitUntil: (p) => p };
const env = {
  HOME_LAT: "51.5080", HOME_LON: "-0.1281",
  WORK_LAT: "51.5054", WORK_LON: "-0.0235",
  DEVICE_TOKEN: "secret",
};
const call = (path, token = "secret", e = env) =>
  worker.fetch(new Request(`https://w.dev${path}`, { headers: { "X-Device-Token": token } }), e, ctx);

// Open-Meteo answers for every test below; the other services are mocked per test through
// `globalThis.fetch = ...`, which this wrapper keeps as the fallback.
let weatherCalls = 0;
let mockFetch;
Object.defineProperty(globalThis, "fetch", {
  configurable: true,
  get: () => async (url, ...rest) => {
    if (!String(url).startsWith("https://api.open-meteo.com/")) return mockFetch(url, ...rest);
    weatherCalls++;
    return Response.json({ current: { temperature_2m: 17.4, weather_code: 61, wind_speed_10m: 22.6, visibility: 24000 } });
  },
  set: (f) => void (mockFetch = f),
});

let osrmCalls = 0;
let osrmUp = true;
let tomtomLive = 1800;
globalThis.fetch = async (url) => {
  if (String(url).startsWith("https://api.tomtom.com/")) {
    assert.match(String(url), /51\.508,-0\.1281:51\.5054,-0\.0235\/json\?key=tt&traffic=true/);
    return Response.json({ routes: [{ summary: {
      lengthInMeters: 10400, travelTimeInSeconds: tomtomLive, noTrafficTravelTimeInSeconds: 1200 } }] });
  }
  osrmCalls++;
  assert.match(String(url), /route\/v1\/driving\/-0\.1281,51\.508;-0\.0235,51\.5054|-0\.0235,51\.5054;-0\.1281,51\.508/);
  if (!osrmUp) return new Response("down", { status: 503 });
  return Response.json({ code: "Ok", routes: [{ distance: 9876, duration: 1500 }] });
};

// ~7.3 km between the two placeholder points
assert.ok(Math.abs(haversineKm({ lat: 51.508, lon: -0.1281 }, { lat: 51.5054, lon: -0.0235 }) - 7.25) < 0.1);

assert.equal((await call("/commute", "wrong")).status, 401);

let r = await (await call("/commute")).json();
assert.deepEqual([r.from, r.to, r.km, r.min, r.source], ["Home", "Work", 9.9, 25, "osrm"]);
assert.equal(osrmCalls, 1);

await call("/commute"); // served from cache
assert.equal(osrmCalls, 1);

osrmUp = false;
r = await (await call("/commute?dir=home")).json();
assert.deepEqual([r.from, r.to, r.source, r.min], ["Work", "Home", "straight", null]);
assert.equal(r.km, r.straight_km);

r = await call("/commute", "", { ...env, DEVICE_TOKEN: undefined, HOME_LAT: undefined });
assert.equal(r.status, 500);

// TomTom with live traffic: 30 min vs 20 normal = ratio 1.5 -> level 2 (medium)
store.clear();
const tt = { ...env, TOMTOM_KEY: "tt" };
r = await (await call("/commute", "secret", tt)).json();
assert.deepEqual([r.source, r.km, r.min, r.normal_min, r.delay_min, r.ratio, r.level], ["tomtom", 10.4, 30, 20, 10, 1.5, 2]);
assert.deepEqual(r.weather, { kind: "rain", temp: 17, wind: 23 });
assert.equal(r.usual_min, undefined);
for (const [live, level] of [[1250, 0], [1400, 1], [2000, 3]]) {
  store.clear();
  tomtomLive = live;
  assert.equal((await (await call("/commute", "secret", tt)).json()).level, level);
}

// Places sent by the Stick win over the secrets
store.clear();
tomtomLive = 1800;
const seen = [];
const realFetch = mockFetch;
globalThis.fetch = async (url) => { seen.push(String(url)); return Response.json({ routes: [{ summary: {
  lengthInMeters: 5000, travelTimeInSeconds: 600, noTrafficTravelTimeInSeconds: 600 } }] }); };
r = await (await call("/commute?home=44.4268,26.1025&work=44.4500,%2026.0800&hn=Casa&wn=Birou&dir=home", "secret", tt)).json();
assert.deepEqual([r.from, r.to, r.km, r.level], ["Birou", "Casa", 5, 0]);
assert.match(seen[0], /44\.45,26\.08:44\.4268,26\.1025/);
assert.equal((await call("/commute?home=nope&work=1,2", "secret", tt)).status, 500);

// Usual time and the worst incident on the route: an accident on the bridge beats a longer queue.
globalThis.fetch = async (url) => {
  assert.match(String(url), /sectionType=traffic/);
  return Response.json({ routes: [{
    summary: { lengthInMeters: 15100, travelTimeInSeconds: 1320, noTrafficTravelTimeInSeconds: 900,
      historicTrafficTravelTimeInSeconds: 1080 },
    legs: [{ points: [{ latitude: 38.6781, longitude: -9.1712 }, { latitude: 38.68, longitude: -9.172 },
      { latitude: 38.6915, longitude: -9.1773 }, { latitude: 38.70, longitude: -9.17 }, { latitude: 38.7075, longitude: -9.1364 }] }],
    sections: [
      { sectionType: "TRAFFIC", simpleCategory: "JAM", delayInSeconds: 480, startPointIndex: 3, endPointIndex: 4,
        tec: { causes: [{ mainCauseCode: 1 }] } },
      { sectionType: "TRAFFIC", simpleCategory: "OTHER", delayInSeconds: 330, startPointIndex: 1, endPointIndex: 2,
        tec: { causes: [{ mainCauseCode: 2 }] } },
      { sectionType: "TRAFFIC", simpleCategory: "JAM", delayInSeconds: 20, startPointIndex: 0, endPointIndex: 1 },
    ],
  }] });
};
store.clear();
r = await (await call("/commute?home=38.6781,-9.1712&work=38.7075,-9.1364", "secret", tt)).json();
assert.deepEqual([r.min, r.usual_min, r.incident], [22, 18, "Accident on bridge +6 min"]);
const weatherBefore = weatherCalls;
await call("/commute?home=38.6781,-9.1712&work=38.7075,-9.1364", "secret", tt);
assert.equal(weatherCalls, weatherBefore); // weather is cached too

// Address search through TomTom, with a bias towards the other place.
globalThis.fetch = async (url) => {
  assert.match(String(url), /search\/2\/search\/Rua%20Augusta\.json\?key=tt&limit=5&lat=38\.7&lon=-9\.1/);
  return Response.json({ results: [{ address: { streetName: "Rua Augusta", freeformAddress: "Rua Augusta, 1100-053 Lisboa" },
    position: { lat: 38.7106789, lon: -9.1373456 } }] });
};
r = await (await call("/geocode?q=Rua%20Augusta&near=38.7,-9.1", "secret", tt)).json();
assert.deepEqual(r.results, [{ name: "Rua Augusta", address: "Rua Augusta, 1100-053 Lisboa", lat: 38.71068, lon: -9.13735 }]);
assert.equal((await call("/geocode?q=ab", "secret", tt)).status, 400);
// A key without the Search API gets 403 from TomTom: fall back to OpenStreetMap.
globalThis.fetch = async (url) => {
  if (String(url).startsWith("https://api.tomtom.com/")) return new Response("forbidden", { status: 403 });
  assert.match(String(url), /nominatim\.openstreetmap\.org\/search\?format=jsonv2&limit=5&q=Rua%20Augusta/);
  return Response.json([{ name: "Rua Augusta", display_name: "Rua Augusta, Baixa, Lisboa", lat: "38.7106789", lon: "-9.1373456" }]);
};
r = await (await call("/geocode?q=Rua%20Augusta", "secret", tt)).json();
assert.deepEqual(r.results, [{ name: "Rua Augusta", address: "Rua Augusta, Baixa, Lisboa", lat: 38.71068, lon: -9.13735 }]);
assert.equal((await call("/geocode?q=Rua", "wrong", tt)).status, 401);
globalThis.fetch = realFetch;

// Sun over Lisbon: high at summer noon, set at night, near the horizon around the equinox sunset.
assert.ok(sunElevation(38.72, -9.14, new Date("2026-06-21T12:30:00Z")) > 70);
assert.ok(sunElevation(38.72, -9.14, new Date("2026-06-21T23:00:00Z")) < -20);
assert.ok(Math.abs(sunElevation(38.72, -9.14, new Date("2026-03-20T18:39:00Z"))) < 2);
r = await (await call("/commute?home=44.4268,26.1025&work=44.45,26.08", "secret", tt)).json();
assert.ok(["dawn", "day", "dusk", "night"].includes(r.light));

console.log("worker tests passed");
