// Commute Worker: returns home <-> work distance and travel time as small JSON for the StickS3.
//
// GET /commute?home=lat,lon&work=lat,lon&hn=Home&wn=Work   home -> work
// add &dir=home                                            work -> home
// GET /geocode?q=Rua Augusta 1, Lisboa[&near=lat,lon]       address search for the Stick's setup page
//
// Every /commute reply also carries "light": "dawn", "day", "dusk" or "night", from the sun's height
// at the start of the trip right now, so the Stick can draw the scene at the right time of day,
// and "weather" ({kind: clear|cloudy|rain|storm|fog, temp, wind}) from Open-Meteo (no key needed).
// With TomTom, it also has "usual_min" (TomTom's historic time for this hour and weekday) and
// "incident" (the worst one on the route, e.g. "Accident on bridge +6 min"), when there is one.
//
// The Stick sends Home and Work from its setup page. Without them the Worker falls back to the
// secrets HOME_LAT, HOME_LON, WORK_LAT, WORK_LON (and HOME_LABEL / WORK_LABEL vars).
// With a TOMTOM_KEY secret, the route comes from TomTom with live traffic, and the reply carries
// the normal (no-traffic) time, the ratio between the two and a traffic level 0-3.
// Without it (or if TomTom fails) the public OSRM server gives a no-traffic route, and if that
// fails too the straight-line (haversine) distance is returned with source "straight".

// Live time / normal time thresholds for levels 1 (light), 2 (medium), 3 (heavy).
const LEVELS = [1.1, 1.3, 1.6];

const CACHE_SECONDS = 300; // be polite to the public OSRM server

export default {
  async fetch(request, env, ctx) {
    const url = new URL(request.url);

    if (url.pathname === "/" || url.pathname === "/health") {
      return json({ ok: true });
    }
    if (url.pathname !== "/commute" && url.pathname !== "/geocode") {
      return json({ error: "not found" }, 404);
    }

    // Optional shared token, so random visitors can't burn your OSRM calls.
    if (!authorized(request, env)) {
      return json({ error: "unauthorized" }, 401);
    }

    if (url.pathname === "/geocode") {
      const q = (url.searchParams.get("q") || "").trim();
      if (q.length < 3) return json({ error: "type at least 3 letters" }, 400);
      let near = null;
      try {
        if (url.searchParams.get("near")) near = pair(url.searchParams.get("near"), "near");
      } catch {}
      // TomTom first (its key may not include the Search API), then OpenStreetMap's Nominatim.
      const errors = [];
      if (env.TOMTOM_KEY) {
        try {
          return json({ results: await tomtomSearch(q, near, env.TOMTOM_KEY) }, 200, 3600);
        } catch (e) {
          errors.push(`tomtom: ${e.message}`);
        }
      }
      try {
        return json({ results: await nominatimSearch(q) }, 200, 3600);
      } catch (e) {
        errors.push(`osm: ${e.message}`);
      }
      return json({ error: `search failed (${errors.join("; ")})` }, 502);
    }

    let trip;
    try {
      trip = currentTrip(env, url.searchParams);
    } catch (e) {
      return json({ error: e.message }, 500);
    }

    const reverse = url.searchParams.get("dir") === "home";
    const [a, b] = reverse ? [trip.to, trip.from] : [trip.from, trip.to];
    const from = { lat: a.lat, lon: a.lon };
    const to = { lat: b.lat, lon: b.lon };
    const fromLabel = a.name;
    const toLabel = b.name;

    // Cache per trip, keyed on a synthetic URL so the token never ends up in the key.
    const cache = caches.default;
    const cacheKey = new Request(
      `https://commute.cache/${from.lat},${from.lon}/${to.lat},${to.lon}/${encodeURIComponent(fromLabel + ">" + toLabel)}`,
    );
    // Light and weather change on their own clocks, so they're added fresh to every reply.
    const sun = sunPhase(from, new Date());
    const weather = await currentWeather(from, to, cache, ctx);
    const cached = await cache.match(cacheKey);
    if (cached) return json({ ...(await cached.json()), ...sun, ...weather });

    const straightKm = haversineKm(from, to);
    const body = {
      from: fromLabel,
      to: toLabel,
      km: round1(straightKm),
      min: null,
      normal_min: null,
      delay_min: null,
      ratio: null,
      level: -1, // -1 = no traffic data
      straight_km: round1(straightKm),
      source: "straight",
      updated: new Date().toISOString(),
      ...sun,
      ...weather,
    };

    const errors = [];
    if (env.TOMTOM_KEY) {
      try {
        const route = await tomtomRoute(from, to, env.TOMTOM_KEY);
        const s = route.summary;
        const live = s.travelTimeInSeconds;
        const normal = s.noTrafficTravelTimeInSeconds || live;
        body.km = round1(s.lengthInMeters / 1000);
        body.min = Math.round(live / 60);
        body.normal_min = Math.round(normal / 60);
        body.delay_min = Math.max(0, body.min - body.normal_min);
        body.ratio = Math.round((live / normal) * 100) / 100;
        body.level = LEVELS.filter((t) => body.ratio >= t).length;
        if (s.historicTrafficTravelTimeInSeconds) body.usual_min = Math.round(s.historicTrafficTravelTimeInSeconds / 60);
        const incident = worstIncident(route);
        if (incident) body.incident = incident;
        body.source = "tomtom";
      } catch (e) {
        errors.push(`tomtom: ${e.message}`);
      }
    }
    if (body.source === "straight") {
      try {
        const route = await osrmRoute(from, to, env.OSRM_URL || "https://router.project-osrm.org");
        body.km = round1(route.distance / 1000);
        body.min = Math.round(route.duration / 60);
        body.source = "osrm";
      } catch (e) {
        errors.push(`osrm: ${e.message}`);
      }
    }
    if (errors.length) body.error = errors.join("; ");

    const response = json(body, 200, body.source === "straight" ? 60 : CACHE_SECONDS);
    ctx.waitUntil(cache.put(cacheKey, response.clone()));
    return response;
  },
};

