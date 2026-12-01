#pragma once

#include "editor/CompletionItem.h"
#include "editor/SymbolLocation.h"
#include "io/DocumentFile.h"
#include "io/SessionStore.h"
#include "project/ProjectCommands.h"
#include "workspace/DiffView.h"
#include "workspace/ProcessesPanel.h"

#include <QAtomicInt>
#include <QColor>
#include <QIcon>
#include <QDateTime>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QSharedPointer>
#include <QStringList>
#include <QTabWidget>

#include <functional>

class ProcessOrchestrator;
class QFileSystemWatcher;

class CodeEditor;
class HexView;
class LanguageDefinition;
class LanguageRegistry;
class ProcessesPanel;
class QLabel;
class QToolButton;
class SymbolIndex;
class TerminalView;
class Theme;

// The tab strip and the documents behind it. Each tab page is either a
// CodeEditor (text) or a HexView (bytes) over one DocumentFile; the page
// widget itself is the key for everything else. Keeps tab titles, dirty
// markers, and editor settings in sync.
class TabWorkspace : public QTabWidget
{
    Q_OBJECT

public:
    TabWorkspace(const LanguageRegistry *registry, const Theme *theme, ProcessOrchestrator *orchestrator,
                 QWidget *parent = nullptr);
    // Stops an external lookup that is still running, so exit does not wait for it.
    ~TabWorkspace() override;

    // Null when the current tab is the other page type.
    CodeEditor *currentEditor() const;
    HexView *currentHexView() const;
    const DocumentFile &fileFor(QWidget *page) const;
    QString titleFor(QWidget *page) const;
    // The tab's title and path, as the Processes page names the owner of
    // work done for it.
    QString ownerFor(QWidget *page) const;

    // Runs on the UI thread when a save has finished, with whether the file
    // was written.
    using SaveDone = std::function<void(bool written)>;
    // What closing a tab came to. Saving: its text is being written, and the
    // tab closes when the file holds it. Kept: the user cancelled.
    enum class CloseResult { Closed, Saving, Kept };

    void newDocument();
    // Focuses the existing tab when the file is already open.
    void openFile(const QString &path);
    // Points tabs at a renamed file, or at files inside a renamed folder.
    void retargetPath(const QString &from, const QString &to);
    // Closes every document at `path` or inside it, without asking to save.
    // Saving would write the text back onto a path the explorer just cleared.
    void closeDocumentsAt(const QString &path);
    // A save takes the text now and writes it off the UI thread. The tab
    // stays modified until the file holds that text, and is marked saved
    // then only if it was not edited meanwhile. fileSaved or saveFailed
    // follows. See docs/decisions/0022-save-runs-off-the-ui-thread.md.
    void saveCurrent();
    // `directory` is where the dialog opens. An existing document keeps its
    // file name, but the dialog does not start in that file's old folder.
    // False when the dialog was cancelled, and nothing is written.
    bool saveCurrentAs(const QString &directory, SaveDone done = {});
    // Gives the current document `path` and writes it there: what Save As
    // does once the dialog has answered.
    void saveCurrentTo(const QString &path, SaveDone done = {});
    // Asks first when the tab has unsaved text. `keepOne` opens an untitled
    // document when the last one closes.
    CloseResult closeTab(int index, bool keepOne = false);
    void closeTabKeepingOne(int index) { closeTab(index, true); }
    // Closes every document, asking about each one with unsaved text. Kept
    // as soon as one question is cancelled; the tabs before it are closed.
    CloseResult closeAllDocuments();
    // A save has not finished yet. writesFinished follows the last one.
    bool writing() const { return !m_writing.isEmpty(); }

    // Swaps the current tab between the text editor and the hex editor.
    // Clean files reopen from their exact bytes; edited or untitled buffers
    // are encoded the way Save would write them.
    void setCurrentHexMode(bool hex);

    Session captureSession() const;
    // Reads tab contents off the UI thread, then builds the tabs.
    // sessionRestored fires when the tabs exist.
    void restoreSession(const Session &session);

