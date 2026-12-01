#include "workspace/TabWorkspace.h"

#include "editor/CodeEditor.h"
#include "editor/ExternalLookup.h"
#include "editor/SymbolIndex.h"
#include "hex/HexView.h"
#include "io/PathCompare.h"
#include "process/ProcessOrchestrator.h"
#include "process/UiPost.h"
#include "syntax/LanguageRegistry.h"
#include "terminal/TerminalView.h"
#include "workspace/DocumentTabBar.h"
#include "workspace/ProcessesPanel.h"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontMetrics>
#include <QIcon>
#include <QResizeEvent>
#include <QTextCursor>
#include <QTimer>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QSharedPointer>
#include <QTabBar>
#include <QToolButton>

namespace {

bool isPageModified(QWidget *page)
{
    if (auto *editor = qobject_cast<CodeEditor *>(page))
        return editor->document()->isModified();
    return static_cast<HexView *>(page)->isModified();
}


void setPageModified(QWidget *page, bool modified)
{
    if (auto *editor = qobject_cast<CodeEditor *>(page))
        editor->document()->setModified(modified);
    else
        static_cast<HexView *>(page)->setModified(modified);
}

// What the Processes page shows as the owner of work done for a document.
QString ownerLabel(const QString &title, const QString &path)
{
    return path.isEmpty() ? title : title + QStringLiteral(" — ") + path;
}

} // namespace

TabWorkspace::~TabWorkspace()
{
    m_externalGeneration->fetchAndAddOrdered(1);
}

TabWorkspace::TabWorkspace(const LanguageRegistry *registry, const Theme *theme, ProcessOrchestrator *orchestrator,
                           QWidget *parent)
    : QTabWidget(parent)
    , m_registry(registry)
    , m_symbols(new SymbolIndex(registry, orchestrator, this))
    , m_orchestrator(orchestrator)
    , m_theme(theme)
{
    auto *bar = new DocumentTabBar(this);
    setTabBar(bar);
    setMovable(true);
    setDocumentMode(true);
    bar->setExpanding(false);
    // Closing the rightmost document must land on its neighbour, not on +.
    bar->setSelectionBehaviorOnRemove(QTabBar::SelectLeftTab);
    bar->setContextMenuPolicy(Qt::CustomContextMenu);

    m_newTabPage = new QWidget(this);
    addTab(m_newTabPage, QString());
    setTabToolTip(0, QStringLiteral("New Document (Ctrl+N)"));
    // The + has no close button, so its label carries both side insets.
    // Document tabs keep theirs on the title and close wrapper instead.
    auto *plus = new QLabel(QStringLiteral("+"), this);
    plus->setObjectName(QStringLiteral("newTabLabel"));
    plus->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *plusWrap = new QWidget(this);
    auto *plusLayout = new QHBoxLayout(plusWrap);
    plusLayout->setSpacing(0);
    plusLayout->setContentsMargins(10, 0, 10, 0);
    plusLayout->addWidget(plus);
    tabBar()->setTabButton(0, QTabBar::LeftSide, plusWrap);

    connect(bar, &DocumentTabBar::newTabRequested, this, &TabWorkspace::newDocument);
    connect(bar, &DocumentTabBar::tabHovered, this, [this](int index) {
        m_hoveredTab = index;
        updateCloseButtons();
    });
    connect(bar, &QTabBar::tabMoved, this, [this] { updateCloseButtons(); });
    connect(bar, &QWidget::customContextMenuRequested, this, &TabWorkspace::showTabMenu);
    m_fileWatcher = new QFileSystemWatcher(this);
    connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        // A program that replaces the file takes a moment to finish. The
        // read happens off the UI thread, and the file is watched again
        // when its text arrives: replacing a file drops it from the watch.
        QTimer::singleShot(100, this, [this, path] { reloadExternal(path); });
    });

    connect(bar, &QTabBar::tabMoved, this, [this](int, int) {
        if (m_adjustingTabs)
            return;
        QList<QWidget *> tools(m_terminals.cbegin(), m_terminals.cend());
        tools.append(QList<QWidget *>(m_tools.cbegin(), m_tools.cend()));
        for (QWidget *page : {static_cast<QWidget *>(m_processes), static_cast<QWidget *>(m_diff)}) {
            if (page != nullptr)
                tools.append(page);
        }
        std::sort(tools.begin(), tools.end(), [this](QWidget *a, QWidget *b) { return indexOf(a) < indexOf(b); });
        m_adjustingTabs = true;
        int want = count() - 1 - int(tools.size());
        for (QWidget *page : std::as_const(tools)) {
            const int have = indexOf(page);
            if (have != want)
                tabBar()->moveTab(have, want);
            ++want;
        }
        m_adjustingTabs = false;
    });

    connect(this, &QTabWidget::currentChanged, this, [this](int index) {
        // Wheel or keyboard navigation can still select +; step back onto
        // the last document. Clicks never select it (see DocumentTabBar).
        if (widget(index) == m_newTabPage && documentCount() > 0) {
            setCurrentIndex(index - 1);
            return;
        }
        emit processesCurrent(widget(index) == m_processes);
        for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it)
            refreshTabTitle(*it);
        updateCloseButtons();
        emit statusChanged();
    });
}

int TabWorkspace::documentCount() const
{
    return m_pages.size();
}

QStringList TabWorkspace::documentPaths() const
{
    QStringList paths;
    for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
        if (!it->file.path().isEmpty())
            paths.append(it->file.path());
    }
    return paths;
}

CodeEditor *TabWorkspace::currentEditor() const
{
    return qobject_cast<CodeEditor *>(currentWidget());
}

HexView *TabWorkspace::currentHexView() const
{
    return qobject_cast<HexView *>(currentWidget());
}

const DocumentFile &TabWorkspace::fileFor(QWidget *page) const
{
    const auto it = m_pages.constFind(page);
    if (it == m_pages.cend()) {
        static const DocumentFile empty;
        return empty;
    }
    return it->file;
}

QString TabWorkspace::titleFor(QWidget *page) const
{
    if (page == m_processes)
        return QStringLiteral("Processes");
    if (page == m_diff)
        return m_diff->content().title;
    if (m_terminals.contains(page) || m_tools.contains(page))
        return tabText(indexOf(page));
    const auto it = m_pages.constFind(page);
    return it == m_pages.cend() ? QString() : it->title;
}

