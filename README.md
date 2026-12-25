# Smownload

A small desktop downloader for public video links — paste a URL, pick a
quality, press Enter. Built with C++ and Qt Quick, powered by yt-dlp and
ffmpeg.

![Smownload](share/screenshot.png)

**YouTube** is the primary target. **X, Instagram, TikTok and Vimeo** are
supported but marked *in testing*: they work best-effort and only for public,
authorized media. Playlists, channels, private or login-only videos, DRM, and
arbitrary URLs are deliberately rejected — smownload is not a general-purpose
scraper.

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
hash-verified helpers and produces `dist\Smownload-Windows-x64.zip` — unzip
it anywhere and open `smownload.exe`.

Both packages also build in CI: `.github/workflows/packages.yml` runs on
`workflow_dispatch` and on pushes to `main`/`v*` tags, and uploads the
artifacts. To publish a release matching a tag like `v0.1.0`, run the
workflow on the tag, download both artifacts, and attach them to a GitHub
release — the in-app update check compares the tag name (`v?X.Y.Z`) and links
to the releases page; it never downloads anything itself.

`packaging/fetch.py` is the shared downloader: every helper is fetched over
HTTPS to a temp file, its SHA-256 is verified before anything is extracted or
executed, and archives are extracted selectively by basename — never
`extractall`.

## License

MIT. The starter files, theme/live-palette plumbing, and portal file picker
follow the Omarchy app templates and Omacut (David Heinemeier Hansson), under
the same license.
