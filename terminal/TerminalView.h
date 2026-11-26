#pragma once

#include <vterm.h>

#include <QColor>
#include <QElapsedTimer>
#include <QList>
#include <QPoint>
#include <QVector>
#include <QWidget>

class QTimer;

// A cell grid for one shell. Bytes from the pseudoconsole are VT; keys go back
// out as inputGenerated. The grid fills contentsRect(), so contents margins
// pad it with the background color.
class TerminalView : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalView(QWidget *parent = nullptr);
    ~TerminalView() override;

    void pushBytes(const QByteArray &data);
    // `palette` is ANSI colors 0–15. An empty list leaves the current palette.
    void setColors(const QColor &foreground, const QColor &background, const QColor &selection,
                   const QList<QColor> &palette = {});
    void reset();
    // Tells the pseudoconsole the cell size once the widget has one.
    void syncSize();
    // Scrollback plus the screen, as plain text. Trailing blank rows are omitted.
    QString transcript() const;

    int rows() const { return m_rows; }
    int cols() const { return m_cols; }

    // Copy and paste. Ctrl+C copies while text is selected and interrupts
    // otherwise, so a copy drops the selection: the next Ctrl+C reaches the
    // shell. Ctrl+Shift+C, Ctrl+Insert, Ctrl+V, Ctrl+Shift+V, Shift+Insert,
    // the right-click menu, and Edit > Copy and Paste end up here too.
    bool hasSelection() const;
    void copySelection();
    void pasteClipboard();
    // Types `text` as one paste: a shell that asked for bracketed paste gets
    // it whole and does not run it line by line.
    void paste(const QString &text);
    void selectAll();
    void clearSelection();

signals:
    void inputGenerated(const QByteArray &data);
    void resized(int rows, int cols);
    // Files were dropped on the view. How a path is written depends on the
    // shell, which the view does not know.
    void pathsDropped(const QStringList &paths);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    bool event(QEvent *event) override;
    bool focusNextPrevChild(bool next) override;

private:
    struct Point
    {
        int line = 0;
        int col = 0;
    };

    static const VTermScreenCallbacks *callbacks();
    static int damageThunk(VTermRect rect, void *user);
    static int moveCursorThunk(VTermPos pos, VTermPos oldPos, int visible, void *user);
    static int setTermPropThunk(VTermProp prop, VTermValue *val, void *user);
    static int bellThunk(void *user);
    static int resizeThunk(int rows, int cols, void *user);
    static int pushLineThunk(int cols, const VTermScreenCell *cells, void *user);
    static int popLineThunk(int cols, VTermScreenCell *cells, void *user);
    static int clearThunk(void *user);
    static void outputThunk(const char *bytes, size_t length, void *user);

    int onDamage(VTermRect rect);
    int onMoveCursor(VTermPos pos, int visible);
    int onSetTermProp(VTermProp prop, VTermValue *val);
    int onResize(int rows, int cols);
    int onPushLine(int cols, const VTermScreenCell *cells);
    int onPopLine(int cols, VTermScreenCell *cells);
    int onClearHistory();

    void sendText(const QString &text);
    // What a key or a paste does first: the view returns to the prompt and
    // the selection goes.
    void beginInput();
    void stickToBottom();
    // The text of one line between two columns, both included, without the
    // blanks that pad its end.
    QString rowText(int line, int from, int to) const;
    void selectWordAt(const Point &point);
    void selectLineAt(const Point &point);
    // Scrolls one line while a drag is held past the top or bottom edge.
    void scrollDrag();
    void discardHistory(int count);
    int firstLine() const;
    bool cellAt(int line, int col, VTermScreenCell *cell) const;
    Point pointAt(const QPoint &pos) const;
    bool cellSelected(int line, int col) const;
    QString textFor(const VTermScreenCell &cell) const;
    QColor colorFor(VTermColor color, bool foreground) const;

    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    QTimer *m_blink = nullptr;
    QFont m_boldFont;
    QColor m_foreground = Qt::white;
    QColor m_background = QColor(0x1e, 0x1e, 0x1e);
    QColor m_selection = QColor(0x26, 0x4f, 0x78);
    QList<QColor> m_palette;
    QVector<QVector<VTermScreenCell>> m_scrollback;
    int m_scrollOffset = 0;
    int m_rows = 24;
    int m_cols = 80;
    int m_cellWidth = 1;
    int m_cellHeight = 1;
    int m_cursorRow = 0;
    int m_cursorCol = 0;
    int m_cursorShape = VTERM_PROP_CURSORSHAPE_BLOCK;
    bool m_cursorVisible = true;
    bool m_cursorPhase = true;
    bool m_dragging = false;
    bool m_selecting = false;
    Point m_anchor;
    Point m_focus;
    // Where the pointer is during a drag, for scrolling past an edge.
    QPoint m_dragPosition;
    QTimer *m_dragScroll = nullptr;
    // Runs from a double-click, so the press that follows is a triple-click.
    QElapsedTimer m_doubleClick;
};