    void setTheme(const Theme *theme);
    // Active title, inactive title, the line drawn between tabs, and the
    // opaque fill behind the scroll arrows.
    void setTabColors(const QColor &active, const QColor &inactive, const QColor &separator,
                      const QColor &scrollButton);
    // File name to the icon drawn beside a document tab. The explorer's
    // theme supplies it; this module does not include that one.
    using FileIcon = std::function<QIcon(const QString &fileName)>;
    void setFileIcon(FileIcon iconFor);
    void setWordWrap(bool wrap);
    void setLineNumbersVisible(bool visible);
    void setBytesPerRow(int count);
    // Folder Save As opens in when a document has no path of its own yet,
    // and the folder close-prompts reuse.
    void setSaveDirectory(const QString &directory) { m_saveDirectory = directory; }
    int bytesPerRow() const { return m_bytesPerRow; }
    // Manual syntax override for the active text tab, e.g. styling an
    // unsaved buffer as Markdown before it has an extension to detect from.
    void setCurrentLanguage(const LanguageDefinition *definition);
    void setIndent(const IndentSettings &indent);
    // Folder whose source files are indexed for Ctrl+click. An empty root
    // keeps only the open buffers. `hide` is the project's name list.
    void setSymbolProject(const QString &root, const QStringList &hide);
    // `false` drops the index and stops further scans.
    void setSymbolNavigation(bool enabled);
    // `false` leaves package imports and unresolved stylesheet names unlinked.
    void setExternalNavigation(bool enabled);
    // `false` stops scheduling checks and clears spans in open editors.
    void setSyntaxEnabled(bool enabled);
    void setCompletionEnabled(bool enabled);
    // Focuses the Processes tab, creating it when it is closed. Only one exists.
    void showProcesses();
    void closeProcesses();
    bool processesOpen() const { return m_processes != nullptr; }
    bool isProcesses(QWidget *page) const { return page != nullptr && page == m_processes; }
    ProcessesPanel *processes() const { return m_processes; }
    // Opens the comparison in the Diff tab, creating it when it is closed.
    // Only one exists; a new comparison replaces the one it shows.
    void showDiff(const DiffContent &content, const QList<LineChange> &changes);
    // Shows a running shell in a tab. The shell belongs to the window's
    // TerminalSessions; the tab only shows its view, and is not kept in the
    // session, because a shell cannot be started again where it left off.
    void addTerminalPage(TerminalView *view, const QString &title);
    // The shell was renamed. A view that is not in a tab is left alone:
    // the same signal reaches the shells docked in the Terminal panel.
    void setTerminalTitle(TerminalView *view, const QString &title);
    // Shows a page a feature made, such as the agent graph, as a tab, and
    // brings it to the front. Showing the same widget again only brings it
    // to the front. Closing the tab deletes the widget.
    void showToolPage(QWidget *page, const QString &title);
    // Processes, Diff, terminals, and a feature's own pages: pages that are
    // not documents. They sit between the documents and the + tab, and have
    // no file, pin, or save.
    bool isToolPage(QWidget *page) const
    {
        return page != nullptr
               && (page == m_processes || page == m_diff || m_terminals.contains(page) || m_tools.contains(page));
    }
    CodeEditor *editorFor(quintptr editorId) const;
    // The text editor open on `path`, or null.
    CodeEditor *editorForPath(const QString &path) const;
    QList<CodeEditor *> editors() const;
    // Replaces the editor's text as one undo step and saves the file.
    void writeEditor(CodeEditor *editor, const QString &text, SaveDone done);
    // Focuses the open document and moves its cursor. A path that is not open
    // is left alone; check rows belong to documents that are still open.
    void goToDiagnostic(const QString &path, quintptr editorId, int line, int column);
    // Focuses `editorId`, or the tab on `path`, or opens `path`, and moves to
    // the 1-based line and column.
    void revealDefinition(const QString &path, quintptr editorId, int line, int column);
    // Looks an external link up under node_modules on a worker, and opens
    // what it finds. A newer click wins.
    void openExternal(CodeEditor *editor, const SymbolLocation &target);
    // The editor a command's output will replace. Cleared in the hex view.
    void rememberCommandEditor(const QString &name);
    void applyCommandOutput(const QString &name, const QString &text);

