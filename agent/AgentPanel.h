#pragma once

#include "agent/AcpTypes.h"

#include <QList>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;
class QTimer;
class QToolButton;
class QVBoxLayout;

// One button on a card. `closes` false leaves the card up, as Open Diff does.
struct AgentChoice
{
    QString label;
    std::function<void()> chosen;
    bool closes = true;
};

// The conversation with the agent: a transcript, the questions waiting for
// an answer, and the prompt box. It shows what it is told and reports what
// the user does; AgentController and AgentHost decide. See docs/agent.md.
class AgentPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AgentPanel(QWidget *parent = nullptr);

    void setAgents(const QStringList &names, const QString &current);
    QString currentAgent() const;
    // Takes the choice of another entry away, for a conversation that was
    // opened for one entry: with a scope, or by an orchestrating agent.
    void setEntryLocked(bool locked);
    // The folder the agent is held to, shown under the status. Empty hides it.
    void setScope(const QString &folder);
    // One control per setting the agent offers, in its order: a list for a
    // select, a check box for a boolean. An empty list hides the row.
    void setConfigOptions(const QList<AgentConfigOption> &options);
    // On: the agent's thinking is drawn in full as it streams. Off: one
    // "Thinking" line while it streams, and nothing afterwards.
    void setShowThinking(bool show);
    // The usage line under the status is drawn from the agent's usage
    // updates and stays until this clears it, when the session ends.
    void clearUsage();
    void setStatus(const QString &text);
    // While busy, Send is Stop.
    void setBusy(bool busy);
    void clearTranscript();
    // `files` are what the message was sent with, shown under it as links.
    void addUserMessage(const QString &text, const QStringList &files);
    // Adds files to the next message, as chips above the prompt. A file
    // already there is not added twice. The chips go when the message is sent.
    void addAttachments(const QStringList &paths);
    void addNote(const QString &text);
    void applyUpdate(const AgentUpdate &update);
    // A card that stays until one of its choices closes it. `dismissed` runs
    // instead when dismissAll() clears it first. Returns the card's id.
    int ask(const QString &title, const QString &detail, const QList<AgentChoice> &choices,
            std::function<void()> dismissed);
    // Presses a card's button for the user: what a click on it does.
    void choose(int card, int choice);
    void dismissAll();
    // The title of the oldest card still waiting for an answer, or empty
    // when none is: what the agent is waiting for the user to decide.
    QString waitingTitle() const;
    // Whether the Autopilot button can be pressed: an agent is running,
    // the project lets it use the terminal, and it has no scope.
    void setAutopilotAvailable(bool available);
    // Shows autopilot as on: the button is checked, and a bar under the
    // status says so.
    void setAutopilot(bool on);
    void focusInput();
    QSize sizeHint() const override { return {380, 600}; }

signals:
    void agentChosen(const QString &name);
    void restartRequested();
    void configOptionChosen(const QString &id, const QVariant &value);
    void showThinkingToggled(bool show);
    // `files` are the attached ones, in the order they were added.
    void promptSubmitted(const QString &text, const QStringList &files, bool attachCurrentFile);
    // The Attach button: the user wants to pick files.
    void attachRequested();
    // Paths dropped on the panel, from the explorer or from Windows. They
    // are not checked here; a folder can be among them.
    void filesDropped(const QStringList &paths);
    void cancelRequested();
    // The Autopilot button was pressed. `on` is what the user asked for.
    void autopilotRequested(bool on);
    // The Stop Agent button.
    void stopEverythingRequested();
    // A card was opened, answered, or dismissed.
    void cardsChanged();
    void locationActivated(const QString &path, int line);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Entry
    {
        enum class Kind { User, Agent, Thought, Tool, Plan, Note };
        Kind kind = Kind::Note;
        QString text;
        QString toolCallId;
        QString title;
        QString status;
        QList<AgentToolLocation> locations;
        QList<AgentPlanEntry> plan;
        // On a user message, the files it was sent with.
        QStringList files;
    };
    struct Card
    {
        int id = 0;
        QString title;
        QWidget *widget = nullptr;
        QList<AgentChoice> choices;
        std::function<void()> dismissed;
    };

    void submit();
    // Draws one chip for each attached file. A click on a chip removes it.
    void showAttachments();
    // Appends a chunk to the last entry when it is the same kind of text.
    void appendText(Entry::Kind kind, const QString &text);
    void applyTool(const AgentUpdate &update);
    void scheduleRender();
    void render();
    QString markdown() const;
    void closeCard(QWidget *widget);

    QComboBox *m_agents = nullptr;
    QToolButton *m_thinking = nullptr;
    QToolButton *m_autopilot = nullptr;
    QWidget *m_autopilotBar = nullptr;
    QLabel *m_scope = nullptr;
    QWidget *m_options = nullptr;
    QGridLayout *m_optionLayout = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_usage = nullptr;
    QTextBrowser *m_transcript = nullptr;
    QWidget *m_cards = nullptr;
    QVBoxLayout *m_cardLayout = nullptr;
    QPlainTextEdit *m_input = nullptr;
    QWidget *m_chips = nullptr;
    // The files the next message is sent with.
    QStringList m_attached;
    QCheckBox *m_attach = nullptr;
    QPushButton *m_send = nullptr;
    QTimer *m_render = nullptr;
    QList<Entry> m_entries;
    QList<Card> m_open;
    int m_cardsAsked = 0;
    bool m_busy = false;
};
