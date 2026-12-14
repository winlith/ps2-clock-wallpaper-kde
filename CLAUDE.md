# CLAUDE.md

## What this is

ps2-clock-wallpaper-kde: the PS2's Crystal Clock as a KDE Plasma 6 wallpaper, rendered from the user's
own BIOS dump. A helper process (`PS2ClockWallpaper`, `src/wallpaper`) renders with Vulkan and hands
frames to a QML module in plasmashell (`plasma/module`, `org.ps2clock.wallpaper`) as DMA-BUF images; the
Plasma package is `plasma/package`. The clock scene (`src/scene`), renderer (`src/render`) and asset
decoders (`src/assets`) come from CrystalOSD and reproduce the console's arithmetic. How it fits together:
`docs/design.md`.

## Rules

1. No Sony data in the repository, ever: no BIOS, `.elf`, disc image or file extracted from them. The
   program map holds addresses and SHA-256 digests only.
2. A change to `src/scene` must not change any frame the clock draws; a difference with no known cause is
   a failure, never a tolerance.
3. Comments only for reverse-engineered arithmetic. English only. Types PascalCase; files and folders
   snake_case.
4. Commit only when the author asks; explicit paths; never push without the author's word; never any
   attribution to an AI.
5. Long commands run in the background; never poll.

## Build and test

- `tools/build.sh configure linux-tests`, `tools/build.sh build linux-tests-debug`, `tools/test.sh`
  (labels: `clock`, `wallpaper`, `fast`, `slow`).
- `PS2CLOCK_BIOS_DIR=<folder>` at configure (kept by the build tree until set again or cleared with
  `-DPS2CLOCK_BIOS_DIR=`) runs the four tests that read a BIOS:
  the folder holds `.bin` dumps whose names contain `SCPH50003` and `SCPH10000`. Without it they are
  skipped; a folder lacking either dump fails them.
- `tools/build.sh configure linux`, `tools/build.sh build linux-release` → `bin/PS2ClockWallpaper` and
  `build/linux/qml/org/ps2clock/wallpaper`.
- `tools/wallpaper/install.sh` / `uninstall.sh` for the user's session; `PS2CLOCK_NO_SESSION=1` makes
  `uninstall.sh` leave plasmashell and the systemd environment alone (for trying it in a scratch `HOME`).

## Commits

`Type(Scope): Imperative description`, at most 72 characters; the body explains why.
Types `Fix Feat Refactor Perf Build Docs`; scopes `Scene Render Assets Wallpaper Plasma Project`.
