#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
#
# Runs everything that can be checked without a robot:
#
#   1. the unit and integration tests (tests/) with twister
#   2. the application on native_sim, with the HTTP interface checked
#      against the behaviour of the original (tools/check_http_api.py)
#
# Usage, in a Zephyr environment (west in the PATH, ZEPHYR_BASE set):
#
#   tools/run_tests.sh

set -e
cd "$(dirname "$0")/.."

OUT=${TMPDIR:-/tmp}/sesame-tests
SIM=build-sim/zephyr/zephyr.exe

echo "=== Unit and integration tests ==="
west twister -T tests -p native_sim --outdir "$OUT/twister" --clobber-output

echo "=== Application on native_sim ==="
west build -b native_sim -d build-sim

# Without -uart_stdinout the shell is on a pseudo terminal, so the
# simulator does not need a console.
"$SIM" > "$OUT/sim.log" 2>&1 &
trap "kill $! 2>/dev/null || true" EXIT
sleep 2

python3 tools/check_http_api.py --wifi-sim

echo "=== All tests passed ==="
