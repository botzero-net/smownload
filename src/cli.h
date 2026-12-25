#pragma once

#include <QStringList>

class QCoreApplication;

// The headless commands: --help, --version, download, skill install.
// Returns the exit code when argv held one of them, or -1 for the GUI.
int runCliCommand(QCoreApplication &app, const QStringList &arguments);
