#pragma once

// Call at the start of every boot: releases the pins held during deep sleep.
void powerOnBoot();

// Call immediately before deep sleep: puts the LoRa radio to sleep and cuts
// peripheral power. The e-ink panel keeps its image without power.
void powerPrepareForSleep();
