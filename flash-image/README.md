# Cardputer launcher suite — flashable image bundle

Known-good, hardware-verified binaries for the full **launcher + FT8 + WSPR + GPS/LoRa**
suite on an M5Cardputer ADV (ESP32-S3, 8 MB flash). Flashing this bundle restores all
four apps onto a wiped device — no rebuild needed (the app `.bin`s are slot-independent).

## Flash one device

1. Put the Cardputer in **download mode**: hold **G0/BOOT**, tap **RESET**, release G0.
2. Run (from this folder):
   ```bash
   ./flash_all.sh COM15        # or the port the board enumerates as
   ```
   Omit the port to let esptool auto-detect (only safe with one board in download mode).
3. It reboots into the launcher menu. Repeat for the second Cardputer.

In the menu: `;` / `.` move, **Enter** boots an app. Inside any app, **G0/BOOT** returns
to the menu. Apps are independent OTA images — pick at boot, switch any time with G0.

## Flash map (decoded from `partition-table.bin`, esp32s3, dio/80m/8MB)

| Offset     | Region          | File                  | Slot size |
|------------|-----------------|-----------------------|-----------|
| `0x0`      | bootloader      | `bootloader.bin`      | —         |
| `0x8000`   | partition table | `partition-table.bin` | —         |
| `0xf000`   | otadata         | `otadata.bin`         | boots launcher |
| `0x20000`  | factory         | `launcher.bin`        | 1 MB      |
| `0x120000` | ota_0 = FT8     | `ft8.bin`             | 2 MB      |
| `0x320000` | ota_1 = WSPR    | `wspr.bin`            | 1 MB      |
| `0x420000` | ota_2 = GPS/LoRa| `gpschat.bin`         | 1.75 MB   |

`otadata.bin` resets the OTA selector so the board always powers up into the launcher.

## Provenance (binaries built from)

| App      | Repo                          | Commit    |
|----------|-------------------------------|-----------|
| launcher | jeremywho/cardputer-launcher  | `31887d0` (master) |
| FT8      | jeremywho/Mini-FT8            | `b421cf2` (main) |
| WSPR     | jeremywho/Mini-WSPR           | `9fcc75d` (master) |
| gpschat  | jeremywho/cardputer-launcher  | `31887d0` (gpschat/) |

`sha256sum *.bin` to verify integrity (recorded at stage time):
```
850175f4… bootloader.bin     b6ba8afb… partition-table.bin
7d2c7ac4… otadata.bin        540e65c6… launcher.bin
2b82b155… ft8.bin            6002dcb4… wspr.bin
8efad1c6… gpschat.bin
```

## Rebuilding an app (only when you change its source)

The slot a `.bin` lands in does NOT need to match how it was built — any app image runs
from any OTA slot. So you only rebuild the app you changed, then drop its fresh `.bin`
here under the name in the table above.

```bash
. C:\esp\esp-idf\export.ps1     # PowerShell, once per shell
# launcher (also regenerates bootloader/partition-table/otadata):
#   cd cardputer-launcher        && idf.py build
# gpschat:
#   cd cardputer-launcher/gpschat && idf.py build   -> build/gpschat.bin
# FT8:    in Mini-FT8            -> idf.py build     -> build/mini_ft8.bin
# WSPR:   in Mini-WSPR          -> idf.py build     -> build/mini_wspr.bin
```
A transient `ld returned 5` / `internal compiler error` on this box is Raptor-Lake
instability — just retry the build, no code change. FT8 expects ESP-IDF 5.5.1; building
it on a different IDF churns its `sdkconfig`/`dependencies.lock` (restore those after).

## Caveats

- **gpschat LoRa is hardcoded to 915 MHz US ISM** (ITU Region 2). Not legal elsewhere —
  rebuild gpschat with a region-legal frequency before using it outside Region 2.
- Flash **one board at a time** unless you pass an explicit, distinct `-b`/port per board.
- These are exact, on-air-verified bytes; prefer flashing them over rebuilding unless you
  intentionally changed an app.
