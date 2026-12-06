#include "settings.h"

#include <DNSServer.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#include <algorithm>
#include <vector>

#include "portal_page.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
constexpr const char* kWifiNetworks[][2] = {{"", ""}};
constexpr const char* kWorkerUrl = "";
constexpr const char* kDeviceToken = "";
#endif

namespace {

constexpr const char* kAp = "StickS3-Commute";
constexpr const char* kNs = "commute";

// secrets.example.h placeholders count as unset.
bool real(const char* v) { return v && v[0] && !strstr(v, "YOUR-SUBDOMAIN") && strcmp(v, "Home Wi-Fi") != 0; }

String esc(const String& s) {
    String o;
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

String jsonEsc(const String& s) {
    String o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (c == '<') o += "\\u003c";
        else if ((uint8_t)c >= 0x20) o += c;
    }
    return o;
}

String page(const Settings& s, const String& nets) {
    String h = FPSTR(kPortalPage);
    h.replace("{{NETS}}", nets);
    h.replace("{{SSID}}", esc(s.ssid));
    h.replace("{{PASSHINT}}", s.pass.length() ? "Saved. Leave empty to keep it" : "Password");
    h.replace("{{HNAME}}", esc(s.homeName));
    h.replace("{{HOME}}", esc(s.home));
    h.replace("{{WNAME}}", esc(s.workName));
    h.replace("{{WORK}}", esc(s.work));
    h.replace("{{URL}}", esc(s.url));
    h.replace("{{TOKEN}}", esc(s.token));
    h.replace("{{TOKOPEN}}", s.token.length() ? " open" : "");
    return h;
}

// The saved password for a remembered network, or "" (with known=false) for a new one.
String knownPass(const Settings& s, const String& ssid, bool* known = nullptr) {
    for (auto& n : s.networks)
        if (n.first == ssid) {
            if (known) *known = true;
            return n.second;
        }
    if (known) *known = false;
    return "";
}

// Puts ssid first in the remembered list, dropping the oldest past kMaxNetworks.
void remember(Preferences& p, const Settings& s, const String& ssid, const String& pass) {
    std::vector<std::pair<String, String>> list = {{ssid, pass}};
    for (auto& n : s.networks)
        if (n.first != ssid && list.size() < settings::kMaxNetworks) list.push_back(n);
    for (size_t i = 0; i < settings::kMaxNetworks; i++) {
        String k = "w" + String(i);
        if (i < list.size()) {
            p.putString((k + "s").c_str(), list[i].first);
            p.putString((k + "p").c_str(), list[i].second);
        } else {
            p.remove((k + "s").c_str());
            p.remove((k + "p").c_str());
        }
    }
}

// GET through the Stick's own Wi-Fi connection, for the page's address search and test.
int httpsGet(const String& url, const String& token, String& body) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    if (!http.begin(client, url)) return -1;
    http.setTimeout(10000);
    if (token.length()) http.addHeader("X-Device-Token", token);
    int code = http.GET();
    body = code > 0 ? http.getString() : "";
    http.end();
    return code;
}

}  // namespace

