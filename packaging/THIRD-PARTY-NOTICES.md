# Third-party components bundled in smownload packages

smownload itself is distributed under the license in `LICENSE`. Its starter
files, theme/live-palette plumbing and portal file picker derive from the
Omarchy app templates (theme and translator helpers) and Omacut's file
picker, Copyright (c) 2026 David Heinemeier Hansson, MIT.

The portable packages additionally bundle the components below. License
texts included in the package live in the `licenses/` directory; upstream
locations are listed for reference.

Distributors of these packages are responsible for satisfying the license
conditions of every bundled component — including making the complete
corresponding source code for the exact shipped versions (with their
dependencies and build scripts) available alongside any release. The links
below point at the relevant upstream sources but are not a substitute for
that obligation. The bundled artifacts are upstream prebuilt binaries — this
document is not a full corresponding-source bundle and does not guarantee
that every nested dependency's sources are individually enumerated.

## Qt 6.8.3 (The Qt Company) — LGPLv3, among others

- Source archive for this exact version:
  https://download.qt.io/archive/qt/6.8/6.8.3/single/qt-everywhere-src-6.8.3.tar.xz
  (SHA-256: cdd3a69967208276bb01af7ace7dba0ba53e679f886a4cbe624225c60fb73f2c)
- Per-module sources: https://download.qt.io/archive/qt/6.8/6.8.3/submodules/
- Licenses used by Qt: https://doc.qt.io/qt-6/licenses-used-in-qt.html
- The app links Qt dynamically, so the deployed Qt libraries can be replaced
  or rebuilt by the user as the LGPL intends. No claim is made that the
  binaries are byte-unmodified upstream builds — packaging tooling may patch
  them (e.g. RPATH via patchelf).

## yt-dlp standalone (release 2026.12.12) — GPLv3+

- Source tag: https://github.com/yt-dlp/yt-dlp/tree/2026.12.12
- Build definition and pinned dependencies:
  https://github.com/yt-dlp/yt-dlp/blob/2026.12.12/pyproject.toml
- Standalone build workflows:
  https://github.com/yt-dlp/yt-dlp/tree/2026.12.12/.github/workflows
- yt-dlp-ejs pinned at 0.9.0: https://github.com/yt-dlp/ejs/tree/0.9.0
- License text: `licenses/GPL-3.0.txt` for the combined executable;
  `licenses/yt-dlp-LICENSE` (Unlicense) for yt-dlp's own source.
- The shipped artifact is the upstream `yt-dlp_linux` / `yt-dlp.exe`
  standalone build, which is a frozen package containing the Python runtime
  and third-party libraries with their own licenses; see
  https://github.com/yt-dlp/yt-dlp#dependencies and the license notes in the
  release.

## FFmpeg / FFprobe — GPLv3 (yt-dlp's FFmpeg-Builds)

- FFmpeg source at the exact commit:
  https://github.com/FFmpeg/FFmpeg/tree/271954a4f8
- Build scripts and licenses:
  https://github.com/yt-dlp/FFmpeg-Builds/tree/autobuild-2026-12-24-21-38
- These builds are compiled `--enable-gpl`; license text: `licenses/GPL-3.0.txt`.

## Deno v2.9.10 — MIT

- Source tag: https://github.com/denoland/deno/tree/v2.9.10
- Exact dependency lockfile:
  https://github.com/denoland/deno/blob/v2.9.10/Cargo.lock
- License text: `licenses/Deno-MIT-LICENSE.md`

## AppImage runtime (type2-runtime, release 20251108) — MIT

- Applies only to the AppImage: its executable prefix is the upstream
  type2-runtime binary — it *is* distributed inside the package. The `.deb`
  uses the extracted payload directly without it.
- Source tag: https://github.com/AppImage/type2-runtime/tree/20251108
- The runtime embeds additional statically linked components (squashfuse,
  zstd, etc.) per the license file in `licenses/type2-runtime-LICENSE`.
- License text: `licenses/type2-runtime-LICENSE`

## System libraries (Linux packages) — various open licenses

- Shared libraries deployed next to the app come from Debian 12 (bookworm)
  binary packages; Debian source packages and per-file copyright notices are
  at https://sources.debian.org — many of those notices are also copied into
  the package under `usr/share/doc/`. See `debian-sources.tsv` in the package
  for the package-to-source inventory produced at build time.
- ICU 73 (bundled by the Qt SDK) source: https://github.com/unicode-org/icu

## NSIS installer runtime — zlib/libpng

- The Windows setup (`Smownload-Setup-x64.exe`) is built with NSIS 3 and
  embeds NSIS's installer runtime (built-in zlib compression, MUI2 pages
  only); the exact compiler version is logged during the package build.
- License: zlib/libpng — https://nsis.sourceforge.io/License
- Source: https://github.com/kichik/nsis
- License text: `licenses/NSIS-license.txt`
- The installer is unsigned; Windows SmartScreen may warn.

## Packaging helpers (build-time only, not shipped inside the app)

- linuxdeploy 1-alpha-20251107-1, linuxdeploy-plugin-qt 1-alpha-20250213-1 —
  MIT: https://github.com/linuxdeploy (linuxdeploy also generates the
  `AppRun` wrapper script shipped in the AppDir)
- appimagetool 1.9.1 — MIT: https://github.com/AppImage/appimagetool

## Historical note: the published v0.1.1 Windows zip

The already-released `Smownload-Windows-x64.zip` (v0.1.1) additionally
bundled Microsoft's proprietary `D3Dcompiler_47.dll` and Qt's
`opengl32sw.dll` (open-source Mesa). That artifact is unchanged; newer
Windows packages exclude system redistributables (the Visual C++ runtime is
expected to be installed on the user's system).