QString TabWorkspace::ownerFor(QWidget *page) const
{
    return ownerLabel(titleFor(page), fileFor(page).path());
}

QWidget *TabWorkspace::pageForPath(const QString &path) const
{
    // An untitled document has no path, and no path names it.
    const QString absolute = absolutePath(path);
    if (absolute.isEmpty())
        return nullptr;
    for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
        if (samePath(it->file.path(), absolute))
            return it.key();
    }
    return nullptr;
}

void TabWorkspace::focusPage(QWidget *page)
{
    setCurrentWidget(page);
    page->setFocus();
}

void TabWorkspace::newDocument()
{
    addEditor(DocumentFile(), QString(), QStringLiteral("Untitled %1").arg(++m_untitledCount));
}

void TabWorkspace::openFile(const QString &path)
{
    openThen(absolutePath(path), QStringLiteral("Open file"), [](QWidget *) {});
}

void TabWorkspace::openThen(const QString &absolute, const QString &task, std::function<void(QWidget *page)> then)
{
    if (QWidget *page = pageForPath(absolute)) {
        focusPage(page);
        then(page);
        return;
    }
    QPointer<TabWorkspace> alive(this);
    m_orchestrator->submit(QStringLiteral("open:%1").arg(absolute), task, QFileInfo(absolute).fileName(), 0,
                           absolute, [alive, absolute, then] {
        DocumentFile file(absolute);
        const QString text = file.load();
        postToUi(alive, [alive, file, text, absolute, then] {
            // The same file may have been opened while this one was read.
            QWidget *page = alive->pageForPath(absolute);
            if (page == nullptr)
                page = alive->addEditor(file, text, file.fileName());
            else
                alive->focusPage(page);
            then(page);
        });
    });
}

void TabWorkspace::retargetPath(const QString &from, const QString &to)
{
    const QString moved = absolutePath(from);
    for (auto it = m_pages.begin(); it != m_pages.end(); ++it) {
        const QString path = absolutePath(it->file.path());
        if (!pathInside(path, moved))
            continue;
        const QString newPath = absolutePath(to) + path.mid(moved.length());
        it->file.setPath(newPath);
        unwatchFile(path);
        watchFile(newPath);
        it->title = it->file.fileName();
        if (auto *editor = qobject_cast<CodeEditor *>(it.key())) {
            editor->setLanguage(m_registry->definitionForPath(newPath));
            editor->setFilePath(newPath);
            applyIndent(editor, newPath);
        }
        setTabToolTip(indexOf(it.key()), newPath);
        refreshTabTitle(it.key());
    }
    emit statusChanged();
}

void TabWorkspace::closeDocumentsAt(const QString &path)
{
    const QString root = absolutePath(path);
    QList<QWidget *> closing;
    for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
        if (pathInside(absolutePath(it->file.path()), root))
            closing.append(it.key());
    }
    for (QWidget *page : closing)
        removePage(page, true);
}

void TabWorkspace::showProcesses()
{
    if (m_processes != nullptr) {
        setCurrentWidget(m_processes);
        return;
    }
    m_processes = new ProcessesPanel(this);
    connect(m_processes, &ProcessesPanel::cancelRequested, this, &TabWorkspace::processCancelRequested);
    connect(m_processes, &ProcessesPanel::reloadRequested, this, &TabWorkspace::processReloadRequested);
    connect(m_processes, &ProcessesPanel::restartServicesRequested, this,
            &TabWorkspace::processServicesRestartRequested);
    insertToolPage(m_processes, QStringLiteral("Processes"));
}

void TabWorkspace::showDiff(const DiffContent &content, const QList<LineChange> &changes)
{
    if (m_diff == nullptr) {
        m_diff = new DiffView(m_registry, m_theme, this);
        connect(m_diff, &DiffView::openRequested, this, &TabWorkspace::openFile);
        m_diff->setContent(content, changes);
        insertToolPage(m_diff, content.title);
    } else {
        m_diff->setContent(content, changes);
        setTabText(indexOf(m_diff), content.title);
        setCurrentWidget(m_diff);
    }
    setTabToolTip(indexOf(m_diff), content.path);
    emit statusChanged();
}

void TabWorkspace::addTerminalPage(TerminalView *view, const QString &title)
{
    m_terminals.insert(view);
    insertToolPage(view, title);
    view->setFocus();
    emit statusChanged();
}

void TabWorkspace::showToolPage(QWidget *page, const QString &title)
{
    if (m_tools.contains(page)) {
        setCurrentWidget(page);
        return;
    }
    m_tools.insert(page);
    insertToolPage(page, title);
    emit statusChanged();
}

void TabWorkspace::setTerminalTitle(TerminalView *view, const QString &title)
{
    if (!m_terminals.contains(view))
        return;
    setTabText(indexOf(view), title);
    emit statusChanged();
}

void TabWorkspace::insertToolPage(QWidget *page, const QString &title)
{
    const int index = count() - 1;
    insertTab(index, page, title);
    auto *close = new QToolButton(this);
    close->setObjectName(QStringLiteral("tabCloseButton"));
    close->setText(QStringLiteral("\u2715"));
    close->setToolTip(QStringLiteral("Close Tab"));
    close->setFocusPolicy(Qt::NoFocus);
    close->setFixedSize(18, 18);
    connect(close, &QToolButton::clicked, this, [this, page] { closeTab(indexOf(page)); });
    tabBar()->setTabButton(index, QTabBar::RightSide, close);
    setCurrentWidget(page);
}

void TabWorkspace::closeProcesses()
{
    if (m_processes == nullptr)
        return;
    const int index = indexOf(m_processes);
    if (index >= 0)
        closeTab(index);
}

