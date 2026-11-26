#pragma once

#include <QString>
#include <QStringList>

// Windows UNC paths stay inside the app. A Linux path exists only at the
// folder picker and when a command is handed to wsl.exe.
namespace WslPath {

struct LinuxPath
{
    QString distro;
    QString path;

    bool valid() const { return !distro.isEmpty(); }
};

// The path of wsl.exe.
QString executable();

// Installed distro names. The default distro is first. Starts wsl.exe and
// waits for it, so it is called from orchestrator work only.
QStringList distros();

// Absolute Linux home for `distro`, or empty when WSL cannot answer. Starts
// wsl.exe and waits for it, so it is called from orchestrator work only.
QString home(const QString &distro);

// The \\wsl.localhost path QFile can open for an absolute Linux path in
// `distro`. Only rewrites the string; `~` is the caller's to expand.
QString toWindows(const QString &distro, const QString &linuxPath);

// Empty when `windowsPath` is not under \\wsl.localhost or \\wsl$.
// The distro root's Linux path is "/".
LinuxPath toLinux(const QString &windowsPath);

bool isDistroRoot(const QString &windowsPath);

// The path a distro names `windowsPath` by: its own path for a file on a
// distro's share, and the drive's mount, /mnt/<drive>/..., for a file on a
// Windows drive. Any other path is returned as it is.
QString inDistro(const QString &windowsPath);

} // namespace WslPath