    // Open documents; count() also includes the trailing + tab.
    int documentCount() const;
    // Saved paths of the open documents. An untitled tab is left out.
    QStringList documentPaths() const;

signals:
    // Cursor moved, document swapped, or file identity changed; the status
    // bar and window title re-read everything on this signal.
    void statusChanged();
    void sessionRestored();
    // A document was written; the argument is the folder it was written in.
    void fileSaved(const QString &directory);
    // The file could not be written. The tab stays modified.
    void saveFailed(const QString &path);
    // No save is in flight any more.
    void writesFinished();
    // A definition was opened in a file other than the one that was current.
    void fileRevealed(const QString &path);
    // Open in New Window, on a document that has a path. The tab stays.
    void newWindowRequested(const QString &path);
    void syntaxRequested(CodeEditor *editor);
    void completionRequested(CodeEditor *editor, const QString &trigger);
    void signatureRequested(CodeEditor *editor);
    void documentationRequested(CodeEditor *editor, const CompletionItem &item);
    // Ctrl+click on a name at this 1-based position that the editor's own
    // index does not resolve to a project file. `fallback` is the external
    // link found there, or a location with `external` false when there is
    // none. See docs/decisions/0021-definitions-come-from-the-completion-script.md.
    void definitionRequested(CodeEditor *editor, int line, int column, const SymbolLocation &fallback);
    void editorClosed(quintptr editorId);
    // A text editor was created for a document, including a hex page turned back into text.
    void editorOpened(CodeEditor *editor);
    void editorRetargeted(CodeEditor *editor);
    void processesCurrent(bool current);
    void processCancelRequested(const QString &key);
    void processReloadRequested(const QString &key);
    void processServicesRestartRequested();
    // Move to Panel on a terminal tab. The view has left the tab strip and
    // its shell goes on running.
    void terminalDockRequested(TerminalView *view);
    // The name typed for a terminal tab. Empty restores the shell's own.
    void terminalRenamed(TerminalView *view, const QString &name);
    // A terminal tab was closed, which ends its shell.
    void terminalClosed(TerminalView *view);

private:
    struct Page {
        DocumentFile file;
        QString title;
        QLabel *iconLabel = nullptr;
        QLabel *titleLabel = nullptr;
        QToolButton *closeButton = nullptr;
        bool pinned = false;
        // What the editor itself last wrote to the file, as a hash of that
        // text or those bytes. The file watcher reports the editor's own
        // write like any other, and this is how it is told apart.
        bool wrote = false;
        size_t written = 0;
    };

    // One save: what to write, taken on the UI thread, and who is waiting.
    struct Write {
        QPointer<QWidget> page;
        DocumentFile file;
        bool hex = false;
        QString text;
        QByteArray bytes;
        // The document's revision when the text was taken.
        int revision = 0;
        QList<SaveDone> done;
    };

