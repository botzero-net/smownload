#!/bin/bash
# Repack a built Smownload AppImage as a Debian .deb: the extracted AppDir
# lands in /opt/smownload, so nothing needs FUSE at runtime.
set -euo pipefail

image=$(realpath "$1")
out=$(dirname "$image")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

"$image" --appimage-extract >/dev/null

mkdir -p pkg/{DEBIAN,opt,usr/bin,usr/share/applications,usr/share/icons/hicolor/scalable/apps,usr/share/doc/smownload}
mv squashfs-root pkg/opt/smownload
app=$PWD/pkg/opt/smownload

version=$("$app/AppRun" --version | awk '$1=="smownload" {print $2}')
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]

# /usr/bin/smownload runs the AppDir entry point; AppRun resolves its own
# location, so no APPDIR or symlinks into the build tree are needed.
printf '%s\n' '#!/bin/sh' 'exec /opt/smownload/AppRun "$@"' > pkg/usr/bin/smownload
chmod 755 pkg/usr/bin/smownload

install -Dm644 "$app/usr/share/applications/smownload.desktop" pkg/usr/share/applications/smownload.desktop
install -Dm644 "$app/smownload.svg" pkg/usr/share/icons/hicolor/scalable/apps/smownload.svg
cp -a "$app/usr/share/licenses/smownload/." pkg/usr/share/doc/smownload/

installed_size=$(du -sk pkg | cut -f1)

cat > pkg/DEBIAN/control <<EOF
Package: smownload
Version: ${version}-1
Architecture: amd64
Section: video
Priority: optional
Maintainer: Smownload contributors <61260167+botzero-net@users.noreply.github.com>
Homepage: https://github.com/botzero-net/smownload
Installed-Size: ${installed_size}
Depends: ca-certificates, libc6 (>= 2.36), libstdc++6, libgcc-s1, libgl1,
 libegl1, libopengl0, libx11-6, libx11-xcb1, libxcb1, libxcb-icccm4, libxcb-image0,
 libxcb-keysyms1, libxcb-render-util0, libxcb-shape0, libxcb-xinerama0,
 libxcb-xkb1, libxcb-cursor0, libxcb-randr0, libxcb-render0, libxcb-shm0,
 libxcb-sync1, libxcb-xfixes0, libxkbcommon0, libxkbcommon-x11-0,
 libfontconfig1, libfreetype6, libdbus-1-3, libssl3, libglib2.0-0, zlib1g,
 libwayland-client0, libwayland-cursor0, libwayland-egl1, libsm6
Recommends: xdg-desktop-portal, xdg-utils, fonts-dejavu-core
Description: Friendly YouTube video downloader
 Smownload is a small Qt Quick desktop front end for yt-dlp. Paste a link,
 pick a quality and folder, and it saves the video, bundling its own
 yt-dlp, FFmpeg and Deno helpers so no extra tools are required.
EOF

file="smownload_${version}-1_amd64.deb"
dpkg-deb --root-owner-group -Zzstd -z10 --build pkg "$out/$file"
cd "$out"
sha256sum "$file" > "$file.sha256"
echo "Built $out/$file"
