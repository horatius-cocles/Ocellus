#!/bin/sh
# Every PC test (gcc, python3). No hardware needed. Usage: test/run_tests.sh [image folder]
set -e
cd "$(dirname "$0")/.."
OUT=$(mktemp -d); trap 'rm -rf "$OUT"' EXIT
CC="${CC:-gcc} -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -Isrc -Itest/stubs"
SHOTS=${1:-}
$CC test/test_power.c src/power.c src/extport.c src/battery.c -o "$OUT/power"
"$OUT/power"
$CC -DOCELLUS_HOST_TEST test/test_regs.c src/regs.c -o "$OUT/regs"
"$OUT/regs"
$CC test/test_bus.c src/bq25798.c src/expander.c src/touch.c src/haptic.c src/battery.c -o "$OUT/bus"
"$OUT/bus"
$CC test/test_logic.c src/term.c src/kbd.c src/monitor.c src/clock.c src/eventlog.c src/snake.c -o "$OUT/logic"
"$OUT/logic"
$CC -DOCELLUS_HOST_TEST test/test_screens.c src/ui.c src/screens.c src/render.c src/gfx.c src/regs.c \
    src/term.c src/kbd.c src/monitor.c src/clock.c src/eventlog.c src/snake.c -o "$OUT/screens"
if [ -n "$SHOTS" ]; then mkdir -p "$SHOTS"; "$OUT/screens" "$SHOTS"; else "$OUT/screens"; fi
python3 test/test_ocellusctl.py