function authorized(request, env) {
  return !env.DEVICE_TOKEN || request.headers.get("X-Device-Token") === env.DEVICE_TOKEN;
}

function currentTrip(env, q) {
  if (q.get("home") && q.get("work")) {
    return {
      from: { ...pair(q.get("home"), "home"), name: label(q.get("hn"), "Home") },
      to: { ...pair(q.get("work"), "work"), name: label(q.get("wn"), "Work") },
    };
  }
  return {
    from: { ...point(env.HOME_LAT, env.HOME_LON, "HOME"), name: env.HOME_LABEL || "Home" },
    to: { ...point(env.WORK_LAT, env.WORK_LON, "WORK"), name: env.WORK_LABEL || "Work" },
  };
}

// "51.5080, -0.1281" -> { lat, lon }, rounded to ~10 m so nearby requests share the cache.
function pair(text, name) {
  const [lat, lon] = String(text).split(",").map((v) => parseFloat(v));
  if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) throw new Error(`${name} is not "lat,lon"`);
  return { lat: Math.round(lat * 1e4) / 1e4, lon: Math.round(lon * 1e4) / 1e4 };
}

const label = (v, fallback) => (v || "").trim().slice(0, 16) || fallback;

function point(lat, lon, name) {
  const p = { lat: parseFloat(lat), lon: parseFloat(lon) };
  if (!Number.isFinite(p.lat) || !Number.isFinite(p.lon)) {
    throw new Error(`${name}_LAT / ${name}_LON not set`);
  }
  return p;
}

async function osrmRoute(from, to, base) {
  // OSRM wants lon,lat order.
  const u = `${base}/route/v1/driving/${from.lon},${from.lat};${to.lon},${to.lat}?overview=false`;
  const res = await fetch(u, {
    headers: { "User-Agent": "sticks3-commute-worker" },
    signal: AbortSignal.timeout(8000),
  });
  if (!res.ok) throw new Error(`OSRM HTTP ${res.status}`);
  const data = await res.json();
  if (data.code !== "Ok" || !data.routes?.length) throw new Error(`OSRM ${data.code}`);
  return data.routes[0]; // { distance: metres, duration: seconds }
}

