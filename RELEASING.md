# Releasing the Cardputer launcher suite

A release bundles the flashable binaries (launcher + FT8 + WSPR + gpschat) as **GitHub
Release assets**, so the whole suite can be restored onto a wiped board from any machine —
even after this repo's `build/` dirs and the FT8/WSPR worktrees are gone.

## What a release contains

The 9 files in `flash-image/`: the **7 binaries** + `flash_all.sh` + `README.md`.

Binaries are deliberately **not** committed to git (`.gitignore` excludes
`flash-image/*.bin`); they exist only as Release assets. Everything needed to flash a
board lives in one downloadable release.

## Cut a new release

1. **Stage the current known-good binaries** into `flash-image/`. If you changed an
   app's source, rebuild just that app and copy its fresh `.bin` in under the name the
   table in `flash-image/README.md` uses (the images are slot-independent). The 7 files:

   | file | built from | command |
   |------|-----------|---------|
   | `bootloader.bin`, `partition-table.bin`, `otadata.bin`, `launcher.bin` | `cardputer-launcher` (root) | `idf.py build` → `build/{bootloader/bootloader,partition_table/partition-table,ota_data_initial,cardputer_launcher}.bin` |
   | `gpschat.bin` | `cardputer-launcher/gpschat` | `idf.py build` → `build/gpschat.bin` |
   | `ft8.bin` | `Mini-FT8` | `idf.py build` → `build/mini_ft8.bin` |
   | `wspr.bin` | `Mini-WSPR` | `idf.py build` → `build/mini_wspr.bin` |

2. **Record provenance** — the source commit of each app (launcher / FT8 / WSPR) goes in
   the release notes. Grab them with `git -C <repo> rev-parse --short HEAD`.

3. **Sanity-check sizes** vs the slots (else the board won't boot the offending app):
   factory ≤ 1 MB, ota_0(FT8) ≤ 2 MB, ota_1(WSPR) ≤ 1 MB, ota_2(gpschat) ≤ 1.75 MB.

4. **Create the release** (bump the tag — see Versioning):

   ```bash
   cd /c/Data/Repos/cardputer-launcher
   gh release create v1.1 \
     flash-image/*.bin flash-image/flash_all.sh flash-image/README.md \
     --repo jeremywho/cardputer-launcher \
     --title "v1.1 — <what changed>" \
     --notes-file <(printf '...')      # or --notes "..."
   ```

5. **Verify**: `gh release view v1.1 --repo jeremywho/cardputer-launcher` — confirm all 9
   assets uploaded.

## Restore a board from a release (any machine)

```bash
gh release download v1.0 -R jeremywho/cardputer-launcher -D flash-image
bash flash-image/flash_all.sh <PORT>      # board in download mode; repeat per board
```

## Versioning

Tag `vMAJOR.MINOR.PATCH` (`v1.0` = `v1.0.0`):

- **MAJOR** — partition-table layout / offset change (consumers must full-flash; old slot
  bins may not fit). The offsets live in `flash-image/README.md` and `partitions.csv`.
- **MINOR** — an app updated, or an app added/removed from a slot.
- **PATCH** — binary rebuild, doc/script fix, no behavior change.

History:
- **v1.0** — initial suite: launcher + FT8 (ota_0) + WSPR (ota_1) + gpschat GPS/LoRa (ota_2).