CodeEditor *TabWorkspace::createEditor(const DocumentFile &file, const QString &text, const QString &title,
                                        const LanguageDefinition *language)
{
    auto *editor = new CodeEditor(m_registry, this);
    editor->setOrchestrator(m_orchestrator);
    // The page is not registered yet, and setting the text below starts a scan.
    editor->setWorkOwner(ownerLabel(title, file.path()));
    editor->setTheme(m_theme);
    editor->setLanguage(language != nullptr ? language : m_registry->definitionForPath(file.path()));
    editor->setSymbolIndex(m_symbols);
    editor->setFilePath(file.path());
    applyIndent(editor, file.path());
    connect(editor, &CodeEditor::definitionActivated, this, &TabWorkspace::revealDefinition);
    connect(editor, &CodeEditor::definitionRequested, this,
            [this, editor](int line, int column, const SymbolLocation &fallback) {
                emit definitionRequested(editor, line, column, fallback);
            });
    editor->setLineWrapMode(m_wordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    editor->setLineNumbersVisible(m_lineNumbers);
    editor->replaceText(text);
    editor->setSyntaxEnabled(m_syntaxEnabled);
    editor->setCompletionEnabled(m_completion);

    connect(editor, &CodeEditor::syntaxRequested, this, [this, editor] { emit syntaxRequested(editor); });
    connect(editor, &CodeEditor::completionRequested, this,
            [this, editor](const QString &trigger) { emit completionRequested(editor, trigger); });
    connect(editor, &CodeEditor::documentationRequested, this,
            [this, editor](const CompletionItem &item) { emit documentationRequested(editor, item); });
    connect(editor, &CodeEditor::signatureRequested, this, [this, editor] { emit signatureRequested(editor); });
    connect(editor, &CodeEditor::filePathChanged, this, [this, editor] { emit editorRetargeted(editor); });
    connect(editor->document(), &QTextDocument::modificationChanged, this,
            [this, editor] { refreshTabTitle(editor); });
    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [this, editor] {
        if (currentWidget() == editor)
            emit statusChanged();
    });
    emit editorOpened(editor);
    return editor;
}

HexView *TabWorkspace::createHexView(const QByteArray &bytes)
{
    auto *view = new HexView(this);
    view->setTheme(m_theme);
    view->setBytesPerRow(m_bytesPerRow);
    view->setData(bytes);

    connect(view, &HexView::modificationChanged, this, [this, view] { refreshTabTitle(view); });
    connect(view, &HexView::cursorChanged, this, [this, view] {
        if (currentWidget() == view)
            emit statusChanged();
    });
    return view;
}

void TabWorkspace::setSymbolProject(const QString &root, const QStringList &hide)
{
    m_symbolRoot = root;
    m_symbols->setProject(root, hide);
}

void TabWorkspace::setExternalNavigation(bool enabled)
{
    m_symbols->setExternalEnabled(enabled);
}

QList<CodeEditor *> TabWorkspace::editors() const
{
    QList<CodeEditor *> found;
    for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
        if (auto *editor = qobject_cast<CodeEditor *>(it.key()))
            found.append(editor);
    }
    return found;
}

void TabWorkspace::setSyntaxEnabled(bool enabled)
{
    m_syntaxEnabled = enabled;
    for (CodeEditor *editor : editors())
        editor->setSyntaxEnabled(enabled);
}

void TabWorkspace::setCompletionEnabled(bool enabled)
{
    m_completion = enabled;
    for (CodeEditor *editor : editors())
        editor->setCompletionEnabled(enabled);
}

CodeEditor *TabWorkspace::editorFor(quintptr editorId) const
{
    for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
        if (quintptr(it.key()) == editorId)
            return qobject_cast<CodeEditor *>(it.key());
    }
    return nullptr;
}

CodeEditor *TabWorkspace::editorForPath(const QString &path) const
{
    return qobject_cast<CodeEditor *>(pageForPath(path));
}

void TabWorkspace::writeEditor(CodeEditor *editor, const QString &text, SaveDone done)
{
    editor->applyCommandOutput(text);
    writePage(editor, std::move(done));
}

void TabWorkspace::goToDiagnostic(const QString &path, quintptr editorId, int line, int column)
{
    CodeEditor *editor = editorFor(editorId);
    if (!editor)
        editor = editorForPath(path);
    if (!editor)
        return;
    setCurrentWidget(editor);
    editor->goTo(line, column);
    editor->setFocus();
}

void TabWorkspace::openExternal(CodeEditor *editor, const SymbolLocation &target)
{
    const int generation = m_externalGeneration->fetchAndAddOrdered(1) + 1;
    ExternalQuery query;
    query.target = target;
    query.root = m_symbolRoot;
    if (target.kind == ExternalKind::Stylesheet)
        query.text = editor->toPlainText();
    query.cancelled = [latest = m_externalGeneration, generation] { return latest->loadAcquire() != generation; };

    const LanguageRegistry *registry = m_registry;
    QPointer<TabWorkspace> alive(this);
    m_orchestrator->submit(QStringLiteral("external"), QStringLiteral("External lookup"), ownerFor(editor), 0,
                           query.target.path,
                           [alive, query, registry, generation] {
        const SymbolLocation found = findExternal(query, registry);
        if (found.line == 0)
            return;
        postToUi(alive, [alive, found, generation] {
            if (alive->m_externalGeneration->loadAcquire() == generation)
                alive->revealDefinition(found.path, 0, found.line, found.column);
        });
    });
}

void TabWorkspace::setSymbolNavigation(bool enabled)
{
    const bool was = m_symbols->isEnabled();
    m_symbols->setEnabled(enabled);
    if (!enabled || was)
        return;
    for (CodeEditor *editor : editors())
        editor->refreshSymbols();
}

void TabWorkspace::revealDefinition(const QString &path, quintptr editorId, int line, int column)
{
    const QString here = fileFor(currentWidget()).path();
    // Puts the cursor on the definition, and tells the explorer when that
    // is in another file than the one the click came from.
    const auto arrive = [this, here, line, column](QWidget *page) {
        if (auto *editor = qobject_cast<CodeEditor *>(page))
            editor->goTo(line, column);
        page->setFocus();
        const QString target = fileFor(page).path();
        if (!target.isEmpty() && !samePath(target, here))
            emit fileRevealed(target);
    };
    if (CodeEditor *editor = editorFor(editorId)) {
        focusPage(editor);
        arrive(editor);
        return;
    }
    const QString absolute = absolutePath(path);
    if (!absolute.isEmpty())
        openThen(absolute, QStringLiteral("Open definition"), arrive);
}

void TabWorkspace::setIndent(const IndentSettings &indent)
{
    m_indent = indent;
    for (CodeEditor *editor : editors())
        applyIndent(editor, editor->filePath());
}

