---
name: smownload
description: Download a public video with the smownload CLI.
---

# Smownload = Social Media (D)ownload

`smownload download URL` saves a public video from YouTube, X (Twitter), or
Instagram Reels using yt-dlp and FFmpeg. On X, right-click the video and select
**Copy video address**. For Instagram Reels, use the Reel's URL.

TikTok, Vimeo, and other Instagram video posts are in testing. Facebook is not
supported. Only download videos you have permission to save.

```bash
smownload download URL [--quality best|2160|1080|720|mp3] [--output DIR] [--json]
```

- `--quality` picks a height cap or `mp3` for audio only. Default: `best`.
- `--output` chooses the folder (default: the user's Downloads).
- `--json` prints `{"path": ..., "title": ...}`; the path alone otherwise.
- Exit code 0 on success, 1 with the error on stderr.

Playlist, channel, private and login-only links are rejected. `smownload
--help` lists every option.
