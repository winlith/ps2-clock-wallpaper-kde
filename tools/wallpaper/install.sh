#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

libexec="$HOME/.local/libexec/ps2-clock-wallpaper"
qml="$HOME/.local/lib/qt6/qml"
module="$qml/org/ps2clock/wallpaper"
envfile="${XDG_CONFIG_HOME:-$HOME/.config}/plasma-workspace/env/ps2-clock-wallpaper.sh"
built="build/linux/qml/org/ps2clock/wallpaper"

for tool in cmake kpackagetool6 glslc; do
    command -v "$tool" > /dev/null || { echo "install: '$tool' is not installed" >&2; exit 1; }
done

cmake --preset linux -DPS2CLOCK_HELPER_PATH="$libexec/PS2ClockWallpaper"
cmake --build --preset linux-release --target PS2ClockWallpaper PS2ClockWallpaperPlugin

manifest="$libexec/created-directories"
created=()
[[ -f "$manifest" ]] && mapfile -t created < "$manifest"
for directory in "$HOME/.local" "$HOME/.local/libexec" "$libexec" "$HOME/.local/lib" "$HOME/.local/lib/qt6" "$qml" "$qml/org" "$qml/org/ps2clock" \
                 "${XDG_DATA_HOME:-$HOME/.local/share}" "${XDG_DATA_HOME:-$HOME/.local/share}/plasma" "${XDG_DATA_HOME:-$HOME/.local/share}/plasma/wallpapers" \
                 "${XDG_CONFIG_HOME:-$HOME/.config}" "$(dirname "$(dirname "$envfile")")" "$(dirname "$envfile")"; do
    [[ -d "$directory" ]] || created+=("$directory")
done

place() {
    install -D -m "$1" "$2" "$3.new"
    mv -f "$3.new" "$3"
}

place 755 bin/PS2ClockWallpaper "$libexec/PS2ClockWallpaper"
if [[ -d "$libexec" ]]; then
    find "$libexec" -mindepth 1 -maxdepth 1 ! -name PS2ClockWallpaper ! -name created-directories -exec rm -rf {} +
fi
for shader in bin/shaders/*.spv; do
    place 644 "$shader" "$libexec/shaders/$(basename "$shader")"
done

rm -rf "$module"
place 644 "$built/qmldir" "$module/qmldir"
place 644 "$built/PS2ClockWallpaperModule.qmltypes" "$module/PS2ClockWallpaperModule.qmltypes"
place 755 "$built/libPS2ClockWallpaperPlugin.so" "$module/libPS2ClockWallpaperPlugin.so"

if kpackagetool6 --type Plasma/Wallpaper --show org.ps2clock.wallpaper > /dev/null 2>&1; then
    kpackagetool6 --type Plasma/Wallpaper --upgrade plasma/package
else
    kpackagetool6 --type Plasma/Wallpaper --install plasma/package
fi

mkdir -p "$(dirname "$envfile")"
printf '%s\n' "${created[@]}" | awk 'NF && !seen[$0]++' > "$manifest"
cat > "$envfile" <<EOF
export QML_IMPORT_PATH="$qml\${QML_IMPORT_PATH:+:\$QML_IMPORT_PATH}"
export PS2CLOCK_HELPER="$libexec/PS2ClockWallpaper"
EOF

cat <<EOF

Installed the PS2 Crystal Clock wallpaper:
  helper   $libexec
  module   $module
  package  org.ps2clock.wallpaper
  session  $envfile

Plasma reads $envfile when a session starts. Log out and back in once,
or load it into the running session and restart Plasma's shell:

  source "$envfile"
  systemctl --user import-environment QML_IMPORT_PATH PS2CLOCK_HELPER
  systemctl --user restart plasma-plasmashell

Then right-click the desktop, Configure Desktop and Wallpaper, choose "PS2 Crystal Clock"
and pick your PS2 BIOS dump.
EOF
