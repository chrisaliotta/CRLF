#pragma once

#include "git/GitTypes.h"
#include "project/ProjectCommands.h"

#include <QColor>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QWidget>

class DirectoryFilter;
class ExplorerDelegate;
class ExplorerModel;
class ExplorerTree;
class FileIconTheme;
class ProcessOrchestrator;
class QLabel;
class QModelIndex;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeView;

// File tree scoped to one user-chosen folder, shown left of the editor.
// A click opens a file or toggles a folder. Ctrl+click and Shift+click select
// more rows, and the selection can be cut, copied, deleted, or dragged onto
// a folder. The drop is confirmed before it moves.
class ExplorerPanel : public QWidget
{
    Q_OBJECT
    friend class ExplorerDelegate;
    friend class ExplorerTree;

public:
    explicit ExplorerPanel(QWidget *parent = nullptr);

    // warnIfMissing is false for the folder restored at startup: a missing
    // saved folder closes the explorer instead of interrupting launch.
    void setRootPath(const QString &path, bool warnIfMissing = true);
    void setOrchestrator(ProcessOrchestrator *orchestrator);
    void setIconTheme(const FileIconTheme *theme);
    void setGroups(const QString &directory, const QList<FileGroup> &groups);
    // Name patterns from `hide`. A pattern with * or ? is a wildcard.
    void setHidden(const QStringList &patterns);
    // Lists `directory` again, after files were written there outside the
    // panel.
    void refresh(const QString &directory);
    // Lists every folder the tree shows again. The tree follows changes on
    // its own; this catches what a watch can miss, when the window comes
    // back to the front.
    void refreshListed();
    // Expands the folders above `path` and selects that file.
    void reveal(const QString &path);
    // Source-control letters keyed by lower-case absolute path. A changed
    // file draws its letter at the right edge of the row, and a folder draws
    // a dot. The name keeps the explorer colors.
    void setGitBadges(const QHash<QString, GitBadge> &badges);
    void setGitColors(const QColor &added, const QColor &modified, const QColor &deleted, const QColor &conflicted);
    // Muted names, the folders that contain the file in front, every open
    // file, and the file in front.
    void setNameColors(const QColor &muted, const QColor &path, const QColor &open, const QColor &active);
    // Empty when the front tab has no saved path.
    void setActivePath(const QString &path);
    // Saved paths of the documents open in tabs.
    void setOpenPaths(const QStringList &paths);
    // True while the tree has the keyboard, so Cut, Copy, and Paste act on it.
    bool hasTreeFocus() const;
    void cutSelection();
    void copySelection();
    void pasteSelection();
    // Empty until the user has chosen a folder.
    QString rootPath() const { return m_rootPath; }

signals:
    void fileActivated(const QString &path);
    void rootPathChanged(const QString &path);
    // A file or folder was renamed, so open tabs can follow it.
    void pathMoved(const QString &from, const QString &to);
    // A file or folder was deleted or moved away. An open tab on it closes,
    // so a later save cannot write the text back to the old path.
    void pathClosed(const QString &path);
    void closeRequested();
    // The edited group list. MainWindow writes it into a workspace file.
    void virtualFoldersEdited(const QList<FileGroup> &groups);
    // Open in New Window, on a folder.
    void newWindowRequested(const QString &folder);
    // Attach to Agent, on a file.
    void attachRequested(const QString &path);
    // New Agent Scoped to This Folder, on a folder.
    void agentScopeRequested(const QString &folder);

private:
    QToolButton *makeHeaderButton(const QString &glyph, const QString &toolTip);
    void scopeToParent();
    void expandAll();
    void collapseAll();
    void expandChildren(const QModelIndex &parent);
    void showContextMenu(const QPoint &pos);
    void setClipboard(const QStringList &paths, bool cut);
    // Drops a cut path, and any cut path inside it, after a move or a delete.
    void forgetClipboard(const QString &path);
    void paste(const QString &directory);
    void confirmAndMove(const QStringList &sources, const QString &directory);
    void createVirtualFolder(const QString &directory);
    void addToVirtualFolder(const QStringList &filePaths, int groupIndex);
    void setGroupRecursive(int groupIndex, bool recursive);
    void commitGroups(const QList<FileGroup> &groups);
    void deletePaths(const QStringList &paths);
    void activateCurrent();
    QStringList selectedPaths() const;
    // The selection when `path` is one of its rows, otherwise that row alone.
    // A path inside a chosen folder is left out; the folder carries it.
    QStringList operationPaths(const QString &path) const;
    // The folder a keyboard paste lands in: the current folder, or the
    // folder that holds the current file.
    QString pasteDirectory() const;
    // New File and New Folder: the entry is made on disk under a stand-in
    // name, and its row opens for the name to be typed.
    void createEntry(const QString &directory, bool folder);
    void insertNewEntry(const QString &directory);
    void finishNewEntry(int hint);
    bool removeNewEntry(const QString &path);
    void showRootReady();
    void continueReveal();
    void showRootFailed();
    void warn(const QString &message);

    QString m_rootPath;
    // Last folder whose listing succeeded. A failed open returns to this one.
    QString m_announcedRoot;
    QString m_restoreRoot;
    bool m_warnIfMissing = true;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_loading = nullptr;
    QToolButton *m_parentButton = nullptr;
    QStackedWidget *m_stack = nullptr;
    ExplorerModel *m_model = nullptr;
    // Hides directories whose names start with '.' when that option is on.
    // The tree shows this model; m_model stays the file-system source.
    DirectoryFilter *m_filter = nullptr;
    QTreeView *m_tree = nullptr;
    // Reads the listed folders again every few seconds, for a root whose
    // changes are not reported, such as a WSL share.
    QTimer *m_poll = nullptr;
    // Expand All keeps descending as folders finish loading; any collapse
    // or rescope ends it.
    bool m_expandingAll = false;
    QStringList m_clipboardPaths;
    bool m_clipboardCut = false;
    // Set for the duration of a drag so each source row can be drawn faded.
    QStringList m_dragPaths;
    // The file in front. Folders that contain it take the path color.
    QString m_activePath;
    // Lower-case cleaned paths of every open document.
    QSet<QString> m_openPaths;
    QColor m_nameColor;
    QColor m_pathColor;
    QColor m_openColor;
    QColor m_activeColor;
    // Set while a New File or New Folder row is waiting for its name. The
    // original path is the stand-in on disk; the current path follows a
    // successful rename.
    bool m_newIsFolder = false;
    QString m_pendingDirectory;
    QString m_newFileOriginal;
    QString m_newFilePath;
    QString m_typedName;
    // File to select once each parent directory has been listed.
    QString m_revealPath;
    QHash<QString, GitBadge> m_gitBadges;
    // By GitTone.
    QColor m_gitColors[4];
};
