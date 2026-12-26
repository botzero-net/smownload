# Smownload = Social Media (D)ownload

[MIT license](LICENSE) · [Browse source](src/) · [Inspect and build](#inspect-and-build)

Smownload is a free desktop app for downloading public videos from **YouTube**,
**X (Twitter)**, **Instagram Reels**, and **TikTok**. It's built with C++ and
Qt Quick and uses yt-dlp and FFmpeg.

## Supported platforms

| Platform | How to get the link |
| --- | --- |
| YouTube | Open the video and select **Share** → **Copy**. |
| X (Twitter) | Right-click the video and select **Copy video address**. |
| Instagram Reels | Open the Reel and copy its URL from the browser's address bar. |
| TikTok | Copy the video URL and paste it into Smownload to choose a resolution. |

**In testing:** Vimeo and other Instagram video posts. **Facebook is not supported.**

**Vimeo login errors:** If you see “The web client only works when logged-in,”
signing in to Vimeo in your browser won't help. Smownload doesn't use your
browser session or support signing in. If the creator has enabled downloads,
use the **Download** button on the video's Vimeo page instead.

Only download public videos you have permission to save. Smownload doesn't
support playlists, channels, private or login-only videos, or DRM-protected media.

![Smownload v0.1.1 download window](share/screenshot.png)

*Smownload v0.1.1 still labels X, Instagram, and TikTok as “In testing.”
X videos, Instagram Reels, and TikTok videos have since been tested successfully.*

## Usage

Open `smownload`, paste a video link (or press **Paste**), choose a quality
and a folder, then hit Enter or the Download button. Quality caps the video at
that height (`bv*[height<=N]+ba/b[height<=N]`) or extracts audio with MP3. The
download folder defaults to your Downloads and is remembered between runs.

Closing the window mid-download asks before cancelling.

### Command line

```bash
smownload                              # open the window
smownload download URL [--quality best|2160|1080|720|mp3] [--output DIR] [--json]
smownload skill install [--json]       # install the bundled agent skill
smownload --help
```

`download` prints the saved file's path (JSON with `--json`) or the error on
stderr, and exits 0 or 1.

### Updates

**Check for updates** asks GitHub once — only when you click it — whether
`botzero-net/smownload` has a newer release, then offers a link to the
releases page. It never downloads or installs anything itself, and the app
makes no other network calls beyond the download you start.

## Shortcuts

| Key           | Action                          |
|---------------|----------------------------------|
| Enter         | Download the link                |
| Ctrl+L        | Focus the link field             |
| Ctrl+O        | Choose the folder                |
| F1 / Ctrl+?   | Show or hide the shortcuts       |
| Ctrl+W        | Close the window                 |
| Ctrl+Q        | Quit                             |

## Dependencies

Runtime: `yt-dlp`, `ffmpeg`/`ffprobe`, and `node` or `deno` (YouTube's
signature checks need a JavaScript runtime). Packaged tool binaries are picked
up from a `tools/` directory beside the binary.

Build: `cmake`, Qt 6.8 or later (`Core Gui Network Qml Quick QuickControls2 Test`, plus
`DBus` on Linux).

```bash
bin/build    # into build/
bin/test     # build + offscreen tests
```

## Installing

```bash
cmake --install build --prefix ~/.local   # binary, icon, launcher entry
```

## Packages

The portable packages bundle everything the app shells out to — the yt-dlp
standalone binary (which already includes EJS support), ffmpeg/ffprobe, Deno
as the JavaScript runtime for YouTube's signature checks, and the Qt runtime —
plus a normal Linux desktop's shared libraries are still assumed. Bundled
tools live in `tools/` next to the binary and take precedence over `PATH`.
Licenses and notices: `packaging/THIRD-PARTY-NOTICES.md`.

A local build instead expects Qt ≥ 6.8, a recent `yt-dlp` with `yt-dlp-ejs`,
`ffmpeg`/`ffprobe` and `node` or `deno` on `PATH`, and the usual desktop
libraries.

```bash
bin/package-linux    # rootless Podman (or CONTAINER_ENGINE=docker)
                     # -> dist/Smownload-x86_64.AppImage + .sha256
                     #    dist/smownload_0.1.1-1_amd64.deb + .sha256
```

Using the AppImage:

```bash
chmod +x Smownload-x86_64.AppImage
./Smownload-x86_64.AppImage
# if FUSE is unavailable: ./Smownload-x86_64.AppImage --appimage-extract-and-run
```

On Debian 12+ (x86-64) the `.deb` needs no FUSE — it installs the app under
`/opt/smownload` with a `smownload` launcher entry:

```bash
sudo apt install ./smownload_0.1.1-1_amd64.deb   # resolves its dependencies
smownload                                       # or use the app launcher
# upgrading: install the newer .deb the same way
```

On Windows, `packaging/windows.ps1` builds, tests, deploys Qt, fetches the
hash-verified helpers and produces two things: `dist\Smownload-Windows-x64.zip` —
a portable zip you can unzip anywhere and open `smownload.exe` — and
`dist\Smownload-Setup-x64.exe`, a per-user NSIS setup that installs to
`%LOCALAPPDATA%\Programs\Smownload`, adds a Start menu shortcut and an
"Uninstall" entry (removes only its own files; downloads and settings are
untouched). The installer is unsigned, so SmartScreen may warn; it installs
under the current user only and needs no admin rights. Installed packages
carry the same `smownload-source.zip` + `SOURCE-COMMIT.txt` inside the
install directory.

The `.exe` is produced only by CI builds or opted-in local runs. To build it
locally, set the flag once and run the packaging script (needs pwsh 7,
NSIS, ImageMagick `magick`, Python 3):

```powershell
$env:SMOWNLOAD_BUILD_INSTALLER = '1'
.\packaging\windows.ps1
```

On Windows the app uses normal system APIs and needs the Visual C++
2015–2022 x64 runtime installed
(<https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist>).
The current source policy does not alter already published binaries: the
legacy `v0.1.1` Windows zip additionally bundles Microsoft's
`D3Dcompiler_47.dll` and Qt's `opengl32sw.dll` (Mesa).

All packages also build in CI: `.github/workflows/packages.yml` runs on
`workflow_dispatch` and on pushes to `main`/`v*` tags, and uploads the
artifacts. To publish a release matching a tag like `v0.1.0`, run the
workflow on the tag, download the package artifacts, and attach them to a GitHub
release — the in-app update check compares the tag name (`v?X.Y.Z`) and links
to the releases page; it never downloads anything itself.

`packaging/fetch.py` is the shared downloader: every helper is fetched over
HTTPS to a temp file, its SHA-256 is verified before anything is extracted or
executed, and archives are extracted selectively by basename — never
`extractall`.

Starting with CI builds after v0.1.1, packages also embed
`smownload-source.zip` (a `git archive` of the exact commit) plus
`SOURCE-COMMIT.txt`, so those release binaries carry the matching
first-party source (earlier published packages predate this). Local
`bin/package-linux` runs work without them — the archive step only runs
under CI.

## Inspect and build

Smownload is open source under the MIT license, which permits inspection,
modification, redistribution and commercial use, subject to retaining the
copyright notice and license text. Bundled third-party components keep their
own licenses — see `packaging/THIRD-PARTY-NOTICES.md`.

Read the code here, or in CI packages built after v0.1.1:

- [src/main.cpp](src/main.cpp) — app entry; [src/Main.qml](src/Main.qml) — the whole UI
- [src/backend.cpp](src/backend.cpp) — download invocation, update check, tool resolution
- [src/cli.cpp](src/cli.cpp) — the command line; [tests/](tests/) — the test suite
- [packaging/](packaging/) — build/packaging scripts; [.github/workflows/](.github/workflows/) — CI
- [packaging/THIRD-PARTY-NOTICES.md](packaging/THIRD-PARTY-NOTICES.md) — bundled components

The GitHub release's *Source code* archives are snapshots of the release
tag. Newer packages also ship `smownload-source.zip` + `SOURCE-COMMIT.txt`
inside: check the AppImage with `./Smownload-x86_64.AppImage
--appimage-extract` (see `squashfs-root/usr/share/smownload/`), the `.deb`
with `dpkg-deb -x smownload_*.deb dir` (under `dir/opt/smownload/usr/share/smownload/`),
and the Windows zip by unzipping (`Smownload/`). The same license texts and
third-party notices are under each package's license directory.

To build and test from a fresh clone:

```bash
git clone https://github.com/botzero-net/smownload.git
cd smownload
git switch --detach v0.1.1   # optional: check out a release tag
bin/test
```

## License

MIT. The starter files, theme/live-palette plumbing, and portal file picker
follow the Omarchy app templates and Omacut (David Heinemeier Hansson), under
the same license.
