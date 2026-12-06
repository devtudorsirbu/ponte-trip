#include "ota.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <LauncherApp.h>
#include <WiFiClientSecure.h>

#include "version.h"

namespace ota {

String checkAndUpdate(const Settings& s, void (*progress)(int percent)) {
    if (s.url.isEmpty() || WiFi.status() != WL_CONNECTED) return "";

    String manifestUrl = settings::apiUrl(s.url, "firmware/manifest.json");
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    if (!http.begin(client, manifestUrl)) return "";
    http.setTimeout(10000);
    if (s.token.length()) http.addHeader("X-Device-Token", s.token);
    int code = http.GET();
    String body = code == 200 ? http.getString() : "";
    http.end();
    if (code != 200) {
        Serial.printf("OTA: manifest %s -> %d\n", manifestUrl.c_str(), code);
        return "";  // no firmware published (yet): nothing to do
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) return "";
    int version = doc["version"] | 0;
    String binUrl = doc["url"] | "";
    Serial.printf("OTA: running %d, published %d\n", FW_VERSION, version);
    if (version <= FW_VERSION || binUrl.isEmpty()) return "";

    // A relative url sits on the Worker's own address.
    if (binUrl.startsWith("/")) {
        String base = settings::apiUrl(s.url, "");
        base.remove(base.length() - 1);
        binUrl = base + binUrl;
    }

    // Under the StickS3 Launcher the spare OTA slot belongs to another app: the Launcher downloads
    // the new build into our own slot and starts us again (it gives up on a url after 3 failures).
    if (launcher::present()) {
        if (launcher::updateGaveUp(binUrl)) return "";
        progress(0);
        launcher::requestUpdate(binUrl, WiFi.SSID(), WiFi.psk());
        return "Update failed";
    }

    static void (*cb)(int) = nullptr;
    cb = progress;
    httpUpdate.onProgress([](int done, int total) {
        if (cb && total > 0) cb(done * 100 / total);
    });
    httpUpdate.rebootOnUpdate(true);
    WiFiClientSecure binClient;
    binClient.setInsecure();
    progress(0);
    t_httpUpdate_return r = httpUpdate.update(binClient, binUrl, String(FW_VERSION));
    // Only reached when the update didn't happen; on success the Stick restarts into the new build.
    Serial.printf("OTA: update failed (%d) %s\n", httpUpdate.getLastError(), httpUpdate.getLastErrorString().c_str());
    return r == HTTP_UPDATE_NO_UPDATES ? "" : "Update failed";
}

}  // namespace ota
