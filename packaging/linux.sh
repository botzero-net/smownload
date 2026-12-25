#!/usr/bin/env bash
# Runs inside the smownload-builder image: build, test, deploy, pack.
# Source is at /src (read-only); the only output is /out.
set -euo pipefail

cd "$(mktemp -d)"

cmake -S /src -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j 3
DESTDIR="$PWD/AppDir" cmake --install build

python3 /src/packaging/fetch.py linux "$PWD/build/tools"
PATH="$PWD/build/tools:$PATH" QT_QUICK_BACKEND=software \
    ctest --test-dir build --output-on-failure --no-tests=error

python3 /src/packaging/fetch.py appimage "$PWD/deploy"
export PATH="$PWD/deploy:$PATH"
export QML_SOURCES_PATHS=/src/src
# linuxdeploy resolves dependencies with ldd, so Qt must be visible.
export LD_LIBRARY_PATH="${CMAKE_PREFIX_PATH:-/opt/Qt/6.8.3/gcc_64}/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export EXTRA_QT_MODULES='svg'
export EXTRA_PLATFORM_PLUGINS='libqoffscreen.so;libqwayland-egl.so;libqwayland-generic.so'

linuxdeploy-x86_64.AppImage --appdir AppDir --plugin qt \
    -d /src/share/smownload.desktop -i /src/share/smownload.svg

# Bundle licenses and notices alongside the binary.
mkdir -p AppDir/usr/share/licenses/smownload
cp /src/LICENSE /src/packaging/THIRD-PARTY-NOTICES.md AppDir/usr/share/licenses/smownload/
cp -a /src/packaging/licenses AppDir/usr/share/licenses/smownload/licenses

# Inventory the Debian-provided system libraries linuxdeploy bundled in,
# and copy each package's copyright notice alongside. Qt/ICU libraries come
# from the Qt SDK, not Debian, and are excluded explicitly so they can never
# be mapped to unrelated Debian package versions. Any other bundled library
# that cannot be traced to a Debian package fails the build.
{
    echo -e "binary_package\tsource_package\tsource_version\tsource_url"
    for so in AppDir/usr/lib/*.so*; do
        base=$(basename "$so")
        case $base in libQt6*|libicu*) continue ;; esac
        sys=$(ldconfig -p | awk -v b="$base" '$1 == b && !found { print $NF; found = 1 }')
        if [ -z "$sys" ]; then
            echo "no system path for bundled library $base" >&2
            exit 1
        fi
        owner=""
        for candidate in "$sys" "$(realpath "$sys")" "/usr${sys#/usr}"; do
            if owner=$(dpkg-query -S "$candidate" 2>/dev/null); then
                break
            fi
        done
        if [ -z "$owner" ]; then
            echo "no Debian package owns bundled library $base ($sys)" >&2
            exit 1
        fi
        pkg=${owner%%:*}
        dpkg-query -W -f='${binary:Package}\t${source:Package}\t${source:Version}\thttps://sources.debian.org/src/${source:Package}/${source:Version}/\n' "$pkg"
        if [ -f "/usr/share/doc/$pkg/copyright" ]; then
            install -Dm644 "/usr/share/doc/$pkg/copyright" "AppDir/usr/share/doc/$pkg/copyright"
        fi
    done | sort -u
} > AppDir/usr/share/licenses/smownload/debian-sources.tsv

# Release builds embed the first-party source archive + commit produced by
# CI; plain local builds skip this and are unaffected.
if [[ ${SMOWNLOAD_RELEASE_BUILD:-false} == true ]]; then
    mkdir -p AppDir/usr/share/smownload
    cp /src/build/source/smownload-source.zip /src/build/source/SOURCE-COMMIT.txt \
        AppDir/usr/share/smownload/
fi

# Helpers go in after linuxdeploy so its stripping cannot break them.
cp -a build/tools AppDir/usr/bin/

ARCH=x86_64 appimagetool-x86_64.AppImage \
    --runtime-file "$PWD/deploy/runtime-x86_64" \
    AppDir /out/Smownload-x86_64.AppImage

cd /out
sha256sum Smownload-x86_64.AppImage > Smownload-x86_64.AppImage.sha256

# Also repack the same AppDir as a FUSE-free .deb.
bash /src/packaging/deb.sh /out/Smownload-x86_64.AppImage
