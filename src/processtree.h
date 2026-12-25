#pragma once

#include <QtGlobal>

class QProcess;

// Cancelling a download has to reach yt-dlp's own children (ffmpeg,
// ffprobe, node), not only the direct child, or a merge keeps running.
namespace ProcessTree {

// Arrange for the process to run in its own group (Unix: a new session;
// Windows: a job object that dies with us), then return the id kill()
// takes. Call before start().
void arrange(QProcess &process);

// Terminate the whole tree the process leads. No-op when not running.
void kill(QProcess &process);

} // namespace ProcessTree
