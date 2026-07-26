#pragma once

#include <Arduino.h>

// Parses an ISO "YYYY-MM-DD" target date. Returns false unless all three fields
// are present and in range, so a malformed value can never reach the countdown
// logic as a partially-parsed (and therefore uninitialised) date.
bool parseTargetDate(const String &s, int &year, int &month, int &day);
