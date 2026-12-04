// Fallback settings for when there is NO SD card (or no /config.json on it).
//
// Copy this file to "secrets.h" (same folder) and fill it in.  secrets.h is
// in .gitignore, so your Wi-Fi password and token never reach GitHub.
// Without secrets.h the firmware still builds; it just cannot join Wi-Fi
// until a card with /config.json is fitted.
#pragma once

// Same layout as /config.json on the SD card (docs/REQUIREMENTS.md section 4).
#define SG_FALLBACK_CONFIG_JSON R"json(
{
  "wifi": [
    {"ssid": "YourWifi", "password": "your-wifi-password"}
  ],
  "lan_server_url": "http://192.168.1.50:8765/upload",
  "server_url": "",
  "token": "the-same-token-as-the-server",
  "ota_password": "pick-something",
  "ota_window_s": 300
}
)json"

// The root certificate for server_url when it is https://...
// Paste the PEM text between the markers, or leave empty and put the same
// text in /ca.pem on the SD card instead.
#define SG_ROOT_CA_PEM ""
