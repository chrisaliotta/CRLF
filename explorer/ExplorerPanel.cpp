#include "explorer/ExplorerPanel.h"

#include "explorer/ExplorerModel.h"
#include "io/FileOperations.h"
#include "io/NamePattern.h"
#include "io/PathCompare.h"
#include "io/WslPath.h"

#include <QCoreApplication>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QAbstractItemDelegate>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QRegularExpression>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kPollIntervalMs = 3000;

QString directoryName(const QString &path)
{
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

// The parent of a drive root or a distro share is the path itself, so the
// parent button can decide from the string without stating the share.
QString parentDirectory(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    const int slash = clean.lastIndexOf(QLatin1Char('/'));
    if (slash <= 0)
        return clean;
    QString parent = clean.left(slash);
    if (parent.size() == 2 && parent.at(1) == QLatin1Char(':'))
        parent += QLatin1Char('/');
    return parent;
}

bool canScopeUp(const QString &path)
{
    if (WslPath::isDistroRoot(path))
        return false;
    return parentDirectory(path).compare(QDir::cleanPath(path), Qt::CaseInsensitive) != 0;
}

bool containsPath(const QStringList &paths, const QString &path)
{
    return std::any_of(paths.cbegin(), paths.cend(),
                       [&path](const QString &item) { return samePath(item, path); });
}

// A file inside a chosen folder is carried by that folder.
QStringList outermostPaths(const QStringList &paths)
{
    QStringList kept;
    for (const QString &path : paths) {
        const bool nested = std::any_of(paths.cbegin(), paths.cend(), [&path](const QString &other) {
            return !samePath(path, other) && pathInside(path, other);
        });
        if (!nested)
            kept.append(path);
    }
    return kept;
}

} // namespace

// Draws a cut or in-progress drag row faded so the two states read at a glance.
// A name is muted, an open tab's color, the file in front, or the color of
// the folders that contain that file. A git letter or folder dot is drawn
// at the right in its own color.
class ExplorerDelegate : public QStyledItemDelegate
{
public:
    explicit ExplorerDelegate(ExplorerPanel *panel, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_panel(panel)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const QString path = index.data(ExplorerModel::FilePathRole).toString();
        const bool dragging = containsPath(m_panel->m_dragPaths, path);
        const bool cut = m_panel->m_clipboardCut && containsPath(m_panel->m_clipboardPaths, path);
        const auto badge = m_panel->m_gitBadges.constFind(path.toLower());
        const bool marked = !path.isEmpty() && badge != m_panel->m_gitBadges.cend();
        QColor name = m_panel->m_nameColor;
        if (!path.isEmpty()) {
            if (!m_panel->m_activePath.isEmpty() && samePath(path, m_panel->m_activePath))
                name = m_panel->m_activeColor;
            else if (m_panel->m_openPaths.contains(path.toLower()))
                name = m_panel->m_openColor;
            else if (!m_panel->m_activePath.isEmpty() && pathInside(m_panel->m_activePath, path))
                name = m_panel->m_pathColor;
        }
        QStyleOptionViewItem styled(option);
        if (name.isValid()) {
            styled.palette.setColor(QPalette::Text, name);
            styled.palette.setColor(QPalette::HighlightedText, name);
        }
        painter->save();
        if (dragging || cut)
            painter->setOpacity(dragging ? 0.35 : 0.45);
        QStyledItemDelegate::paint(painter, styled, index);
        if (marked) {
            painter->setPen(m_panel->m_gitColors[int(badge->tone)]);
            painter->drawText(option.rect.adjusted(0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter,
                              QString(badge->letter));
        }
        painter->restore();
    }

private:
    ExplorerPanel *m_panel;
};

// Internal drag of the selection onto a folder. The base drop would move
// immediately; this asks first and expands a hovered folder while the drag
// is held over it.
class ExplorerTree : public QTreeView
{
public:
    explicit ExplorerTree(ExplorerPanel *panel)
        : QTreeView(panel)
        , m_panel(panel)
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        // A click here takes the keyboard. A click in the editor gives it back.
        setFocusPolicy(Qt::ClickFocus);
        // Hovering a collapsed folder with a dragged row opens it.
        setAutoExpandDelay(600);
        setViewportMargins(12, 0, 0, 0);
        setIconSize(QSize(16, 16));
    }

