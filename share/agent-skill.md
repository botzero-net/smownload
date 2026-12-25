---
name: smownload
description: Download a public video with the smownload CLI.
---

# smownload

`smownload download URL` saves a public video (YouTube; X, Instagram, TikTok
and Vimeo in testing) to a folder, using yt-dlp and ffmpeg.

```bash
smownload download URL [--quality best|2160|1080|720|mp3] [--output DIR] [--json]
```

- `--quality` picks a height cap or `mp3` for audio only. Default: `best`.
- `--output` chooses the folder (default: the user's Downloads).
- `--json` prints `{"path": ..., "title": ...}`; the path alone otherwise.
- Exit code 0 on success, 1 with the error on stderr.

Playlist, channel, private and login-only links are rejected. `smownload
--help` lists every option.
