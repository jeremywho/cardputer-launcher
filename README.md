# cardputer-launcher

A tiny **OTA app launcher** for the M5 Cardputer ADV (ESP32-S3): several independent
firmware apps live on one device, you pick which to boot from a menu, and **G0/BOOT**
returns to the menu from any app.

Built so [Mini-FT8](https://github.com/jeremywho/Mini-FT8) and
[Mini-WSPR](https://github.com/jeremywho/Mini-WSPR) — which evolve as their own projects —
can share a single Cardputer, plus a third app, **gpschat** (GPS + LoRa chat), that ships
in this repo.

## The suite

| Slot | App | What it is |
|------|-----|-----------|
| `factory` | **launcher** | the boot menu — this repo, `main/` |
| `ota_0` | **FT8** | [Mini-FT8](https://github.com/jeremywho/Mini-FT8) — FT8 RX/TX via (tr)uSDX |
| `ota_1` | **WSPR** | [Mini-WSPR](https://github.com/jeremywho/Mini-WSPR) — GPS-disciplined WSPR beacon |
| `ota_2` | **gpschat** | GPS info + LoRa chat — this repo, `gpschat/` |

## Flash the whole suite onto a board

Binaries ship as the [`v1.0` Release](https://github.com/jeremywho/cardputer-launcher/releases/tag/v1.0)
(not committed to the tree):

```bash
gh release download v1.0 -R jeremywho/cardputer-launcher -D flash-image
bash flash-image/flash_all.sh <PORT>      # board in download mode: hold G0/BOOT, tap RESET, release
```

- **[FLASH-PROMPT.md](FLASH-PROMPT.md)** — paste-to-reflash prompt for a Claude Code session.
- **[flash-image/README.md](flash-image/README.md)** — flash map, exact offsets, provenance, per-app rebuild.
- **[RELEASING.md](RELEASING.md)** — cutting a new `vX.Y` release.

## How it works

- **Independent apps, shared partition table.** Each app is a normal ESP-IDF app; the
  launcher's `partitions.csv` defines the slots. App images are **slot-independent** — the
  same `.bin` runs from any OTA slot — so you flash an app's existing `.bin` into a slot
  without rebuilding it per-slot.
- **Return to launcher = G0/BOOT.** Each app reads **GPIO0 raw** (`gpio_get_level(0)==0`),
  *not* `M5Cardputer.BtnA` (FT8's display-only init never wires the M5 button object). On
  press it sets the boot partition back to `factory` and resets. Flashed standalone, an app
  *is* the factory partition, so the hook is a true no-op — the same binary works both inside
  the suite and on its own.

Offsets (esp32s3, dio/80m/8MB): factory `0x20000`, ota_0 `0x120000`, ota_1 `0x320000`,
ota_2 `0x420000`, otadata `0xf000`. Full map in [flash-image/README.md](flash-image/README.md).

## gpschat — GPS + LoRa chat (`gpschat/`)

Its own ESP-IDF project (`set(EXTRA_COMPONENT_DIRS ../components)` to share the vendored M5
stack). **Tab** toggles a GPS view and the chat; type+**Enter** broadcasts; **Enter** on an
empty line pings, and any board that hears it auto-replies a pong stamped with signal
strength (range test). Two Cardputers chat bidirectionally over 915 MHz LoRa via a
**from-scratch bit-banged SX1262 driver** (`gpschat/main/sx1262.{c,h}`).

> ⚠️ **915 MHz US ISM (ITU Region 2) is hardcoded** in `sx1262_init(915000000)`. Not legal
> elsewhere — change the frequency before using gpschat outside Region 2.

### Cardputer ADV hardware traps (verified against the driver — read before touching the radio)

These cost real debugging time and are not obvious from M5's libraries:

1. **Antenna/PA power is gated by a PI4IOE5V6408 expander** (I2C `0x43`, pin **P0 high**).
   M5's driver never sets it; without it the SX1262 is deaf *and* mute. Drive registers
   `0x03=0x01, 0x07=0x00, 0x05=0x01`.
2. **Set that expander via a *temporary* raw `i2c_master` bus created BEFORE
   `M5Cardputer.begin()`** and torn down right after. Touching it through M5's `In_I2C`
   *after* `begin()` silently kills the keyboard (shared SDA/SCL on GPIO **8/9**; the ADV
   keyboard is a TCA8418 at `0x34` on that same bus).
3. **SX1262 SPI reads return `[status, data…]`** right after the opcode+address — there is
   **no** extra NOP byte. Adding one shifts every byte by one (bogus register probes, and a
   dropped first received character).

LoRa pins (from `sx1262.c`): `sck=40 mosi=14 miso=39 cs=5 reset=3 busy=6 dio1=4`, TCXO on
DIO3. Radio: 915 MHz, SF7 / BW125 / CR4-5, +17 dBm, private sync word `0x1424`. GPS is an
ATGM336H over UART (see `gpschat/main/gps.cpp`).

## Build

```bash
. C:\esp\esp-idf\export.ps1        # ESP-IDF 5.4.x
idf.py build                       # launcher (repo root)
cd gpschat && idf.py build         # gpschat
```

FT8 and WSPR build from their own repos (see those). A transient `ld returned 5` /
`internal compiler error` on some hosts is machine instability — just retry, no code change.

## License

MIT.