    // The file-icon style sheet polishes the view and clears viewport margins.
    bool event(QEvent *event) override
    {
        const bool handled = QTreeView::event(event);
        if (event->type() == QEvent::Polish)
            setViewportMargins(12, 0, 0, 0);
        return handled;
    }

protected:
    void startDrag(Qt::DropActions supportedActions) override
    {
        const QModelIndexList indexes = selectedIndexes();
        if (indexes.isEmpty())
            return;
        QMimeData *mime = model()->mimeData(indexes);
        if (mime == nullptr)
            return;

        const QModelIndex index = indexes.first();
        const QRect rect = visualRect(index);
        QPixmap shot = viewport()->grab(rect);
        QPixmap ghost(shot.size());
        ghost.setDevicePixelRatio(shot.devicePixelRatio());
        ghost.fill(Qt::transparent);
        QPainter painter(&ghost);
        painter.setOpacity(0.6);
        painter.drawPixmap(0, 0, shot);
        painter.end();

        auto *drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->setPixmap(ghost);
        const QPoint hotspot = viewport()->mapFromGlobal(QCursor::pos()) - rect.topLeft();
        drag->setHotSpot(QPoint(qBound(0, hotspot.x(), rect.width()),
                                qBound(0, hotspot.y(), rect.height())));

        m_panel->m_dragPaths.clear();
        const QList<QUrl> urls = mime->urls();
        for (const QUrl &url : urls)
            m_panel->m_dragPaths.append(QDir::cleanPath(url.toLocalFile()));
        viewport()->update();
        drag->exec(supportedActions, Qt::MoveAction);
        m_panel->m_dragPaths.clear();
        viewport()->update();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Delete) {
            m_panel->deletePaths(m_panel->selectedPaths());
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            m_panel->activateCurrent();
            return;
        }
        // Edit > Cut, Copy, and Paste take these while they are enabled.
        // A hex tab disables them, and the keys still belong to the tree.
        if (event->modifiers() == Qt::ControlModifier) {
            if (event->key() == Qt::Key_X) {
                m_panel->cutSelection();
                return;
            }
            if (event->key() == Qt::Key_C) {
                m_panel->copySelection();
                return;
            }
            if (event->key() == Qt::Key_V) {
                m_panel->pasteSelection();
                return;
            }
        }
        QTreeView::keyPressEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->source() == this)
            QTreeView::dragEnterEvent(event);
        else
            event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (event->source() != this) {
            event->ignore();
            return;
        }
        QTreeView::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event->source() != this || !event->mimeData()->hasUrls()) {
            event->ignore();
            return;
        }
        QStringList dropped;
        const QList<QUrl> urls = event->mimeData()->urls();
        for (const QUrl &url : urls) {
            const QString path = QDir::cleanPath(url.toLocalFile());
            if (!path.isEmpty())
                dropped.append(path);
        }
        if (dropped.isEmpty()) {
            event->ignore();
            return;
        }
        const QModelIndex index = indexAt(event->position().toPoint());
        if (index.isValid()) {
            const QModelIndex target = sourceIndex(index);
            if (files()->isVirtual(target)) {
                const int group = files()->virtualGroup(target);
                const QString home = files()->virtualDirectory(target);
                event->acceptProposedAction();
                QTimer::singleShot(0, m_panel, [panel = m_panel, dropped, group, home] {
                    for (const QString &path : dropped) {
                        if (QFileInfo(path).isDir() || !samePath(QFileInfo(path).absolutePath(), home)) {
                            panel->warn(QStringLiteral("Drop a file from this folder."));
                            return;
                        }
                    }
                    panel->addToVirtualFolder(dropped, group);
                });
                return;
            }
        }
        QString directory = m_panel->m_rootPath;
        if (index.isValid()) {
            const QModelIndex target = sourceIndex(index);
            const QString path = files()->filePath(target);
            directory = files()->isDir(target) ? path : QFileInfo(path).absolutePath();
        }
        event->acceptProposedAction();
        // The drag pixmap stays up until this returns, so confirm afterwards.
        QTimer::singleShot(0, m_panel, [panel = m_panel, dropped, directory] {
            panel->confirmAndMove(dropped, directory);
        });
    }

private:
    ExplorerModel *files() const
    {
        auto *proxy = qobject_cast<QAbstractProxyModel *>(model());
        return static_cast<ExplorerModel *>(proxy != nullptr ? proxy->sourceModel() : model());
    }

    QModelIndex sourceIndex(const QModelIndex &index) const
    {
        auto *proxy = qobject_cast<QAbstractProxyModel *>(model());
        return proxy != nullptr ? proxy->mapToSource(index) : index;
    }

    ExplorerPanel *m_panel;
};

// Drops directories whose names start with '.' while leaving dot files,
// such as .gitignore, in the tree. The scoped folder itself is the model's only
// top-level row and stays visible even when its name starts with '.'.
class DirectoryFilter : public QSortFilterProxyModel
{
public:
    explicit DirectoryFilter(QObject *parent)
        : QSortFilterProxyModel(parent)
    {
    }

    bool hideDotFolders = true;
    QStringList hidden;

    void setHideDotFolders(bool hide)
    {
        hideDotFolders = hide;
        beginFilterChange();
        endFilterChange();
    }

    void setHidden(const QStringList &patterns)
    {
        hidden = patterns;
        beginFilterChange();
        endFilterChange();
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        auto *files = static_cast<ExplorerModel *>(sourceModel());
        const QModelIndex index = files->index(sourceRow, 0, sourceParent);
        if (files->isPlaceholder(index))
            return true;
        const QString name = files->fileName(index);
        if (nameMatchesAny(hidden, name))
            return false;
        if (!hideDotFolders || !sourceParent.isValid())
            return true;
        return !files->isDir(index) || !name.startsWith(QLatin1Char('.'));
    }
};

