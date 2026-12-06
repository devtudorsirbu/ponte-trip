# Ponte Trip

Live drive time between any two places, shown over a pixel-art scene of Lisbon's
**Ponte 25 de Abril**, on an M5Stack StickS3.

<p align="center">
  <img src="preview/scenes/hero-dusk-lisbon.gif" width="480" alt="Golden hour over the bridge, heading to Lisbon, no traffic">
</p>

<table>
  <tr>
    <td><img src="preview/scenes/dawn-lisbon.gif" alt="Dawn, heading to Lisbon"><br><sub>Dawn, towards Lisbon</sub></td>
    <td><img src="preview/scenes/rain-lisbon.gif" alt="Rain and wind"><br><sub>Rain and wind</sub></td>
    <td><img src="preview/scenes/day-heavy.gif" alt="Heavy traffic on a clear day"><br><sub>Heavy traffic</sub></td>
  </tr>
  <tr>
    <td><img src="preview/scenes/dusk-almada.gif" alt="Dusk, heading to Almada and Cristo Rei"><br><sub>Dusk, towards Cristo Rei</sub></td>
    <td><img src="preview/scenes/fog-almada.gif" alt="Fog over the Tagus"><br><sub>Fog over the Tagus</sub></td>
    <td><img src="preview/scenes/night-almada.gif" alt="Windy night"><br><sub>Windy night</sub></td>
  </tr>
</table>

<details>
<summary><b>More previews:</b> the four traffic levels, a storm with an accident, every weather</summary>

<br>

When TomTom reports an incident on the bridge, a warning sign flashes on the deck and the bottom line
takes turns with it:

<img src="preview/scenes/storm-incident.gif" width="480" alt="Storm over the bridge, with an accident warning on the deck">

| No traffic | Light | Medium | Heavy |
|---|---|---|---|
| ![](preview/scenes/traffic-0.gif) | ![](preview/scenes/traffic-1.gif) | ![](preview/scenes/traffic-2.gif) | ![](preview/scenes/traffic-3.gif) |

![Six weather and incident scenes](preview/scenes/weather-grid.png)

</details>

The Stick joins your Wi-Fi and asks a small Cloudflare Worker (yours, free tier) for the trip.
Traffic, weather and incidents come from TomTom and Open-Meteo, and the scene follows them: busy
cars when it's slow, rain and fog over the Tagus, dawn, day, dusk and night from the real sun.
You set your two places on the Stick's own setup page, so it works for any trip anywhere; only the
artwork is Lisbon.

```
StickS3 ──Wi-Fi──▶ your Worker ──▶ TomTom (traffic, optional key)  ─┐ fallback: OSRM, then
                                ├─▶ Open-Meteo (weather, no key)     │ straight-line distance
                                └─▶ serves firmware updates (OTA)   ─┘
```

- `worker/`: the Cloudflare Worker (plain JS, no runtime dependencies).
- `firmware/`: PlatformIO project for the StickS3 (ESP32-S3).
- `preview/`: animations rendered from the real scene code (`scene.cpp` compiled on a PC).

## What the Stick shows

An animated Ponte 25 de Abril. The cars on the near lane follow your live traffic:

| Level | Live time vs normal | Cars |
|---|---|---|
| No traffic | under 1.1× | few, fast |
| Light | 1.1× to 1.3× | more, slower |
| Medium | 1.3× to 1.6× | busy, brake lights on |
| Heavy | 1.6× and up | bumper to bumper, stop-and-go |

The bridge faces Lisbon (castle, ferry) on the way to work and Almada (Cristo Rei, sailboat) on the
way home. Dawn, day, dusk and night follow the real sun. The weather (Open-Meteo, no key) adds clouds,
rain, storms with lightning, or fog over the Tagus, and wind speeds the clouds up and whitecaps the water.

On top: `Home > Work`, the temperature, and the minutes in a colour that goes green, yellow, orange,
red, dark red as the trip gets slower than normal (like Google Maps). At the bottom: the delay
(`+9 min  Medium`) and the battery. If TomTom reports an incident on the route, the bottom line takes
turns with it in amber (`! Accident on bridge +6 min`), and a warning sign flashes on the deck when
it's on the bridge itself. The small graph in the bottom-right corner shows the last 4 hours of live
times for this direction, with TomTom's usual time for the hour as a dotted line.

- **A click** refreshes now (the first press after the screen dims just wakes it).
- **A hold** cycles demo scenes: none, light, medium, heavy, off. Handy to show it off without traffic.
- **B click** swaps direction (Home > Work / Work > Home).
- **B hold** opens the setup page (Wi-Fi, places, Worker URL, token).
- **Shake** wakes the screen and refreshes.
- **Turn it upside down** swaps direction; the screen flips with it.
- Refreshes every 5 minutes, screen dims after 30 s.
- Without a TomTom key there's no "normal" time to compare to, so you get the no-traffic scene with
  white minutes and "No traffic data".
- Which physical key M5Unified calls A vs B: run the starter sketch, it shows it on screen.

## Live traffic (TomTom)

The free OSRM router has no traffic. For the traffic levels the Worker uses TomTom's Routing API,
which returns both the live time and the no-traffic time for the same route.

1. Sign up at <https://developer.tomtom.com>, create an app, copy its API key (free tier: 2,500 requests a day;
   this Worker uses at most about 576, one per direction every 5 minutes).
