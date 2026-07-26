#include "display.h"
#include <heltec-eink-modules.h>
#include "config.h"
#include "number60pt7b.h"
#include "number10pt7b.h"

static EInkDisplay_VisionMasterE213V1_1 display;

void displayInit() {
    // heltec-eink-modules writes the panel reset line before configuring it as
    // an output (Platforms/VisionMasterE213/spi.cpp), which logs
    // "IO 3 is not set as GPIO" and silently drops the write, leaving reset
    // un-driven through panel init. Claim the pin here first — the library's
    // begin() is lazy, so this runs ahead of it.
    //
    // Done in project code on purpose: heltec-eink-modules/ is gitignored, so a
    // patch made there is untracked and any re-fetch would revert it.
    pinMode(DISPLAY_RST_PIN, OUTPUT);
    digitalWrite(DISPLAY_RST_PIN, HIGH);
}

static void drawBatteryPercent(int percent) {
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", percent);
    display.setFont(NULL);
    display.setTextSize(1);
    int w = display.getTextWidth(buf);
    display.setCursor(display.width() - w - 4, 4);
    display.print(buf);
}

void displayShowCountdown(int days, int targetYear, int targetMonth, int targetDay, bool syncIndicator, int batteryPercent) {
    display.setRotation(USB_LEFT);
    display.clear();
    display.setTextColor(BLACK);

    // Large days number, centered upper area
    String daysStr = String(days);
    display.setFont(&number60pt7b);
    int numW = display.getTextWidth(daysStr.c_str());
    int numX = (display.width() - numW) / 2;
    display.setCursor(numX, 88);
    display.print(daysStr);

    // Target date label
    display.setFont(&number10pt7b);
    const char* months[] = {"JANUARY","FEBRUARY","MARCH","APRIL","MAY","JUNE",
                            "JULY","AUGUST","SEPTEMBER","OCTOBER","NOVEMBER","DECEMBER"};
    // Bounds-check rather than indexing blind: an out-of-range month here would
    // be an out-of-bounds read straight into a format string.
    const char* monthName = (targetMonth >= 1 && targetMonth <= 12)
                          ? months[targetMonth - 1] : "???";
    char dateBuf[32];
    snprintf(dateBuf, sizeof(dateBuf), "%s %d, %d", monthName, targetDay, targetYear);
    int dateW = display.getTextWidth(dateBuf);
    display.setCursor((display.width() - dateW) / 2, 114);
    display.print(dateBuf);

    // Battery percent, top-right
    if (batteryPercent >= 0) {
        drawBatteryPercent(batteryPercent);
    }

    // Tiny sync indicator dot in bottom-right corner
    if (syncIndicator) {
        display.fillRect(display.width() - 6, display.height() - 6, 4, 4, BLACK);
    }

    display.update();
}

void displayShowSetupMode() {
    display.setRotation(USB_LEFT);
    display.clear();
    display.setTextColor(BLACK);
    display.setFont(&number10pt7b);

    display.setCursor(10, 30);
    display.print("SETUP MODE");

    display.setCursor(10, 60);
    display.print("WiFi: Countdown");

    display.setCursor(10, 90);
    display.print("Go to: 192.168.4.1");

    display.update();
}
