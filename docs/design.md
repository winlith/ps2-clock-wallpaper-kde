# ps2-clock-wallpaper-kde — design

The PlayStation 2's Crystal Clock as an animated KDE Plasma 6 wallpaper on Wayland, rendered from the
user's own PS2 BIOS dump. This project comes from CrystalOSD (JeanxPereira), a reimplementation of the
PS2 OSD in C++ and Vulkan measured against the console; it keeps CrystalOSD's clock scene and renderer
and adds the BIOS reading, the helper and the Plasma parts.

Comments in `src/` that cite `facts/…` or `References/…` point into CrystalOSD, where those pages and
models record how each value was measured: they are at its commit
[`039cc58`](https://github.com/JeanxPereira/CrystalOSD/tree/039cc58), not in this repository.

## What is shown

The plain clock: rods, orbs, background and camera, on local time, as the OSD shows the clock alone in
its Full screen type (no letterbox bars), with the rods appearing at start. No text, no menus, no sound.
Two things are left out on purpose: the OSD's right-edge column (an opaque black strip it draws every
frame, x 637.5 to 639.5 of 640) and the picture's outermost pixel ring (see Pacing).

## Data from the BIOS

The clock needs its textures, the rod mesh and constants the OSD program reads. All come from the user's
dump, never from this repository:

- **Textures:** `TEXIMAGE` from the ROMDIR, decoded by the OSD's own decoders (`src/assets`).
- **Program:** `OSDSYS`, expanded with the OSD's `Expand`. The scene reads constants through
  `scene::ProgramImage` at HDD OSD 1.10U addresses; `src/wallpaper/bios_program.cpp` builds that image
  from the BIOS with the program map (`src/wallpaper/program_map.inc`).
- **The map:** one entry per block the clock reads: its HDD OSD 1.10U address and length, the SHA-256 of
  HDD OSD 1.10U's bytes there (a hash, never the bytes), and a locator: by offset from an anchor block found
  by its hash, or through the instruction that loads it, for values in the small-constant pool the
  compiler reordered. Blocks under 16 bytes carry no digest of their own and are checked together by one
  digest; zero blocks and an explicit allow-list (the time-zone count, 128) need no BIOS. Each clock
  texture's SHA-256 is in the map too.
- **Verification:** every block and texture found must match its hash. A BIOS where one differs is
  refused with the reason; nothing is approximated. A BIOS is supported when everything resolves and
  verifies; SCPH-39004 (v1.6) and SCPH-50003 (v2.0) are; SCPH-10000 (v0.1) has no `OSDSYS` body and is
  refused. The map was generated against HDD OSD 1.10U in CrystalOSD; it is not regenerated here.
- **Cache:** the decoded data goes to `~/.cache/ps2-clock-wallpaper/<osdsys sha256>/`.

The clock is started alone by `scene::coldStartClock` and `scene::startClockAlone` (`src/scene`), which
build the clock from the BIOS-derived inputs and apply the clock's side of the OSD's way from the main
menu to the clock alone. In CrystalOSD this was proven frame for frame equal to the clock reached through
the real menus, and the BIOS-built clock equal to HDD OSD 1.10U's.

## Architecture

```
plasmashell (Qt Quick, OpenGL)                          PS2ClockWallpaper (one helper process)
┌────────────────────────────────────────┐  socket     ┌─────────────────────────────────────────┐
│ package (QML) per screen               │ ◀─ frame ── │ BIOS → textures, mesh, program image     │
│  main.qml → CrystalClock item          │  (DMA-BUF   │ WallpaperClock: the clock on local time  │
│  config.qml: BIOS, fill, frame rate,   │   fds once, │ NativeRenderer (headless Vulkan)         │
│   resolution, antialiasing             │   then      │ ExportRing: 3 exportable images per      │
│ QML module org.ps2clock.wallpaper      │   indices)  │   output, DRM format modifier            │
│  HelperConnection (one per BIOS)       │ ─ need ───▶ │ steps at 59.94 Hz, draws at the pace     │
│  CrystalClockItem: EGLImage → texture  │ ─ pace ───▶ │   asked                                  │
│  FrameSlots, DmabufTexture             │ ─ release ▶ │                                          │
└────────────────────────────────────────┘             └─────────────────────────────────────────┘
```

| Unit | Path | Role |
|---|---|---|
| BIOS reading | `src/wallpaper/{osdsys,code_window,sha256,bios_program}.*`, `program_map.inc` | Expanded `OSDSYS`, locators, hash checks, the program image, the mesh |
| Clock | `src/wallpaper/wallpaper_clock.*`, `src/scene`, `src/app/clock_screen.*` | The clock alone on local time; the time zone followed through summer time; the column pass removed |
| Helper | `src/wallpaper/{main,helper}.cpp` | Executable `PS2ClockWallpaper`: pacing, outputs, protocol |
| Export ring | `src/wallpaper/export_ring.*` | Exportable `VkImage`s (XBGR8888, a modifier both sides accept), their fds, ownership to the foreign queue |
| Framing | `src/wallpaper/framing.*` | Fill and Fit, output sizes, render size, the pacer |
| Protocol | `src/wallpaper/protocol.*` | Line messages over `SOCK_SEQPACKET` with fds by `SCM_RIGHTS`, version 2 |
| QML module | `plasma/module` | `HelperConnection`, `CrystalClockItem`, `FrameSlots`, `DmabufTexture` |
| Package | `plasma/package` | `metadata.json`, `contents/ui/{main,config}.qml`, `Covered.qml`, `contents/config/main.xml` |
| Install | `tools/wallpaper/{install,uninstall}.sh` | Per-user install under `~/.local`, and its complete removal |