async function tomtomRoute(from, to, key) {
  const u =
    `https://api.tomtom.com/routing/1/calculateRoute/${from.lat},${from.lon}:${to.lat},${to.lon}/json` +
    `?key=${encodeURIComponent(key)}&traffic=true&routeType=fastest&travelMode=car&computeTravelTimeFor=all` +
    `&sectionType=traffic`;
  const res = await fetch(u, { signal: AbortSignal.timeout(8000) });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  const data = await res.json();
  const route = data.routes?.[0];
  if (!route?.summary) throw new Error("no route");
  // summary: lengthInMeters, travelTimeInSeconds, noTrafficTravelTimeInSeconds,
  // historicTrafficTravelTimeInSeconds; sections: traffic events; legs[].points: the route's shape
  return route;
}

// Ponte 25 de Abril, from the Almada toll plaza to the Alcantara end.
const BRIDGE = [
  { lat: 38.6788, lon: -9.1718 },
  { lat: 38.6915, lon: -9.1773 },
  { lat: 38.7035, lon: -9.1791 },
];

// TPEG cause codes TomTom attaches to traffic sections, as short labels for the Stick's footer.
const CAUSES = {
  1: "Queue", 2: "Accident", 3: "Roadworks", 4: "Lane closed", 5: "Road closed", 6: "Slippery road",
  8: "Fire", 9: "Hazard", 10: "Object on road", 11: "Animals", 12: "People on road",
  13: "Breakdown", 16: "Bad weather", 17: "Low visibility", 18: "Heavy rain",
};
const CATEGORIES = { JAM: "Queue", ROAD_WORK: "Roadworks", ROAD_CLOSURE: "Road closed", OTHER: "Incident" };

// The traffic section that matters most: closures and accidents first, then the longest delay.
// Plain queues under a minute are ignored.
function worstIncident(route) {
  const points = (route.legs || []).flatMap((l) => l.points || []);
  const rank = (sec) =>
    (sec.simpleCategory === "ROAD_CLOSURE" ? 2e6 : 0) +
    ([2, 5].includes(sec.tec?.causes?.[0]?.mainCauseCode) ? 1e6 : 0) +
    (sec.delayInSeconds || 0);
  const events = (route.sections || [])
    .filter((sec) => sec.sectionType === "TRAFFIC")
    .filter((sec) => sec.simpleCategory !== "JAM" || (sec.delayInSeconds || 0) >= 60)
    .sort((a, b) => rank(b) - rank(a));
  const sec = events[0];
  if (!sec) return null;
  const label = CAUSES[sec.tec?.causes?.[0]?.mainCauseCode] || CATEGORIES[sec.simpleCategory] || "Incident";
  const span = points.slice(sec.startPointIndex ?? 0, (sec.endPointIndex ?? points.length - 1) + 1);
  const onBridge = span.some((p) => BRIDGE.some((b) => haversineKm({ lat: p.latitude, lon: p.longitude }, b) < 0.8));
  const delay = Math.round((sec.delayInSeconds || 0) / 60);
  return `${label} ${onBridge ? "on bridge" : "ahead"}${delay > 0 ? ` +${delay} min` : ""}`;
}

// Open-Meteo WMO weather codes -> what the Stick can draw.
function weatherKind(code, visibility) {
  if (code >= 95) return "storm";
  if (code === 45 || code === 48 || (visibility != null && visibility < 1000)) return "fog";
  if ((code >= 51 && code <= 67) || (code >= 71 && code <= 86)) return "rain";
  if (code >= 2) return "cloudy";
  return "clear";
}

// Weather halfway along the trip, cached for 15 minutes. Failing is fine: the scene just stays clear.
async function currentWeather(from, to, cache, ctx) {
  const lat = Math.round(((from.lat + to.lat) / 2) * 20) / 20;
  const lon = Math.round(((from.lon + to.lon) / 2) * 20) / 20;
  const key = new Request(`https://commute.cache/weather/${lat},${lon}`);
  try {
    const hit = await cache.match(key);
    if (hit) return await hit.json();
    const u = `https://api.open-meteo.com/v1/forecast?latitude=${lat}&longitude=${lon}` +
      "&current=temperature_2m,weather_code,wind_speed_10m,visibility";
    const res = await fetch(u, { signal: AbortSignal.timeout(5000) });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const c = (await res.json()).current;
    const weather = {
      weather: {
        kind: weatherKind(c.weather_code, c.visibility),
        temp: Math.round(c.temperature_2m),
        wind: Math.round(c.wind_speed_10m),
      },
    };
    ctx.waitUntil(cache.put(key, json(weather, 200, 900)));
    return weather;
  } catch {
    return {};
  }
}

