#pragma once

#include <Arduino.h>

// Applies a POSIX TZ rule. Must be called on every boot: the clock survives
// deep sleep, but the timezone setting does not.
void clockApplyTimezone(const String &tzRule);

// True once the clock has been set from the network.
bool clockIsSet();

// Requires an active internet connection. Looks up the timezone (public IP
// geolocation, then fallbackZone as an IANA name) and syncs time via NTP.
// tzRule is in/out: if neither source yields a known zone, the existing value
// is kept. Returns false if no timezone is available or NTP fails.
bool clockSyncFromNetwork(const String &fallbackZone, String &tzRule);

// Seconds from `from` until the next local midnight.
long clockSecondsUntilMidnight(time_t from);