void TabWorkspace::applyIndent(CodeEditor *editor, const QString &path)
{
    const QString name = path.isEmpty() ? QString() : QFileInfo(path).fileName();
    const IndentRule rule = indentForFileName(m_indent, name);
    editor->setIndent(rule.spaces, rule.size, rule.keep);
}

void TabWorkspace::watchFile(const QString &path)
{
    if (!path.isEmpty())
        m_fileWatcher->addPath(absolutePath(path));
}

void TabWorkspace::unwatchFile(const QString &path)
{
    // Another tab can still be showing the file.
    if (path.isEmpty() || pageForPath(path) != nullptr)
        return;
    m_fileWatcher->removePath(absolutePath(path));
}

void TabWorkspace::forgetCommandPage(QWidget *page)
{
    for (auto it = m_commandEditors.begin(); it != m_commandEditors.end();) {
        if (it.value() == page)
            it = m_commandEditors.erase(it);
        else
            ++it;
    }
}

void TabWorkspace::rememberCommandEditor(const QString &name)
{
    CodeEditor *editor = currentEditor();
    if (editor)
        m_commandEditors.insert(name, editor);
    else
        m_commandEditors.remove(name);
}

void TabWorkspace::applyCommandOutput(const QString &name, const QString &text)
{
    QWidget *page = m_commandEditors.value(name);
    if (!m_pages.contains(page))
        return;
    auto *editor = qobject_cast<CodeEditor *>(page);
    if (!editor)
        return;
    editor->applyCommandOutput(text);
    if (currentWidget() == page)
        emit statusChanged();
}

bool TabWorkspace::acceptExternalReload(QWidget *page, const QString &path, const QDateTime &modified)
{
    if (m_declinedReload.contains(path) && m_declinedReload.value(path) == modified)
        return false;

    setCurrentIndex(indexOf(page));
    m_reloadPrompt.insert(path);
    const auto choice = QMessageBox::question(
        this, QCoreApplication::applicationName(),
        QStringLiteral("%1 has changed on disk. Reload the file and discard your unsaved edits?")
            .arg(m_pages[page].title),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    m_reloadPrompt.remove(path);
    if (choice != QMessageBox::Yes) {
        m_declinedReload.insert(path, modified);
        return false;
    }
    m_declinedReload.remove(path);
    return true;
}

void TabWorkspace::reloadExternal(const QString &path)
{
    const QString clean = absolutePath(path);
    if (m_reloadPrompt.contains(clean))
        return;

    QWidget *page = pageForPath(clean);
    if (page == nullptr)
        return;
    const DocumentFile file = m_pages[page].file;
    const QString title = m_pages[page].title;

    const bool hex = qobject_cast<HexView *>(page) != nullptr;
    QPointer<TabWorkspace> alive(this);
    QPointer<QWidget> alivePage(page);
    m_orchestrator->submit(QStringLiteral("reload:%1").arg(clean), QStringLiteral("Reload"), title, 0, clean,
                           [alive, alivePage, file, clean, hex] {
        const QFileInfo info(clean);
        if (!info.exists())
            return;
        const QDateTime modified = info.lastModified();
        DocumentFile probe = file;
        QString text;
        QByteArray bytes;
        if (hex)
            bytes = probe.loadBytes();
        else
            text = probe.load();
        postToUi(alive, [alive, alivePage, probe, clean, hex, text, bytes, modified] {
            if (!alivePage.isNull())
                alive->applyExternalReload(alivePage, probe, clean, hex, text, bytes, modified);
        });
    });
}

void TabWorkspace::applyExternalReload(QWidget *page, const DocumentFile &loaded, const QString &clean, bool hex,
                                       const QString &text, const QByteArray &bytes, const QDateTime &modified)
{
    // The tab may have been closed, or saved under another name, while the
    // file was read.
    if (!m_pages.contains(page) || !samePath(m_pages[page].file.path(), clean))
        return;
    m_fileWatcher->addPath(clean);
    if (m_reloadPrompt.contains(clean))
        return;
    // The editor's own save. Text typed since then is not a conflict with
    // the file; it is simply not saved yet.
    const Page &entry = m_pages[page];
    if (entry.wrote && entry.written == (hex ? qHash(bytes) : qHash(text)))
        return;

    if (hex) {
        auto *view = static_cast<HexView *>(page);
        if (bytes == view->data())
            return;
        if (isPageModified(page) && !acceptExternalReload(page, clean, modified))
            return;
        m_pages[page].file = loaded;
        const qint64 position = view->cursorOffset();
        view->setData(bytes);
        view->setCursorOffset(qMin(position, qint64(bytes.size())));
    } else {
        auto *editor = static_cast<CodeEditor *>(page);
        if (text == editor->toPlainText())
            return;
        if (isPageModified(page) && !acceptExternalReload(page, clean, modified))
            return;
        m_pages[page].file = loaded;
        const int position = editor->textCursor().position();
        editor->replaceText(text);
        QTextCursor cursor = editor->textCursor();
        const int end = qMax(0, int(editor->document()->characterCount()) - 1);
        cursor.setPosition(qMin(position, end));
        editor->setTextCursor(cursor);
    }
    refreshTabTitle(page);
    if (currentWidget() == page)
        emit statusChanged();
}

void TabWorkspace::insertPage(int index, QWidget *page, const DocumentFile &file,
                              const QString &title)
{
    // Registered before insertTab so the currentChanged handlers that fire
    // during insertion can already resolve the page.
    m_pages.insert(page, {file, title});
    insertTab(index, page, title);
    installTabChrome(page);
    setTabToolTip(index, file.path());
    watchFile(file.path());
    setCurrentIndex(index);
    page->setFocus();
    for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it)
        refreshTabTitle(*it);
    updateCloseButtons();
}

CodeEditor *TabWorkspace::addEditor(const DocumentFile &file, const QString &text,
                                    const QString &title, const LanguageDefinition *language)
{
    CodeEditor *editor = createEditor(file, text, title, language);
    insertPage(documentCount(), editor, file, title);
    return editor;
}

