#!/bin/bash
set -e

POLL_INTERVAL=0.05

# Prefer PlatformIO's bundled install; other installs may have mismatched Python packages.
PIO="$HOME/.platformio/penv/bin/pio"
[ -x "$PIO" ] || PIO=pio

echo "Waiting for device on /dev/cu.usbmodem*..."
while :; do
    PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -n1 || true)
    [ -n "$PORT" ] && break
    sleep "$POLL_INTERVAL"
done

echo "Found $PORT — starting monitor (Ctrl+C to exit)"
exec "$PIO" device monitor --port "$PORT" --baud 115200
