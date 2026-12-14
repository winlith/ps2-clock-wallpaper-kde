# ps2-clock-wallpaper-kde

The PlayStation 2's Crystal Clock as an animated wallpaper for KDE Plasma 6: the glass rods around the
sphere, the orbs and their trails, on your local time. It is rendered live from **your own PS2 BIOS
dump**, with the console's own clock code reimplemented in C++ and Vulkan; nothing from the console ships
with this project.

![The PS2 Crystal Clock as a KDE Plasma 6 wallpaper at 3840x2160: twelve glass rods around the sphere, one lit for the current hour, and the orbs with their trails](media/screenshot.png)

## You need

- KDE Plasma 6 on Wayland, with Qt Quick on OpenGL (Plasma's default).
- A GPU and driver with Vulkan 1.4 and DMA-BUF export (`VK_EXT_image_drm_format_modifier`,
  `VK_KHR_external_memory_fd`, `VK_EXT_queue_family_foreign`); current Mesa (RADV, ANV) has them.
- A PS2 BIOS dump you made from your console (a `.bin` of 4 MiB). Tested: SCPH-39004 (v1.6) and
  SCPH-50003 (v2.0). The very first models' SCPH-10000 (v0.1) is refused: it does not hold the clock's data in the form later
  BIOSes do.
- To build: Clang with C++26, CMake 4.2 or later, Ninja, `glslc` (Vulkan SDK or `shaderc`), Qt 6
  development files (Core, Quick, OpenGL, DBus), EGL, Vulkan headers, git. VulkanMemoryAllocator,
  vk-bootstrap and nlohmann/json are fetched at configure.

## Install

```sh
tools/wallpaper/install.sh
```

It builds the helper and the plugin and installs them for your user under `~/.local`. Log out and back in
once, or run the three commands it prints. Then right-click the desktop, choose **Configure Desktop and
Wallpaper**, pick **PS2 Crystal Clock** and choose your BIOS dump.

The BIOS is checked against the console's own clock data, block by block, by hash: a dump that differs
anywhere is refused with the reason, never approximated. What it yields is cached in
`~/.cache/ps2-clock-wallpaper`.

## Settings

- **Fill the screen** (default): the 4:3 picture covers the screen, centred; off, it fits with black bars.
- **Frame rate:** 60 (the console's own 59.94), 30, 20 or 15 fps. The motion keeps its speed at any
  rate, and it never draws faster than the screen refreshes.
- **Render resolution:** native, or 2160, 1440, 1080, 720 or 480 lines, scaled up to the screen.
- **Antialiasing:** 4x MSAA, on by default.

Lower frame rates, a lower resolution and no antialiasing use less of the GPU. The wallpaper pauses while
the session is locked and on a screen covered by a maximized or fullscreen window.

## Uninstall

```sh
tools/wallpaper/uninstall.sh
```

It removes everything the installer put in place: the files and the directories the installer created,
the wallpaper's settings in Plasma's configuration (each desktop goes back to the wallpaper it has other
settings for), the session environment and the wallpaper's cache. Only what Plasma itself caches under
`~/.cache` from having loaded the wallpaper may stay. It restarts Plasma's shell while it edits Plasma's
configuration.

## Build and test

```sh
tools/build.sh configure linux-tests
tools/build.sh build linux-tests-debug
tools/test.sh
```

The tests that read a BIOS take your dumps from `PS2CLOCK_BIOS_DIR` at configure (the build tree keeps the
last value given; `-DPS2CLOCK_BIOS_DIR=` clears it): a folder holding an SCPH-50003 and an SCPH-10000 dump, `.bin` files whose names contain
`SCPH50003` and `SCPH10000`. Without it those tests are skipped; with a folder that lacks either dump they
fail and say which is missing. `tools/wallpaper/harness.qml` shows the wallpaper item in a window:

```sh
QML_IMPORT_PATH=$PWD/build/linux-tests/qml PS2CLOCK_HELPER=$PWD/build/linux-tests/bin/PS2ClockWallpaper \
    qml6 tools/wallpaper/harness.qml -- /path/to/your/bios.bin
```

How it works is in [`docs/design.md`](docs/design.md).

## Credits and licence

This project is derived from [CrystalOSD](https://github.com/JeanxPereira/CrystalOSD) by JeanxPereira, a
reimplementation of the PS2 OSD measured against the console, from its commit `039cc58`; the clock scene,
the renderer and the asset decoders are CrystalOSD's work. It was modified from that commit by winlith in
December 2026: reduced to the clock, with the BIOS reading, the helper process and the Plasma wallpaper
added.

Copyright © JeanxPereira (CrystalOSD) and winlith (the wallpaper). Free software under the
[GNU General Public License, version 3](LICENSE) (GPL-3.0-only), as CrystalOSD is. It is not affiliated with Sony Interactive Entertainment;
"PlayStation" and "PS2" are Sony's trademarks.
