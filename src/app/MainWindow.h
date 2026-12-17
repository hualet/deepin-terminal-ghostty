#pragma once

#include "PtySession.h"
#include "StartupOptions.h"
#include "TerminalTheme.h"

#include <DMainWindow>
#include <DTabBar>
#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QString>
#include <QUuid>

#include <functional>
#include <optional>

class QShortcut;
class QVariantAnimation;
class SettingsDialog;
class QAction;
class QActionGroup;
class QSplitter;
class QWidget;

namespace Dtk::Widget {
class DIconButton;
} // namespace Dtk::Widget

DWIDGET_USE_NAMESPACE

struct ServerConfig;
class QStackedWidget;
class RemoteManagementPanel;
class TermPane;
class TerminalWidget;
class VerticalTabSidebar;
class OverviewTransition;
class WorkspaceOverview;
class QTimer;

class MainWindow : public DMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const StartupOptions &startupOptions = {}, QWidget *parent = nullptr);
    ~MainWindow() override;

    QString controlWindowId() const;
    QJsonObject controlSnapshot() const;
    bool controlNewTab(QString *createdPaneId = nullptr);
    bool controlOpenTab(const QString &workingDirectory, const QString &command, const QStringList &environment,
                        QString *createdPaneId = nullptr);
    bool controlSplitPane(const QUuid &paneId, Qt::Orientation orientation, QString *createdPaneId = nullptr);
    bool controlSendText(const QUuid &paneId, const QString &text);
    bool controlExecuteCommand(const QUuid &paneId, const QString &command);

signals:
    void startupSessionFinished(int exitCode);

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onTabAddRequested();
    void onTabCloseRequested(int index, bool hasConfirmed = false);
    void onTabCurrentChanged(int index);
    void onTabMoved(int fromIndex, int toIndex);
    void onTabReleaseRequested(int index);
    void onTerminalTitleChanged(const QString &title);
    void onTerminalSessionClosed();
    void onPaneTerminalChanged(TerminalWidget *term);
    void onSettingsTriggered();
    void showTabContextMenu(int index);
    void closeOtherTabs(int keepIndex);
    void toggleWorkspaceOverview();