namespace {

// The size hint stays the full name, so the tab still asks for that width.
// The paint is the name cut with an ellipsis once the tab is narrower.
class TabTitle : public QLabel
{
public:
    explicit TabTitle(const QString &text, QWidget *parent)
        : QLabel(parent)
        , m_full(text)
    {
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        QLabel::setText(text);
    }

    void setFullText(const QString &text)
    {
        if (m_full == text)
            return;
        m_full = text;
        updateGeometry();
        elide();
    }

    QSize sizeHint() const override
    {
        const QFontMetrics metrics(font());
        return QSize(metrics.horizontalAdvance(m_full), metrics.height());
    }

    QSize minimumSizeHint() const override
    {
        const QFontMetrics metrics(font());
        return QSize(metrics.horizontalAdvance(QStringLiteral("\u2026")), metrics.height());
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        elide();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            elide();
    }

private:
    void elide()
    {
        const int width = contentsRect().width();
        const QString shown = width > 0
                                  ? QFontMetrics(font()).elidedText(m_full, Qt::ElideRight, width)
                                  : m_full;
        if (text() != shown)
            QLabel::setText(shown);
    }

    QString m_full;
};

} // namespace

void TabWorkspace::installTabChrome(QWidget *page)
{
    const int index = indexOf(page);
    Page &entry = m_pages[page];

    auto *icon = new QLabel(this);
    icon->setFixedSize(16, 16);
    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    entry.iconLabel = icon;

    // The bar draws one font for every tab, so the title is its own label
    // and can be muted or italic on its own. The bar's text is cleared so
    // the name is not drawn twice. The label keeps the full name as its
    // size hint and draws an ellipsis when the tab is narrower.
    auto *title = new TabTitle(entry.title, this);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    entry.titleLabel = title;
    setTabText(index, QString());
    // Horizontal insets live here. The tab stylesheet's own padding would
    // sit outside these buttons and stack with them.
    auto *titleWrap = new QWidget(this);
    // Clicks belong to the tab bar, and to the close button when the title
    // is fitted across the same pixels.
    titleWrap->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *titleLayout = new QHBoxLayout(titleWrap);
    titleLayout->setSpacing(4);
    titleLayout->setContentsMargins(10, 0, 8, 0);
    titleLayout->addWidget(icon);
    titleLayout->addWidget(title);
    tabBar()->setTabButton(index, QTabBar::LeftSide, titleWrap);

    auto *close = new QToolButton(this);
    close->setObjectName(QStringLiteral("tabCloseButton"));
    close->setText(QStringLiteral("\u2715"));
    close->setToolTip(QStringLiteral("Close Tab"));
    close->setFocusPolicy(Qt::NoFocus);
    close->setFixedSize(18, 18);
    entry.closeButton = close;

    // The wrapper keeps its width while the button is hidden, so hovering
    // a tab does not resize it. The right margin is the room past the button.
    auto *wrapper = new QWidget(this);
    wrapper->setFixedWidth(26);
    auto *layout = new QHBoxLayout(wrapper);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 8, 0);
    layout->addWidget(close);
    tabBar()->setTabButton(index, QTabBar::RightSide, wrapper);

    connect(close, &QToolButton::clicked, this, [this, wrapper] {
        for (int i = 0; i < count(); ++i) {
            if (tabBar()->tabButton(i, QTabBar::RightSide) == wrapper) {
                emit tabCloseRequested(i);
                return;
            }
        }
    });

    refreshTabTitle(page);
    updateCloseButtons();
}

void TabWorkspace::writePage(QWidget *page, SaveDone done)
{
    Write write;
    write.page = page;
    write.file = m_pages[page].file;
    if (auto *editor = qobject_cast<CodeEditor *>(page)) {
        write.text = editor->toPlainText();
        write.revision = editor->documentRevision();
    } else {
        write.hex = true;
        write.bytes = static_cast<HexView *>(page)->data();
    }
    if (done)
        write.done.append(std::move(done));

    const QString key = absolutePath(write.file.path()).toLower();
    if (!m_writing.contains(key)) {
        startWrite(key, write);
        return;
    }
    // A write of this file is in flight. This one waits for it, and takes
    // the place of an older one still waiting: only the newest text needs
    // to reach the disk, and whoever waited on the older one is answered
    // with this one.
    const auto waiting = m_queuedWrites.constFind(key);
    if (waiting != m_queuedWrites.cend())
        write.done = waiting->done + write.done;
    m_queuedWrites.insert(key, write);
}

void TabWorkspace::startWrite(const QString &key, const Write &write)
{
    m_writing.insert(key);
    const QString path = write.file.path();
    QPointer<TabWorkspace> alive(this);
    m_orchestrator->submit(QStringLiteral("save:%1").arg(path), QStringLiteral("Save"), QFileInfo(path).fileName(), 0,
                           path, [alive, key, write] {
        const bool written = write.hex ? write.file.saveBytes(write.bytes) : write.file.save(write.text);
        postToUi(alive, [alive, key, write, written] { alive->finishWrite(key, write, written); });
    });
}

void TabWorkspace::finishWrite(const QString &key, const Write &write, bool written)
{
    m_writing.remove(key);
    const QString path = write.file.path();
    QWidget *page = write.page;
    // The tab may have closed, or been saved under another name, while the
    // file was written.
    const bool shown = page != nullptr && m_pages.contains(page) && samePath(m_pages[page].file.path(), path);
    if (written && shown) {
        // A file that did not exist until now could not be watched before.
        m_fileWatcher->addPath(absolutePath(path));
        Page &entry = m_pages[page];
        entry.wrote = true;
        entry.written = write.hex ? qHash(write.bytes) : qHash(write.text);
        // Text typed while the file was written is not in the file, so the
        // tab stays modified. It stays modified after a failed write too:
        // closing it still asks, and the session snapshot carries the text.
        const bool unchanged = write.hex ? static_cast<HexView *>(page)->data() == write.bytes
                                         : static_cast<CodeEditor *>(page)->documentRevision() == write.revision;
        if (unchanged)
            setPageModified(page, false);
    }
    if (written)
        emit fileSaved(QFileInfo(path).absolutePath());
    else
        emit saveFailed(path);
    for (const SaveDone &done : write.done)
        done(written);

    if (m_queuedWrites.contains(key))
        startWrite(key, m_queuedWrites.take(key));
    else if (m_writing.isEmpty())
        emit writesFinished();
}

