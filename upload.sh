#!/bin/bash
set -e

BUILD_DIR=".pio/build/vision-master-e213"
POLL_INTERVAL=0.05

# Always use PlatformIO's own venv. A bare `pio` resolves to the pyenv shim,
# whose click 8.3 is incompatible with the bundled esptool 5.0 and fails during
# bootloader.bin generation.
PIO=~/.platformio/penv/bin/pio

echo "Building..."
"$PIO" run

# Take the first port that is present. Do NOT try to detect a "newly appeared"
# port by name: this board always re-enumerates as the same /dev/cu.usbmodemXXXX,
# so a re-plug is indistinguishable from a stale entry, and keying on novelty
# means an already-connected board is never accepted.
wait_for_port() {
    PORT=""
    while [ -z "$PORT" ]; do
        PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -n1 || true)
        [ -z "$PORT" ] && sleep "$POLL_INTERVAL"
    done
    echo "Found $PORT"
}

echo "Waiting for device on /dev/cu.usbmodem*..."
wait_for_port

ESPTOOL=~/.platformio/packages/tool-esptoolpy/esptool.py
PYTHON=~/.platformio/penv/bin/python

echo "Erasing flash..."
"$PYTHON" "$ESPTOOL" --chip esp32s3 --port "$PORT" --baud 921600 \
    --before usb_reset erase_flash

# erase_flash finishes with a hard reset, which drops and re-enumerates the USB
# port. Settle first so we don't grab the stale node, then wait for it to come
# back — otherwise the write below runs against a port that no longer exists and
# leaves the board with erased flash and no firmware.
echo "Waiting for device to re-enumerate after erase..."
sleep 2
wait_for_port

echo "Uploading..."
"$PYTHON" "$ESPTOOL" --chip esp32s3 --port "$PORT" --baud 921600 \
    --before usb_reset --after hard_reset \
    write_flash -z --flash_mode dio --flash_freq 80m --flash_size 8MB \
    0x0000  "$BUILD_DIR/bootloader.bin" \
    0x8000  "$BUILD_DIR/partitions.bin" \
    0x10000 "$BUILD_DIR/firmware.bin"

echo "Done."
