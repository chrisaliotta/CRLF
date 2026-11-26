#include "app/Actions.h"

#include <QKeySequence>

Actions::Actions(QObject *parent)
{
    const auto make = [parent](const QString &text, const QKeySequence &shortcut) {
        auto *action = new QAction(text, parent);
        if (!shortcut.isEmpty())
            action->setShortcut(shortcut);
        return action;
    };

    newFile = make(QStringLiteral("&New"), QKeySequence::New);
    newWindow = make(QStringLiteral("New &Window"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    open = make(QStringLiteral("&Open..."), QKeySequence::Open);
    openFolder = make(QStringLiteral("Open &Folder..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    openFolderInNewWindow = make(QStringLiteral("Open Folder in New Win&dow..."), QKeySequence());
    openWslFolder = make(QStringLiteral("Open &WSL Folder..."), QKeySequence());
    copyApplicationFiles = make(QStringLiteral("Copy Application Files to Wor&kspace..."), QKeySequence());
    copyApplicationFiles->setEnabled(false);
    workspaceScripts = make(QStringLiteral("Workspace &Scripts..."), QKeySequence());
    workspaceScripts->setEnabled(false);
    save = make(QStringLiteral("&Save"), QKeySequence::Save);
    saveAs = make(QStringLiteral("Save &As..."), QKeySequence::SaveAs);
    persistEdits = make(QStringLiteral("&Remember Unsaved Edits"), QKeySequence());
    persistEdits->setCheckable(true);
    persistEdits->setChecked(true);
    closeTab = make(QStringLiteral("&Close Tab"), QKeySequence::Close);
    quit = make(QStringLiteral("E&xit"), QKeySequence::Quit);

    undo = make(QStringLiteral("&Undo"), QKeySequence::Undo);
    redo = make(QStringLiteral("&Redo"), QKeySequence::Redo);
    cut = make(QStringLiteral("Cu&t"), QKeySequence::Cut);
    copy = make(QStringLiteral("&Copy"), QKeySequence::Copy);
    paste = make(QStringLiteral("&Paste"), QKeySequence::Paste);
    find = make(QStringLiteral("&Find/Replace..."), QKeySequence::Find);
    gotoLine = make(QStringLiteral("&Go to Line..."), QKeySequence(Qt::CTRL | Qt::Key_G));

    explorer = make(QStringLiteral("&Explorer"), QKeySequence(Qt::CTRL | Qt::Key_B));
    explorer->setCheckable(true);
    agent = make(QStringLiteral("&Agent"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    agent->setCheckable(true);
    // Pause is a key a shell does not take, so both work while a terminal
    // has the keyboard.
    agentGraph = make(QStringLiteral("Agent &Graph"), QKeySequence());
    autopilot = make(QStringLiteral("Agent Autopilot"), QKeySequence(Qt::Key_Pause));
    agentStop = make(QStringLiteral("Stop All Agents"), QKeySequence(Qt::SHIFT | Qt::Key_Pause));
    terminal = make(QStringLiteral("&Terminal"), QKeySequence(Qt::CTRL | Qt::Key_QuoteLeft));
    terminal->setCheckable(true);
    newTerminalTab = make(QStringLiteral("&New Terminal Tab"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_QuoteLeft));
    processes = make(QStringLiteral("&Processes"), QKeySequence());
    processes->setCheckable(true);
    wordWrap = make(QStringLiteral("&Word Wrap"), QKeySequence());
    wordWrap->setCheckable(true);
    lineNumbers = make(QStringLiteral("&Line Numbers"), QKeySequence());
    lineNumbers->setCheckable(true);
    lineNumbers->setChecked(true);
    hexMode = make(QStringLiteral("&Hex Editor"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
    hexMode->setCheckable(true);
    byteColumns = make(QStringLiteral("Byte &Columns..."), QKeySequence());
    byteColumns->setEnabled(false);
    zoomIn = make(QStringLiteral("Zoom &In"), QKeySequence::ZoomIn);
    zoomOut = make(QStringLiteral("Zoom &Out"), QKeySequence::ZoomOut);
    zoomReset = make(QStringLiteral("&Reset Zoom"), QKeySequence(Qt::CTRL | Qt::Key_0));

    foldAll = make(QStringLiteral("&Fold All"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft));
    unfoldAll = make(QStringLiteral("&Unfold All"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight));

    sourceControl = make(QStringLiteral("&Source Control"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
    sourceControl->setCheckable(true);
    gitRefresh = make(QStringLiteral("&Refresh"), QKeySequence());
    gitFetchAll = make(QStringLiteral("&Fetch All"), QKeySequence());
    gitPull = make(QStringLiteral("P&ull"), QKeySequence());
    gitPush = make(QStringLiteral("&Push"), QKeySequence());
    gitCommit = make(QStringLiteral("&Commit..."), QKeySequence());
    gitBranches = make(QStringLiteral("&Branches..."), QKeySequence());
    gitStash = make(QStringLiteral("&Stash Changes"), QKeySequence());
    gitPopStash = make(QStringLiteral("P&op Stash"), QKeySequence());
    gitOpenChanges = make(QStringLiteral("Open &Changes"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_D));
    gitFileHistory = make(QStringLiteral("File &History"), QKeySequence());
}

void Actions::setTextEditingEnabled(bool enabled)
{
    for (QAction *action : {undo, redo, cut, copy, paste, find, gotoLine, wordWrap, lineNumbers, zoomIn,
                            zoomOut, zoomReset, foldAll, unfoldAll})
        action->setEnabled(enabled);
}