## Protocol (version 2)

plasmashell → helper: `hello <version> <modifiers…>`, `need <screen> <width> <height> fill|fit`,
`gone <screen>`, `pace <milli-Hz> <samples>`, `release <output> <index>`, `pause`, `resume`.
Helper → plasmashell: `hello <version>`, `buffers <output> <width> <height> <fourcc> <modifier> <stride>
<offset>` with 3 fds, `frame <output> <index>`, `error <kind> <text>` (`protocol`, `bios`, `capability`,
`render`). `SOCK_SEQPACKET` keeps each message with its own fds.

## Outputs and framing

- Each item asks for its size in device pixels, scaled to the chosen render resolution (Native, or 2160,
  1440, 1080, 720 or 480 lines; above the screen's own it is native).
- The helper renders once at the largest 4:3 size needed (Fill: the box covering the screen; Fit: the box
  inside it) and adds a smaller output only for a screen needing more than 2x reduction; secondary outputs
  are ordered by size on both sides.
- Fill shows the centre of the picture covering the screen (on 16:9 the band the OSD's own bars frame);
  Fit shows all of it with black bars. Qt scales with linear filtering.

## Pacing

- The clock always steps at the console's 59.94 Hz; the helper draws only on the steps the pacer allows.
  The pace is the highest any visible screen asks for: min(its limit — 60, 30, 20 or 15 fps as whole
  divisions of 59.94 — its refresh rate, 59.94). Motion keeps its speed at any rate.
- Drawing fewer frames than are stepped changes only the outermost pixel ring, which the OSD's targets
  carry over from older draws. The helper renders 2 pixels larger and exports the inside 1:1, so what is
  shown is bit-identical to drawing every step (`DrawSkipTest`).
- Antialiasing is 4x MSAA or none (the highest any screen asks for).

## Visibility

- A screen is hidden when its item or window is hidden or minimized, or a maximized or fullscreen window of
  the current desktop and activity covers it (`Covered.qml`, through `org.kde.taskmanager`).
- The session being locked (`org.freedesktop.ScreenSaver`) hides every screen.
- When every screen is hidden the helper pauses: it sleeps on its socket and does no GPU work. On resume it
  sets the clock to the current local time; missed steps are not replayed.

## Images between the processes

- Each item imports each image of its output once as an `EGLImage` and texture, adopts an output's
  images when a frame for it arrives (a screen joining after the images exist), and releases an image when
  it no longer shows it. `HelperConnection` counts the items holding an image and tells the helper only
  when all have let it go; releases without a holder are dropped.
- Items are keyed per item, not per screen name.

## Errors

The desktop never shows garbage: any failure shows the clock's background colour with the reason in the
middle of the screen.

| Failure | Behaviour |
|---|---|
| No BIOS chosen | Asks for one |
| BIOS unreadable, no `TEXIMAGE` or `OSDSYS`, a block or texture differs | `error bios` with the reason; no restart until a setting or a screen's size changes |
| No Vulkan device, no export or modifier support, EGL without DMA-BUF import | `error capability` or the item's own message |
| Qt Quick not on OpenGL | The item's message |
| Helper crash, stall (no frame for 1 s while not paused), `error render` | Restart with backoff 1, 2, 4 … 30 s; after 5 crashes in a minute, stop and show the reason; the next frame clears it |

## Install

`tools/wallpaper/install.sh` builds the Release helper and plugin and installs them under `~/.local`
(helper, its shaders and SDL3 in `~/.local/libexec/ps2-clock-wallpaper`, the module in
`~/.local/lib/qt6/qml/org/ps2clock/wallpaper`, the package through `kpackagetool6`), writes
`~/.config/plasma-workspace/env/ps2-clock-wallpaper.sh` (`QML_IMPORT_PATH`, `PS2CLOCK_HELPER`) and records
the directories it created. `uninstall.sh` stops plasmashell, removes the wallpaper's groups from Plasma's
desktop and lock-screen configuration and returns each desktop to the wallpaper it has other settings for,
removes the files, the cache, the session's entries and exactly the directories the installer created, and
starts plasmashell again.

## Tests

`tools/test.sh` runs them; the four that read a BIOS (`WallpaperClockTest`, `ExportRingTest`,
`DrawSkipTest`, `HelperProcessTest`) take their dumps from `PS2CLOCK_BIOS_DIR` and are skipped without it.
The rest need no data: hashing, the code window, framing and the pacer, the protocol, `FrameSlots`, the
connection against a fake helper, the DMA-BUF import in a Qt Quick window, the Vulkan device, the program
image, host time and inputs.