private:
    struct TabRecord {
        int id = 0;
        QPointer<TermPane> pane;
        QString title;
        bool expanded = true;
        bool hasPendingCommandResult = false;
    };

    MainWindow(const StartupOptions &startupOptions, QWidget *parent, bool createInitialTab);
    DTabBar *ensureTabBar();
    QWidget *ensureTabTitlebarWidget();
    QWidget *ensureCompactTitlebarWidget();
    void detachTabBarFromTitlebarWidget();
    void setupTitleBar();
    void addTab(bool activate = true, const std::optional<PtySession::StartOptions> &startOptions = std::nullopt);
    void connectPaneSignals(TermPane *pane);
    void adoptDetachedTab(TabRecord record, bool activate = true);
    void detachTabToNewWindow(int index);
    void closePane(TermPane *pane);
    TermPane *currentPane() const;
    TerminalWidget *currentTerminal() const;
    int indexOfTabId(int tabId) const;
    void moveTabById(int tabId, int targetIndex);
    TabRecord *tabRecordForPane(TermPane *pane);
    void refreshTabRecord(TabRecord &record);
    void refreshTabRecords();
    void syncTabWidgetsFromRecords();
    void refreshSidebar();
    void setVerticalTabsEnabled(bool enabled);
    void setSidebarCollapsed(bool collapsed);
    void animateSidebarWidth(bool collapsed);
    void setSidebarSplitterWidth(int sidebarWidth);
    void applySidebarWidth();
    void updateSidebarWidthLimits();
    int expandedSidebarWidth() const;
    void rebuildCentralLayout();
    void updateTitlebarPresentation();
    void setupShortcuts();
    void setWorkspaceOverviewVisible(bool visible);
    void activateOverviewTab(int tabId);
    void refreshWorkspaceOverview();
    void syncOverviewAction();
    void updateOverviewGeometry();
    QPixmap grabOverviewFrame(QWidget *widget);
    void beginOverviewTransition(bool entering, const QPixmap &currentFrame);
    void startOverviewTransition(bool entering, const QPixmap &currentFrame);
    void updateShortcut(QShortcut *shortcut, const QString &name);
    void closeOtherTabs();
    void gotoTab(int index);
    void onShortcutRenameTitle();
    void renameTabTitle(int index);
    void onShortcutDisplayShortcuts();
    void onShortcutCustomCommand();
    void onShortcutRemoteManagement();
    void onConnectRemoteServer(const ServerConfig &config);
    TerminalTheme resolveTheme(const QString &scheme) const;
    TerminalTheme resolveTheme() const;
    void applyThemeToAll();
    void previewThemeScheme(const QString &scheme);
    void clearThemePreview();
    void commitThemeScheme(const QString &scheme);
    void showExitConfirmDialog(const QString &title, const QString &body, std::function<void()> onConfirm);
    void saveSessionState();
    void restoreSession();
    void restorePreviousSession();

    QPointer<DTabBar> m_tabBar;
    QStackedWidget *m_stackWidget = nullptr;
    QWidget *m_contentHost = nullptr;
    SettingsDialog *m_settingsDialog = nullptr;
    WorkspaceOverview *m_workspaceOverview = nullptr;
    QTimer *m_overviewRefreshTimer = nullptr;
    QAction *m_overviewAction = nullptr;
    QList<QPair<QPointer<QShortcut>, bool>> m_overviewShortcutStates;
    bool m_refreshingOverview = false;
    OverviewTransition *m_overviewTransition = nullptr;
    int m_overviewTransitionSerial = 0;
    VerticalTabSidebar *m_verticalSidebar = nullptr;
    QSplitter *m_mainSplitter = nullptr;
    QAction *m_verticalTabsAction = nullptr;
    QActionGroup *m_themeGroup = nullptr;
    bool m_verticalTabsEnabled = false;
    bool m_sidebarCollapsed = false;
    int m_sidebarExpandedWidth = 0;
    QPointer<QVariantAnimation> m_sidebarTransition;
    QPointer<DIconButton> m_sidebarToggleButton;
    int m_titlebarDefaultHeight = 0;
    int m_nextTabId = 1;
    QUuid m_controlWindowId;
    QList<TabRecord> m_tabs;
    QPointer<QWidget> m_tabTitlebarWidget;
    QPointer<QWidget> m_compactTitlebarWidget;
    QPointer<RemoteManagementPanel> m_remotePanel;
    StartupOptions m_startupOptions;
    bool m_startupSessionHandled = false;
    bool m_hasConfirmedClose = false;
    QAction *m_restoreSessionAction = nullptr;
    bool m_compositorHasBlur = false;
    QString m_previewColorScheme;
    void initWindowEffects();
    void applyOpacityToAll();
    void setWindowBlurEnabled(bool enabled);
    void onCompositorCapabilitiesChanged();
    QList<TerminalTheme> m_themes;

    QShortcut *m_scWorkspaceOverview = nullptr;
    QShortcut *m_scNewTab = nullptr;
    QShortcut *m_scCloseTab = nullptr;
    QShortcut *m_scCloseOtherTabs = nullptr;
    QShortcut *m_scPrevTab = nullptr;
    QShortcut *m_scNextTab = nullptr;
    QShortcut *m_scVSplit = nullptr;
    QShortcut *m_scHSplit = nullptr;
    QShortcut *m_scCloseWorkspace = nullptr;
    QShortcut *m_scCloseOtherWorkspaces = nullptr;
    QShortcut *m_scSelectUpper = nullptr;
    QShortcut *m_scSelectLower = nullptr;
    QShortcut *m_scSelectLeft = nullptr;
    QShortcut *m_scSelectRight = nullptr;
    QShortcut *m_scFullscreen = nullptr;
    QShortcut *m_scRenameTitle = nullptr;
    QShortcut *m_scDisplayShortcuts = nullptr;
    QShortcut *m_scCustomCommand = nullptr;
    QShortcut *m_scRemoteManagement = nullptr;
    QShortcut *m_scRestoreSession = nullptr;
};
