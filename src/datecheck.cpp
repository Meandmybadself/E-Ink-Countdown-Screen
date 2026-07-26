#include "datecheck.h"
#include "config.h"

static bool isLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int daysInMonth(int y, int m) {
    static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && isLeapYear(y)) return 29;
    return lengths[m - 1];
}

bool parseTargetDate(const String &s, int &year, int &month, int &day) {
    int y = 0, m = 0, d = 0;

    // sscanf leaves later fields untouched on a short match and happily accepts
    // "6" where "2026" was meant, so check the assignment count and then every
    // range. Writing to locals first keeps the caller's values unchanged on
    // failure rather than half-updated.
    if (sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return false;
    if (y < TARGET_YEAR_MIN || y > TARGET_YEAR_MAX) return false;
    if (m < 1 || m > 12) return false;
    if (d < 1 || d > daysInMonth(y, m)) return false;

    year = y;
    month = m;
    day = d;
    return true;
}
