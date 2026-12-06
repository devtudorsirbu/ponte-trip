// StickS3 Commute: joins Wi-Fi, asks the Cloudflare Worker for the home <-> work trip and shows it
// over an animated bridge scene whose traffic matches the live delay.
// A click: refresh now.  B click: swap direction.  A hold: cycle demo scenes (none/light/medium/heavy/off).
// B hold: setup page (Wi-Fi + Worker URL), which also opens by itself on first boot.
// Shake: wake and refresh.  Turn the Stick upside down: swap direction (the screen flips with it).
#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <LauncherApp.h>

#include "ota.h"
#include "scene.h"
#include "settings.h"
#include "version.h"

LAUNCHER_APP_NAME("Commute");  // the name the StickS3 Launcher menu shows

constexpr uint32_t kRefreshMs = 5 * 60 * 1000;  // Worker caches 5 min too
constexpr uint32_t kRetryMs = 30 * 1000;         // after a failed refresh
constexpr int kFetchAttempts = 3;
constexpr uint32_t kUpdateCheckMs = 6 * 60 * 60 * 1000;
constexpr uint32_t kDimAfterMs = 30 * 1000;
constexpr uint32_t kFrameMs = 33;  // ~30 fps
constexpr uint8_t kBrightOn = 120;
constexpr uint8_t kBrightDim = 20;

WiFiMulti wifiMulti;
Settings conf;

struct Commute {
    bool ok = false;
    String from, to, source, error;
    float km = 0, straightKm = 0, ratio = 1;
    int min = -1, normalMin = -1, delayMin = 0;
    int level = -1;  // -1 no traffic data, 0..3 none/light/medium/heavy
    int usualMin = -1;
    String incident;
};

// Today's live times per direction, one slot per refresh, oldest first; -1 = no reading.
constexpr int kHistoryLen = 48;  // 4 h at one reading every 5 min
struct History {
    int16_t v[kHistoryLen];
    int n = 0;
    History() { memset(v, 0xff, sizeof v); }
    void add(int min) {
        if (n == kHistoryLen) memmove(v, v + 1, sizeof v - sizeof v[0]), n--;
        v[n++] = min;
    }
};
History history[2];  // [toHome]

Commute last;
bool toHome = false;
scene::Light light = scene::kDay;  // from the Worker's "light" and "weather", kept across failed refreshes
scene::Weather weather = scene::kClear;
bool windy = false;
int temperature = -999;
int demoLevel = -1;  // -1 = off, else 0..3
uint32_t lastFetchMs = 0;
bool lastFetchFailed = false;
uint32_t lastUpdateCheckMs = 0;
uint32_t lastInputMs = 0;
uint32_t lastFrameMs = 0;
bool dimmed = false;
String overlay;

const char* const kLevelNames[] = {"No traffic", "Light", "Medium", "Heavy"};

