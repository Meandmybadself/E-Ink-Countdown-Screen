#include "power.h"
#include <Arduino.h>
#include <driver/gpio.h>
#include <heltec-eink-modules.h>  // board pin definitions and Platform::VExtOff()

// SX1262 SetSleep command; 0x04 = warm start (retain configuration)
#define SX1262_CMD_SET_SLEEP  0x84
#define SX1262_SLEEP_WARM     0x04
#define SX1262_BUSY_TIMEOUT_MS 20

void powerOnBoot() {
    // Set each level before releasing its hold, so the pin doesn't float.
    pinMode(PIN_LORA_NSS, OUTPUT);
    digitalWrite(PIN_LORA_NSS, HIGH);
    gpio_hold_dis((gpio_num_t)PIN_LORA_NSS);

    // Left off here; the display library powers it up when it first draws.
    Platform::VExtOff();
    gpio_hold_dis((gpio_num_t)PIN_PCB_VEXT);
}

static void waitForRadio() {
    unsigned long start = millis();
    while (digitalRead(PIN_LORA_BUSY) == HIGH) {
        if (millis() - start > SX1262_BUSY_TIMEOUT_MS) {
            Serial.println("LoRa radio still busy");
            return;
        }
        delay(1);
    }
}

// The radio is never otherwise used, so it is driven by bit-banging rather than
// pulling in a LoRa library. Adapted from the library's Wireless Paper
// Platform::prepareToSleep(), which targets the same SX1262.
static void sleepRadio() {
    pinMode(PIN_LORA_BUSY, INPUT);
    digitalWrite(PIN_LORA_SCK, LOW);   // SPI mode 0: clock idles low
    pinMode(PIN_LORA_SCK, OUTPUT);
    pinMode(PIN_LORA_MOSI, OUTPUT);

    // If still asleep from last time, a pulse on NSS wakes the radio. It
    // ignores commands until BUSY drops.
    digitalWrite(PIN_LORA_NSS, LOW);
    delay(1);
    digitalWrite(PIN_LORA_NSS, HIGH);
    delay(1);
    waitForRadio();

    digitalWrite(PIN_LORA_NSS, LOW);
    shiftOut(PIN_LORA_MOSI, PIN_LORA_SCK, MSBFIRST, SX1262_CMD_SET_SLEEP);
    shiftOut(PIN_LORA_MOSI, PIN_LORA_SCK, MSBFIRST, SX1262_SLEEP_WARM);
    digitalWrite(PIN_LORA_NSS, HIGH);

    pinMode(PIN_LORA_SCK, INPUT);
    pinMode(PIN_LORA_MOSI, INPUT);

    // NSS must stay high through deep sleep, or the radio wakes up again.
    gpio_hold_en((gpio_num_t)PIN_LORA_NSS);
}

static void powerOffPeripherals() {
    // Float the display's signal pins so they can't back-power the panel.
    const int displayPins[] = {PIN_DISPLAY_DC, PIN_DISPLAY_CS, PIN_DISPLAY_RST,
                               DEFAULT_CLK, DEFAULT_SDI};
    for (int pin : displayPins) pinMode(pin, INPUT);

    Platform::VExtOff();
    gpio_hold_en((gpio_num_t)PIN_PCB_VEXT);
}

void powerPrepareForSleep() {
    sleepRadio();
    powerOffPeripherals();
}
