#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include "config.h"
#include "storage.h"
#include "portal.h"
#include "display.h"
#include "battery.h"
#include "clock.h"
#include "power.h"

static bool inSetupMode = false;

// --- WiFi helpers ---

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

static void wifiOff() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

// --- Date calculation ---

static long dateToDays(int y, int m, int d) {
    if (m <= 2) { y--; m += 12; }
    return 365L * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d;
}

static int calculateDaysRemaining(time_t at, int targetYear, int targetMonth, int targetDay) {
    struct tm local;
    localtime_r(&at, &local);

    int nowY = local.tm_year + 1900;
    int nowM = local.tm_mon + 1;
    int nowD = local.tm_mday;

    long today  = dateToDays(nowY, nowM, nowD);
    long target = dateToDays(targetYear, targetMonth, targetDay);
    long diff   = target - today;

    Serial.printf("Today: %04d-%02d-%02d, Target: %04d-%02d-%02d, Diff: %ld\n",
                  nowY, nowM, nowD, targetYear, targetMonth, targetDay, diff);

    return (diff > 0) ? (int)diff : 0;
}

// --- Battery ---

static int millivoltsToPercent(int mv) {
    if (mv <= 0) return -1;
    long pct = (long)(mv - BATTERY_EMPTY_MV) * 100 /
               (BATTERY_FULL_MV - BATTERY_EMPTY_MV);
    return pct < 0 ? 0 : (pct > 100 ? 100 : (int)pct);
}

// --- Sleep ---

static void deepSleep(long seconds) {
    Serial.printf("Sleeping %ld seconds...\n", seconds);
    Serial.flush();
    wifiOff();
    powerPrepareForSleep();
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    esp_deep_sleep_start();
}

// --- Update screen, then sleep until midnight ---

static void showAndSleep(const String &targetDate, bool timerWake) {
    int targetYear, targetMonth, targetDay;
    sscanf(targetDate.c_str(), "%d-%d-%d", &targetYear, &targetMonth, &targetDay);

    int batteryMv = batteryReadMillivolts();
    int batteryPercent = millivoltsToPercent(batteryMv);
    Serial.printf("Battery: %d%% (%d mV)\n", batteryPercent, batteryMv);

    // A timer wake can land slightly before midnight. Treat that as the new
    // day, so we don't show yesterday's count and wake again moments later.
    time_t now = time(nullptr);
    time_t effective = now + (timerWake ? EARLY_WAKE_GRACE_SEC : 0);

    int days = calculateDaysRemaining(effective, targetYear, targetMonth, targetDay);
    displayShowCountdown(days, targetYear, targetMonth, targetDay, batteryPercent);

    // Measured after the (slow) display refresh so it doesn't delay the wake.
    time_t afterDraw = time(nullptr);
    effective += afterDraw - now;
    long sleepSec = (long)(effective - afterDraw) +
                    clockSecondsUntilMidnight(effective) + MIDNIGHT_MARGIN_SEC;

    deepSleep(sleepSec);
}

static void enterSetupMode() {
    inSetupMode = true;
    displayShowSetupMode();
    portalStart();
}

// --- Main ---

void setup() {
    Serial.begin(115200);
    delay(100);
    powerOnBoot();

    bool timerWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
    Serial.printf("\nBoot (%s)\n", timerWake ? "timer wake" : "reset/power-on");

    // Check for reset button hold
    pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
    if (digitalRead(RESET_BUTTON_PIN) == LOW) {
        Serial.print("Reset button pressed, hold for 3s...");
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
            Serial.println(" released early, normal boot.");
        }
    }

    // Check if device is configured
    if (!storageIsConfigured()) {
        Serial.println("No config — setup mode");
        enterSetupMode();
        return;
    }

    // Load config
    String ssid, password, targetDate, tz;
    if (!storageLoadConfig(ssid, password, targetDate, tz)) {
        Serial.println("Config read error — setup mode");
        storageClear();
        enterSetupMode();
        return;
    }

    clockApplyTimezone(tz);

    // The clock keeps running through deep sleep, so the network is only needed
    // if it has been lost (power loss or the RST button).
    if (!clockIsSet()) {
        Serial.println("Clock not set — syncing");
        bool synced = connectWiFi(ssid.c_str(), password.c_str()) &&
                      clockSyncFromNetwork("", tz);
        wifiOff();

        if (!synced) {
            // Without the time there's nothing to show. Leave the e-ink image
            // alone and try again later.
            deepSleep(RETRY_SLEEP_SEC);
            return;
        }
        storageSaveTimezone(tz);
    }

    showAndSleep(targetDate, timerWake);
}

void loop() {
    if (!inSetupMode) return;

    portalLoop();

    // Setup has already synced the clock: draw the countdown and go to sleep.
    if (portalIsComplete()) {
        portalStop();

        String ssid, password, targetDate, tz;
        if (storageLoadConfig(ssid, password, targetDate, tz)) {
            clockApplyTimezone(tz);
            showAndSleep(targetDate, false);
        } else {
            ESP.restart();
        }
    }
}
