#!/bin/bash
# Reflash the COMPLETE Cardputer launcher suite onto ONE M5Cardputer ADV.
# Lays down bootloader + partition table + otadata + launcher(factory) + all 3 apps,
# so the device boots straight into the launcher menu. Run once per device; repeat
# for the second Cardputer.
#
#   Usage:  ./flash_all.sh [PORT]
#     ./flash_all.sh COM15          # Windows
#     ./flash_all.sh /dev/ttyACM0   # Linux/mac
#     ./flash_all.sh                # no PORT -> esptool auto-detects
#                                   #   (only safe when ONE board is in download mode)
#
# Put the board in DOWNLOAD MODE first: hold G0/BOOT, tap RESET, release G0.
# After flashing it reboots into the launcher: ;/. move, Enter boots an app,
# G0/BOOT inside any app returns to the menu.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
PORT="${1:-}"
PORTARG=""
[ -n "$PORT" ] && PORTARG="-p $PORT"

# esptool: pip-installed (esptool.py / esptool) or the ESP-IDF python module.
if command -v esptool.py >/dev/null 2>&1; then ESPTOOL="esptool.py"
elif command -v esptool   >/dev/null 2>&1; then ESPTOOL="esptool"
else ESPTOOL="python -m esptool"; fi

echo "Flashing full suite with: $ESPTOOL   port=${PORT:-auto-detect}"
$ESPTOOL --chip esp32s3 $PORTARG -b 460800 \
  --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB \
  0x0      "$DIR/bootloader.bin"      \
  0x8000   "$DIR/partition-table.bin" \
  0xf000   "$DIR/otadata.bin"         \
  0x20000  "$DIR/launcher.bin"        \
  0x120000 "$DIR/ft8.bin"             \
  0x320000 "$DIR/wspr.bin"            \
  0x420000 "$DIR/gpschat.bin"

echo ""
echo "Done -> board reboots into the launcher menu."
echo "If it can't connect: lower -b to 115200 and re-enter download mode"
echo "(hold G0/BOOT, tap RESET, release G0). A mid-way failure is safe to retry."