ExplorerPanel::ExplorerPanel(QWidget *parent)
    : QWidget(parent)
{
    // Plain QWidget subclasses ignore stylesheet backgrounds without this.
    setAttribute(Qt::WA_StyledBackground, true);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("explorerTitle"));
    QToolButton *expandButton = makeHeaderButton(QStringLiteral("\u229E"), QStringLiteral("Expand All"));
    QToolButton *collapseButton =
        makeHeaderButton(QStringLiteral("\u229F"), QStringLiteral("Collapse All"));
    m_parentButton = makeHeaderButton(QStringLiteral("\u2191"), QStringLiteral("Parent Folder"));
    QToolButton *closeButton = makeHeaderButton(QStringLiteral("\u2715"),
                                                QStringLiteral("Close Explorer"));
    connect(expandButton, &QToolButton::clicked, this, &ExplorerPanel::expandAll);
    connect(collapseButton, &QToolButton::clicked, this, &ExplorerPanel::collapseAll);
    connect(m_parentButton, &QToolButton::clicked, this, &ExplorerPanel::scopeToParent);
    connect(closeButton, &QToolButton::clicked, this, &ExplorerPanel::closeRequested);

    m_model = new ExplorerModel(this);
    connect(m_model, &ExplorerModel::fileRenamed, this,
            [this](const QString &directory, const QString &oldName, const QString &newName) {
                const QDir dir(directory);
                const QString from = dir.filePath(oldName);
                const QString to = dir.filePath(newName);
                if (!m_newFilePath.isEmpty() && samePath(from, m_newFilePath))
                    m_newFilePath = to;
                emit pathMoved(from, to);
            });
    connect(m_model, &ExplorerModel::directoryLoaded, this, [this](const QString &path) {
        if (samePath(path, m_rootPath))
            showRootReady();
        if (m_expandingAll)
            expandChildren(m_filter->mapFromSource(m_model->index(path)));
        if (!m_pendingDirectory.isEmpty() && samePath(path, m_pendingDirectory)) {
            const QString directory = m_pendingDirectory;
            m_pendingDirectory.clear();
            insertNewEntry(directory);
        }
        if (!m_revealPath.isEmpty())
            continueReveal();
    });
    connect(m_model, &ExplorerModel::listingFailed, this, [this](const QString &path) {
        if (samePath(path, m_rootPath))
            showRootFailed();
    });

    // Reading a folder nobody is looking at would be wasted work, and on a
    // WSL share each read wakes the distro.
    m_poll = new QTimer(this);
    m_poll->setInterval(kPollIntervalMs);
    connect(m_poll, &QTimer::timeout, this, [this] {
        if (isVisible() && window()->isActiveWindow())
            m_model->refreshListed();
    });

    m_filter = new DirectoryFilter(this);
    m_filter->setSourceModel(m_model);
    m_filter->hideDotFolders = QSettings().value(QStringLiteral("hideDotFolders"), true).toBool();

    m_tree = new ExplorerTree(this);
    m_tree->setModel(m_filter);
    auto *delegate = new ExplorerDelegate(this, m_tree);
    m_tree->setItemDelegate(delegate);
    connect(delegate, &QAbstractItemDelegate::commitData, this, [this](QWidget *editor) {
        if (m_newFilePath.isEmpty())
            return;
        if (auto *line = qobject_cast<QLineEdit *>(editor))
            m_typedName = line->text().trimmed();
    });
    connect(delegate, &QAbstractItemDelegate::closeEditor, this,
            [this](QWidget *, QAbstractItemDelegate::EndEditHint hint) { finishNewEntry(int(hint)); });
    m_tree->setHeaderHidden(true);
    // The platform default (20) steps each nested folder quite far to the right.
    m_tree->setIndentation(12);
    // Single clicks already toggle folders; a double click would toggle twice more.
    m_tree->setExpandsOnDoubleClick(false);
    // Renaming only starts from the context menu.
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);

    // Clicks on the branch arrow expand natively and never emit clicked().
    // Ctrl and Shift are selecting, so they neither open a file nor toggle a folder.
    connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        if (QGuiApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
            return;
        const QModelIndex source = m_filter->mapToSource(index);
        if (m_model->isPlaceholder(source))
            return;
        if (m_model->isDir(source))
            m_tree->setExpanded(index, !m_tree->isExpanded(index));
        else
            emit fileActivated(m_model->filePath(source));
    });
    connect(m_tree, &QTreeView::expanded, this, [this](const QModelIndex &index) {
        m_model->setExpanded(m_filter->mapToSource(index), true);
    });
    connect(m_tree, &QTreeView::collapsed, this, [this](const QModelIndex &index) {
        m_expandingAll = false;
        m_model->setExpanded(m_filter->mapToSource(index), false);
        // Dropping rows inside the collapse handler reenters the view.
        const QPersistentModelIndex source = m_filter->mapToSource(index);
        QTimer::singleShot(0, this, [this, source] {
            if (source.isValid() && !m_model->isVirtual(source))
                m_model->markStale(source);
        });
    });
    connect(m_tree, &QTreeView::customContextMenuRequested, this, &ExplorerPanel::showContextMenu);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 6, 0);
    header->setSpacing(2);
    header->addWidget(m_titleLabel, 1);
    header->addWidget(expandButton);
    header->addWidget(collapseButton);
    header->addWidget(m_parentButton);
    header->addWidget(closeButton);

    m_loading = new QLabel(QStringLiteral("Loading…"), this);
    m_loading->setObjectName(QStringLiteral("explorerLoading"));
    m_loading->setAlignment(Qt::AlignCenter);

    m_stack = new QStackedWidget(this);
    m_stack->setFrameShape(QFrame::NoFrame);
    m_stack->addWidget(m_loading);
    m_stack->addWidget(m_tree);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(header);
    layout->addWidget(m_stack, 1);
}

