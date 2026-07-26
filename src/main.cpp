#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include "config.h"
#include "storage.h"
#include "portal.h"
#include "display.h"
#include "battery.h"
#include "datecheck.h"

RTC_DATA_ATTR int bootCount = 0;
RTC_DATA_ATTR int daysRemaining = -1;   // -1 = needs initial sync
RTC_DATA_ATTR uint8_t daysSinceSync = 0;
RTC_DATA_ATTR bool isRetrying = false;
RTC_DATA_ATTR uint8_t retryCount = 0;
RTC_DATA_ATTR uint32_t chargingWakes = 0;

static bool inSetupMode = false;

// --- WiFi & Time helpers ---

static bool connectWiFi(const char* ssid, const char* password) {
    Serial.print("Connecting to WiFi...");
    WiFi.begin(ssid, password);

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > WIFI_TIMEOUT_MS) {
            Serial.println(" FAILED!");
            return false;
        }
        delay(250);
        Serial.print(".");
    }

    Serial.println(" connected!");
    return true;
}

static bool syncTime(const char* tz) {
    Serial.println("Syncing time with NTP...");
    configTzTime(tz, NTP_SERVER);

    struct tm timeinfo;
    for (int i = 0; i < 10; i++) {
        if (getLocalTime(&timeinfo, 500)) {
            char buf[32];
            strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
            Serial.printf("Time synced: %s\n", buf);
            return true;
        }
    }
    Serial.println("NTP sync FAILED!");
    return false;
}

// Is the system wallclock actually set? Only a deep-sleep wake preserves it —
// RST, power-on, and reflash all leave it at the epoch, and every getLocalTime()
// for the rest of that boot then fails. A 0ms timeout makes this a single
// non-blocking probe (getLocalTime already rejects anything before 2016).
static bool clockIsValid() {
    struct tm timeinfo;
    return getLocalTime(&timeinfo, 0);
}

// --- Date calculation ---

static long dateToDays(int y, int m, int d) {
    if (m <= 2) { y--; m += 12; }
    return 365L * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d;
}

static int calculateDaysRemaining(int targetYear, int targetMonth, int targetDay) {
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo)) return -1;

    int nowY = timeinfo.tm_year + 1900;
    int nowM = timeinfo.tm_mon + 1;
    int nowD = timeinfo.tm_mday;

    long today  = dateToDays(nowY, nowM, nowD);
    long target = dateToDays(targetYear, targetMonth, targetDay);
    long diff   = target - today;

    Serial.printf("Today: %04d-%02d-%02d, Target: %04d-%02d-%02d, Diff: %ld\n",
                  nowY, nowM, nowD, targetYear, targetMonth, targetDay, diff);

    return (diff > 0) ? (int)diff : 0;
}

// --- Sleep ---

static void deepSleep(int seconds) {
    Serial.printf("Sleeping %d seconds...\n", seconds);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);

    // Also wake on the config button so a press acts immediately instead of
    // waiting out the sleep interval. The button is active-low, so the internal
    // pull-up has to be held through sleep or the pad floats and wakes at random.
    rtc_gpio_pullup_en((gpio_num_t)RESET_BUTTON_PIN);
    rtc_gpio_pulldown_dis((gpio_num_t)RESET_BUTTON_PIN);
    esp_sleep_enable_ext1_wakeup(BIT64(RESET_BUTTON_PIN), ESP_EXT1_WAKEUP_ANY_LOW);

    esp_deep_sleep_start();
}

// --- Sync attempt ---

static bool trySync(const char* ssid, const char* password, const char* tz) {
    if (!connectWiFi(ssid, password)) return false;
    bool ok = syncTime(tz);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    return ok;
}

// --- Main ---

