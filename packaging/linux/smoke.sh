#!/usr/bin/env bash
# The binary must open a GUI and stay in the event loop for the smoke interval.
set -euo pipefail
out=$(realpath "${1:?Usage: smoke.sh OUTPUT_DIR}")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export XDG_CONFIG_HOME="$tmp/config" XDG_RUNTIME_DIR="$tmp/run"
mkdir -m 700 "$XDG_RUNTIME_DIR"
cd "$tmp"
smoke() {
    local rc=0
    timeout 4 "$@" > startup.log 2>&1 || rc=$?
    if [[ "$rc" != 124 ]]; then
        cat startup.log >&2
        echo "Unexpected startup exit code: $rc" >&2
        exit 1
    fi
}
dpkg-deb -x "$out"/*.deb deb
desktop-file-validate deb/usr/share/applications/smartwh-desktop.desktop
smoke deb/usr/bin/smartWH-desktop
"$out"/*.AppImage --appimage-extract > /dev/null
test -e squashfs-root/usr/plugins/platforms/libqxcb.so || find squashfs-root -name libqxcb.so | grep -q .
smoke squashfs-root/AppRun