2. `npx wrangler secret put TOMTOM_KEY` and paste it.

If TomTom fails, the Worker falls back to OSRM, then to the straight-line distance.

## 1. Deploy the Worker

Needs Node 18+ and a free Cloudflare account.

```bash
cd worker
npm install
npx wrangler login                 # opens the browser once
npx wrangler deploy                # prints https://sticks3-commute.<you>.workers.dev

npx wrangler secret put DEVICE_TOKEN   # any random string; the Stick sends it in a header
npx wrangler secret put TOMTOM_KEY     # for live traffic, see above

# Home and Work are entered on the Stick's setup page. Optional fallback if the Stick sends none:
# npx wrangler secret put HOME_LAT / HOME_LON / WORK_LAT / WORK_LON
```

Check it:

```bash
curl -H "X-Device-Token: <your token>" "https://sticks3-commute.<you>.workers.dev/commute?home=51.5080,-0.1281&work=51.5054,-0.0235"
# {"from":"Home","to":"Work","km":12.4,"min":26,"normal_min":20,"delay_min":6,"ratio":1.3,"level":2,
#  "straight_km":9.8,"source":"tomtom","updated":"..."}
curl -H "X-Device-Token: <your token>" "https://sticks3-commute.<you>.workers.dev/commute?home=51.5080,-0.1281&work=51.5054,-0.0235&dir=home"
```

Labels shown on the Stick are `HOME_LABEL` / `WORK_LABEL` in `wrangler.toml` (redeploy after changing).
Responses are cached for 5 minutes so the public OSRM server isn't hammered.

Local run without deploying: `cp .dev.vars.example .dev.vars && npx wrangler dev`.
Offline unit test (mocks OSRM): `npm test`.

## 2. Install on the Stick

Build it (see *Building it yourself* below), then flash `firmware-merged.bin` at offset `0x0`:

**Browser flasher (Chrome/Edge):** hold the side button ~2 s until the green LED blinks, open
<https://espressif.github.io/esptool-js/>, connect, add the merged file at `0x0`, Program.

**esptool:** `esptool.py --chip esp32s3 write_flash 0x0 .pio/build/sticks3/firmware-merged.bin`

## 3. First boot: setup page

Nothing private is compiled into the .bin. On first boot the Stick shows **Setup**:

1. On your phone, join the Wi-Fi network **StickS3-Commute** (no password).
2. The setup page pops up (or open `http://192.168.4.1`).
3. **Wi-Fi:** tap your 2.4 GHz network, type its password and tap **Connect**. The Stick joins it
   while the setup page stays open, so the next steps can reach the internet through it.
4. **Places:** give each place a label (shown on the Stick) and search for its address; tap the
   right match. Pasting coordinates (`38.6781, -9.1712`) still works under "Or paste coordinates".
5. **Worker:** its address (`/commute` is added if missing) and, only if you set one, the `DEVICE_TOKEN`.
   **Test the trip** shows what the Stick will get, then **Save and restart**.

Address search uses the Worker's `/geocode` route (TomTom Search with the same `TOMTOM_KEY`, or
OpenStreetMap's Nominatim without one), so redeploy the Worker after updating.

Settings stay in the Stick's flash across reboots. **Hold B** at any time to open the setup page
again (new Wi-Fi, new places, new Worker); **B click** there cancels.

## Updates over the air

The Stick checks `<worker>/firmware/manifest.json` at startup and every 6 hours. When the Worker
publishes a higher build number than the Stick runs, the Stick downloads it into its spare app slot
("Installing update 45%" on screen) and restarts into it. Settings are kept.

To release an update:

1. Bump `FW_VERSION` in `firmware/src/version.h`.
2. `cd firmware && pio run`. This also copies the build and a new `manifest.json` into
   `worker/public/firmware/`.
3. `cd ../worker && npx wrangler deploy`.

OTA needs the Stick to run this firmware on its own (written at `0x0` with
the merged file), because a multi-app launcher layout has no spare app slot. The setup screen
shows the running build (`v3` in the corner).

## Building it yourself

```bash
cd firmware
pio run      # output: .pio/build/sticks3/firmware.bin and firmware-merged.bin
```

`include/secrets.h` is optional: copy `secrets.example.h` to it if you want Wi-Fi networks and the
Worker URL baked in as defaults, so a fresh install skips the setup page.

## Troubleshooting

| Screen says | Meaning |
|---|---|
| `No Wi-Fi` | SSID/password wrong, or the network is 5 GHz only (ESP32 is 2.4 GHz). Hold B to fix it |
| `HTTP 401` | The token on the setup page doesn't match the Worker's `DEVICE_TOKEN` |
| `HTTP 500` | One of the `HOME_*` / `WORK_*` secrets isn't set |
| `No traffic data` | `TOMTOM_KEY` not set, or TomTom failed and OSRM answered |
| `Direct distance (no route)` | OSRM couldn't route (down, or a point is off-road); straight-line shown |

## Ideas for later

- Show the time only on weekday mornings, deep-sleep the rest of the time to save the 250 mAh battery.

## Licence

MIT, see `LICENSE`. The bridge, Lisbon and Almada are drawn from scratch in code (`firmware/src/scene.cpp`).
