#!/usr/bin/env bash
# Build installable amd64 artifacts from a native Ubuntu Qt 5 release executable.
set -euo pipefail

version=${1:?Usage: package.sh VERSION EXECUTABLE OUTPUT_DIR}
binary=$(realpath "${2:?Missing executable}")
output=$(realpath -m "${3:?Missing output directory}")
repo=$(cd "$(dirname "$0")/../.." && pwd)
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[a-zA-Z0-9.]+)?$ ]]
[[ -x "$binary" && $(dpkg --print-architecture) == amd64 ]]
mkdir -p "$output"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

# With the package built on Ubuntu 22.04 the ABI requirements follow Jammy.
debversion=${version/-/\~}
pkg="$work/deb"
install -Dm755 "$binary" "$pkg/usr/bin/smartWH-desktop"
install -Dm644 "$repo/packaging/linux/smartwh-desktop.desktop" "$pkg/usr/share/applications/smartwh-desktop.desktop"
install -Dm644 "$repo/assets/logo-dark.svg" "$pkg/usr/share/icons/hicolor/scalable/apps/smartwh-desktop.svg"
doc="$pkg/usr/share/doc/smartwh-desktop"
install -Dm644 "$repo/LICENSE" "$doc/copyright"
install -m644 "$repo"/packaging/licenses/*.txt "$doc/"
install -m644 "$repo/assets/tabler/LICENSE" "$doc/Tabler-LICENSE.txt"

mkdir -p debian "$pkg/DEBIAN"
touch debian/control
deps=$(dpkg-shlibdeps -O "$binary")
cat > "$pkg/DEBIAN/control" <<CONTROL
Package: smartwh-desktop
Version: $debversion
Architecture: amd64
Maintainer: Smart Warehouse team <noreply@github.com>
Depends: ${deps#shlibs:Depends=}, libqt5svg5
Section: misc
Priority: optional
Description: Smart Warehouse desktop client
 Qt application for managing warehouse inventory, operations and tasks.
CONTROL
dpkg-deb --root-owner-group --build "$pkg" "$output/smartwh-desktop_${version}_amd64.deb"

# All three upstream packaging binaries are identified by release and checksum.
tools=${SMARTWH_APPIMAGE_TOOLS:-"$work/tools"}
mkdir -p "$tools"
fetch_tool() {
    local name=$1 url=$2 sha=$3
    if [[ ! -f "$tools/$name" ]]; then
        curl --fail --location --retry 3 "$url" --output "$tools/$name"
    fi
    echo "$sha  $tools/$name" | sha256sum --check
}
fetch_tool linuxdeploy-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
    c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
fetch_tool linuxdeploy-plugin-qt-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
    15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724
fetch_tool runtime-x86_64 \
    https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

# Extract the build tools so packaging also works on runners without FUSE.
for name in linuxdeploy linuxdeploy-plugin-qt; do
    mkdir -p "$work/$name"
    install -m755 "$tools/$name-x86_64.AppImage" "$work/$name/tool"
    (cd "$work/$name" && ./tool --appimage-extract >/dev/null)
done
mkdir -p "$work/bin"
ln -s "$work/linuxdeploy-plugin-qt/squashfs-root/AppRun" "$work/bin/linuxdeploy-plugin-qt"
export PATH="$work/bin:$PATH"
export QMAKE=/usr/lib/qt5/bin/qmake
export EXTRA_QT_MODULES=svg
appdir="$work/AppDir"
mkdir "$appdir"
cp -r "$pkg/usr" "$appdir/"
deploy="$work/linuxdeploy/squashfs-root/AppRun"
"$deploy" --appdir "$appdir" --plugin qt

# Keep distro copyright notices for the library and plugin files distributed inside the image.
find "$appdir/usr" -type f -name '*.so*' -printf '%f\n' | sort -u > "$work/shared-objects"
while IFS= read -r library; do
    # dpkg-query matches the symlink/SONAME spelling chosen by linuxdeploy.
    dpkg-query -S "*/$library" 2>/dev/null || true
done < "$work/shared-objects" | sed -E 's/: .*//;s/:[a-z0-9-]+$//' | sort -u > "$work/library-packages"
while IFS= read -r package; do
    notice="/usr/share/doc/$package/copyright"
    if [[ -f "$notice" ]]; then
        install -Dm644 "$notice" "$appdir/usr/share/doc/smartwh-desktop/libraries/$package.txt"
    fi
done < "$work/library-packages"

export LDAI_RUNTIME_FILE="$tools/runtime-x86_64" LDAI_NO_APPSTREAM=1
export LDAI_OUTPUT="$output/SmartWarehouse-$version-linux-x86_64.AppImage"
"$deploy" --appdir "$appdir" --output appimage
