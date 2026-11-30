#include "clock.h"
#include "config.h"
#include "tz_table.h"
#include <HTTPClient.h>
#include <esp_sntp.h>
#include <time.h>

// Any time before this (2025-01-01 UTC) means the clock was never set.
static const time_t MIN_VALID_EPOCH = 1735689600;

static const char* ruleForZone(const String &zone) {
    for (const TzEntry &entry : TZ_TABLE) {
        if (zone == entry.name) return entry.rule;
    }
    return nullptr;
}

static String lookupZoneByIP() {
    HTTPClient http;
    http.setConnectTimeout(HTTP_TIMEOUT_MS);
    http.setTimeout(HTTP_TIMEOUT_MS);

    String zone;
    if (http.begin(TZ_LOOKUP_URL)) {
        int status = http.GET();
        if (status == HTTP_CODE_OK) {
            zone = http.getString();
            zone.trim();
        } else {
            Serial.printf("Timezone lookup failed: %d\n", status);
        }
        http.end();
    }
    return zone;
}

void clockApplyTimezone(const String &tzRule) {
    setenv("TZ", tzRule.c_str(), 1);
    tzset();
}

bool clockIsSet() {
    return time(nullptr) >= MIN_VALID_EPOCH;
}

bool clockSyncFromNetwork(const String &fallbackZone, String &tzRule) {
    String zone = lookupZoneByIP();
    const char* rule = ruleForZone(zone);
    if (!rule) {
        zone = fallbackZone;
        rule = ruleForZone(zone);
    }

    if (rule) {
        tzRule = rule;
        Serial.printf("Timezone: %s (%s)\n", zone.c_str(), rule);
    } else if (tzRule.length() > 0) {
        Serial.printf("Timezone: keeping saved rule %s\n", tzRule.c_str());
    } else {
        Serial.println("Timezone unknown");
        return false;
    }

    // Wait for an actual NTP response: the clock may already hold an older
    // time, which would make getLocalTime() succeed immediately.
    Serial.println("Syncing time with NTP...");
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTzTime(tzRule.c_str(), NTP_SERVER);

    unsigned long start = millis();
    bool synced = false;
    while (!synced && millis() - start < NTP_TIMEOUT_MS) {
        delay(100);
        synced = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
    }
    esp_sntp_stop();  // no background resyncs

    if (!synced) {
        Serial.println("NTP sync FAILED!");
        return false;
    }

    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
    Serial.printf("Time synced: %s\n", buf);
    return true;
}

long clockSecondsUntilMidnight(time_t from) {
    struct tm local;
    localtime_r(&from, &local);
    local.tm_mday += 1;
    local.tm_hour = 0;
    local.tm_min = 0;
    local.tm_sec = 0;
    local.tm_isdst = -1;  // let mktime resolve DST, so 23h and 25h days work
    return (long)(mktime(&local) - from);
}