QToolButton *ExplorerPanel::makeHeaderButton(const QString &glyph, const QString &toolTip)
{
    auto *button = new QToolButton(this);
    button->setText(glyph);
    button->setToolTip(toolTip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(22, 22);
    return button;
}

void ExplorerPanel::setGitBadges(const QHash<QString, GitBadge> &badges)
{
    m_gitBadges = badges;
    m_tree->viewport()->update();
}

void ExplorerPanel::setGitColors(const QColor &added, const QColor &modified, const QColor &deleted,
                                 const QColor &conflicted)
{
    m_gitColors[int(GitTone::Added)] = added;
    m_gitColors[int(GitTone::Modified)] = modified;
    m_gitColors[int(GitTone::Deleted)] = deleted;
    m_gitColors[int(GitTone::Conflicted)] = conflicted;
    m_tree->viewport()->update();
}

void ExplorerPanel::setNameColors(const QColor &muted, const QColor &path, const QColor &open, const QColor &active)
{
    m_nameColor = muted;
    m_pathColor = path;
    m_openColor = open;
    m_activeColor = active;
    m_tree->viewport()->update();
}

void ExplorerPanel::setOpenPaths(const QStringList &paths)
{
    QSet<QString> open;
    for (const QString &path : paths) {
        if (!path.isEmpty())
            open.insert(QDir::cleanPath(path).toLower());
    }
    if (open == m_openPaths)
        return;
    m_openPaths = open;
    m_tree->viewport()->update();
}

void ExplorerPanel::setActivePath(const QString &path)
{
    if (path.isEmpty()) {
        if (m_activePath.isEmpty())
            return;
        m_activePath.clear();
    } else if (samePath(path, m_activePath)) {
        return;
    } else {
        m_activePath = QDir::cleanPath(path);
    }
    m_tree->viewport()->update();
}

bool ExplorerPanel::hasTreeFocus() const
{
    return m_tree->hasFocus() || m_tree->viewport()->hasFocus();
}

void ExplorerPanel::cutSelection()
{
    const QStringList paths = outermostPaths(selectedPaths());
    if (!paths.isEmpty())
        setClipboard(paths, true);
}

void ExplorerPanel::copySelection()
{
    const QStringList paths = outermostPaths(selectedPaths());
    if (!paths.isEmpty())
        setClipboard(paths, false);
}

void ExplorerPanel::pasteSelection()
{
    if (m_clipboardPaths.isEmpty() || m_rootPath.isEmpty())
        return;
    paste(pasteDirectory());
}

void ExplorerPanel::setIconTheme(const FileIconTheme *theme)
{
    m_model->setIconTheme(theme);
}

void ExplorerPanel::setGroups(const QString &directory, const QList<FileGroup> &groups)
{
    m_model->setGroups(directory, groups);
}

void ExplorerPanel::setHidden(const QStringList &patterns)
{
    m_filter->setHidden(patterns);
}

void ExplorerPanel::refresh(const QString &directory)
{
    m_model->refresh(QDir::cleanPath(directory));
}

void ExplorerPanel::refreshListed()
{
    m_model->refreshListed();
}

void ExplorerPanel::setOrchestrator(ProcessOrchestrator *orchestrator)
{
    m_model->setOrchestrator(orchestrator);
}

void ExplorerPanel::setRootPath(const QString &path, bool warnIfMissing)
{
    if (path.isEmpty())
        return;
    m_restoreRoot = m_announcedRoot;
    m_warnIfMissing = warnIfMissing;
    m_rootPath = path;
    m_expandingAll = false;
    m_titleLabel->setText(directoryName(path));
    const WslPath::LinuxPath linux = WslPath::toLinux(path);
    m_titleLabel->setToolTip(linux.valid() ? linux.path : QDir::toNativeSeparators(path));
    m_parentButton->setEnabled(canScopeUp(path));
    m_stack->setCurrentWidget(m_loading);
    m_model->setRootPath(path);
    m_tree->setRootIndex(m_filter->mapFromSource(m_model->rootIndex()));
    if (m_model->watched())
        m_poll->stop();
    else
        m_poll->start();
}

void ExplorerPanel::showRootReady()
{
    m_stack->setCurrentWidget(m_tree);
    if (samePath(m_announcedRoot, m_rootPath))
        return;
    m_announcedRoot = m_rootPath;
    emit rootPathChanged(m_rootPath);
}

void ExplorerPanel::showRootFailed()
{
    m_stack->setCurrentWidget(m_tree);
    if (samePath(m_announcedRoot, m_rootPath))
        return;
    const QString restore = m_restoreRoot;
    const bool warn = m_warnIfMissing;
    m_restoreRoot.clear();
    if (warn)
        this->warn(QStringLiteral("That folder was not found."));
    if (!restore.isEmpty() && !samePath(restore, m_rootPath))
        setRootPath(restore, false);
    else if (!warn)
        emit closeRequested();
}

void ExplorerPanel::reveal(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    const QString root = QDir::cleanPath(m_rootPath);
    if (clean.isEmpty() || root.isEmpty())
        return;
    if (!pathInside(clean, root))
        return;
    m_revealPath = clean;
    continueReveal();
}

void ExplorerPanel::continueReveal()
{
    if (m_revealPath.isEmpty() || m_rootPath.isEmpty())
        return;
    const QString root = QDir::cleanPath(m_rootPath);
    QStringList directories;
    QString dir = parentDirectory(m_revealPath);
    while (!samePath(dir, root)) {
        if (samePath(dir, parentDirectory(dir)))
            break;
        directories.prepend(dir);
        dir = parentDirectory(dir);
    }

    QModelIndex source = m_model->rootIndex();
    if (!m_model->isListed(source)) {
        if (m_model->canFetchMore(source))
            m_model->fetchMore(source);
        return;
    }
    for (const QString &directory : directories) {
        const QModelIndex child = m_model->existingIndex(directory);
        if (!child.isValid()) {
            m_revealPath.clear();
            return;
        }
        const QModelIndex view = m_filter->mapFromSource(child);
        if (!view.isValid()) {
            m_revealPath.clear();
            return;
        }
        m_tree->expand(view);
        if (!m_model->isListed(child)) {
            if (m_model->canFetchMore(child))
                m_model->fetchMore(child);
            return;
        }
        source = child;
    }
    if (!m_model->isListed(source)) {
        if (m_model->canFetchMore(source))
            m_model->fetchMore(source);
        return;
    }

    const QModelIndex file = m_model->existingIndex(m_revealPath);
    if (!file.isValid()) {
        m_revealPath.clear();
        return;
    }
    const QModelIndex view = m_filter->mapFromSource(file);
    if (!view.isValid()) {
        m_revealPath.clear();
        return;
    }
    QList<QModelIndex> ancestors;
    for (QModelIndex parent = view.parent(); parent.isValid() && parent != m_tree->rootIndex();
         parent = parent.parent())
        ancestors.prepend(parent);
    for (const QModelIndex &parent : ancestors)
        m_tree->expand(parent);
    m_tree->setCurrentIndex(view);
    m_tree->scrollTo(view, QAbstractItemView::PositionAtCenter);
    m_revealPath.clear();
}

void ExplorerPanel::scopeToParent()
{
    setRootPath(parentDirectory(m_rootPath));
}

void ExplorerPanel::expandAll()
{
    m_expandingAll = true;
    expandChildren(m_tree->rootIndex());
}

void ExplorerPanel::collapseAll()
{
    m_tree->collapseAll();
    m_expandingAll = false;
}

void ExplorerPanel::expandChildren(const QModelIndex &parent)
{
    for (int row = 0; row < m_filter->rowCount(parent); ++row) {
        const QModelIndex child = m_filter->index(row, 0, parent);
        const QModelIndex source = m_filter->mapToSource(child);
        if (m_model->isPlaceholder(source) || !m_model->isDir(source))
            continue;
        m_tree->expand(child);
        // Folders not loaded yet continue from directoryLoaded instead.
        if (!m_model->canFetchMore(source))
            expandChildren(child);
    }
}

void ExplorerPanel::showContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_tree->indexAt(pos);
    const QModelIndex source = m_filter->mapToSource(index);
    const bool onItem = index.isValid() && !m_model->isPlaceholder(source);
    const bool virtualFolder = onItem && m_model->isVirtual(source);
    const QString path = onItem && !virtualFolder ? m_model->filePath(source) : m_rootPath;
    const bool onFolder = onItem && m_model->isDir(source) && !virtualFolder;
    // Pasting onto a file drops into the folder that holds it.
    const QString pasteTarget = !onItem || onFolder ? path : QFileInfo(path).absolutePath();

    QMenu menu(this);
    if (onFolder) {
        menu.addAction(QStringLiteral("Scope to This Folder"), this, [this, path] { setRootPath(path); });
        menu.addAction(QStringLiteral("Open in New Window"), this, [this, path] { emit newWindowRequested(path); });
        menu.addAction(QStringLiteral("New Agent Scoped to This Folder"), this,
                       [this, path] { emit agentScopeRequested(path); });
    }
    menu.addAction(QStringLiteral("Scope to Parent Folder"), this, &ExplorerPanel::scopeToParent)
        ->setEnabled(m_parentButton->isEnabled());
    menu.addSeparator();
    menu.addAction(QStringLiteral("Expand All"), this, &ExplorerPanel::expandAll);
    menu.addAction(QStringLiteral("Collapse All"), this, &ExplorerPanel::collapseAll);
    QAction *hideDotFolders = menu.addAction(QStringLiteral("Hide Dot Folders"));
    hideDotFolders->setCheckable(true);
    hideDotFolders->setChecked(m_filter->hideDotFolders);
    connect(hideDotFolders, &QAction::toggled, this, [this](bool hide) {
        m_filter->setHideDotFolders(hide);
        QSettings().setValue(QStringLiteral("hideDotFolders"), hide);
    });
    if (virtualFolder) {
        const int group = m_model->virtualGroup(source);
        QAction *recursive = menu.addAction(QStringLiteral("Apply in Subfolders"));
        recursive->setCheckable(true);
        if (group >= 0 && group < m_model->groups().size())
            recursive->setChecked(m_model->groups().at(group).recursive);
        connect(recursive, &QAction::toggled, this, [this, group](bool checked) {
            setGroupRecursive(group, checked);
        });
    }
    if (!virtualFolder) {
        menu.addSeparator();
        const QString newFileDirectory = !onItem ? m_rootPath
                                           : onFolder ? path
                                                      : QFileInfo(path).absolutePath();
        menu.addAction(QStringLiteral("New File"), this, [this, newFileDirectory] {
            createEntry(newFileDirectory, false);
        })->setEnabled(!newFileDirectory.isEmpty());
        menu.addAction(QStringLiteral("New Folder"), this, [this, newFileDirectory] {
            createEntry(newFileDirectory, true);
        })->setEnabled(!newFileDirectory.isEmpty());
        menu.addAction(QStringLiteral("New Virtual Folder"), this, [this, newFileDirectory] {
            createVirtualFolder(newFileDirectory);
        })->setEnabled(!newFileDirectory.isEmpty());
        menu.addSeparator();
        menu.addAction(QStringLiteral("Reveal in File Explorer"), this, [this, path, onItem] {
            if (onItem)
                FileOperations::revealInFileExplorer(path);
            else
                QDesktopServices::openUrl(QUrl::fromLocalFile(m_rootPath));
        });
        if (onItem && !onFolder)
            menu.addAction(QStringLiteral("Attach to Agent"), this, [this, path] { emit attachRequested(path); });
        menu.addSeparator();
        if (onItem) {
            const QStringList paths = operationPaths(path);
            menu.addAction(QStringLiteral("Cut"), this, [this, paths] { setClipboard(paths, true); });
            menu.addAction(QStringLiteral("Copy"), this, [this, paths] { setClipboard(paths, false); });
        }
        menu.addAction(QStringLiteral("Paste"), this, [this, pasteTarget] { paste(pasteTarget); })
            ->setEnabled(!m_clipboardPaths.isEmpty());
        if (onItem) {
            menu.addSeparator();
            menu.addAction(QStringLiteral("Rename"), this, [this, index] { m_tree->edit(index); });
            const QStringList paths = operationPaths(path);
            menu.addAction(QStringLiteral("Delete"), this, [this, paths] { deletePaths(paths); });
        }
    }
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void ExplorerPanel::setClipboard(const QStringList &paths, bool cut)
{
    m_clipboardPaths = paths;
    m_clipboardCut = cut;
    m_tree->viewport()->update();
}

void ExplorerPanel::forgetClipboard(const QString &path)
{
    if (!m_clipboardCut)
        return;
    m_clipboardPaths.removeIf([&path](const QString &item) { return pathInside(item, path); });
}

void ExplorerPanel::paste(const QString &directory)
{
    const QStringList sources = outermostPaths(m_clipboardPaths);
    const QString target = QDir::cleanPath(directory);
    for (const QString &source : sources) {
        if (pathInside(target, source)) {
            warn(QStringLiteral("A folder cannot be pasted into itself."));
            return;
        }
    }
    QStringList pending;
    for (const QString &source : sources) {
        if (!(m_clipboardCut && samePath(QFileInfo(source).absolutePath(), target)))
            pending.append(source);
    }
    if (pending.isEmpty()) {
        if (m_clipboardCut)
            m_clipboardPaths.clear();
        m_tree->viewport()->update();
        return;
    }

    for (const QString &source : pending) {
        const QString destination = FileOperations::availableDestination(source, target);
        if (!m_clipboardCut) {
            if (!FileOperations::copy(source, destination)) {
                warn(QStringLiteral("Could not copy \"%1\".").arg(QDir::toNativeSeparators(source)));
                m_model->refresh(target);
                return;
            }
            continue;
        }
        if (!FileOperations::move(source, destination)) {
            warn(QStringLiteral("Could not move \"%1\".").arg(QDir::toNativeSeparators(source)));
            m_model->refresh(target);
            m_tree->viewport()->update();
            return;
        }
        m_model->discard(source);
        emit pathClosed(source);
        emit pathMoved(source, destination);
    }
    if (m_clipboardCut)
        m_clipboardPaths.clear();
    m_model->refresh(target);
    m_tree->viewport()->update();
}

void ExplorerPanel::commitGroups(const QList<FileGroup> &groups)
{
    const QString directory = m_model->projectDirectory().isEmpty() ? m_rootPath : m_model->projectDirectory();
    m_model->setGroups(directory, groups);
    emit virtualFoldersEdited(groups);
}

void ExplorerPanel::createVirtualFolder(const QString &directory)
{
    const QString base = m_model->projectDirectory().isEmpty() ? m_rootPath : m_model->projectDirectory();
    const QString cleanBase = QDir::cleanPath(base);
    const QString cleanDirectory = QDir::cleanPath(directory);
    if (!pathInside(cleanDirectory, cleanBase)) {
        warn(QStringLiteral("Virtual folders belong to the folder that holds the .crlf files."));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("New Virtual Folder"));
    auto *nameEdit = new QLineEdit(&dialog);
    auto *recursive = new QCheckBox(QStringLiteral("Apply in subfolders"), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *form = new QFormLayout(&dialog);
    form->addRow(QStringLiteral("Name"), nameEdit);
    form->addRow(recursive);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
        warn(QStringLiteral("Enter a folder name."));
        return;
    }

    QString relative = QDir(cleanBase).relativeFilePath(cleanDirectory);
    if (relative == QLatin1String("."))
        relative.clear();

    QList<FileGroup> groups = m_model->groups();
    for (const FileGroup &existing : groups) {
        if (existing.name.compare(name, Qt::CaseInsensitive) == 0
            && existing.path.compare(relative, Qt::CaseInsensitive) == 0) {
            warn(QStringLiteral("A virtual folder with that name already exists here."));
            return;
        }
    }

    FileGroup group;
    group.name = name;
    group.path = relative;
    group.recursive = recursive->isChecked();
    groups.append(group);
    commitGroups(groups);
}

void ExplorerPanel::addToVirtualFolder(const QStringList &filePaths, int groupIndex)
{
    QList<FileGroup> groups = m_model->groups();
    if (groupIndex < 0 || groupIndex >= groups.size())
        return;
    bool changed = false;
    for (const QString &filePath : filePaths) {
        const QString name = QFileInfo(filePath).fileName();
        FileGroup &group = groups[groupIndex];
        // An exact entry for this file. A wildcard that happens to match it is
        // a rule about other files too, and is left alone.
        const auto namesFile = [&name](const QString &pattern) {
            return !isWildcard(pattern) && pattern.compare(name, Qt::CaseInsensitive) == 0;
        };
        if (std::any_of(group.files.cbegin(), group.files.cend(), namesFile))
            continue;
        for (int i = 0; i < groups.size(); ++i) {
            if (i != groupIndex)
                groups[i].files.removeIf(namesFile);
        }
        group.files.append(name);
        changed = true;
    }
    if (changed)
        commitGroups(groups);
}

void ExplorerPanel::setGroupRecursive(int groupIndex, bool recursive)
{
    QList<FileGroup> groups = m_model->groups();
    if (groupIndex < 0 || groupIndex >= groups.size() || groups.at(groupIndex).recursive == recursive)
        return;
    groups[groupIndex].recursive = recursive;
    commitGroups(groups);
}

void ExplorerPanel::confirmAndMove(const QStringList &sources, const QString &directory)
{
    const QString target = QDir::cleanPath(directory);
    const QStringList moving = outermostPaths(sources);
    for (const QString &source : moving) {
        if (pathInside(target, source)) {
            warn(QStringLiteral("A folder cannot be moved into itself."));
            return;
        }
    }
    // Dropping an item onto the folder it already lives in changes nothing.
    QStringList pending;
    for (const QString &source : moving) {
        if (!samePath(QFileInfo(source).absolutePath(), target))
            pending.append(source);
    }
    if (pending.isEmpty())
        return;

    const QString prompt = pending.size() == 1
                               ? QStringLiteral("Do you wish to move %1 \"%2\" to \"%3\"?")
                                     .arg(QFileInfo(pending.first()).isDir() ? QStringLiteral("folder")
                                                                              : QStringLiteral("file"),
                                          QFileInfo(pending.first()).fileName(), directoryName(target))
                               : QStringLiteral("Do you wish to move %1 items to \"%2\"?")
                                     .arg(pending.size())
                                     .arg(directoryName(target));
    const auto choice = QMessageBox::question(this, QCoreApplication::applicationName(), prompt);
    if (choice != QMessageBox::Yes)
        return;

    for (int i = 0; i < pending.size(); ++i) {
        const QString name = QFileInfo(pending.at(i)).fileName();
        if (QFileInfo::exists(QDir(target).filePath(name))) {
            warn(QStringLiteral("\"%1\" already exists.").arg(name));
            return;
        }
        for (int j = 0; j < i; ++j) {
            if (QFileInfo(pending.at(j)).fileName().compare(name, Qt::CaseInsensitive) == 0) {
                warn(QStringLiteral("\"%1\" already exists.").arg(name));
                return;
            }
        }
    }
    for (const QString &source : pending) {
        const QString destination = QDir(target).filePath(QFileInfo(source).fileName());
        if (!FileOperations::move(source, destination)) {
            warn(QStringLiteral("Could not move \"%1\".").arg(QDir::toNativeSeparators(source)));
            m_model->refresh(target);
            m_tree->viewport()->update();
            return;
        }
        m_model->discard(source);
        forgetClipboard(source);
        emit pathClosed(source);
        emit pathMoved(source, destination);
    }
    m_model->refresh(target);
    m_tree->viewport()->update();
}

void ExplorerPanel::createEntry(const QString &directory, bool folder)
{
    m_newIsFolder = folder;
    const QModelIndex sourceParent = m_model->index(directory);
    const QModelIndex parent = m_filter->mapFromSource(sourceParent);
    if (!sourceParent.isValid())
        return;
    // The root's children are already the visible rows.
    if (parent.isValid() && parent != m_tree->rootIndex())
        m_tree->expand(parent);
    // A folder that has not been listed yet reports the new row only after
    // its first load. index() inserts a file once that listing is in place.
    if (!m_model->isListed(sourceParent)) {
        m_pendingDirectory = directory;
        if (m_model->canFetchMore(sourceParent))
            m_model->fetchMore(sourceParent);
        return;
    }
    insertNewEntry(directory);
}

void ExplorerPanel::insertNewEntry(const QString &directory)
{
    const QModelIndex directoryIndex = m_model->index(directory);
    const QString base = m_newIsFolder ? QStringLiteral("untitled folder") : QStringLiteral("untitled");
    QString name = base;
    for (int n = 2; m_model->containsName(directoryIndex, name); ++n)
        name = QStringLiteral("%1 %2").arg(base).arg(n);
    const QString path = QDir(directory).filePath(name);
    const bool created = m_newIsFolder ? QDir(directory).mkdir(name) : QFile(path).open(QIODevice::WriteOnly);
    if (!created) {
        warn(QStringLiteral("Could not create \"%1\".").arg(name));
        return;
    }

    // Asking the model for the path inserts the row now, ahead of the
    // listing that follows the change on disk.
    const QModelIndex index = m_filter->mapFromSource(m_model->index(path));
    if (index.isValid() && index.parent().isValid() && index.parent() != m_tree->rootIndex())
        m_tree->expand(index.parent());
    if (!index.isValid()) {
        removeNewEntry(path);
        warn(QStringLiteral("Could not create \"%1\".").arg(name));
        return;
    }
    m_newFileOriginal = path;
    m_newFilePath = path;
    m_typedName.clear();
    m_tree->scrollTo(index);
    m_tree->edit(index);
    auto *line = qobject_cast<QLineEdit *>(m_tree->indexWidget(index));
    if (line == nullptr) {
        m_newFileOriginal.clear();
        m_newFilePath.clear();
        m_model->remove(m_filter->mapToSource(index));
        warn(QStringLiteral("Could not create \"%1\".").arg(name));
        return;
    }
    line->clear();
    line->setPlaceholderText(m_newIsFolder ? QStringLiteral("Folder name") : QStringLiteral("File name"));
    line->setFocus();
}

bool ExplorerPanel::removeNewEntry(const QString &path)
{
    return m_newIsFolder ? QDir().rmdir(path) : QFile::remove(path);
}

void ExplorerPanel::finishNewEntry(int hint)
{
    const QString original = m_newFileOriginal;
    const QString current = m_newFilePath;
    const QString typed = m_typedName;
    m_newFileOriginal.clear();
    m_newFilePath.clear();
    m_typedName.clear();
    if (original.isEmpty())
        return;

    const bool cancelled = hint == int(QAbstractItemDelegate::RevertModelCache) || typed.isEmpty();
    const bool renamed = current.compare(original, Qt::CaseInsensitive) != 0;
    if (cancelled || !renamed) {
        const QModelIndex index = m_model->index(original);
        if (index.isValid())
            m_model->remove(index);
        else
            removeNewEntry(original);
        if (!cancelled && !typed.isEmpty())
            warn(QStringLiteral("Could not create \"%1\".").arg(typed));
        return;
    }
    // A new file opens as a document. A new folder is only shown.
    if (!m_newIsFolder)
        emit fileActivated(current);
}

void ExplorerPanel::deletePaths(const QStringList &paths)
{
    const QStringList removing = outermostPaths(paths);
    if (removing.isEmpty())
        return;
    const bool recycled = FileOperations::usesRecycleBin(removing.first());
    const QString question =
        removing.size() == 1
            ? (recycled ? QStringLiteral("Move \"%1\" to the Recycle Bin?") : QStringLiteral("Delete \"%1\"?"))
                  .arg(QFileInfo(removing.first()).fileName())
            : (recycled ? QStringLiteral("Move %1 items to the Recycle Bin?") : QStringLiteral("Delete %1 items?"))
                  .arg(removing.size());
    const auto choice = QMessageBox::question(this, QCoreApplication::applicationName(), question);
    if (choice != QMessageBox::Yes)
        return;
    for (const QString &path : removing) {
        const QString name = QFileInfo(path).fileName();
        if (!FileOperations::remove(path)) {
            warn(QStringLiteral("Could not delete \"%1\".").arg(recycled ? QDir::toNativeSeparators(path) : name));
            return;
        }
        m_model->discard(path);
        forgetClipboard(path);
        emit pathClosed(path);
    }
}

void ExplorerPanel::activateCurrent()
{
    const QModelIndex index = m_tree->currentIndex();
    if (!index.isValid())
        return;
    const QModelIndex source = m_filter->mapToSource(index);
    if (m_model->isPlaceholder(source))
        return;
    if (m_model->isDir(source))
        m_tree->setExpanded(index, !m_tree->isExpanded(index));
    else
        emit fileActivated(m_model->filePath(source));
}

QStringList ExplorerPanel::selectedPaths() const
{
    QStringList paths;
    const QModelIndexList indexes = m_tree->selectionModel()->selectedIndexes();
    for (const QModelIndex &index : indexes) {
        const QString path = m_model->filePath(m_filter->mapToSource(index));
        if (!path.isEmpty())
            paths.append(path);
    }
    return paths;
}

QStringList ExplorerPanel::operationPaths(const QString &path) const
{
    const QStringList selected = selectedPaths();
    return outermostPaths(containsPath(selected, path) ? selected : QStringList{path});
}

QString ExplorerPanel::pasteDirectory() const
{
    const QModelIndex index = m_tree->currentIndex();
    if (!index.isValid())
        return m_rootPath;
    const QModelIndex source = m_filter->mapToSource(index);
    if (m_model->isPlaceholder(source))
        return m_rootPath;
    if (m_model->isVirtual(source))
        return m_model->virtualDirectory(source);
    const QString path = m_model->filePath(source);
    return m_model->isDir(source) ? path : QFileInfo(path).absolutePath();
}

void ExplorerPanel::warn(const QString &message)
{
    QMessageBox::warning(this, QCoreApplication::applicationName(), message);
}
