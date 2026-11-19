#pragma once

#include <QString>

// How two paths are compared everywhere in the application: separators and
// `.` and `..` are cleaned first, and letter case is ignored, as the Windows
// file system does.

// The two paths name the same file or folder.
bool samePath(const QString &left, const QString &right);

// `path` is `folder` itself or lies anywhere under it.
bool pathInside(const QString &path, const QString &folder);
