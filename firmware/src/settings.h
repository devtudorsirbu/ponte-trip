#pragma once
// Wi-Fi and Worker settings, saved in flash (NVS) by the on-device setup page, so one firmware.bin
// works for anyone and nothing private is compiled in. include/secrets.h is optional and only
// supplies defaults for a build of your own.
#include <Arduino.h>

#include <utility>
#include <vector>

struct Settings {
    String ssid, pass;    // network saved from the setup page (the last one picked)
    // Every network joined from the setup page, newest first (up to kMaxNetworks), so the Stick
    // finds home again after a hotspot without asking for the password.
    std::vector<std::pair<String, String>> networks;
    String url, token;    // Worker /commute URL and its DEVICE_TOKEN
    String homeName, home;  // "Home", "51.5080, -0.1281"
    String workName, work;
};

namespace settings {

constexpr size_t kMaxNetworks = 5;

Settings load();  // saved values, falling back to secrets.h
bool configured(const Settings& s);
bool hasPlaces(const Settings& s);
String urlEncode(const String& s);
// The Worker URL as typed on the setup page, pointed at one of its routes ("commute", "geocode").
String apiUrl(const String& url, const char* route);

// Opens the "StickS3-Commute" access point with a setup page at 192.168.4.1, calls draw(ssid)
// so the screen can explain what to do, then saves and restarts once the form is submitted.
// B click cancels without saving and returns (the app then runs as before, or offline).
void runPortal(const Settings& current, void (*draw)(const char* apName));

// Extra networks compiled in from secrets.h (kWifiNetworks), for wifiMulti.
size_t compiledNetworkCount();
const char* compiledSsid(size_t i);
const char* compiledPass(size_t i);

}  // namespace settings
