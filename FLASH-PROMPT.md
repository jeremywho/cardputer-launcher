# Reflash prompt

Paste the block below into a Claude Code session to reflash the M5Cardputer ADV boards
with the full launcher suite (**launcher + FT8 + WSPR + GPS/LoRa chat**). It pulls the
known-good binaries from the `v1.0` GitHub Release, so it works on any machine — no build
environment and no local checkout of the binaries needed.

## Prompt

```
Reflash my two M5Cardputer ADV boards with the full launcher suite
(launcher + FT8 + WSPR + GPS/LoRa chat). Pull the known-good bundle from the
GitHub Release, then flash each board:

  gh release download v1.0 -R jeremywho/cardputer-launcher -D flash-image

Then one board at a time (I have two):
1. Ask me to put the board in download mode (hold G0/BOOT, tap RESET, release
   G0) and give you its COM port — or detect it with PowerShell
   [System.IO.Ports.SerialPort]::GetPortNames().
2. Run:  bash flash-image/flash_all.sh <PORT>     (e.g. flash_all.sh COM15)
3. Confirm it boots into the launcher menu (;/. move, Enter boots an app, G0
   returns to the menu), then have me swap to the second board and repeat.

The images are slot-independent and on-air-verified — flash as-is, don't rebuild
unless I tell you I changed an app's source. Details in flash-image/README.md.
```

## Requirements

- `gh` (authenticated) and `esptool` (pip-installed or via ESP-IDF), plus a USB cable.
- Flash one board at a time; if only one device is in download mode you can omit the port.

## Notes

- `gpschat` LoRa is hardcoded to **915 MHz US ISM** (ITU Region 2) — not legal elsewhere.
- `flash-image/README.md` — flash map, offsets, provenance, and per-app rebuild steps.
- `RELEASING.md` — cutting a new `vX.Y` release when you change an app.
