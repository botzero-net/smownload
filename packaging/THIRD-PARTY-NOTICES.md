# Third-party components bundled in smownload packages

smownload itself is distributed under the license in `LICENSE`. The portable
packages additionally bundle the components below. License texts included in
the package live in the `licenses/` directory; upstream locations are listed
for reference.

Distributors of these packages are responsible for satisfying the license
conditions of every bundled component — including making the complete
corresponding source code for the exact shipped versions (with their
dependencies and build scripts) available alongside any release. The links
below point at the relevant upstream sources but are not a substitute for
that obligation.

## Qt 6.8.3 (The Qt Company) — LGPLv3, among others

- Release archive and sources for this exact version:
  https://download.qt.io/official_releases/qt/6.8/6.8.3/
- Licenses used by Qt: https://doc.qt.io/qt-6/licenses-used-in-qt.html
- The app links Qt dynamically and the deployed libraries are unmodified.

## yt-dlp standalone (release 2026.12.12) — GPLv3+

- Source tag: https://github.com/yt-dlp/yt-dlp/tree/2026.12.12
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
- License text: `licenses/Deno-MIT-LICENSE.md`

## AppImage runtime (type2-runtime, release 20251108) — MIT

- The AppImage's executable prefix is the upstream type2-runtime binary —
  it *is* distributed inside the package.
- Source tag: https://github.com/AppImage/type2-runtime/tree/20251108
- License text: `licenses/type2-runtime-LICENSE`

## Packaging helpers (build-time only, not shipped inside the app)

- linuxdeploy, linuxdeploy-plugin-qt — MIT: https://github.com/linuxdeploy
- appimagetool — MIT: https://github.com/AppImage/appimagetool