// Sun elevation in degrees at a place and time (NOAA's low-precision formulas, good to ~0.5 deg).
function sunElevation(lat, lon, date) {
  const rad = Math.PI / 180;
  const d = date.getTime() / 86400000 - 10957.5; // days since J2000.0
  const g = (357.529 + 0.98560028 * d) * rad;
  const l = (280.459 + 0.98564736 * d + 1.915 * Math.sin(g) + 0.02 * Math.sin(2 * g)) * rad;
  const e = (23.439 - 0.00000036 * d) * rad;
  const ra = Math.atan2(Math.cos(e) * Math.sin(l), Math.cos(l));
  const dec = Math.asin(Math.sin(e) * Math.sin(l));
  const gmst = (18.697374558 + 24.06570982441908 * d) % 24;
  const ha = (gmst * 15 + lon) * rad - ra;
  return Math.asin(Math.sin(lat * rad) * Math.sin(dec) + Math.cos(lat * rad) * Math.cos(dec) * Math.cos(ha)) / rad;
}

// Night once the sun is 4 deg below the horizon, dawn or dusk from there to 6 deg above, day beyond.
function sunPhase(place, date) {
  const el = sunElevation(place.lat, place.lon, date);
  const rising = sunElevation(place.lat, place.lon, new Date(date.getTime() + 600000)) > el;
  const light = el < -4 ? "night" : el < 6 ? (rising ? "dawn" : "dusk") : "day";
  return { light, sun_elev: Math.round(el * 10) / 10 };
}

// Up to 5 matches as { name, address, lat, lon }.
async function tomtomSearch(q, near, key) {
  let u = `https://api.tomtom.com/search/2/search/${encodeURIComponent(q)}.json?key=${encodeURIComponent(key)}&limit=5`;
  if (near) u += `&lat=${near.lat}&lon=${near.lon}`;
  const res = await fetch(u, { signal: AbortSignal.timeout(8000) });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  const data = await res.json();
  return (data.results || []).map((r) => ({
    name: r.poi?.name || [r.address?.streetName, r.address?.streetNumber].filter(Boolean).join(" ") || r.address?.municipality || q,
    address: r.address?.freeformAddress || "",
    lat: round5(r.position.lat),
    lon: round5(r.position.lon),
  }));
}

async function nominatimSearch(q) {
  const u = `https://nominatim.openstreetmap.org/search?format=jsonv2&limit=5&q=${encodeURIComponent(q)}`;
  const res = await fetch(u, { headers: { "User-Agent": "sticks3-commute-worker" }, signal: AbortSignal.timeout(8000) });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  return (await res.json()).map((r) => ({
    name: r.name || r.display_name.split(",")[0],
    address: r.display_name,
    lat: round5(+r.lat),
    lon: round5(+r.lon),
  }));
}

function haversineKm(a, b) {
  const R = 6371;
  const rad = (d) => (d * Math.PI) / 180;
  const dLat = rad(b.lat - a.lat);
  const dLon = rad(b.lon - a.lon);
  const h = Math.sin(dLat / 2) ** 2 + Math.cos(rad(a.lat)) * Math.cos(rad(b.lat)) * Math.sin(dLon / 2) ** 2;
  return 2 * R * Math.asin(Math.sqrt(h));
}

const round1 = (x) => Math.round(x * 10) / 10;
const round5 = (x) => Math.round(x * 1e5) / 1e5;

function json(obj, status = 200, maxAge = 0) {
  return new Response(JSON.stringify(obj), {
    status,
    headers: {
      "Content-Type": "application/json",
      "Cache-Control": maxAge ? `max-age=${maxAge}` : "no-store",
    },
  });
}

// Exported for the local test script.
export { haversineKm, LEVELS, sunElevation, weatherKind };