namespace settings {

Settings load() {
    Settings s;
    Preferences p;
    p.begin(kNs, true);
    s.ssid = p.getString("ssid", "");
    s.pass = p.getString("pass", "");
    s.url = p.getString("url", "");
    s.token = p.getString("token", "");
    s.homeName = p.getString("hname", "Home");
    s.home = p.getString("home", "");
    s.workName = p.getString("wname", "Work");
    s.work = p.getString("work", "");
    for (size_t i = 0; i < kMaxNetworks; i++) {
        String id = p.getString(("w" + String(i) + "s").c_str(), "");
        if (id.length()) s.networks.push_back({id, p.getString(("w" + String(i) + "p").c_str(), "")});
    }
    p.end();
    // Builds before v7 kept only one network.
    if (s.ssid.length() && std::none_of(s.networks.begin(), s.networks.end(), [&](const std::pair<String, String>& n) { return n.first == s.ssid; }))
        s.networks.insert(s.networks.begin(), {s.ssid, s.pass});
    if (s.url.isEmpty() && real(kWorkerUrl)) s.url = kWorkerUrl;
    if (s.token.isEmpty() && kDeviceToken[0] && strcmp(kDeviceToken, "change-me") != 0) s.token = kDeviceToken;
    return s;
}

// "51.5080, -0.1281" (Google Maps' copy format) -> "51.5080,-0.1281", or "" if it isn't a lat,lon pair.
// Brackets, spaces and anything else that isn't part of a number are dropped.
static String cleanPair(const String& raw) {
    String v;
    for (char c : raw)
        if (isdigit(c) || c == '.' || c == '-' || c == ',') v += c;
    int comma = v.indexOf(',');
    if (comma < 1 || comma != v.lastIndexOf(',')) return "";
    float lat = v.substring(0, comma).toFloat(), lon = v.substring(comma + 1).toFloat();
    if (lat < -90 || lat > 90 || lon < -180 || lon > 180 || (lat == 0 && lon == 0)) return "";
    return v;
}

bool hasPlaces(const Settings& s) { return s.home.length() && s.work.length(); }

String urlEncode(const String& s) {
    static const char* hex = "0123456789ABCDEF";
    String o;
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == ',') o += char(c);
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

// "https://x.workers.dev", ".../", ".../commute" or ".../commute?..." -> "https://x.workers.dev/<route>".
String apiUrl(const String& url, const char* route) {
    String b = url;
    b.trim();
    int q = b.indexOf('?');
    if (q >= 0) b = b.substring(0, q);
    while (b.endsWith("/")) b.remove(b.length() - 1);
    if (b.endsWith("/commute")) b.remove(b.length() - 8);
    else if (b.endsWith("/geocode")) b.remove(b.length() - 8);
    return b + "/" + route;
}

bool configured(const Settings& s) {
    return s.url.length() && (s.ssid.length() || !s.networks.empty() || compiledNetworkCount() > 0);
}

size_t compiledNetworkCount() {
    size_t n = 0;
    for (auto& w : kWifiNetworks) n += real(w[0]);
    return n;
}

const char* compiledSsid(size_t i) {
    for (auto& w : kWifiNetworks)
        if (real(w[0]) && i-- == 0) return w[0];
    return "";
}

const char* compiledPass(size_t i) {
    for (auto& w : kWifiNetworks)
        if (real(w[0]) && i-- == 0) return w[1];
    return "";
}

void runPortal(const Settings& current, void (*draw)(const char* apName)) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP_STA);
    int found = WiFi.scanNetworks();
    // Strongest first, one row per name: [{"s":"name","b":1-4,"l":1 if locked}]
    String nets = "[";
    std::vector<int> order;
    for (int i = 0; i < found; i++)
        if (WiFi.SSID(i).length()) order.push_back(i);
    std::sort(order.begin(), order.end(), [](int a, int b) { return WiFi.RSSI(a) > WiFi.RSSI(b); });
    std::vector<String> seen;
    for (int i : order) {
        String name = WiFi.SSID(i);
        if (std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
        seen.push_back(name);
        int rssi = WiFi.RSSI(i), bars = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
        if (nets.length() > 1) nets += ",";
        bool known = false;
        knownPass(current, name, &known);
        nets += "{\"s\":\"" + jsonEsc(name) + "\",\"b\":" + bars + ",\"l\":" + (WiFi.encryptionType(i) != WIFI_AUTH_OPEN) +
                ",\"k\":" + known + "}";
    }
    nets += "]";
    WiFi.scanDelete();

    WiFi.softAP(kAp);
    DNSServer dns;
    dns.start(53, "*", WiFi.softAPIP());  // any hostname -> us, so phones pop the page up
    WebServer web(80);
    bool saved = false;

    // Join the home network alongside the access point, so the page can search and test.
    String joinSsid = current.ssid, joinPass = current.pass;
    // A join that can't succeed makes the radio scan every channel, and the access point hops
    // along with it, so phones lose StickS3-Commute. Give up after kJoinTimeoutMs.
    constexpr uint32_t kJoinTimeoutMs = 12000;
    bool joining = false, gaveUp = false;
    uint32_t joinStartedMs = 0;
    if (joinSsid.length()) {
        WiFi.begin(joinSsid.c_str(), joinPass.c_str());
        joining = true;
        joinStartedMs = millis();
    }

    web.on("/join", HTTP_POST, [&]() {
        joinSsid = web.arg("ssid");
        // An empty password uses the remembered one for that network.
        joinPass = web.arg("pass").length() ? web.arg("pass") : knownPass(current, joinSsid);
        WiFi.disconnect(false);
        WiFi.begin(joinSsid.c_str(), joinPass.c_str());
        joining = true;
        gaveUp = false;
        joinStartedMs = millis();
        web.send(200, "application/json", "{}");
    });
    web.on("/status", [&]() {
        wl_status_t st = WiFi.status();
        const char* state = !joining ? "idle"
                            : st == WL_CONNECTED ? "ok"
                            : gaveUp || st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL ? "fail"
                                                                                : "trying";
        web.send(200, "application/json", String("{\"state\":\"") + state + "\",\"ssid\":\"" + jsonEsc(joinSsid) + "\"}");
    });
    auto proxy = [&](const char* route, const String& query) {
        if (WiFi.status() != WL_CONNECTED) {
            web.send(200, "application/json", "{\"error\":\"Connect Wi-Fi in step 1 first.\"}");
            return;
        }
        String body;
        int code = httpsGet(apiUrl(web.arg("url"), route) + "?" + query, web.arg("token"), body);
        // The Worker's own replies (results, or {"error": ...} for a bad search) go straight through.
        if (code == 200 || code == 400 || code == 502) {
            web.send(200, "application/json", body);
        } else {
            String why = code == 401 ? "The device token doesn't match the Worker."
                         : code == 404 ? "That Worker has no " + String(route) + " yet. Check the address, or redeploy it."
                         : code < 0    ? "Couldn't reach the Worker. Check its address."
                                       : "The Worker answered HTTP " + String(code) + ".";
            web.send(200, "application/json", "{\"error\":\"" + jsonEsc(why) + "\"}");
        }
    };
    web.on("/search", [&]() {
        String q = "q=" + urlEncode(web.arg("q"));
        if (web.arg("near").length()) q += "&near=" + urlEncode(web.arg("near"));
        proxy("geocode", q);
    });
    web.on("/test", [&]() {
        proxy("commute", "home=" + urlEncode(web.arg("home")) + "&work=" + urlEncode(web.arg("work")) +
                             "&hn=" + urlEncode(web.arg("hn")) + "&wn=" + urlEncode(web.arg("wn")));
    });
    web.on("/save", HTTP_POST, [&]() {
        Preferences p;
        p.begin(kNs, false);
        String ssid = web.arg("ssid");
        String pass = web.arg("pass").length()                              ? web.arg("pass")
                      : ssid == joinSsid && WiFi.status() == WL_CONNECTED ? joinPass
                                                                          : knownPass(current, ssid);
        p.putString("ssid", ssid);
        p.putString("pass", pass);
        if (ssid.length()) remember(p, current, ssid, pass);
        String url = web.arg("url");
        url.trim();
        p.putString("url", url.length() ? apiUrl(url, "commute") : "");
        p.putString("token", web.arg("token"));
        p.putString("hname", web.arg("hname").length() ? web.arg("hname") : "Home");
        p.putString("home", cleanPair(web.arg("home")));
        p.putString("wname", web.arg("wname").length() ? web.arg("wname") : "Work");
        p.putString("work", cleanPair(web.arg("work")));
        p.end();
        String done = FPSTR(kPortalSaved);
        done.replace("{{SSID}}", esc(ssid));
        web.send(200, "text/html", done);
        saved = true;
    });
    web.onNotFound([&]() { web.send(200, "text/html", page(current, nets)); });
    web.begin();
    draw(kAp);

    uint32_t savedAt = 0;
    for (;;) {
        dns.processNextRequest();
        web.handleClient();
        M5.update();
        if (joining && !gaveUp && WiFi.status() != WL_CONNECTED && millis() - joinStartedMs > kJoinTimeoutMs) {
            WiFi.disconnect(false);  // stop the station only; the access point stays up
            gaveUp = true;
        }
        if (M5.BtnB.wasClicked() && !saved) {
            web.stop();
            dns.stop();
            WiFi.softAPdisconnect(true);
            WiFi.disconnect(true);
            WiFi.mode(WIFI_STA);
            return;
        }
        if (saved && !savedAt) savedAt = millis();
        if (savedAt && millis() - savedAt > 1500) ESP.restart();
        delay(2);
    }
}

}  // namespace settings
