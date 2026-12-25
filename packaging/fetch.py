#!/usr/bin/env python3
"""Download the third-party helpers smownload packages, hash-verified.

Usage: python3 packaging/fetch.py linux|windows|appimage DEST

Everything is downloaded to a temporary file, its SHA-256 is checked before
any byte is extracted or executed, and archives are opened selectively by
basename with stream copies only -- never extractall.
"""

import hashlib
import http.client
import os
import shutil
import sys
import tarfile
import tempfile
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

BASE = "https://github.com/"

# name -> (release path under github.com, sha256)
LINUX = {
    "yt-dlp": ("yt-dlp/yt-dlp/releases/download/2026.12.12/yt-dlp_linux",
               "57fb976d662123be366065e364f0f4a8924007c2988c7b1ca3b309201333cc7a"),
    "deno.zip": ("denoland/deno/releases/download/v2.9.10/deno-x86_64-unknown-linux-gnu.zip",
                 "8ce63c0f2940d01c56d01c24669876398f2308ace98791f0648e882e09cb2b63"),
    "ffmpeg.tar.xz": ("yt-dlp/FFmpeg-Builds/releases/download/autobuild-2026-12-24-21-38/ffmpeg-N-130744-g271954a4f8-linux64-gpl.tar.xz",
                      "579114b6fe28dfca42c9b250e80037d235247ff046eab1e82b0aaf1b9b0136bc"),
}

WINDOWS = {
    "yt-dlp.exe": ("yt-dlp/yt-dlp/releases/download/2026.12.12/yt-dlp.exe",
                   "4ecf269cf8d492df9a1e5c8b52658a2b531bb18cb7739045229707fa3d8c76b6"),
    "deno.zip": ("denoland/deno/releases/download/v2.9.10/deno-x86_64-pc-windows-msvc.zip",
                 "a450f28de01bcad49005eb4a1963883e871c19a0a1f642292882e5d079f3482d"),
    "ffmpeg.zip": ("yt-dlp/FFmpeg-Builds/releases/download/autobuild-2026-12-24-21-38/ffmpeg-N-130744-g271954a4f8-win64-gpl.zip",
                   "ee5e24be5df70accd8a88d797da7474b833bd0ceb51995c2909af6aafb28a5d1"),
}

APPIMAGE = {
    "linuxdeploy-x86_64.AppImage": ("linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage",
                                    "c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"),
    "linuxdeploy-plugin-qt-x86_64.AppImage": ("linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage",
                                              "15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724"),
    "appimagetool-x86_64.AppImage": ("AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage",
                                     "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"),
    "runtime-x86_64": ("AppImage/type2-runtime/releases/download/20251108/runtime-x86_64",
                       "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"),
}


TRANSIENT = (TimeoutError, ConnectionError,
             urllib.error.URLError, http.client.IncompleteRead)


def download(url: str, sha256: str) -> Path:
    """Fetch url to a temp file, return it only if the hash matches.

    Release CDNs stall mid-body; partial progress is kept and resumed with
    a Range request so a retry never loses bytes already written."""
    fd, tmp_name = tempfile.mkstemp(prefix="smownload-fetch-")
    tmp_path = Path(tmp_name)
    try:
        with os.fdopen(fd, "wb"):
            pass  # create the file
        for _ in range(12):
            have = tmp_path.stat().st_size
            req = urllib.request.Request(url)
            if have:
                req.add_header("Range", f"bytes={have}-")
            try:
                resp = urllib.request.urlopen(req, timeout=15)
            except urllib.error.HTTPError as e:
                if e.code == 416:
                    break  # have == total already
                raise  # permanent error
            except TRANSIENT:
                continue  # resume from `have`
            with resp:
                if resp.status == 200:
                    mode = "wb"  # full body (Range ignored or not sent)
                elif resp.status == 206:
                    mode = "ab"
                else:
                    raise RuntimeError(f"unexpected status {resp.status}")
                try:
                    with open(tmp_path, mode) as out:
                        while True:
                            chunk = resp.read(1 << 20)
                            if not chunk:
                                break
                            out.write(chunk)
                    break  # body fully read
                except TRANSIENT:
                    continue  # resume from `have` next round
        else:
            raise RuntimeError(f"too many stalls downloading {url}")
        hasher = hashlib.sha256()
        with open(tmp_path, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                hasher.update(chunk)
        if hasher.hexdigest() != sha256:
            tmp_path.unlink(missing_ok=True)
            sys.exit(f"SHA-256 mismatch for {url}\n  expected {sha256}")
        return tmp_path
    except BaseException:
        tmp_path.unlink(missing_ok=True)
        raise


def extract_zip(archive: Path, wanted: set, dest: Path, mode: int):
    with zipfile.ZipFile(archive) as zf:
        for info in zf.infolist():
            name = Path(info.filename).name
            if name in wanted:
                target = dest / name
                with zf.open(info) as src, open(target, "wb") as out:
                    shutil.copyfileobj(src, out)
                target.chmod(mode)
                wanted.discard(name)
    missing(archive, wanted)


def extract_tar(archive: Path, wanted: set, dest: Path, mode: int):
    with tarfile.open(archive) as tf:
        for member in tf:
            name = Path(member.name).name
            if member.isfile() and name in wanted:
                target = dest / name
                with tf.extractfile(member) as src, open(target, "wb") as out:
                    shutil.copyfileobj(src, out)
                target.chmod(mode)
                wanted.discard(name)
    missing(archive, wanted)


def missing(archive: Path, wanted: set):
    if wanted:
        sys.exit(f"{archive} did not contain: {', '.join(sorted(wanted))}")


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("linux", "windows", "appimage"):
        sys.exit(__doc__.strip())
    which, dest = sys.argv[1], Path(sys.argv[2])
    dest.mkdir(parents=True, exist_ok=True)
    table = {"linux": LINUX, "windows": WINDOWS, "appimage": APPIMAGE}[which]

    for name, (path, sha256) in table.items():
        url = BASE + path
        print(f"fetch {url}", flush=True)
        tmp = download(url, sha256)
        try:
            if name.endswith(".zip"):
                wanted = {"deno.exe" if which == "windows" else "deno"}
                if name == "ffmpeg.zip":
                    wanted = {"ffmpeg.exe", "ffprobe.exe"}
                extract_zip(tmp, set(wanted), dest, 0o755)
            elif name.endswith(".tar.xz"):
                extract_tar(tmp, {"ffmpeg", "ffprobe"}, dest, 0o755)
            else:
                out = dest / name
                shutil.move(tmp, out)
                out.chmod(0o755)
        finally:
            tmp.unlink(missing_ok=True)
    print(f"ok -> {dest}")


if __name__ == "__main__":
    main()