    void insertToolPage(QWidget *page, const QString &title);
    // The document open on `path`, or null.
    QWidget *pageForPath(const QString &path) const;
    void focusPage(QWidget *page);
    // Focuses the tab already open on `absolute`, or reads the file on the
    // pool and opens one. `then` runs once that page is in front.
    void openThen(const QString &absolute, const QString &task, std::function<void(QWidget *page)> then);
    CodeEditor *createEditor(const DocumentFile &file, const QString &text, const QString &title,
                             const LanguageDefinition *language = nullptr);
    void applyExternalReload(QWidget *page, const DocumentFile &loaded, const QString &clean, bool hex,
                             const QString &text, const QByteArray &bytes, const QDateTime &modified);
    void applyRestoredSession(const QList<SessionTab> &tabs, const QList<DocumentFile> &files,
                              const QStringList &texts, const QList<QByteArray> &bytes,
                              int activeIndex);
    HexView *createHexView(const QByteArray &bytes);
    void insertPage(int index, QWidget *page, const DocumentFile &file, const QString &title);
    void applyIndent(CodeEditor *editor, const QString &path);
    void watchFile(const QString &path);
    void unwatchFile(const QString &path);
    void forgetCommandPage(QWidget *page);
    // False when the user keeps unsaved edits. `modified` is the file's time
    // on disk, read with its text.
    bool acceptExternalReload(QWidget *page, const QString &path, const QDateTime &modified);
    void reloadExternal(const QString &path);
    CodeEditor *addEditor(const DocumentFile &file, const QString &text, const QString &title,
                          const LanguageDefinition *language = nullptr);
    // Saves the current document, asking for a file first when it has none.
    // False when that dialog was cancelled.
    bool saveCurrentPage(SaveDone done);
    // Takes the page's text and queues its write. Two saves of one file are
    // written one after the other, and only the newest of those waiting.
    void writePage(QWidget *page, SaveDone done = {});
    void startWrite(const QString &key, const Write &write);
    void finishWrite(const QString &key, const Write &write, bool written);
    // Takes the tab away without asking.
    void removePage(QWidget *page, bool keepOne);
    // Puts `replacement` where `page` is, for the switch between text and hex.
    void replacePage(QWidget *page, QWidget *replacement, const DocumentFile &file);
    // Replaces the style-drawn close button so the spacing around it can be
    // controlled; Qt ignores stylesheet margins on QTabBar::close-button.
    void installTabChrome(QWidget *page);
    void refreshTabTitle(QWidget *page);
    void updateCloseButtons();
    void showTabMenu(const QPoint &pos);
    void setPinned(int index, bool pinned);
    // Pinned documents occupy the leading tabs. The + tab stays last.
    void orderPinnedTabs();
    // `others` keeps `clicked`. `toTheRight` keeps `clicked` and everything
    // before it. Pinned tabs stay open either way.
    void closeUnpinned(int clicked, bool others, bool toTheRight);

    const LanguageRegistry *m_registry;
    SymbolIndex *m_symbols = nullptr;
    ProcessOrchestrator *m_orchestrator;
    ProcessesPanel *m_processes = nullptr;
    DiffView *m_diff = nullptr;
    // The shells shown as tabs. Each page is a TerminalView.
    QSet<QWidget *> m_terminals;
    // The pages shown with showToolPage.
    QSet<QWidget *> m_tools;
    bool m_adjustingTabs = false;
    const Theme *m_theme;
    // Empty page behind the always-last + tab, which scrolls with the
    // documents like a browser's new-tab button.
    QWidget *m_newTabPage = nullptr;
    QHash<QWidget *, Page> m_pages;
    bool m_wordWrap = false;
    bool m_lineNumbers = true;
    QString m_saveDirectory;
    int m_bytesPerRow = 16;
    int m_untitledCount = 0;
    int m_hoveredTab = -1;
    QColor m_activeTitle;
    QColor m_inactiveTitle;
    FileIcon m_iconFor;
    QFileSystemWatcher *m_fileWatcher = nullptr;
    // Command name to the editor whose text was sent as that command's input.
    QHash<QString, QWidget *> m_commandEditors;
    // Paths with a reload question open, so a second disk event during the
    // dialog does not ask again.
    QSet<QString> m_reloadPrompt;
    // Disk time of a change the user chose not to load. A later write, with
    // a newer time, asks again.
    QHash<QString, QDateTime> m_declinedReload;
    // Files with a write in flight, by lower-case path, and the newest save
    // waiting behind each.
    QSet<QString> m_writing;
    QHash<QString, Write> m_queuedWrites;
    IndentSettings m_indent;
    bool m_syntaxEnabled = false;
    bool m_completion = false;
    // node_modules is searched from here when the document has no path.
    QString m_symbolRoot;
    // Shared with the lookup worker, which stops once a newer click bumps it.
    QSharedPointer<QAtomicInt> m_externalGeneration = QSharedPointer<QAtomicInt>::create(0);
};