void setup() {
    Serial.begin(115200);
    delay(100);

    bootCount++;
    Serial.printf("\nBoot #%d | days=%d | sync=%d | retry=%d/%d\n",
                  bootCount, daysRemaining, daysSinceSync, isRetrying, retryCount);

    // Must run before the first display call — see displayInit().
    displayInit();

    int batteryMv = batteryReadMillivolts();
    int batteryPercent = -1;
    if (batteryMv > 0) {
        long pct = (long)(batteryMv - BATTERY_EMPTY_MV) * 100 /
                   (BATTERY_FULL_MV - BATTERY_EMPTY_MV);
        batteryPercent = pct < 0 ? 0 : (pct > 100 ? 100 : (int)pct);
    }
    Serial.printf("Battery: %d%% (%d mV)\n", batteryPercent, batteryMv);

    // The pad was held by rtc_gpio during sleep; release it so the normal GPIO
    // driver can read the button again.
    rtc_gpio_deinit((gpio_num_t)RESET_BUTTON_PIN);

    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
        Serial.println("Woken by button press");
    }

    // Config-clear button (GPIO 21). Hold 3s to wipe config and drop into setup
    // mode; a short press just falls through to a normal refresh, which is a
    // handy "update now" without waiting out the sleep interval.
    pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
    if (digitalRead(RESET_BUTTON_PIN) == LOW) {
        Serial.print("Button held, keep holding 3s to clear config...");
        unsigned long start = millis();
        while (digitalRead(RESET_BUTTON_PIN) == LOW) {
            if (millis() - start >= RESET_HOLD_MS) {
                Serial.println(" clearing config!");
                storageClear();
                break;
            }
            delay(50);
        }
        if (millis() - start < RESET_HOLD_MS) {
            Serial.println(" released early, refreshing.");
        }
    }

    // Check if device is configured
    if (!storageIsConfigured()) {
        Serial.println("No config — setup mode");
        inSetupMode = true;
        displayShowSetupMode();
        portalStart();
        return;
    }

    // Load config
    String ssid, password, targetDate, tz;
    if (!storageLoadConfig(ssid, password, targetDate, tz)) {
        Serial.println("Config read error — setup mode");
        storageClear();
        inSetupMode = true;
        displayShowSetupMode();
        portalStart();
        return;
    }

    // Validate before use. A bad stored date (e.g. "0006-10-04" from a mistyped
    // year) would otherwise count down to the year 6 and show 0 days forever,
    // with no way out but a reflash. Treat it as unconfigured instead.
    int targetYear, targetMonth, targetDay;
    if (!parseTargetDate(targetDate, targetYear, targetMonth, targetDay)) {
        Serial.printf("Stored target date invalid (\"%s\") — setup mode\n", targetDate.c_str());
        storageClear();
        inSetupMode = true;
        displayShowSetupMode();
        portalStart();
        return;
    }

    // The TZ env var lives in RAM and is lost across deep sleep, while the RTC
    // clock survives. Re-apply it every boot or localtime_r() quietly falls back
    // to UTC on wake paths that skip the NTP sync, shifting the day boundary.
    setenv("TZ", tz.c_str(), 1);
    tzset();

    // Last known count, for the boot log and as a diagnostic. Never trusted as
    // the displayed value — everything below derives the count from the clock.
    if (daysRemaining < 0) {
        daysRemaining = storageLoadDays();
        Serial.printf("Loaded days from NVS: %d\n", daysRemaining);
    }

    // --- Establish the wallclock before anything reads it ---
    // This is what makes a plain RST recover. A hard reset clears RTC memory
    // and the RTC timer, so the clock is unset and every date calculation for
    // the rest of the boot would fail. Sync first rather than falling through
    // to a guessed count.
    if (!clockIsValid()) {
        Serial.printf("Clock unset — NTP sync required (attempt %d/%d)\n",
                      retryCount + 1, MAX_RETRIES);
        if (trySync(ssid.c_str(), password.c_str(), tz.c_str())) {
            isRetrying = false;
            retryCount = 0;
            daysSinceSync = 1;
            Serial.println("Clock established");
        } else {
            // No clock means no trustworthy count. Leave NVS and the panel
            // exactly as they are rather than showing a fabricated number.
            retryCount++;
            isRetrying = true;
            int backoff = RETRY_SLEEP_SEC;
            if (retryCount >= MAX_RETRIES) {
                retryCount = 0;
                backoff = SLEEP_DURATION_SEC;
                Serial.println("Max retries — backing off to daily");
            }
            Serial.printf("Sync failed — stored count and display untouched, sleep %ds\n", backoff);
            deepSleep(backoff);
            return;
        }
    }

    // --- Clock is valid from here: always derive the count from wallclock ---
    int computed = calculateDaysRemaining(targetYear, targetMonth, targetDay);
    if (computed < 0) {
        // Unreachable in practice — the clock was just validated. Bail out
        // without mutating stored state rather than guessing.
        Serial.println("Unexpected clock read failure — sleeping");
        deepSleep(SLEEP_DURATION_SEC);
        return;
    }
    daysRemaining = computed;
    storageSaveDays(daysRemaining);

    // --- Charging wake: fast refresh cadence while on USB ---
    // There is no VBUS pin, but the USB-Serial-JTAG peripheral knows whether a
    // host is talking to us (SOF-based, not an ISR). That is far more reliable
    // than the voltage guess below, which misses a charging pack sitting at
    // 4.06 V. Keep the voltage test as a fallback for dumb chargers, which
    // supply power but never send SOF packets.
    bool usbPlugged = Serial.isPlugged();
    if (usbPlugged || batteryMv > BATTERY_CHARGING_MV) {
        chargingWakes++;

        if (chargingWakes % CHARGING_SYNC_WAKES == 0) {
            Serial.println("Charging-mode NTP resync");
            if (trySync(ssid.c_str(), password.c_str(), tz.c_str())) {
                daysSinceSync = 1;
            }
        }

        Serial.printf("On USB (%d mV, usb=%d, wake %u) — %d days, sleep %ds\n",
                      batteryMv, usbPlugged, chargingWakes, daysRemaining, CHARGING_POLL_SEC);
        displayShowCountdown(daysRemaining, targetYear, targetMonth, targetDay, false, batteryPercent);
        deepSleep(CHARGING_POLL_SEC);
        return;
    }

    // Reset charging counter when we leave charging mode.
    chargingWakes = 0;

    // --- Normal daily wake ---
    Serial.printf("Daily update: %d days remaining\n", daysRemaining);

    // Periodic resync bounds RTC drift. The clock is already valid, so a
    // failure here is not fatal — the count computed above still stands.
    bool syncFailed = false;
    daysSinceSync++;

    if (daysSinceSync >= SYNC_INTERVAL_DAYS) {
        Serial.println("Periodic sync due");
        if (trySync(ssid.c_str(), password.c_str(), tz.c_str())) {
            int corrected = calculateDaysRemaining(targetYear, targetMonth, targetDay);
            if (corrected >= 0 && corrected != daysRemaining) {
                daysRemaining = corrected;
                storageSaveDays(daysRemaining);
                Serial.printf("Sync corrected to %d days\n", daysRemaining);
            }
            daysSinceSync = 1;
        } else {
            syncFailed = true;
            Serial.println("Periodic sync failed — clock still valid, retry next wake");
        }
    }

    displayShowCountdown(daysRemaining, targetYear, targetMonth, targetDay, syncFailed, batteryPercent);
    deepSleep(SLEEP_DURATION_SEC);
}

void loop() {
    if (inSetupMode) {
        portalLoop();
    }
}