void TabWorkspace::saveCurrent()
{
    QWidget *page = currentWidget();
    if (!isToolPage(page) && page != m_newTabPage)
        saveCurrentPage({});
}

bool TabWorkspace::saveCurrentPage(SaveDone done)
{
    QWidget *page = currentWidget();
    const QString path = m_pages[page].file.path();
    if (path.isEmpty())
        return saveCurrentAs(m_saveDirectory, std::move(done));
    m_saveDirectory = QFileInfo(path).absolutePath();
    writePage(page, std::move(done));
    return true;
}

bool TabWorkspace::saveCurrentAs(const QString &directory, SaveDone done)
{
    QWidget *page = currentWidget();
    if (isToolPage(page) || page == m_newTabPage)
        return false;
    const QString existing = m_pages[page].file.path();
    QString suggested = existing;
    if (!directory.isEmpty()) {
        const QString name = existing.isEmpty() ? m_pages[page].title : QFileInfo(existing).fileName();
        suggested = QDir(directory).filePath(name);
    }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save As"), suggested);
    if (path.isEmpty())
        return false;
    saveCurrentTo(path, std::move(done));
    return true;
}

void TabWorkspace::saveCurrentTo(const QString &path, SaveDone done)
{
    QWidget *page = currentWidget();
    Page &entry = m_pages[page];
    const QString previous = entry.file.path();
    entry.file.setPath(path);
    unwatchFile(previous);
    entry.title = entry.file.fileName();
    if (auto *editor = qobject_cast<CodeEditor *>(page)) {
        editor->setLanguage(m_registry->definitionForPath(path));
        editor->setFilePath(path);
        applyIndent(editor, path);
    }
    setTabToolTip(indexOf(page), path);
    refreshTabTitle(page);
    m_saveDirectory = QFileInfo(path).absolutePath();
    writePage(page, std::move(done));
    emit statusChanged();
}

