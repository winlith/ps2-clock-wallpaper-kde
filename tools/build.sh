#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 ]]; then
    echo "usage: tools/build.sh configure|build|test <preset> [args...]" >&2
    exit 2
fi
action=$1
preset=$2
shift 2

cd "$(dirname "$0")/.."
case "$action" in
    configure) exec cmake --preset "$preset" "$@" ;;
    build) exec cmake --build --preset "$preset" "$@" ;;
    test) exec ctest --preset "$preset" "$@" ;;
    *) echo "unknown action '$action' (configure, build, test)" >&2; exit 2 ;;
esac