bool connectWifi() {
    if (WiFi.status() == WL_CONNECTED) return true;
    if (wifiMulti.run(10000) != WL_CONNECTED) return false;  // scans, joins the strongest known AP
    Serial.printf("Wi-Fi: %s %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
    return true;
}

Commute fetchCommute(bool reverse) {
    Commute c;
    if (!connectWifi()) {
        c.error = "No Wi-Fi";
        return c;
    }

    String url = settings::apiUrl(conf.url, "commute") + "?";
    if (settings::hasPlaces(conf)) {
        url += "home=" + settings::urlEncode(conf.home) + "&work=" + settings::urlEncode(conf.work) +
               "&hn=" + settings::urlEncode(conf.homeName) + "&wn=" + settings::urlEncode(conf.workName);
    }
    if (reverse) url += "&dir=home";

    // Connection errors (a Wi-Fi blip, a slow TLS handshake, DNS) are usually gone a second later,
    // so try a few times before giving up.
    int code = 0;
    String body;
    for (int attempt = 0; attempt < kFetchAttempts; attempt++) {
        if (attempt) {
            delay(1500);
            if (!connectWifi()) break;
        }
        WiFiClientSecure client;
        client.setInsecure();  // workers.dev cert isn't pinned; the token still guards the endpoint
        HTTPClient http;
        if (!http.begin(client, url)) {
            c.error = "Bad URL";
            return c;
        }
        http.setTimeout(10000);
        if (conf.token.length()) http.addHeader("X-Device-Token", conf.token);
        code = http.GET();
        body = code > 0 ? http.getString() : "";
        http.end();
        Serial.printf("GET %s -> %d %s\n", url.c_str(), code, body.c_str());
        if (code > 0) break;
    }
    if (code != 200) {
        c.error = code < 0 ? String("Can't reach Worker") : String("HTTP " + String(code));
        if (WiFi.status() != WL_CONNECTED) c.error = "No Wi-Fi";
        if (code == 500 && !settings::hasPlaces(conf)) c.error = "Set Home & Work";
        return c;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        c.error = "Bad JSON";
        return c;
    }
    c.ok = true;
    c.from = doc["from"] | "Home";
    c.to = doc["to"] | "Work";
    c.km = doc["km"] | 0.0f;
    c.straightKm = doc["straight_km"] | 0.0f;
    c.min = doc["min"].isNull() ? -1 : doc["min"].as<int>();
    c.normalMin = doc["normal_min"].isNull() ? -1 : doc["normal_min"].as<int>();
    c.delayMin = doc["delay_min"] | 0;
    c.ratio = doc["ratio"].isNull() ? 1.0f : doc["ratio"].as<float>();
    c.level = doc["level"] | -1;
    c.source = doc["source"] | "";
    static const char* const kLights[] = {"dawn", "day", "dusk", "night"};
    const char* l = doc["light"] | "";
    for (int i = 0; i < 4; i++)
        if (!strcmp(l, kLights[i])) light = scene::Light(i);
    c.usualMin = doc["usual_min"] | -1;
    c.incident = doc["incident"] | "";
    JsonObjectConst w = doc["weather"];
    if (!w.isNull()) {
        static const char* const kKinds[] = {"clear", "cloudy", "rain", "storm", "fog"};
        const char* k = w["kind"] | "clear";
        weather = scene::kClear;
        for (int i = 0; i < 5; i++)
            if (!strcmp(k, kKinds[i])) weather = scene::Weather(i);
        temperature = w["temp"].isNull() ? -999 : int(roundf(w["temp"].as<float>()));
        windy = (w["wind"] | 0.0f) > 35;  // km/h, a stiff breeze over the Tagus
    }
    return c;
}

String formatMinutes(int min) {
    if (min < 0) return "";
    if (min >= 60) return String(min / 60) + "h" + (min % 60 < 10 ? "0" : "") + String(min % 60);
    return String(min) + " min";
}

// What the scene should show right now: live data, or a canned trip in demo mode.
void sceneState(int& level, SceneText& t) {
    Commute c = last;
    if (demoLevel >= 0) {
        static const float kDemoRatio[] = {1.0f, 1.2f, 1.45f, 1.9f};
        c.ok = true;
        c.from = toHome ? "Work" : "Home";
        c.to = toHome ? "Home" : "Work";
        c.km = 12.4f;
        c.normalMin = 20;
        c.ratio = kDemoRatio[demoLevel];
        c.min = int(roundf(20 * c.ratio));
        c.delayMin = c.min - 20;
        c.level = demoLevel;
        c.source = "tomtom";
        c.usualMin = 20;
        if (demoLevel == 3) c.incident = "Accident on bridge +" + String(c.delayMin) + " min";
    }

    level = c.level;
    t.overlay = overlay;
    t.header = c.ok ? c.from + " > " + c.to : String(toHome ? "Work > Home" : "Home > Work");
    t.minutes = c.ok ? formatMinutes(c.min) : "";
    // Without traffic data there's no "normal" to compare against, so the minutes stay white.
    t.minutesColor = c.level >= 0 ? scene::delayColor(c.ratio) : TFT_WHITE;

    if (!c.ok) {
        if (t.overlay.isEmpty()) t.overlay = conf.url.isEmpty() ? "Not set up" : (c.error.length() ? c.error : "Press A");
        t.footer = "Retrying in 30 s   A: now";
    } else if (c.level >= 0) {
        t.footer = c.delayMin > 0 ? String(String("+") + c.delayMin + " min  ") : String("On time  ");
        t.footer += kLevelNames[c.level];
    } else if (c.source == "osrm") {
        t.footer = "No traffic data";
    } else {
        t.footer = "Direct distance (no route)";
    }
    if (demoLevel >= 0) t.footer += "  DEMO";
    if (c.ok) {
        t.usualMin = c.usualMin;
        t.note = c.incident;
        t.noteOnBridge = c.incident.indexOf("on bridge") >= 0;
    }
    t.temp = temperature;
    const History& h = history[toHome];
    if (demoLevel < 0) {
        t.history = h.v;
        t.historyLen = h.n;
    } else {  // a made-up morning that peaks and eases off
        static int16_t demo[24];
        for (int i = 0; i < 24; i++) demo[i] = 18 + int(12 * expf(-(i - 14) * (i - 14) / 18.0f)) + (i * 7 % 3);
        t.history = demo;
        t.historyLen = 24;
    }
    t.footer += "   " + String(M5.Power.getBatteryLevel()) + "%";
}

void render() {
    int level;
    SceneText t;
    sceneState(level, t);
    scene::drawFrame(toHome ? scene::kToAlmada : scene::kToLisbon, light, weather, windy, level, t, millis());
}

void refresh() {
    overlay = WiFi.status() == WL_CONNECTED ? "Updating..." : "Connecting to Wi-Fi";
    render();  // show the badge before the blocking fetch
    overlay = "";
    Commute c = fetchCommute(toHome);
    // Keep showing the old numbers if a refresh fails but we had good data for this direction.
    if (c.ok || !last.ok) last = c;
    if (c.ok && c.level >= 0 && c.min > 0) history[toHome].add(c.min);
    lastFetchMs = millis();
    lastFetchFailed = !c.ok;
}

void wake() {
    lastInputMs = millis();
    if (dimmed) {
        M5.Display.setBrightness(kBrightOn);
        dimmed = false;
    }
}

// Shown while a new firmware downloads; the Stick restarts into it when done.
void drawUpdating(int percent) {
    static int shown = -1;
    if (percent == shown) return;
    shown = percent;
    M5.Display.setBrightness(kBrightOn);
    overlay = "Installing update " + String(percent) + "%";
    render();
}

void checkForUpdate() {
    lastUpdateCheckMs = millis();
    String err = ota::checkAndUpdate(conf, drawUpdating);
    overlay = "";
    if (err.length()) Serial.println(err);
}

void swapDirection() {
    toHome = !toHome;
    last = Commute();  // don't show the other direction's numbers
    refresh();
}

// Motion from the IMU: a shake refreshes, turning the Stick upside down swaps direction.
namespace motion {
float refX = 0, refY = 0;  // gravity in the screen plane when the Stick was last settled
bool haveRef = false;
uint32_t flippedSince = 0, lastShakeMs = 0, stillSince = 0;

void poll() {
    if (!M5.Imu.isEnabled()) return;
    float ax, ay, az;
    if (!M5.Imu.getAccel(&ax, &ay, &az)) return;
    uint32_t now = millis();
    float g = sqrtf(ax * ax + ay * ay + az * az);

    if (g > 2.0f && now - lastShakeMs > 1500) {
        lastShakeMs = now;
        flippedSince = 0;
        bool wasDim = dimmed;
        wake();
        M5.Speaker.tone(2400, 40);
        if (!wasDim) refresh();
        return;
    }
    if (now - lastShakeMs < 1000) return;  // let it settle after a shake

    float inPlane = sqrtf(ax * ax + ay * ay);
    bool upright = fabsf(az) < 0.6f && inPlane > 0.6f && fabsf(g - 1) < 0.25f;
    if (!upright) {  // lying flat or moving: nothing to compare against
        flippedSince = 0;
        stillSince = 0;
        return;
    }
    float x = ax / inPlane, y = ay / inPlane;
    if (!haveRef) {
        if (!stillSince) stillSince = now;
        if (now - stillSince > 500) refX = x, refY = y, haveRef = true;
        return;
    }
    if (x * refX + y * refY < -0.6f) {  // gravity points the other way: turned upside down
        if (!flippedSince) flippedSince = now;
        if (now - flippedSince > 800) {
            flippedSince = 0;
            refX = x, refY = y;
            M5.Display.setRotation(M5.Display.getRotation() == 1 ? 3 : 1);
            wake();
            M5.Speaker.tone(1200, 40);
            swapDirection();
        }
    } else {
        flippedSince = 0;
        if (x * refX + y * refY > 0.9f) refX = refX * 0.98f + x * 0.02f, refY = refY * 0.98f + y * 0.02f;
    }
}
}  // namespace motion

void drawSetup(const char* apName) {
    auto& d = M5.Display;
    d.fillScreen(TFT_BLACK);
    d.setTextDatum(top_left);
    d.setFont(&fonts::FreeSansBold9pt7b);
    d.setTextColor(TFT_ORANGE, TFT_BLACK);
    d.drawString("Setup", 8, 6);
    d.setFont(&fonts::Font2);
    d.setTextColor(TFT_WHITE, TFT_BLACK);
    d.drawString("1. On your phone, join Wi-Fi:", 8, 34);
    d.setTextColor(TFT_CYAN, TFT_BLACK);
    d.drawString(apName, 22, 52);
    d.setTextColor(TFT_WHITE, TFT_BLACK);
    d.drawString("2. The setup page opens, or go to", 8, 74);
    d.setTextColor(TFT_CYAN, TFT_BLACK);
    d.drawString("192.168.4.1", 22, 92);
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    d.drawString("B: cancel", 8, 116);
    d.setTextDatum(top_right);
    d.drawString("v" + String(FW_VERSION), 232, 116);
    d.setTextDatum(top_left);
}

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setRotation(1);  // landscape, 240x135
    M5.Display.setBrightness(kBrightOn);
    M5.Speaker.setVolume(64);
    scene::begin();

    conf = settings::load();
    if (!settings::configured(conf)) settings::runPortal(conf, drawSetup);

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // modem sleep makes the tiny antenna miss packets and TLS time out
    for (auto& n : conf.networks) wifiMulti.addAP(n.first.c_str(), n.second.c_str());  // the strongest one wins
    for (size_t i = 0; i < settings::compiledNetworkCount(); i++)
        wifiMulti.addAP(settings::compiledSsid(i), settings::compiledPass(i));

    wake();
    Serial.printf("StickS3 Commute v%d\n", FW_VERSION);
    refresh();
    checkForUpdate();
}