TabWorkspace::CloseResult TabWorkspace::closeTab(int index, bool keepOne)
{
    QWidget *page = widget(index);
    if (!isToolPage(page) && isPageModified(page)) {
        setCurrentIndex(index);
        const auto choice = QMessageBox::question(
            this, QCoreApplication::applicationName(),
            QStringLiteral("Save changes to %1?").arg(m_pages[page].title),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        if (choice == QMessageBox::Cancel)
            return CloseResult::Kept;
        if (choice == QMessageBox::Save) {
            // The tab goes once the file holds its text. A write that fails,
            // or text typed while it ran, leaves the tab where it is.
            QPointer<QWidget> alive(page);
            const bool saving = saveCurrentPage([this, alive, keepOne](bool written) {
                if (written && !alive.isNull() && m_pages.contains(alive) && !isPageModified(alive))
                    removePage(alive, keepOne);
            });
            return saving ? CloseResult::Saving : CloseResult::Kept;
        }
    }
    removePage(page, keepOne);
    return CloseResult::Closed;
}

TabWorkspace::CloseResult TabWorkspace::closeAllDocuments()
{
    CloseResult result = CloseResult::Closed;
    for (int index = documentCount() - 1; index >= 0; --index) {
        const CloseResult closed = closeTab(index);
        if (closed == CloseResult::Kept)
            return CloseResult::Kept;
        if (closed == CloseResult::Saving)
            result = CloseResult::Saving;
    }
    return result;
}

void TabWorkspace::removePage(QWidget *page, bool keepOne)
{
    removeTab(indexOf(page));
    if (page == m_processes) {
        m_processes = nullptr;
        emit processesCurrent(false);
    } else if (page == m_diff) {
        m_diff = nullptr;
    } else if (m_terminals.remove(page)) {
        emit terminalClosed(static_cast<TerminalView *>(page));
    } else if (m_tools.remove(page)) {
        // Nothing else knows the page.
    } else {
        const QString closed = m_pages[page].file.path();
        if (auto *editor = qobject_cast<CodeEditor *>(page)) {
            editor->setSyntaxEnabled(false);
            emit editorClosed(quintptr(editor));
        }
        m_pages.remove(page);
        forgetCommandPage(page);
        if (m_pages.isEmpty())
            m_untitledCount = 0;
        unwatchFile(closed);
        orderPinnedTabs();
        // Closing a tab that is not in front does not change the current
        // page, and the explorer still needs the shorter list of open files.
        emit statusChanged();
    }
    page->deleteLater();
    if (keepOne && documentCount() == 0)
        newDocument();
}

void TabWorkspace::setCurrentHexMode(bool hex)
{
    QWidget *page = currentWidget();
    if (isToolPage(page) || page == m_newTabPage)
        return;
    DocumentFile file = m_pages[page].file;
    if (!hex) {
        const QString text = file.decode(static_cast<HexView *>(page)->data());
        replacePage(page, createEditor(file, text, m_pages[page].title), file);
        return;
    }
    // An edited or untitled buffer is shown as the bytes Save would write.
    auto *editor = static_cast<CodeEditor *>(page);
    if (isPageModified(page) || file.path().isEmpty()) {
        replacePage(page, createHexView(file.encode(editor->toPlainText())), file);
        return;
    }
    // A clean file is shown as the bytes it holds, read off the UI thread.
    QPointer<TabWorkspace> alive(this);
    QPointer<QWidget> alivePage(page);
    m_orchestrator->submit(QStringLiteral("hex:%1").arg(file.path()), QStringLiteral("Read bytes"), ownerFor(page), 0,
                           file.path(), [alive, alivePage, file] {
        const QByteArray bytes = file.loadBytes();
        postToUi(alive, [alive, alivePage, bytes] {
            // The tab may have closed, or been edited, while the file was read.
            if (alivePage.isNull() || !alive->m_pages.contains(alivePage))
                return;
            const DocumentFile current = alive->m_pages[alivePage].file;
            auto *editor = static_cast<CodeEditor *>(alivePage.data());
            const QByteArray shown = isPageModified(alivePage) ? current.encode(editor->toPlainText()) : bytes;
            alive->replacePage(alivePage, alive->createHexView(shown), current);
        });
    });
}

void TabWorkspace::replacePage(QWidget *page, QWidget *replacement, const DocumentFile &file)
{
    const int index = indexOf(page);
    QWidget *front = currentWidget();
    const bool modified = isPageModified(page);
    const Page entry = m_pages.take(page);
    forgetCommandPage(page);
    if (auto *editor = qobject_cast<CodeEditor *>(page)) {
        editor->setSyntaxEnabled(false);
        emit editorClosed(quintptr(editor));
    }
    removeTab(index);
    page->deleteLater();
    insertPage(index, replacement, file, entry.title);
    m_pages[replacement].pinned = entry.pinned;
    refreshTabTitle(replacement);
    orderPinnedTabs();
    setPageModified(replacement, modified);
    // Another tab may have come to the front while the bytes were read.
    if (front != page)
        setCurrentWidget(front);
}

Session TabWorkspace::captureSession() const
{
    Session session;
    session.activeIndex = currentIndex();
    for (int i = 0; i < documentCount(); ++i) {
        QWidget *page = widget(i);
        const Page &entry = *m_pages.constFind(page);
        SessionTab tab;
        tab.path = entry.file.path();
        tab.title = entry.title;
        tab.pinned = entry.pinned;
        tab.modified = isPageModified(page);
        if (auto *editor = qobject_cast<CodeEditor *>(page)) {
            tab.language = editor->language()->name;
            if (tab.modified)
                tab.text = editor->toPlainText();
            tab.cursorPosition = editor->textCursor().position();
        } else {
            auto *view = static_cast<HexView *>(page);
            tab.hex = true;
            if (tab.modified)
                tab.bytes = view->data();
            tab.cursorPosition = int(view->cursorOffset());
        }
        session.tabs.append(tab);
    }
    return session;
}

void TabWorkspace::restoreSession(const Session &session)
{
    if (session.tabs.isEmpty()) {
        emit sessionRestored();
        return;
    }

    struct Batch {
        int remaining = 0;
        int activeIndex = 0;
        QList<SessionTab> tabs;
        QList<DocumentFile> files;
        QStringList texts;
        QList<QByteArray> bytes;
    };
    auto batch = QSharedPointer<Batch>::create();
    batch->activeIndex = session.activeIndex;
    batch->remaining = session.tabs.size();
    batch->tabs = session.tabs;
    for (int i = 0; i < session.tabs.size(); ++i) {
        batch->files.append(DocumentFile());
        batch->texts.append(QString());
        batch->bytes.append(QByteArray());
    }

    for (int i = 0; i < session.tabs.size(); ++i) {
        const SessionTab tab = session.tabs.at(i);
        QPointer<TabWorkspace> alive(this);
        m_orchestrator->submit(QStringLiteral("session:%1").arg(i), QStringLiteral("Restore"),
                               ownerLabel(tab.title, tab.path), 0, tab.path.isEmpty() ? tab.title : tab.path,
                               [alive, batch, i, tab] {
            DocumentFile file(tab.path);
            QString text;
            QByteArray bytes;
            if (tab.hex) {
                bytes = tab.modified || tab.path.isEmpty() ? tab.bytes : file.loadBytes();
            } else if (tab.path.isEmpty()) {
                text = tab.text;
            } else {
                // load() records encoding and line endings. A modified tab
                // keeps the persisted buffer instead of the disk text.
                const QString disk = file.load();
                text = tab.modified ? tab.text : disk;
            }
            postToUi(alive, [alive, batch, i, file, text, bytes] {
                batch->files[i] = file;
                batch->texts[i] = text;
                batch->bytes[i] = bytes;
                if (--batch->remaining > 0)
                    return;
                alive->applyRestoredSession(batch->tabs, batch->files, batch->texts, batch->bytes,
                                            batch->activeIndex);
            });
        });
    }
}

void TabWorkspace::applyRestoredSession(const QList<SessionTab> &tabs, const QList<DocumentFile> &files,
                                        const QStringList &texts, const QList<QByteArray> &bytes,
                                        int activeIndex)
{
    QWidget *activePage = nullptr;
    // Inserting each page would otherwise reload project commands and
    // refresh the status bar once per tab.
    blockSignals(true);
    for (int i = 0; i < tabs.size(); ++i) {
        const SessionTab &tab = tabs.at(i);
        const DocumentFile &file = files.at(i);
        if (tab.hex) {
            HexView *view = createHexView(bytes.at(i));
            insertPage(documentCount(), view, file, tab.title);
            m_pages[view].pinned = tab.pinned;
            view->setModified(tab.modified);
            view->setCursorOffset(tab.cursorPosition);
            if (i == activeIndex)
                activePage = view;
        } else {
            const LanguageDefinition *language = tab.language.isEmpty()
                                                     ? nullptr
                                                     : m_registry->definitionForName(tab.language);
            CodeEditor *editor = addEditor(file, texts.at(i), tab.title, language);
            editor->document()->setModified(tab.modified);
            QTextCursor cursor = editor->textCursor();
            cursor.setPosition(qMin(tab.cursorPosition, int(editor->document()->characterCount()) - 1));
            editor->setTextCursor(cursor);
            m_pages[editor].pinned = tab.pinned;
            if (i == activeIndex)
                activePage = editor;
        }
        if (tab.path.isEmpty())
            m_untitledCount = qMax(m_untitledCount, tab.title.section(QLatin1Char(' '), -1).toInt());
    }
    orderPinnedTabs();
    blockSignals(false);
    if (activePage != nullptr)
        setCurrentWidget(activePage);
    emit statusChanged();
    emit sessionRestored();
}

void TabWorkspace::setTheme(const Theme *theme)
{
    m_theme = theme;
    for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it) {
        if (auto *editor = qobject_cast<CodeEditor *>(*it))
            editor->setTheme(theme);
        else
            static_cast<HexView *>(*it)->setTheme(theme);
    }
    if (m_diff != nullptr)
        m_diff->setTheme(theme);
}

void TabWorkspace::setFileIcon(FileIcon iconFor)
{
    m_iconFor = std::move(iconFor);
    for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it)
        refreshTabTitle(*it);
}

void TabWorkspace::setTabColors(const QColor &active, const QColor &inactive,
                                const QColor &separator, const QColor &scrollButton)
{
    m_activeTitle = active;
    m_inactiveTitle = inactive;
    auto *bar = static_cast<DocumentTabBar *>(tabBar());
    bar->setSeparatorColor(separator);
    bar->setScrollButtonColor(scrollButton);
    for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it)
        refreshTabTitle(*it);
}

