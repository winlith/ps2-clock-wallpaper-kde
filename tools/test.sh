#!/usr/bin/env bash
set -euo pipefail

preset=linux-tests-debug
jobs=8
build=1
labels=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --preset) preset=$2; shift 2 ;;
        --jobs) jobs=$2; shift 2 ;;
        --no-build) build=0; shift ;;
        *) labels+=("$1"); shift ;;
    esac
done

known=" clock wallpaper fast slow "
for label in "${labels[@]}"; do
    [[ "$known" == *" $label "* ]] || { echo "unknown label '$label' (known:$known)" >&2; exit 2; }
done

root=$(cd "$(dirname "$0")/.." && pwd)
tree=$root/build/linux-tests
config=Debug
[[ "$preset" == *release ]] && config=Release
[[ -f "$tree/CMakeCache.txt" ]] || { echo "configure first: tools/build.sh configure linux-tests" >&2; exit 2; }

[[ $build -eq 1 ]] && cmake --build --preset "$preset"
selection=()
if [[ ${#labels[@]} -gt 0 ]]; then
    joined=$(IFS='|'; echo "${labels[*]}")
    selection=(-L "^($joined)\$")
fi
cd "$tree"
ctest -C "$config" -j "$jobs" --output-on-failure "${selection[@]}"
