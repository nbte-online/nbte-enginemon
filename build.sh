#!/usr/bin/env bash
# Build Engine Monitor: the HMI plugin (libEngineMon.so -> EngineMon), check its imports against the firmware, stage
# the panel (enginemon-panel), the dashboard (enginemon-view) and the engine log (enginemon-log, with RCBridge's
# diagnostic client), stage the plugin folder
# (default ../../packages/EngineMon).
# Host tests: build/test_core, build/test_panel (saves build/panel.png), build/test_dash (build/dash-*.png).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
cc -std=c11 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra -Werror -I vendor/nbte/c -I src \
    tests/test_core.c src/em_core.c -o build/test_core
cc -std=c11 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra -Werror -I vendor/nbte/c -I src \
    tests/test_dash.c src/em_dash.c src/em_panel.c src/em_core.c vendor/nbte/c/nbte_draw.c vendor/nbte/c/nbte_ttf.c \
    -o build/test_dash
build/test_dash build
cc -std=c11 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra -Werror -I vendor/nbte/c -I src \
    tests/test_panel.c src/em_panel.c src/em_core.c vendor/nbte/c/nbte_draw.c -o build/test_panel
build/test_panel build/panel.png
build/test_core
[[ ${1:-} == --host-only ]] && exit 0
source vendor/nbte/c/qnx-build.sh
qnx_plugin build/EngineMon libEngineMon.so src/enginemon_app.cpp src/em_core.c \
    src/em_log.c src/em_files.c
QNX_CFLAGS+=(-I ../rcbridge/src)
qnx_exe build/enginemon-log src/log_main.c src/em_log.c src/em_files.c ../rcbridge/src/hsfz.c
qnx_exe build/enginemon-panel src/panel_main.c src/em_panel.c src/em_core.c \
    vendor/nbte/c/nbte_screen.c vendor/nbte/c/nbte_draw.c
qnx_exe build/enginemon-view src/view_main.c src/em_dash.c src/em_panel.c src/em_core.c \
    vendor/nbte/c/nbte_appview.c vendor/nbte/c/nbte_overlay.c vendor/nbte/c/nbte_screen.c \
    vendor/nbte/c/nbte_draw.c vendor/nbte/c/nbte_ttf.c
PYTHONPATH=vendor python3 -m nbte.check_symbols --no-probe "$PWD/build/EngineMon" | tail -n 2
OUT=${1:-../../packages/EngineMon}
mkdir -p "$OUT"
cp build/EngineMon build/enginemon-panel build/enginemon-view build/enginemon-log \
    res/EngineMon.xml res/EngineMon.manifest res/nbtapp.ini "$OUT/"
sed -n 's/^#define EM_APP_VERSION "\(.*\)"/\1/p' src/enginemon_app.cpp > "$OUT/version.txt"
chmod 755 "$OUT/EngineMon" "$OUT/enginemon-panel" "$OUT/enginemon-view" "$OUT/enginemon-log"
echo "staged in $OUT"