void TabWorkspace::setCurrentLanguage(const LanguageDefinition *definition)
{
    currentEditor()->setLanguage(definition);
    emit statusChanged();
}

void TabWorkspace::setBytesPerRow(int count)
{
    m_bytesPerRow = qBound(1, count, 64);
    for (auto it = m_pages.keyBegin(); it != m_pages.keyEnd(); ++it) {
        if (auto *view = qobject_cast<HexView *>(*it))
            view->setBytesPerRow(m_bytesPerRow);
    }
}

void TabWorkspace::setWordWrap(bool wrap)
{
    m_wordWrap = wrap;
    for (CodeEditor *editor : editors())
        editor->setLineWrapMode(wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

void TabWorkspace::setLineNumbersVisible(bool visible)
{
    m_lineNumbers = visible;
    for (CodeEditor *editor : editors())
        editor->setLineNumbersVisible(visible);
}

void TabWorkspace::refreshTabTitle(QWidget *page)
{
    if (isToolPage(page) || !m_pages.contains(page))
        return;
    Page &entry = m_pages[page];
    if (entry.titleLabel == nullptr)
        return;
    QFont font = tabBar()->font();
    font.setItalic(isPageModified(page));
    entry.titleLabel->setFont(font);
    const QString title = entry.pinned ? QStringLiteral("\u25C6 ") + entry.title : entry.title;
    static_cast<TabTitle *>(entry.titleLabel)->setFullText(title);
    const QColor color = page == currentWidget() ? m_activeTitle : m_inactiveTitle;
    if (color.isValid()) {
        entry.titleLabel->setStyleSheet(
            QStringLiteral("color: %1; background: transparent;").arg(color.name()));
    }
    if (entry.iconLabel != nullptr && m_iconFor) {
        const QString name = entry.file.path().isEmpty() ? QStringLiteral("untitled")
                                                         : QFileInfo(entry.file.path()).fileName();
        const QPixmap pixmap = m_iconFor(name).pixmap(QSize(16, 16), entry.iconLabel->devicePixelRatioF());
        entry.iconLabel->setPixmap(pixmap);
    }
    if (auto *editor = qobject_cast<CodeEditor *>(page))
        editor->setWorkOwner(ownerFor(editor));
}

void TabWorkspace::updateCloseButtons()
{
    for (int i = 0; i < documentCount(); ++i) {
        QToolButton *close = m_pages.value(widget(i)).closeButton;
        if (close == nullptr)
            continue;
        close->setVisible(i == currentIndex() || i == m_hoveredTab);
    }
}

void TabWorkspace::showTabMenu(const QPoint &pos)
{
    const int index = tabBar()->tabAt(pos);
    if (index < 0 || widget(index) == m_newTabPage)
        return;
    if (isToolPage(widget(index))) {
        QMenu menu(this);
        if (m_terminals.contains(widget(index))) {
            auto *view = static_cast<TerminalView *>(widget(index));
            menu.addAction(QStringLiteral("Move to Panel"), this, [this, view] {
                m_terminals.remove(view);
                removeTab(indexOf(view));
                emit terminalDockRequested(view);
            });
            menu.addAction(QStringLiteral("Rename…"), this, [this, view] {
                bool accepted = false;
                const QString name = QInputDialog::getText(this, QStringLiteral("Rename Terminal"),
                                                           QStringLiteral("Name:"), QLineEdit::Normal,
                                                           tabText(indexOf(view)), &accepted);
                if (accepted)
                    emit terminalRenamed(view, name.trimmed());
            });
            menu.addSeparator();
        }
        menu.addAction(QStringLiteral("Close"), this, [this, index] { closeTabKeepingOne(index); });
        menu.exec(tabBar()->mapToGlobal(pos));
        return;
    }
    const bool pinned = m_pages[widget(index)].pinned;
    const QString path = m_pages[widget(index)].file.path();
    QMenu menu(this);
    menu.addAction(pinned ? QStringLiteral("Unpin") : QStringLiteral("Pin"), this, [this, index, pinned] {
        setPinned(index, !pinned);
    });
    menu.addAction(QStringLiteral("Open in New Window"), this, [this, path] { emit newWindowRequested(path); })
        ->setEnabled(!path.isEmpty());
    menu.addSeparator();
    menu.addAction(QStringLiteral("Close"), this, [this, index] { closeTabKeepingOne(index); });
    menu.addAction(QStringLiteral("Close Others"), this, [this, index] { closeUnpinned(index, true, false); });
    menu.addAction(QStringLiteral("Close to the Right"), this,
                   [this, index] { closeUnpinned(index, false, true); });
    menu.addAction(QStringLiteral("Close All"), this, [this] { closeUnpinned(-1, false, false); });
    menu.exec(tabBar()->mapToGlobal(pos));
}

void TabWorkspace::setPinned(int index, bool pinned)
{
    QWidget *page = widget(index);
    if (page == m_newTabPage || m_pages[page].pinned == pinned)
        return;
    m_pages[page].pinned = pinned;
    orderPinnedTabs();
}

void TabWorkspace::orderPinnedTabs()
{
    QList<QWidget *> ordered;
    int pins = 0;
    for (int i = 0; i < documentCount(); ++i) {
        QWidget *page = widget(i);
        if (m_pages[page].pinned) {
            ordered.insert(pins, page);
            ++pins;
        } else {
            ordered.append(page);
        }
    }
    for (int index = 0; index < ordered.size(); ++index) {
        const int current = indexOf(ordered.at(index));
        if (current != index)
            tabBar()->moveTab(current, index);
    }
    static_cast<DocumentTabBar *>(tabBar())->setPinnedCount(pins);
    for (QWidget *page : ordered)
        refreshTabTitle(page);
}

void TabWorkspace::closeUnpinned(int clicked, bool others, bool toTheRight)
{
    for (int i = documentCount() - 1; i >= 0; --i) {
        if (m_pages[widget(i)].pinned)
            continue;
        if (others && i == clicked)
            continue;
        if (toTheRight && i <= clicked)
            continue;
        if (closeTab(i, true) == CloseResult::Kept)
            return;
    }
}
