#pragma once

// NVS storage keys
#define NVS_NAMESPACE      "countdown"
#define NVS_KEY_SSID       "ssid"
#define NVS_KEY_PASSWORD   "password"
#define NVS_KEY_TARGET     "target_date"
#define NVS_KEY_TZ         "tz"
#define NVS_KEY_CONFIGURED "configured"

// WiFi AP for setup mode
#define AP_SSID "Countdown"

// NTP server
#define NTP_SERVER "pool.ntp.org"

// WiFi connection timeout in milliseconds
#define WIFI_TIMEOUT_MS 15000

// Timezone lookup by public IP; responds with an IANA name as plain text
#define TZ_LOOKUP_URL "http://ip-api.com/line/?fields=timezone"
#define HTTP_TIMEOUT_MS 5000
#define NTP_TIMEOUT_MS  15000

// Sleep scheduling
#define MIDNIGHT_MARGIN_SEC  30      // aim just past midnight
#define EARLY_WAKE_GRACE_SEC 300     // a timer wake this close to midnight counts as the new day
#define RETRY_SLEEP_SEC      14400   // 4 hours; only used if the clock is lost and sync fails

// Reset button (hold on boot to enter setup mode)
#define RESET_BUTTON_PIN   0      // GPIO 0 (Button 1)
#define RESET_HOLD_MS      3000   // Hold 3 seconds to reset

// Battery sense (Heltec Vision Master E213)
#define BATTERY_ADC_PIN    7      // GPIO 7 — ADC1_CH6 tied to VBAT divider
#define BATTERY_CTRL_PIN   46     // GPIO 46 — enables divider when HIGH
#define BATTERY_MULTIPLIER 5.047f // 4.9 * 1.03 — divider + calibration factor
#define BATTERY_FULL_MV    4200   // 4.20 V full
#define BATTERY_EMPTY_MV   3300   // 3.30 V empty (cutoff)
