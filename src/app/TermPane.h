#pragma once

#include "PtySession.h"
#include "SessionSnapshot.h"
#include "TerminalWidget.h"

#include <QColor>
#include <QJsonArray>
#include <QList>
#include <QPair>
#include <QPixmap>
#include <QPointer>
#include <QUuid>
#include <QWidget>

#include <optional>

struct ServerConfig;
class PageSearchBar;
class QVBoxLayout;
class QSplitter;
class TerminalWidget;

class TermPane : public QWidget {
    Q_OBJECT

public:
    struct PaneInfo {
        QUuid id;
        QString title;
        QString iconName;
        bool isActive = false;
        TerminalWidget::CommandState commandState = TerminalWidget::CommandState::Idle;
        // The most urgent OSC 7501 record, if the pane reports any.
        std::optional<ProgramStatus> programStatus;
    };

    explicit TermPane(const std::optional<PtySession::StartOptions> &initialSessionOptions = std::nullopt,
                      QWidget *parent = nullptr);

    QList<PaneInfo> paneInfos() const;
    QJsonArray controlPaneSnapshots() const;
    QUuid activePaneId() const;
    bool focusPane(const QUuid &paneId);
    int runningTerminalCount() const;
    // Drops done and error program status records in every terminal, once
    // the pane is shown to the user.
    void acknowledgeProgramStatuses();

    TerminalWidget *currentTerminal() const;
    void splitCurrent(Qt::Orientation orientation);
    void closeCurrentSplit();
    void focusNavigation(Qt::Edge dir);
    void closeOtherTerminals();
    void executeCommand(const QString &command);
    bool controlSplitPane(const QUuid &paneId, Qt::Orientation orientation, QUuid *newPaneId = nullptr);
    bool sendTextToPane(const QUuid &paneId, const QString &text);
    bool executeCommandInPane(const QUuid &paneId, const QString &command);
    // Per-terminal tab title formats for the active terminal; an empty
    // optional falls back to the global format from settings.
    void setTabTitleFormats(const std::optional<QString> &format, const std::optional<QString> &remoteFormat);
    QString tabTitleFormat() const;
    QString remoteTabTitleFormat() const;
    // Shows a literal title by turning it into a format without variables.
    void setCustomTitle(const QString &title);
    void setOpacity(qreal opacity);
    void connectToRemoteServer(const ServerConfig &config);

    QPixmap renderPreview(const QSize &size) const;
    SplitNode buildSplitTree() const;
    QList<QPair<QString, TerminalWidget *>> restoreFromSplitTree(const SplitNode &node);

    static QString splitterHandleStyleSheet(const QColor &background, const QColor &foreground);
    void refreshDividerStyles(const QColor &background, const QColor &foreground);

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void paneStructureChanged();
    void activePaneChanged(const QUuid &paneId);
    void paneTitleChanged(const QUuid &paneId, const QString &title);
    void paneCommandStateChanged(const QUuid &paneId, TerminalWidget::CommandState state);
    void paneProgramStatusChanged(const QUuid &paneId);
    void terminalTitleChanged(const QString &title);
    void desktopNotificationRequested(const QString &title, const QString &body);
    void startupSessionExited(int exitCode);
    void sessionClosed();
    void currentTerminalChanged(TerminalWidget *term);
    void requestSettings();

private:
    TerminalWidget *createTerminal(const std::optional<PtySession::StartOptions> &options = std::nullopt);
    void setupTerminalConnections(TerminalWidget *term);
    void showPasteConfirmation(TerminalWidget *term, quint64 requestId, const QString &preview);
    void setCurrentTerminal(TerminalWidget *term);
    // Returns whether the title changed (or a notification was forced).
    bool refreshTerminalTitle(TerminalWidget *term, bool forceNotify = false);
    void trackRemoteSession(TerminalWidget *term, const QString &user, const QString &host);
    void removeTerminal(TerminalWidget *term);
    QSplitter *createPaneSplitter(Qt::Orientation orientation);
    QList<TerminalWidget *> terminalsInVisualOrder() const;
    void splitTerminal(TerminalWidget *term, TerminalWidget *newTerm, Qt::Orientation orientation);
    void promoteSingleChildSplitter(QSplitter *splitter);
    void notifyPaneStructureChanged();
    void showTerminalContextMenu(TerminalWidget *term, const QPoint &globalPos);
    void showSearchBar();
    void hideSearchBar();
    void onSearchKeywordChanged(const QString &keyword);
    void onSearchFindNext();
    void onSearchFindPrev();

    TerminalWidget *createTerminalFromNode(const SplitNode &node,
                                           const std::optional<PtySession::StartOptions> &options = std::nullopt);
    QList<QPair<QString, TerminalWidget *>> rebuildTreeRecursive(const SplitNode &node, TerminalWidget *sibling,
                                                                 Qt::Orientation parentOrientation);

    QVBoxLayout *m_layout = nullptr;
    QWidget *m_rootWidget = nullptr;
    QPointer<TerminalWidget> m_currentTerm;
    PageSearchBar *m_searchBar = nullptr;
    QString m_splitterHandleStyleSheet;
    std::optional<PtySession::StartOptions> m_initialSessionOptions;
    QPointer<TerminalWidget> m_startupTerminal;
    bool m_deferPaneStructureChanged = false;
    bool m_pendingPaneStructureChanged = false;
};