void loop() {
    M5.update();

    if (M5.BtnA.wasHold()) {
        wake();
        M5.Speaker.tone(3000, 30);
        demoLevel = demoLevel >= 3 ? -1 : demoLevel + 1;
    } else if (M5.BtnA.wasClicked()) {
        bool wasDim = dimmed;
        wake();
        if (!wasDim) {  // first press only wakes the screen
            M5.Speaker.tone(2000, 40);
            refresh();
        }
    }
    if (M5.BtnB.wasHold()) {
        M5.Display.setBrightness(kBrightOn);
        M5.Speaker.tone(3000, 30);
        settings::runPortal(conf, drawSetup);
        wake();
    }
    if (M5.BtnB.wasClicked()) {
        wake();
        M5.Speaker.tone(1200, 40);
        swapDirection();
    }
    motion::poll();

    if (millis() - lastFetchMs > (lastFetchFailed ? kRetryMs : kRefreshMs)) refresh();
    if (millis() - lastUpdateCheckMs > kUpdateCheckMs) checkForUpdate();

    if (!dimmed && millis() - lastInputMs > kDimAfterMs) {
        M5.Display.setBrightness(kBrightDim);
        dimmed = true;
    }

    if (millis() - lastFrameMs >= kFrameMs) {
        lastFrameMs = millis();
        render();
    }
    delay(2);
}
