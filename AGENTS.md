# AGENTS.md — cardputer-launcher

Session/dev guide for *working on* this repo. See **[README.md](README.md)** for the user-facing
overview and **[flash-image/README.md](flash-image/README.md)** for the flash map / provenance.

## What it is

An OTA app launcher for the M5 Cardputer ADV (ESP32-S3, 8 MB). A `factory`-slot menu boots one of
several apps held in OTA slots; **G0/BOOT** returns to the menu. Two apps live in this repo
(`launcher`, `gpschat`); FT8 and WSPR are separate repos whose `.bin`s flash into slots.

## Layout (two ESP-IDF projects in one repo)

| Path | What |
|---|---|
| `main/launcher_main.cpp` | the launcher (factory app) — the boot menu, `SLOTS[]` table |
| `partitions.csv` | shared slot table (authoritative offsets) |
| `gpschat/` | GPS + LoRa-chat app — its OWN idf project (`EXTRA_COMPONENT_DIRS ../components`) |
| `gpschat/main/gpschat_main.cpp` | the app + Cap hardware setup |
| `gpschat/main/sx1262.{c,h}` | from-scratch bit-banged SX1262 LoRa driver |
| `components/` | vendored M5 stack (M5Unified/M5GFX/M5Cardputer + board_cardputer_adv), shared by both |
| `flash-image/` | known-good binaries + `flash_all.sh` (ships as the `v1.0` Release) |

## Build / flash / test

```powershell
. C:\esp\esp-idf\export.ps1        # ESP-IDF 5.4.x, once per shell
idf.py build                       # launcher (repo root)  -> build/cardputer_launcher.bin
cd gpschat; idf.py build           # gpschat               -> gpschat/build/gpschat.bin
```

- **Flash the whole suite:** `bash flash-image/flash_all.sh <COM>` (board in download mode: hold
  G0/BOOT, tap RESET, release; plain RESET to boot).
- **One app into a slot:** `python -m esptool --chip esp32s3 -p <COM> -b 460800 write_flash <offset> <app.bin>`.
  App `.bin`s are **slot-independent** — any image runs from any OTA slot, no per-slot rebuild.
- No host test suite; verification is on-device (two Cardputers for the LoRa chat).
- Transient `ld returned 5` / `internal compiler error` on this box = Raptor-Lake instability → retry.

## Partition / slot map (esp32s3, dio/80m/8MB)

| Offset | Slot | App |
|---|---|---|
| `0x20000` | factory | launcher |
| `0x120000` | ota_0 | FT8 |
| `0x320000` | ota_1 | WSPR |
| `0x420000` | ota_2 | gpschat |

`otadata` `0xf000` resets boot→launcher. Decode the built table with
`python $IDF/components/partition_table/gen_esp32part.py build/partition_table/partition-table.bin`.
Full detail + provenance in `flash-image/README.md`.

## Return-to-launcher hook (in EACH app)

Every app polls **GPIO0 raw** (`gpio_get_level(0)==0`) in its main loop — NOT `M5.BtnA` (FT8's
display-only init never wires it). On press, `return_to_launcher()` sets the boot partition to
`factory` and resets, **only if** `esp_ota_get_running_partition() != factory`. Standalone, the app
IS the factory partition → true no-op, so the same binary works in the suite and on its own.
(`launcher_main.cpp`, `gpschat_main.cpp`, and FT8/WSPR all carry this hook.)

## gpschat — Cardputer ADV hardware traps (verified against `sx1262.c` — DON'T relearn these)

1. **Antenna/PA power = PI4IOE5V6408 @ I2C `0x43`, P0 high** (regs `0x03=01, 0x07=00, 0x05=01`).
   M5 never sets it → the radio is deaf+mute without it.
2. **Drive that expander on a TEMPORARY raw `i2c_master` bus created BEFORE `M5Cardputer.begin()`**
   and torn down after. Through M5's `In_I2C` after begin it silently kills the keyboard (shared
   SDA/SCL GPIO 8/9; keyboard = TCA8418 @ `0x34`). See `lora_antenna_power_raw()`.
3. **SX1262 SPI reads return `[status, data…]`** after opcode+addr — NO extra NOP byte (an extra one
   shifts everything: bogus register probes, dropped first RX char).

Pins (`sx1262.c`): sck=40 mosi=14 miso=39 cs=5 reset=3 busy=6 dio1=4, TCXO on DIO3. Radio: 915 MHz
SF7/BW125/CR4-5 +17 dBm, private sync `0x1424`. **915 MHz is hardcoded** in `sx1262_init()` — ITU
Region 2 only. GPS = ATGM336H UART (see `gpschat/main/gps.cpp`).

## Adding a 4th app

1. Add a slot to `partitions.csv` (keep 64 KB app alignment; mind the 8 MB budget) and a
   `{ "NAME", ESP_PARTITION_SUBTYPE_APP_OTA_3 }` entry to `SLOTS[]` in `launcher_main.cpp`.
2. Give the app the `return_to_launcher()` hook + the GPIO0 poll.
3. Rebuild the launcher (new table), flash the app `.bin` into the new slot, add it to `flash-image/`
   and bump the Release (`RELEASING.md`).

## State

Suite working + hardware-verified on two Cardputers; published as the `v1.0` Release. gpschat LoRa
chat (text + ping/pong range test) and the GPS view are both verified on-air.
