#!/usr/bin/env bash
set -euo pipefail

plugin="org.ps2clock.wallpaper"
config="${XDG_CONFIG_HOME:-$HOME/.config}"
libexec="$HOME/.local/libexec/ps2-clock-wallpaper"
qml="$HOME/.local/lib/qt6/qml"
module="$qml/org/ps2clock/wallpaper"
envfile="$config/plasma-workspace/env/ps2-clock-wallpaper.sh"
cache="${XDG_CACHE_HOME:-$HOME/.cache}/ps2-clock-wallpaper"
session=$([[ "${PS2CLOCK_NO_SESSION:-}" == 1 ]] && echo no || echo yes)

created=()
[[ -f "$libexec/created-directories" ]] && mapfile -t created < "$libexec/created-directories"

uses() {
    [[ -f "$1" ]] && grep -q "$plugin" "$1"
}

forget() {
    local file=$1 key=$2
    uses "$file" || return 0
    awk -v ours="$plugin" -v key="$key" '
        function wallpaper(header) { return index(header, "[Wallpaper][") }
        FNR == NR {
            if ($0 ~ /^\[/ && wallpaper($0)) {
                at = wallpaper($0)
                base = substr($0, 1, at - 1)
                rest = substr($0, at + 12)
                name = substr(rest, 1, index(rest, "]") - 1)
                if (name == "org.kde.image") image[base] = 1
                else if (name != ours && !(base in other)) other[base] = name
            }
            next
        }
        /^\[/ { section = $0; skip = index($0, "[Wallpaper][" ours "]") > 0 }
        skip { next }
        $0 == "" { ++blank; next }
        { for (; blank > 0; --blank) print "" }
        $0 == key "=" ours {
            print key "=" ((section in image) ? "org.kde.image" : ((section in other) ? other[section] : "org.kde.image"))
            next
        }
        { print }
    ' "$file" "$file" > "$file.ps2clock"
    mv -f "$file.ps2clock" "$file"
}

stopped=no
installed=no
kpackagetool6 --type Plasma/Wallpaper --show "$plugin" > /dev/null 2>&1 && installed=yes
if [[ $session == yes ]] && { [[ $installed == yes ]] || uses "$config/plasma-org.kde.plasma.desktop-appletsrc" || uses "$config/kscreenlockerrc"; }; then
    if systemctl --user is-active --quiet plasma-plasmashell; then
        systemctl --user stop plasma-plasmashell
        stopped=systemd
    elif pgrep -x plasmashell > /dev/null; then
        kquitapp6 plasmashell || true
        stopped=plain
    fi
fi

forget "$config/plasma-org.kde.plasma.desktop-appletsrc" wallpaperplugin
forget "$config/kscreenlockerrc" WallpaperPlugin

if [[ $installed == yes ]]; then
    kpackagetool6 --type Plasma/Wallpaper --remove "$plugin" > /dev/null
fi
rm -rf "$libexec" "$module" "$cache"
rm -f "$envfile"
rmdir "$qml/org/ps2clock" 2> /dev/null || true
while IFS= read -r directory; do
    rmdir "$directory" 2> /dev/null || true
done < <(printf '%s\n' "${created[@]}" | awk 'NF { print length($0) "\t" $0 }' | sort -rn | cut -f2-)

if [[ $session == yes ]]; then
    systemctl --user unset-environment PS2CLOCK_HELPER
    current=$(systemctl --user show-environment | sed -n 's/^QML_IMPORT_PATH=//p')
    if [[ -n "$current" && ! -d "$qml" ]]; then
        kept=$(tr ':' '\n' <<< "$current" | { grep -vxF "$qml" || true; } | paste -sd: -)
        if [[ -n "$kept" ]]; then systemctl --user set-environment QML_IMPORT_PATH="$kept"
        else systemctl --user unset-environment QML_IMPORT_PATH
        fi
    fi
fi

case $stopped in
    systemd) systemctl --user start plasma-plasmashell ;;
    plain) kstart plasmashell > /dev/null 2>&1 || true ;;
esac

echo "Removed the PS2 Crystal Clock wallpaper, its settings and its session environment."
