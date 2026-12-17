#include "MainWindow.h"

#include "AppSettings.h"
#include "ApplicationMetadata.h"
#include "OverviewTransition.h"
#include "PanelMotion.h"
#include "SessionManager.h"
#include "SessionSnapshot.h"
#include "SettingsDialog.h"
#include "TabBar.h"
#include "TabTitleFormat.h"
#include "TermPane.h"
#include "TerminalWidget.h"
#include "ThemeLoader.h"
#include "VerticalTabSidebar.h"
#include "WorkspaceOverview.h"
#include "logging/Logging.h"
#include "remote/RemoteManagementPanel.h"
#include "remote/ServerConfig.h"
#include "remote/ServerConfigManager.h"

#include <DAboutDialog>
#include <DApplication>
#include <DDciIcon>
#include <DDialog>
#include <DGuiApplicationHelper>
#include <DIconButton>
#include <DLineEdit>
#include <DStyleOptionButton>
#include <DTitlebar>
#include <DWindowManagerHelper>
#include <QActionGroup>
#include <QCursor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPalette>
#include <QProcess>
#include <QScopedValueRollback>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <algorithm>

namespace {

constexpr int kOverviewEnterAnimationMs = 240;
constexpr int kOverviewExitAnimationMs = 200;
constexpr int kVerticalTitlebarHeight = 40;
constexpr int kSidebarMinWidth = 150;
constexpr int kSidebarDefaultWidth = 300;
// Share of the eased progress of a sidebar fold at which the faded-out tab
// list switches between title rows and tiles. Up to there the list fades out
// in its old shape, while the sidebar still has the width that shape needs.
constexpr qreal kSidebarSwitchProgress = 0.5;

// DTK paints a checked icon button's glyph in the highlighted-text color,
// meant for a highlight background that a flat button never draws. Keep the
// glyph readable; the checked state is still reported to assistive technology.
class SidebarToggleButton : public DIconButton {
public:
    using DIconButton::DIconButton;

protected:
    void initStyleOption(DStyleOptionButton *option) const override {
        DIconButton::initStyleOption(option);
        option->state &= ~QStyle::State_On;
    }
};

// QWidget::grab() delivers pending move/resize events across the whole
// window, which would lay out never-shown splits in hidden tabs and resize
// their PTYs. Defer those events until the widgets are actually shown.
class HiddenGeometryEventGuard {
public:
    explicit HiddenGeometryEventGuard(QWidget *window) {
        for (auto *widget : window->findChildren<QWidget *>()) {
            if (widget->isVisible() || widget->isWindow())
                continue;
            const bool move = widget->testAttribute(Qt::WA_PendingMoveEvent);
            const bool resize = widget->testAttribute(Qt::WA_PendingResizeEvent);
            if (!move && !resize)
                continue;
            m_states.append({widget, move, resize});
            widget->setAttribute(Qt::WA_PendingMoveEvent, false);
            widget->setAttribute(Qt::WA_PendingResizeEvent, false);
        }
    }
    ~HiddenGeometryEventGuard() {
        for (const auto &state : m_states) {
            if (!state.widget)
                continue;
            state.widget->setAttribute(Qt::WA_PendingMoveEvent, state.move);
            state.widget->setAttribute(Qt::WA_PendingResizeEvent, state.resize);
        }
    }

private:
    struct State {
        QPointer<QWidget> widget;
        bool move = false;
        bool resize = false;
    };
    QList<State> m_states;
};

void limitMenuHeightToScreen(QMenu *menu) {
    if (!menu)
        return;
    if (QScreen *screen = menu->screen()) {
        const int maxHeight = static_cast<int>(screen->availableGeometry().height() * 0.8);
        menu->setMaximumHeight(maxHeight);
    }
}

} // namespace

MainWindow::MainWindow(const StartupOptions &startupOptions, QWidget *parent)
    : MainWindow(startupOptions, parent, true) {}

MainWindow::MainWindow(const StartupOptions &startupOptions, QWidget *parent, bool createInitialTab)
    : DMainWindow(parent),
      m_stackWidget(new QStackedWidget(this)),
      m_contentHost(new QWidget(this)),
      m_controlWindowId(QUuid::createUuid()),
      m_startupOptions(startupOptions) {
    setObjectName(QStringLiteral("mainWindow"));
    setAccessibleName(tr("Deepin Terminal Ghostty"));
    setAccessibleDescription(tr("Main window for the Deepin Terminal Ghostty terminal emulator."));

    m_verticalTabsEnabled = AppSettings::instance()->verticalTabsEnabled();
    m_sidebarCollapsed = AppSettings::instance()->sidebarCollapsed();
    m_sidebarExpandedWidth = AppSettings::instance()->sidebarWidth();

    // Prevent DTK or Qt default actions from intercepting standard
    // terminal keybindings (Ctrl+A–Z). In a terminal every Ctrl+letter
    // combo must be sent to the PTY as a C0 control character.
    for (QAction *action : findChildren<QAction *>()) {
        QKeySequence seq = action->shortcut();
        if (seq.isEmpty())
            continue;
        int key = seq[0].key();
        Qt::KeyboardModifiers mods = seq[0].keyboardModifiers();
        if ((mods & Qt::ControlModifier) && !(mods & Qt::ShiftModifier) && key >= Qt::Key_A && key <= Qt::Key_Z) {
            action->setShortcut(QKeySequence());
        }
    }

    // Window basics
    QSize savedSize = AppSettings::instance()->windowSize();
    resize(savedSize.isValid() ? savedSize : QSize(960, 640));
    setWindowTitle("deepin-terminal-ghostty");
    setWindowIcon(applicationLogoIcon());

    // Central widget host keeps layout switching local to MainWindow.
    setCentralWidget(m_contentHost);
    m_contentHost->installEventFilter(this);
    m_stackWidget->installEventFilter(this);
    rebuildCentralLayout();

    // Hide remote panel when focus moves outside of it.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (!m_remotePanel || !m_remotePanel->isPanelVisible())
            return;
        if (now && m_remotePanel->isAncestorOf(now))
            return;
        if (QApplication::activePopupWidget())
            return;
        if (QApplication::activeModalWidget())
            return;
        m_remotePanel->hidePanel();
    });

    // Remote management panel overlays the right edge of the content host.
    m_remotePanel = new RemoteManagementPanel(m_contentHost);
    m_remotePanel->hide();
    connect(m_remotePanel, &RemoteManagementPanel::connectServer, this, &MainWindow::onConnectRemoteServer);

    // Titlebar: icon + tabs
    setupTitleBar();

    // Connect global settings changes to all terminals
    auto *settings = AppSettings::instance();
    connect(settings, &AppSettings::terminalFontChanged, this, [this](const QFont &font) {
        for (int i = 0; i < m_stackWidget->count(); ++i) {
            if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i))) {
                if (auto *term = pane->currentTerminal())
                    term->setTerminalFont(font);
            }
        }
    });
    connect(settings, &AppSettings::cursorShapeChanged, this, [this](int shape) {
        for (int i = 0; i < m_stackWidget->count(); ++i) {
            if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i))) {
                if (auto *term = pane->currentTerminal())
                    term->setCursorShape(shape);
            }
        }
    });
    connect(settings, &AppSettings::cursorBlinkChanged, this, [this](bool blink) {
        for (int i = 0; i < m_stackWidget->count(); ++i) {
            if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i))) {
                if (auto *term = pane->currentTerminal())
                    term->setCursorBlinkEnabled(blink);
            }
        }
    });
    connect(settings, &AppSettings::scrollbackLinesChanged, this, [this](int lines) {
        for (int i = 0; i < m_stackWidget->count(); ++i) {
            if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i))) {
                if (auto *term = pane->currentTerminal())
                    term->setScrollbackLines(lines);
            }
        }
    });
    connect(settings, &AppSettings::verticalTabsEnabledChanged, this, [this](bool enabled) {
        if (m_verticalTabsAction && m_verticalTabsAction->isChecked() != enabled)
            m_verticalTabsAction->setChecked(enabled);
        setVerticalTabsEnabled(enabled);
    });
    connect(settings, &AppSettings::colorSchemeChanged, this, [this]() {
        m_previewColorScheme.clear();
        applyThemeToAll();
        if (m_themeGroup) {
            QString scheme = AppSettings::instance()->colorScheme();
            for (auto *act : m_themeGroup->actions()) {
                if (act->data().toString() == scheme)
                    act->setChecked(true);
            }
        }
    });
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged, this, [this]() {
        const QString scheme =
            m_previewColorScheme.isEmpty() ? AppSettings::instance()->colorScheme() : m_previewColorScheme;
        if (scheme == QStringLiteral("system"))
            applyThemeToAll();
    });

    ensureTabBar();

    bool restored = false;
    // An explicit startup payload (command, directory, or environment) names
    // the session this window is for; never substitute a restored snapshot.
    if (createInitialTab && AppSettings::instance()->sessionRestore() && m_startupOptions.execute.isEmpty()
        && m_startupOptions.workingDirectory.isEmpty() && m_startupOptions.environment.isEmpty()) {
        auto &mgr = SessionManager::instance();
        if (mgr.hasSnapshot()) {
            QString behavior = AppSettings::instance()->sessionRestoreBehavior();
            if (behavior == QStringLiteral("auto")) {
                restoreSession();
                restored = true;
            } else if (behavior == QStringLiteral("ask")) {
                auto *dlg = new DDialog(this);
                dlg->setWindowTitle(tr("Restore Session"));
                dlg->setMessage(tr("A previous terminal session was found. Restore it?"));
                dlg->addButton(tr("New Terminal"), false, DDialog::ButtonNormal);
                dlg->addButton(tr("Restore Session"), true, DDialog::ButtonRecommend);
                int result = dlg->exec();
                dlg->deleteLater();
                if (result == 1) {
                    restoreSession();
                    restored = true;
                } else {
                    mgr.clearSnapshot();
                }
            }
        }
    }

    if (!restored && createInitialTab) {
        std::optional<PtySession::StartOptions> initialSessionOptions;
        if (!m_startupOptions.execute.isEmpty() || !m_startupOptions.workingDirectory.isEmpty()
            || !m_startupOptions.environment.isEmpty()) {
            initialSessionOptions = PtySession::StartOptions{.command = m_startupOptions.execute,
                                                             .workingDirectory = m_startupOptions.workingDirectory,
                                                             .environment = m_startupOptions.environment};
        }
        addTab(true, initialSessionOptions);
    }

    m_themes = ThemeLoader::loadThemes();
    applyThemeToAll();

    setupShortcuts();
    initWindowEffects();
}

MainWindow::~MainWindow() = default;

DTabBar *MainWindow::ensureTabBar() {
    if (m_tabBar)
        return m_tabBar;

    m_tabBar = new TabBar(this);
    m_tabBar->setObjectName(QStringLiteral("mainTabBar"));
    m_tabBar->setAccessibleName(tr("Terminal tabs"));
    m_tabBar->setAccessibleDescription(tr("Switch between terminal tabs."));
    m_tabBar->setTabsClosable(true);
    m_tabBar->setVisibleAddButton(true);
    m_tabBar->setElideMode(Qt::ElideRight);
    m_tabBar->setFocusPolicy(Qt::NoFocus);
    m_tabBar->setMovable(true);
    m_tabBar->setDragable(true);

    connect(m_tabBar, &DTabBar::tabAddRequested, this, &MainWindow::onTabAddRequested);
    connect(m_tabBar, &DTabBar::tabCloseRequested, this, [this](int index) { onTabCloseRequested(index, false); });
    connect(m_tabBar, &DTabBar::currentChanged, this, &MainWindow::onTabCurrentChanged);
    connect(m_tabBar, &DTabBar::tabBarClicked, this, [this](int index) {
        if (m_workspaceOverview && m_workspaceOverview->isVisible() && index >= 0 && index < m_tabs.size())
            activateOverviewTab(m_tabs.at(index).id);
    });
    connect(m_tabBar, &DTabBar::tabMoved, this, &MainWindow::onTabMoved);
    connect(m_tabBar, &DTabBar::tabReleaseRequested, this, &MainWindow::onTabReleaseRequested);
    connect(static_cast<TabBar *>(m_tabBar.data()), &TabBar::tabMenuRequested, this, &MainWindow::showTabContextMenu);

    return m_tabBar;
}

QWidget *MainWindow::ensureTabTitlebarWidget() {
    if (!m_tabTitlebarWidget) {
        m_tabTitlebarWidget = new QWidget(this);
        m_tabTitlebarWidget->setObjectName(QStringLiteral("tabTitlebarWidget"));
        m_tabTitlebarWidget->setAccessibleName(tr("Horizontal terminal tabs"));
        m_tabTitlebarWidget->setAccessibleDescription(tr("Titlebar area containing terminal tabs."));
        auto *tabLayout = new QHBoxLayout(m_tabTitlebarWidget);
        tabLayout->setContentsMargins(0, 0, 0, 0);
    }

    auto *tabBar = ensureTabBar();
    auto *tabLayout = qobject_cast<QHBoxLayout *>(m_tabTitlebarWidget->layout());
    if (tabLayout && tabLayout->indexOf(tabBar) < 0)
        tabLayout->addWidget(tabBar, 0, Qt::AlignVCenter);

    return m_tabTitlebarWidget;
}

QWidget *MainWindow::ensureCompactTitlebarWidget() {
    if (m_compactTitlebarWidget)
        return m_compactTitlebarWidget;

    m_compactTitlebarWidget = new QWidget(this);
    m_compactTitlebarWidget->setObjectName(QStringLiteral("compactTitlebarWidget"));
    m_compactTitlebarWidget->setAccessibleName(tr("Compact titlebar"));
    m_compactTitlebarWidget->setAccessibleDescription(tr("Titlebar shown when vertical tabs are enabled."));
    m_compactTitlebarWidget->setFixedHeight(36);
    auto *compactLayout = new QHBoxLayout(m_compactTitlebarWidget);
    compactLayout->setContentsMargins(12, 6, 12, 6);
    compactLayout->addStretch(1);

    return m_compactTitlebarWidget;
}

void MainWindow::detachTabBarFromTitlebarWidget() {
    if (!m_tabBar)
        return;

    if (m_tabBar->parentWidget() == m_tabTitlebarWidget)
        m_tabBar->setParent(this);
}

void MainWindow::setupTitleBar() {
    DTitlebar *tb = titlebar();
    if (!tb)
        return;

    tb->setTitle("");
    tb->setIcon(applicationLogoIcon());
    tb->setAutoHideOnFullscreen(true);
    tb->setSwitchThemeMenuVisible(false);

    // Sidebar toggle, laid out like the DTK and dtkdeclarative titlebar
    // sidebar buttons: a flat checkable icon button right after the app icon,
    // checked while the sidebar is expanded.
    m_sidebarToggleButton = new SidebarToggleButton(tb);
    m_sidebarToggleButton->setObjectName(QStringLiteral("sidebarToggleButton"));
    m_sidebarToggleButton->setAccessibleName(tr("Toggle sidebar"));
    m_sidebarToggleButton->setToolTip(tr("Expand or collapse the sidebar"));
    m_sidebarToggleButton->setIcon(DDciIcon::fromTheme(QStringLiteral("window_sidebar")));
    m_sidebarToggleButton->setIconSize(QSize(kVerticalTitlebarHeight, kVerticalTitlebarHeight));
    m_sidebarToggleButton->setFlat(true);
    m_sidebarToggleButton->setCheckable(true);
    m_sidebarToggleButton->setChecked(!m_sidebarCollapsed);
    m_sidebarToggleButton->setVisible(m_verticalTabsEnabled);
    tb->addWidget(m_sidebarToggleButton, Qt::AlignLeft);
    connect(m_sidebarToggleButton, &DIconButton::toggled, this,
            [this](bool expanded) { setSidebarCollapsed(!expanded); });

    // Embed the tab bar into the DTK titlebar via a custom widget.
    ensureTabTitlebarWidget();
    ensureCompactTitlebarWidget();

    auto *menu = new QMenu(this);

    m_overviewAction = menu->addAction(tr("Workspace overview"));
    m_overviewAction->setObjectName(QStringLiteral("workspaceOverviewAction"));
    m_overviewAction->setCheckable(true);
    connect(m_overviewAction, &QAction::triggered, this, &MainWindow::toggleWorkspaceOverview);

    m_verticalTabsAction = menu->addAction(tr("Vertical Tabs"));
    m_verticalTabsAction->setObjectName(QStringLiteral("verticalTabsAction"));
    m_verticalTabsAction->setToolTip(tr("Toggle vertical tab navigation"));
    m_verticalTabsAction->setStatusTip(tr("Toggle vertical tab navigation"));
    m_verticalTabsAction->setCheckable(true);
    m_verticalTabsAction->setChecked(m_verticalTabsEnabled);
    connect(m_verticalTabsAction, &QAction::toggled, this, [this](bool checked) {
        AppSettings::instance()->setVerticalTabsEnabled(checked);
        setVerticalTabsEnabled(checked);
    });

    auto *remoteAction = menu->addAction(tr("Remote Management"));
    remoteAction->setObjectName(QStringLiteral("remoteManagementAction"));
    remoteAction->setToolTip(tr("Open remote server management"));
    remoteAction->setStatusTip(tr("Open remote server management"));
    connect(remoteAction, &QAction::triggered, this, &MainWindow::onShortcutRemoteManagement);

    m_restoreSessionAction = menu->addAction(tr("Restore Previous Session"));
    m_restoreSessionAction->setObjectName(QStringLiteral("restoreSessionAction"));
    m_restoreSessionAction->setToolTip(tr("Restore the last saved terminal session"));
    m_restoreSessionAction->setStatusTip(tr("Restore the last saved terminal session"));
    m_restoreSessionAction->setEnabled(SessionManager::instance().hasSnapshot()
                                       && AppSettings::instance()->sessionRestore());
    connect(m_restoreSessionAction, &QAction::triggered, this, &MainWindow::restorePreviousSession);

    auto *settingsAction = menu->addAction(tr("Settings"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    settingsAction->setToolTip(tr("Open application settings"));
    settingsAction->setStatusTip(tr("Open application settings"));
    connect(settingsAction, &QAction::triggered, this, &MainWindow::onSettingsTriggered);

    menu->addSeparator();

    auto *themeMenu = menu->addMenu(tr("Theme"));
    auto themes = ThemeLoader::loadThemes();
    QString currentScheme = AppSettings::instance()->colorScheme();

    connect(themeMenu, &QMenu::aboutToShow, this, [this, themeMenu]() { limitMenuHeightToScreen(themeMenu); });

    auto *themeGroup = new QActionGroup(themeMenu);
    themeGroup->setExclusive(true);
    m_themeGroup = themeGroup;

    auto *lightAction = themeMenu->addAction(tr("Light"));
    lightAction->setObjectName(QStringLiteral("lightThemeAction"));
    lightAction->setCheckable(true);
    lightAction->setChecked(currentScheme == QStringLiteral("light"));
    lightAction->setData(QStringLiteral("light"));
    themeGroup->addAction(lightAction);
    connect(lightAction, &QAction::triggered, this, [this]() { commitThemeScheme(QStringLiteral("light")); });

    auto *darkAction = themeMenu->addAction(tr("Dark"));
    darkAction->setObjectName(QStringLiteral("darkThemeAction"));
    darkAction->setCheckable(true);
    darkAction->setChecked(currentScheme == QStringLiteral("dark"));
    darkAction->setData(QStringLiteral("dark"));
    themeGroup->addAction(darkAction);
    connect(darkAction, &QAction::triggered, this, [this]() { commitThemeScheme(QStringLiteral("dark")); });

    auto *systemAction = themeMenu->addAction(tr("System"));
    systemAction->setObjectName(QStringLiteral("systemThemeAction"));
    systemAction->setCheckable(true);
    systemAction->setChecked(currentScheme == QStringLiteral("system"));
    systemAction->setData(QStringLiteral("system"));
    themeGroup->addAction(systemAction);
    connect(systemAction, &QAction::triggered, this, [this]() { commitThemeScheme(QStringLiteral("system")); });

    themeMenu->addSeparator();

    QStringList extraNames;
    for (const auto &t : themes) {
        if (t.name != QStringLiteral("dark") && t.name != QStringLiteral("light"))
            extraNames.append(t.name);
    }
    std::sort(extraNames.begin(), extraNames.end(), [&themes](const QString &a, const QString &b) {
        QString dispA, dispB;
        for (const auto &t : themes) {
            if (t.name == a)
                dispA = t.displayName;
            if (t.name == b)
                dispB = t.displayName;
        }
        return dispA.localeAwareCompare(dispB) < 0;
    });

    for (const QString &name : extraNames) {
        QString displayName;
        for (const auto &t : themes) {
            if (t.name == name) {
                displayName = t.displayName;
                break;
            }
        }
        auto *act = themeMenu->addAction(displayName);
        act->setCheckable(true);
        act->setChecked(currentScheme == name);
        act->setData(name);
        themeGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, name]() { commitThemeScheme(name); });
    }

    connect(themeMenu, &QMenu::hovered, this, [this](QAction *action) {
        if (!action || action->isSeparator())
            return;
        const QString scheme = action->data().toString();
        if (!scheme.isEmpty())
            previewThemeScheme(scheme);
    });
    connect(themeMenu, &QMenu::aboutToHide, this, &MainWindow::clearThemePreview);

    menu->addSeparator();

    updateTitlebarPresentation();
    tb->setMenu(menu);
}

void MainWindow::addTab(bool activate, const std::optional<PtySession::StartOptions> &startOptions) {
    qCInfo(appLog) << "Creating terminal tab" << m_nextTabId;
    if (activate && m_workspaceOverview && m_workspaceOverview->isVisible())
        setWorkspaceOverviewVisible(false);
    auto *pane = new TermPane(startOptions, m_stackWidget);

    connectPaneSignals(pane);

    int stackIndex = m_stackWidget->addWidget(pane);
    m_tabs.append(TabRecord{m_nextTabId++, pane, tr("Terminal"), true});

    // DTabBar::addTab returns the visual tab index; we keep it in sync with stack index
    int tabIndex = m_tabBar->addTab(tr("Terminal"));
    m_tabBar->setTabData(tabIndex, stackIndex);

    if (auto *record = tabRecordForPane(pane))
        refreshTabRecord(*record);
    syncTabWidgetsFromRecords();

    if (activate) {
        m_tabBar->setCurrentIndex(tabIndex);
        if (auto *term = pane->currentTerminal())
            term->setFocus();
    }

    if (!m_themes.isEmpty()) {
        auto theme = resolveTheme();
        for (auto *term : pane->findChildren<TerminalWidget *>())
            term->applyTheme(theme);
    }

    if (m_compositorHasBlur) {
        pane->setOpacity(AppSettings::instance()->opacity());
    }
}

void MainWindow::connectPaneSignals(TermPane *pane) {
    if (!pane)
        return;

    connect(pane, &TermPane::terminalTitleChanged, this, &MainWindow::onTerminalTitleChanged);
    connect(pane, &TermPane::desktopNotificationRequested, this, [](const QString &title, const QString &body) {
        QString applicationName = QGuiApplication::applicationDisplayName();
        if (applicationName.isEmpty())
            applicationName = QStringLiteral("Deepin Terminal");

        QDBusMessage message = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
        message << applicationName << uint(0) << QStringLiteral("deepin-terminal-ghostty") << title << body
                << QStringList{} << QVariantMap{} << -1;
        QDBusConnection::sessionBus().asyncCall(message);
    });
    connect(pane, &TermPane::startupSessionExited, this, [this](int exitCode) {
        if (m_startupSessionHandled)
            return;
        m_startupSessionHandled = true;
        Q_EMIT startupSessionFinished(exitCode);
        if (m_startupOptions.waitForChild)
            close();
    });
    connect(pane, &TermPane::sessionClosed, this, &MainWindow::onTerminalSessionClosed);
    connect(pane, &TermPane::currentTerminalChanged, this, &MainWindow::onPaneTerminalChanged);
    connect(pane, &TermPane::paneStructureChanged, this, [this, pane]() {
        if (auto *record = tabRecordForPane(pane))
            refreshTabRecord(*record);
        syncTabWidgetsFromRecords();
    });
    connect(pane, &TermPane::activePaneChanged, this, [this, pane](const QUuid &) {
        if (auto *record = tabRecordForPane(pane))
            refreshTabRecord(*record);
        syncTabWidgetsFromRecords();
    });
    connect(pane, &TermPane::paneTitleChanged, this, [this, pane](const QUuid &, const QString &) {
        if (auto *record = tabRecordForPane(pane))
            refreshTabRecord(*record);
        syncTabWidgetsFromRecords();
    });
    connect(pane, &TermPane::paneCommandStateChanged, this,
            [this, pane](const QUuid &, TerminalWidget::CommandState state) {
                if (auto *record = tabRecordForPane(pane)) {
                    refreshTabRecord(*record);
                    if (state == TerminalWidget::CommandState::Succeeded
                        || state == TerminalWidget::CommandState::Failed) {
                        const int tabIdx = static_cast<int>(record - &m_tabs[0]);
                        if (tabIdx >= 0 && tabIdx < m_tabs.size() && tabIdx != m_tabBar->currentIndex())
                            record->hasPendingCommandResult = true;
                    }
                }
                syncTabWidgetsFromRecords();
            });
    connect(pane, &TermPane::paneProgramStatusChanged, this, [this, pane](const QUuid &) {
        if (auto *record = tabRecordForPane(pane))
            refreshTabRecord(*record);
        syncTabWidgetsFromRecords();
    });
    connect(pane, &TermPane::requestSettings, this, &MainWindow::onSettingsTriggered);
}

void MainWindow::adoptDetachedTab(TabRecord record, bool activate) {
    auto *pane = record.pane.data();
    if (!pane)
        return;

    pane->setParent(m_stackWidget);
    connectPaneSignals(pane);

    const int stackIndex = m_stackWidget->addWidget(pane);
    if (record.id <= 0)
        record.id = m_nextTabId++;
    else
        m_nextTabId = qMax(m_nextTabId, record.id + 1);
    if (record.title.isEmpty())
        record.title = tr("Terminal");
    m_tabs.append(record);

    const int tabIndex = m_tabBar->addTab(record.title);
    m_tabBar->setTabData(tabIndex, stackIndex);

    if (auto *tabRecord = tabRecordForPane(pane))
        refreshTabRecord(*tabRecord);

    if (!m_themes.isEmpty()) {
        auto theme = resolveTheme();
        for (auto *term : pane->findChildren<TerminalWidget *>())
            term->applyTheme(theme);
    }

    if (m_compositorHasBlur)
        pane->setOpacity(AppSettings::instance()->opacity());

    syncTabWidgetsFromRecords();
    if (activate) {
        m_tabBar->setCurrentIndex(tabIndex);
        if (m_workspaceOverview && m_workspaceOverview->isVisible())
            m_workspaceOverview->focusSearch();
        else if (auto *term = pane->currentTerminal())
            term->setFocus();
    }
}

void MainWindow::detachTabToNewWindow(int index) {
    if (index < 0)
        index = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (!m_tabBar || index < 0 || index >= m_tabs.size() || index >= m_tabBar->count())
        return;

    TabRecord record = m_tabs.takeAt(index);
    auto *pane = record.pane.data();
    if (!pane) {
        syncTabWidgetsFromRecords();
        return;
    }

    const bool detachedWasCurrent = (index == m_tabBar->currentIndex());
    m_stackWidget->removeWidget(pane);
    QObject::disconnect(pane, nullptr, this, nullptr);
    pane->setParent(nullptr);
    m_tabBar->removeTab(index);
    syncTabWidgetsFromRecords();

    auto *window = new MainWindow(StartupOptions{}, nullptr, false);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->resize(size());
    window->move(pos() + QPoint(40, 40));
    window->adoptDetachedTab(record, true);
    window->show();
    window->raise();
    window->activateWindow();

    if (m_tabs.isEmpty()) {
        m_hasConfirmedClose = true;
        close();
        return;
    }

    if (detachedWasCurrent) {
        const int nextIndex = qMin(index, m_tabs.size() - 1);
        if (nextIndex >= 0)
            m_tabBar->setCurrentIndex(nextIndex);
    }
}

void MainWindow::onTabAddRequested() {
    if (m_workspaceOverview && m_workspaceOverview->isVisible())
        setWorkspaceOverviewVisible(false);
    std::optional<PtySession::StartOptions> options;
    if (auto *term = currentTerminal()) {
        QString cwd = term->workingDirectory();
        if (!cwd.isEmpty())
            options = PtySession::StartOptions{{}, cwd};
    }
    addTab(true, options);
}

void MainWindow::onTabCloseRequested(int index, bool hasConfirmed) {
    int stackIndex = m_tabBar->tabData(index).toInt();
    QWidget *page = m_stackWidget->widget(stackIndex);
    if (!page)
        return;

    for (auto *terminal : page->findChildren<TerminalWidget *>()) {
        if (terminal->isTerminalBusy()) {
            const auto tabId = m_tabs.at(index).id;
            connect(
                terminal, &TerminalWidget::terminalIdle, this,
                [this, tabId, hasConfirmed] {
                    const int current = indexOfTabId(tabId);
                    if (current >= 0)
                        onTabCloseRequested(current, hasConfirmed);
                },
                Qt::SingleShotConnection);
            return;
        }
    }
    if (!hasConfirmed) {
        auto *pane = qobject_cast<TermPane *>(page);
        if (pane && pane->runningTerminalCount() > 0) {
            const int count = pane->runningTerminalCount();
            const QString body = count == 1 ? tr("There is still a process running in this terminal. "
                                                 "Closing the terminal will kill it.")
                                            : tr("There are still %1 processes running in this terminal. "
                                                 "Closing the terminal will kill all of them.")
                                                  .arg(count);
            showExitConfirmDialog(tr("Close this terminal?"), body, [this, tabId = m_tabs.at(index).id]() {
                const int currentIndex = indexOfTabId(tabId);
                if (currentIndex >= 0)
                    onTabCloseRequested(currentIndex, true);
            });
            return;
        }
    }

    qCInfo(appLog) << "Closing terminal tab at index" << index;

    auto *pane = qobject_cast<TermPane *>(page);
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).pane == pane) {
            m_tabs.removeAt(i);
            break;
        }
    }

    m_stackWidget->removeWidget(page);
    page->deleteLater();

    m_tabBar->removeTab(index);

    // If no tabs left, close the window
    if (m_tabBar->count() == 0) {
        qCInfo(appLog) << "Last tab closed, closing main window";
        close();
        return;
    }

    // Sync remaining tab data with new stack indices
    for (int i = 0; i < m_tabBar->count(); ++i) {
        int oldStackIndex = m_tabBar->tabData(i).toInt();
        if (oldStackIndex > stackIndex) {
            m_tabBar->setTabData(i, oldStackIndex - 1);
        }
    }

    syncTabWidgetsFromRecords();
}

void MainWindow::onTabCurrentChanged(int index) {
    if (index < 0 || index >= m_tabBar->count())
        return;
    if (index >= m_tabs.size()) {
        syncTabWidgetsFromRecords();
        return;
    }

    auto *pane = m_tabs.at(index).pane.data();
    const int stackIndex = m_stackWidget->indexOf(pane);
    if (!pane || stackIndex < 0) {
        qCWarning(appLog) << "Ignoring tab activation for pane outside stack" << index;
        syncTabWidgetsFromRecords();
        return;
    }

    m_tabs[index].hasPendingCommandResult = false;
    // Showing the tab is what makes finished records seen; terminal focus
    // does not reach unfocused splits, an inactive window, or the overview.
    pane->acknowledgeProgramStatuses();
    if (m_tabBar->tabData(index).toInt() != stackIndex)
        m_tabBar->setTabData(index, stackIndex);
    m_stackWidget->setCurrentIndex(stackIndex);

    if (auto *term = pane->currentTerminal()) {
        setWindowTitle(term->property("currentTitle").toString());
        if (!m_workspaceOverview || !m_workspaceOverview->isVisible())
            term->setFocus();
    }

    syncTabWidgetsFromRecords();
}

void MainWindow::onTabMoved(int fromIndex, int toIndex) {
    if (fromIndex < 0 || toIndex < 0 || fromIndex >= m_tabs.size() || toIndex >= m_tabs.size()
        || fromIndex == toIndex) {
        syncTabWidgetsFromRecords();
        return;
    }

    auto *activePane = currentPane();
    m_tabs.move(fromIndex, toIndex);
    syncTabWidgetsFromRecords();

    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).pane != activePane)
            continue;
        if (m_tabBar->currentIndex() != i)
            m_tabBar->setCurrentIndex(i);
        break;
    }
}

void MainWindow::onTabReleaseRequested(int index) {
    detachTabToNewWindow(index);
}

void MainWindow::showTabContextMenu(int index) {
    if (index < 0 || index >= m_tabBar->count() || index >= m_tabs.size())
        return;

    const int tabId = m_tabs.at(index).id;

    QMenu menu(this);
    menu.addAction(tr("Close tab"), this, [this, tabId]() {
        const int idx = indexOfTabId(tabId);
        if (idx >= 0)
            onTabCloseRequested(idx);
    });

    auto *closeOtherAction = menu.addAction(tr("Close other tabs"), this, [this, tabId]() {
        const int idx = indexOfTabId(tabId);
        if (idx >= 0)
            closeOtherTabs(idx);
    });
    closeOtherAction->setEnabled(m_tabBar->count() >= 2);

    menu.addAction(tr("Rename title"), this, [this, tabId]() {
        const int idx = indexOfTabId(tabId);
        if (idx >= 0)
            renameTabTitle(idx);
    });

    menu.exec(QCursor::pos());
}

void MainWindow::onTerminalTitleChanged(const QString &title) {
    auto *pane = qobject_cast<TermPane *>(sender());
    if (!pane)
        return;

    if (auto *record = tabRecordForPane(pane))
        record->title = title.isEmpty() ? tr("Terminal") : title;
    syncTabWidgetsFromRecords();
}

void MainWindow::onTerminalSessionClosed() {
    auto *pane = qobject_cast<TermPane *>(sender());
    if (!pane)
        return;

    qCInfo(appLog) << "Terminal session closed, removing pane";
    closePane(pane);
}

void MainWindow::onPaneTerminalChanged(TerminalWidget *term) {
    if (!term)
        return;
    auto *pane = qobject_cast<TermPane *>(sender());
    if (!pane || pane != currentPane())
        return;
    if (auto *record = tabRecordForPane(pane))
        refreshTabRecord(*record);
    syncTabWidgetsFromRecords();
    if (!m_workspaceOverview || !m_workspaceOverview->isVisible())
        term->setFocus();
}

void MainWindow::closePane(TermPane *pane) {
    if (!pane)
        return;

    const int stackIndex = m_stackWidget->indexOf(pane);
    if (stackIndex < 0)
        return;

    for (int i = 0; i < m_tabBar->count(); ++i) {
        if (m_tabBar->tabData(i).toInt() == stackIndex) {
            onTabCloseRequested(i);
            return;
        }
    }
}

TermPane *MainWindow::currentPane() const {
    return qobject_cast<TermPane *>(m_stackWidget->currentWidget());
}

TerminalWidget *MainWindow::currentTerminal() const {
    if (auto *pane = currentPane())
        return pane->currentTerminal();
    return nullptr;
}

QString MainWindow::controlWindowId() const {
    return m_controlWindowId.toString(QUuid::WithoutBraces);
}

QJsonObject MainWindow::controlSnapshot() const {
    QJsonObject window;
    window.insert(QStringLiteral("id"), controlWindowId());
    window.insert(QStringLiteral("title"), windowTitle());
    window.insert(QStringLiteral("active"), isActiveWindow());

    QJsonArray tabs;
    for (int i = 0; i < m_tabs.size(); ++i) {
        const auto &record = m_tabs.at(i);
        QJsonObject tab;
        tab.insert(QStringLiteral("id"), record.id);
        tab.insert(QStringLiteral("title"), record.title);
        tab.insert(QStringLiteral("active"), i == m_tabBar->currentIndex());
        tab.insert(QStringLiteral("panes"), record.pane ? record.pane->controlPaneSnapshots() : QJsonArray{});
        tabs.append(tab);
    }
    window.insert(QStringLiteral("tabs"), tabs);
    return window;
}

bool MainWindow::controlNewTab(QString *createdPaneId) {
    addTab(true);
    if (createdPaneId) {
        if (auto *pane = currentPane())
            *createdPaneId = pane->activePaneId().toString(QUuid::WithoutBraces);
    }
    return currentPane() != nullptr;
}

bool MainWindow::controlOpenTab(const QString &workingDirectory, const QString &command, const QStringList &environment,
                                QString *createdPaneId) {
    std::optional<PtySession::StartOptions> startOptions;
    if (!command.isEmpty() || !workingDirectory.isEmpty() || !environment.isEmpty())
        startOptions = PtySession::StartOptions{
            .command = command, .workingDirectory = workingDirectory, .environment = environment};

    addTab(true, startOptions);
    if (createdPaneId) {
        if (auto *pane = currentPane())
            *createdPaneId = pane->activePaneId().toString(QUuid::WithoutBraces);
    }
    return currentPane() != nullptr;
}

bool MainWindow::controlSplitPane(const QUuid &paneId, Qt::Orientation orientation, QString *createdPaneId) {
    for (auto &record : m_tabs) {
        if (!record.pane)
            continue;
        QUuid newPaneId;
        if (!record.pane->controlSplitPane(paneId, orientation, &newPaneId))
            continue;
        if (createdPaneId)
            *createdPaneId = newPaneId.toString(QUuid::WithoutBraces);
        refreshTabRecord(record);
        syncTabWidgetsFromRecords();
        return true;
    }
    return false;
}

bool MainWindow::controlSendText(const QUuid &paneId, const QString &text) {
    for (auto &record : m_tabs) {
        if (record.pane && record.pane->sendTextToPane(paneId, text))
            return true;
    }
    return false;
}

bool MainWindow::controlExecuteCommand(const QUuid &paneId, const QString &command) {
    for (auto &record : m_tabs) {
        if (record.pane && record.pane->executeCommandInPane(paneId, command))
            return true;
    }
    return false;
}

int MainWindow::indexOfTabId(int tabId) const {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == tabId)
            return i;
    }
    return -1;
}

void MainWindow::moveTabById(int tabId, int targetIndex) {
    const int sourceIndex = indexOfTabId(tabId);
    if (sourceIndex < 0 || targetIndex < 0 || targetIndex >= m_tabs.size() || sourceIndex == targetIndex)
        return;

    int currentTabId = 0;
    const int currentIndex = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (currentIndex >= 0 && currentIndex < m_tabs.size())
        currentTabId = m_tabs.at(currentIndex).id;

    TabRecord record = m_tabs.takeAt(sourceIndex);
    m_tabs.insert(targetIndex, record);

    const int restoredCurrentIndex = indexOfTabId(currentTabId);
    if (m_tabBar) {
        const QSignalBlocker blocker(m_tabBar);
        syncTabWidgetsFromRecords();
        if (restoredCurrentIndex >= 0 && m_tabBar->currentIndex() != restoredCurrentIndex)
            m_tabBar->setCurrentIndex(restoredCurrentIndex);
    } else {
        syncTabWidgetsFromRecords();
    }

    if (restoredCurrentIndex >= 0)
        onTabCurrentChanged(restoredCurrentIndex);
}

MainWindow::TabRecord *MainWindow::tabRecordForPane(TermPane *pane) {
    if (!pane)
        return nullptr;

    for (auto &record : m_tabs) {
        if (record.pane == pane)
            return &record;
    }
    return nullptr;
}

void MainWindow::refreshTabRecord(TabRecord &record) {
    if (!record.pane) {
        record.title = tr("Terminal");
        return;
    }

    const auto infos = record.pane->paneInfos();
    for (const auto &info : infos) {
        if (info.isActive) {
            record.title = info.title.isEmpty() ? tr("Terminal") : info.title;
            return;
        }
    }

    record.title = tr("Terminal");
}

void MainWindow::refreshTabRecords() {
    for (auto &record : m_tabs)
        refreshTabRecord(record);
}

void MainWindow::syncTabWidgetsFromRecords() {
    for (int i = 0; i < m_tabs.size() && i < m_tabBar->count(); ++i) {
        m_tabBar->setTabText(i, m_tabs.at(i).title);
        m_tabBar->setTabData(i, m_stackWidget->indexOf(m_tabs.at(i).pane));
    }

    const int currentIndex = m_tabBar->currentIndex();
    if (currentIndex >= 0 && currentIndex < m_tabs.size())
        setWindowTitle(m_tabs.at(currentIndex).title);
    else
        setWindowTitle(QStringLiteral("deepin-terminal-ghostty"));

    refreshSidebar();
    if (m_workspaceOverview && m_workspaceOverview->isVisible()) {
        refreshWorkspaceOverview();
        if (!m_workspaceOverview->isAncestorOf(QApplication::focusWidget()) && !QApplication::activeModalWidget())
            m_workspaceOverview->focusSearch();
    }
}

void MainWindow::refreshSidebar() {
    if (!m_verticalSidebar)
        return;
    if (m_verticalSidebar->isTabDragActive())
        return;

    QList<VerticalTabSidebar::TabItem> items;
    items.reserve(m_tabs.size());
    for (int i = 0; i < m_tabs.size(); ++i) {
        const auto &record = m_tabs.at(i);
        VerticalTabSidebar::TabItem item;
        item.id = record.id;
        item.title = record.title.isEmpty() ? tr("Terminal") : record.title;
        item.isCurrent = (i == m_tabBar->currentIndex());
        item.expanded = record.expanded;
        if (record.pane)
            item.panes = record.pane->paneInfos();
        item.hasPendingCommandResult = record.hasPendingCommandResult;
        items.append(item);
    }

    m_verticalSidebar->setItems(items);
    m_verticalSidebar->setVisible(m_verticalTabsEnabled);
}

void MainWindow::onSettingsTriggered() {
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(this);
    }
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

void MainWindow::setVerticalTabsEnabled(bool enabled) {
    if (m_verticalTabsEnabled == enabled)
        return;

    m_verticalTabsEnabled = enabled;
    if (m_verticalTabsAction && m_verticalTabsAction->isChecked() != enabled)
        m_verticalTabsAction->setChecked(enabled);
    updateTitlebarPresentation();
    rebuildCentralLayout();
}

void MainWindow::rebuildCentralLayout() {
    if (!m_contentHost)
        return;

    auto *layout = qobject_cast<QHBoxLayout *>(m_contentHost->layout());
    if (!layout) {
        layout = new QHBoxLayout(m_contentHost);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
    }

    while (QLayoutItem *item = layout->takeAt(0)) {
        delete item;
    }

    // Ensure remote panel stays on top of content host after layout rebuild
    if (m_remotePanel)
        m_remotePanel->raise();

    if (m_verticalTabsEnabled) {
        if (!m_verticalSidebar) {
            m_verticalSidebar = new VerticalTabSidebar(this);
            m_verticalSidebar->setCollapsed(m_sidebarCollapsed);
            qreal opacity = AppSettings::instance()->opacity();
            if (!m_compositorHasBlur)
                opacity = 1.0;
            m_verticalSidebar->setOpacity(opacity);
            connect(m_verticalSidebar, &VerticalTabSidebar::tabActivated, this,
                    [this](int tabId) { gotoTab(indexOfTabId(tabId)); });
            connect(m_verticalSidebar, &VerticalTabSidebar::tabExpansionToggled, this, [this](int tabId) {
                const int index = indexOfTabId(tabId);
                if (index < 0 || index >= m_tabs.size())
                    return;
                m_tabs[index].expanded = !m_tabs[index].expanded;
                refreshSidebar();
            });
            connect(m_verticalSidebar, &VerticalTabSidebar::tabMoveRequested, this, &MainWindow::moveTabById);
            connect(m_verticalSidebar, &VerticalTabSidebar::tabDragFinished, this, &MainWindow::refreshSidebar);
            connect(m_verticalSidebar, &VerticalTabSidebar::addTabRequested, this, &MainWindow::onTabAddRequested);
            connect(m_verticalSidebar, &VerticalTabSidebar::tabCloseRequested, this, [this](int tabId) {
                const int index = indexOfTabId(tabId);
                if (index >= 0)
                    onTabCloseRequested(index, false);
            });
            connect(m_verticalSidebar, &VerticalTabSidebar::tabMenuRequested, this, [this](int tabId) {
                const int index = indexOfTabId(tabId);
                if (index >= 0)
                    showTabContextMenu(index);
            });
        }
        if (!m_mainSplitter) {
            m_mainSplitter = new QSplitter(Qt::Horizontal, this);
            m_mainSplitter->setChildrenCollapsible(false);
            m_mainSplitter->setHandleWidth(1);
            const QPalette palette = DGuiApplicationHelper::instance()->applicationPalette();
            m_mainSplitter->setStyleSheet(TermPane::splitterHandleStyleSheet(palette.color(QPalette::Window),
                                                                             palette.color(QPalette::WindowText)));
            m_mainSplitter->setObjectName(QStringLiteral("verticalTabsSplitter"));
            connect(m_mainSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
                // A fold overrides the handle until it has finished.
                if (m_sidebarCollapsed || !m_verticalSidebar || m_sidebarTransition)
                    return;
                m_sidebarExpandedWidth = m_verticalSidebar->width();
                AppSettings::instance()->saveSidebarWidth(m_sidebarExpandedWidth);
            });
        }
        bool sidebarJustAdded = (m_mainSplitter->indexOf(m_verticalSidebar) < 0);
        if (m_verticalSidebar->parentWidget() != m_mainSplitter)
            m_verticalSidebar->setParent(m_mainSplitter);
        if (m_stackWidget->parentWidget() != m_mainSplitter)
            m_stackWidget->setParent(m_mainSplitter);
        if (sidebarJustAdded)
            m_mainSplitter->insertWidget(0, m_verticalSidebar);
        if (m_mainSplitter->indexOf(m_stackWidget) < 0)
            m_mainSplitter->addWidget(m_stackWidget);
        m_mainSplitter->setStretchFactor(0, 0);
        m_mainSplitter->setStretchFactor(1, 1);
        if (sidebarJustAdded) {
            const int sidebarWidth = m_sidebarCollapsed ? m_verticalSidebar->collapsedWidth() : expandedSidebarWidth();
            m_mainSplitter->setSizes({sidebarWidth, width() - sidebarWidth});
        }
        updateSidebarWidthLimits();
        layout->addWidget(m_mainSplitter);
    } else {
        layout->addWidget(m_stackWidget);
        if (m_verticalSidebar)
            m_verticalSidebar->hide();
    }

    refreshTabRecords();
    refreshSidebar();
    syncOverviewAction();
    if (m_verticalTabsEnabled && m_mainSplitter)
        m_mainSplitter->setVisible(!m_workspaceOverview || !m_workspaceOverview->isVisible());
    if (m_workspaceOverview && m_workspaceOverview->isVisible()) {
        updateOverviewGeometry();
        m_workspaceOverview->raise();
        m_workspaceOverview->focusSearch();
    }
}

int MainWindow::expandedSidebarWidth() const {
    const int preferred = m_sidebarExpandedWidth > 0 ? m_sidebarExpandedWidth : kSidebarDefaultWidth;
    return qMax(kSidebarMinWidth, qMin(preferred, width() / 2));
}

void MainWindow::updateSidebarWidthLimits() {
    if (!m_verticalSidebar)
        return;

    if (m_sidebarCollapsed) {
        // A fixed width also stops the splitter handle from dragging the rail.
        const int railWidth = m_verticalSidebar->collapsedWidth();
        m_verticalSidebar->setMinimumWidth(railWidth);
        m_verticalSidebar->setMaximumWidth(railWidth);
        return;
    }

    m_verticalSidebar->setMinimumWidth(kSidebarMinWidth);
    m_verticalSidebar->setMaximumWidth(width() / 2);
}

void MainWindow::applySidebarWidth() {
    if (!m_verticalSidebar || !m_mainSplitter)
        return;

    // Widen the limits first: the splitter keeps every child inside them,
    // which would otherwise stop the sidebar from shrinking to the rail.
    m_verticalSidebar->setMinimumWidth(0);
    m_verticalSidebar->setMaximumWidth(width());
    setSidebarSplitterWidth(m_sidebarCollapsed ? m_verticalSidebar->collapsedWidth() : expandedSidebarWidth());
    updateSidebarWidthLimits();
}

void MainWindow::setSidebarSplitterWidth(int sidebarWidth) {
    m_mainSplitter->setSizes(
        {sidebarWidth, qMax(0, m_mainSplitter->width() - m_mainSplitter->handleWidth() - sidebarWidth)});
}

void MainWindow::animateSidebarWidth(bool collapsed) {
    VerticalTabSidebar *sidebar = m_verticalSidebar;
    const bool switches = sidebar->isCollapsed() != collapsed;
    const int startWidth = sidebar->width();
    const int endWidth = collapsed ? sidebar->collapsedWidth() : expandedSidebarWidth();
    const qreal startOpacity = sidebar->transitionOpacity();

    // Widen the limits first, as applySidebarWidth() does.
    sidebar->setMinimumWidth(0);
    sidebar->setMaximumWidth(width());

    auto *animation = new QVariantAnimation(this);
    animation->setObjectName(QStringLiteral("sidebarTransition"));
    animation->setDuration(kPanelMotionDurationMs);
    animation->setEasingCurve(kPanelMotionCurve);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this, collapsed, switches, startWidth, endWidth, startOpacity](const QVariant &value) {
                const qreal progress = value.toReal();
                setSidebarSplitterWidth(qRound(startWidth + progress * (endWidth - startWidth)));

                if (!switches) {
                    // Toggled back before the old list had faded out: bring the list straight back.
                    m_verticalSidebar->setTransitionOpacity(
                        startOpacity + (1.0 - startOpacity) * qMin(1.0, progress / kSidebarSwitchProgress));
                    return;
                }

                if (progress < kSidebarSwitchProgress) {
                    m_verticalSidebar->setTransitionOpacity(1.0 - progress / kSidebarSwitchProgress);
                    return;
                }
                // The list is invisible here: this is where rows become tiles or the other way round.
                m_verticalSidebar->setCollapsed(collapsed);
                m_verticalSidebar->setTransitionOpacity((progress - kSidebarSwitchProgress)
                                                        / (1.0 - kSidebarSwitchProgress));
            });
    connect(animation, &QAbstractAnimation::finished, this, [this, collapsed, animation]() {
        if (m_sidebarTransition == animation)
            m_sidebarTransition = nullptr;
        // Land on the same state as a switch without the fold.
        m_verticalSidebar->setCollapsed(collapsed);
        m_verticalSidebar->setTransitionOpacity(1.0);
        applySidebarWidth();
    });
    m_sidebarTransition = animation;
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::setSidebarCollapsed(bool collapsed) {
    if (m_sidebarCollapsed == collapsed)
        return;

    // A running fold set out from the width the sidebar had when it was last
    // expanded; folding again from a half-folded width would lose that one.
    const bool folding = m_sidebarTransition != nullptr;
    m_sidebarCollapsed = collapsed;

    // The toggle is checked while the sidebar is expanded.
    if (m_sidebarToggleButton && m_sidebarToggleButton->isChecked() == collapsed)
        m_sidebarToggleButton->setChecked(!collapsed);
    AppSettings::instance()->saveSidebarCollapsed(collapsed);

    if (!m_verticalSidebar)
        return;

    // Expanding gives back the width the sidebar had before it was collapsed.
    if (collapsed && !folding && m_verticalSidebar->isVisible()) {
        m_sidebarExpandedWidth = m_verticalSidebar->width();
        AppSettings::instance()->saveSidebarWidth(m_sidebarExpandedWidth);
    }

    if (m_sidebarTransition) {
        m_sidebarTransition->stop();
        m_verticalSidebar->setTransitionOpacity(1.0);
    }
    // With nothing on screen to see it move, the sidebar switches at once.
    if (!m_verticalSidebar->isVisible()) {
        m_verticalSidebar->setCollapsed(collapsed);
        applySidebarWidth();
        return;
    }
    animateSidebarWidth(collapsed);
}

void MainWindow::updateTitlebarPresentation() {
    DTitlebar *tb = titlebar();
    if (!tb)
        return;

    if (m_titlebarDefaultHeight <= 0)
        m_titlebarDefaultHeight = tb->height();

    // The sidebar only exists in vertical mode.
    if (m_sidebarToggleButton)
        m_sidebarToggleButton->setVisible(m_verticalTabsEnabled);

    // The titlebar widget of the other mode is not in the titlebar layout.
    // Left visible it would float over the titlebar's top-left corner and
    // swallow the clicks that land there, so the unused one is hidden and
    // the used one shown explicitly.
    if (m_verticalTabsEnabled) {
        detachTabBarFromTitlebarWidget();
        ensureTabBar()->hide();
        auto *compactTitlebar = ensureCompactTitlebarWidget();
        tb->setCustomWidget(compactTitlebar);
        compactTitlebar->show();
        if (m_tabTitlebarWidget)
            m_tabTitlebarWidget->hide();
        tb->setFixedHeight(kVerticalTitlebarHeight);
    } else {
        auto *tabBar = ensureTabBar();
        auto *tabTitlebar = ensureTabTitlebarWidget();
        tb->setCustomWidget(tabTitlebar);
        tabTitlebar->show();
        if (m_compactTitlebarWidget)
            m_compactTitlebarWidget->hide();
        tabBar->show();
        tb->setFixedHeight(m_titlebarDefaultHeight);
    }
}

void MainWindow::toggleWorkspaceOverview() {
    setWorkspaceOverviewVisible(!m_workspaceOverview || !m_workspaceOverview->isVisible());
}

void MainWindow::setWorkspaceOverviewVisible(bool visible) {
    if (visible && m_tabs.isEmpty())
        return;
    if (visible && !m_workspaceOverview) {
        m_workspaceOverview = new WorkspaceOverview(m_contentHost);
        m_workspaceOverview->hide();
        m_overviewRefreshTimer = new QTimer(this);
        m_overviewRefreshTimer->setInterval(500);
        connect(m_overviewRefreshTimer, &QTimer::timeout, this, &MainWindow::refreshWorkspaceOverview);
        connect(m_workspaceOverview, &WorkspaceOverview::dismissRequested, this,
                [this]() { setWorkspaceOverviewVisible(false); });
        connect(m_workspaceOverview, &WorkspaceOverview::tabActivated, this, &MainWindow::activateOverviewTab);
        connect(m_workspaceOverview, &WorkspaceOverview::tabCloseRequested, this, [this](int tabId) {
            const int index = indexOfTabId(tabId);
            if (index >= 0)
                onTabCloseRequested(index);
        });
    }
    if (!m_workspaceOverview || m_workspaceOverview->isVisible() == visible)
        return;
    if (visible) {
        if (m_remotePanel)
            m_remotePanel->hidePanel();
        updateOverviewGeometry();
        const QPixmap terminalFrame = grabOverviewFrame(m_contentHost);
        refreshWorkspaceOverview();
        m_workspaceOverview->show();
        if (m_verticalTabsEnabled && m_mainSplitter)
            m_mainSplitter->hide();
        m_workspaceOverview->raise();
        m_workspaceOverview->focusSearch();
        m_overviewRefreshTimer->start();
        for (auto *shortcut : findChildren<QShortcut *>()) {
            if (shortcut == m_scWorkspaceOverview)
                continue;
            m_overviewShortcutStates.append({shortcut, shortcut->isEnabled()});
            shortcut->setEnabled(false);
        }
        beginOverviewTransition(true, terminalFrame);
    } else {
        const QPixmap overviewFrame = grabOverviewFrame(m_workspaceOverview);
        m_workspaceOverview->hide();
        if (m_verticalTabsEnabled && m_mainSplitter)
            m_mainSplitter->show();
        m_overviewRefreshTimer->stop();
        for (const auto &state : m_overviewShortcutStates) {
            if (state.first)
                state.first->setEnabled(state.second);
        }
        m_overviewShortcutStates.clear();
        if (auto *term = currentTerminal())
            term->setFocus(Qt::OtherFocusReason);
        beginOverviewTransition(false, overviewFrame);
    }
    syncOverviewAction();
}

QPixmap MainWindow::grabOverviewFrame(QWidget *widget) {
    const HiddenGeometryEventGuard guard(this);
    const bool overlayVisible = m_overviewTransition && m_overviewTransition->isVisible();
    if (overlayVisible)
        m_overviewTransition->hide();
    const QPixmap frame = widget->grab();
    if (overlayVisible)
        m_overviewTransition->show();
    return frame;
}

void MainWindow::beginOverviewTransition(bool entering, const QPixmap &currentFrame) {
    if (!isVisible() || currentFrame.isNull() || !DGuiApplicationHelper::isSpecialEffectsEnvironment())
        return;
    if (!m_overviewTransition)
        m_overviewTransition = new OverviewTransition(m_contentHost);
    if (entering)
        m_overviewTransition->begin(currentFrame, QPixmap(), true);
    else
        m_overviewTransition->begin(QPixmap(), currentFrame, false);
    // Capture the destination frame once pending layout and tab changes settle.
    const int serial = ++m_overviewTransitionSerial;
    QTimer::singleShot(0, m_overviewTransition, [this, serial, entering, currentFrame]() {
        if (serial == m_overviewTransitionSerial)
            startOverviewTransition(entering, currentFrame);
    });
}

void MainWindow::startOverviewTransition(bool entering, const QPixmap &currentFrame) {
    if (!m_workspaceOverview || m_workspaceOverview->isVisible() != entering) {
        m_overviewTransition->finish();
        return;
    }
    const int index = m_tabBar ? m_tabBar->currentIndex() : -1;
    const int tabId = index >= 0 && index < m_tabs.size() ? m_tabs.at(index).id : 0;
    QPixmap terminalFrame;
    QPixmap overviewFrame;
    if (entering) {
        terminalFrame = currentFrame;
        QCoreApplication::sendPostedEvents(m_workspaceOverview, QEvent::LayoutRequest);
        m_workspaceOverview->ensureTabVisible(tabId);
        overviewFrame = grabOverviewFrame(m_workspaceOverview);
    } else {
        overviewFrame = currentFrame;
        terminalFrame = grabOverviewFrame(m_contentHost);
    }
    QRect paneRect;
    if (auto *pane = currentPane())
        paneRect = QRect(pane->mapTo(m_contentHost, QPoint()), pane->size()).intersected(m_contentHost->rect());
    QRect cardRect = m_workspaceOverview->previewRect(tabId);
    if (!cardRect.isEmpty())
        cardRect.translate(m_workspaceOverview->pos());
    m_overviewTransition->start(terminalFrame, overviewFrame, paneRect, cardRect,
                                entering ? kOverviewEnterAnimationMs : kOverviewExitAnimationMs);
}

void MainWindow::activateOverviewTab(int tabId) {
    const int index = indexOfTabId(tabId);
    if (index < 0)
        return;
    gotoTab(index);
    setWorkspaceOverviewVisible(false);
}

void MainWindow::syncOverviewAction() {
    const bool visible = m_workspaceOverview && m_workspaceOverview->isVisible();
    if (m_overviewAction)
        m_overviewAction->setChecked(visible);
}

void MainWindow::refreshWorkspaceOverview() {
    if (!m_workspaceOverview || m_refreshingOverview)
        return;
    const QScopedValueRollback<bool> refreshing(m_refreshingOverview, true);
    QList<WorkspaceOverview::Entry> entries;
    for (int i = 0; i < m_tabs.size(); ++i) {
        const auto &record = m_tabs[i];
        QPixmap preview;
        if (record.pane && !record.pane->size().isEmpty()) {
            const QSize size = record.pane->size().scaled(QSize(640, 400), Qt::KeepAspectRatio);
            preview = record.pane->renderPreview(size);
        }
        entries.append({record.id, record.title, preview, i == m_tabBar->currentIndex()});
    }
    m_workspaceOverview->setEntries(entries);
}

void MainWindow::updateOverviewGeometry() {
    if (!m_workspaceOverview)
        return;
    if (m_overviewTransition)
        m_overviewTransition->finish();
    m_workspaceOverview->setGeometry(m_contentHost->rect());
    if (m_workspaceOverview->isVisible())
        m_workspaceOverview->raise();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if ((watched == m_contentHost || watched == m_stackWidget)
        && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
        updateOverviewGeometry();
    return DMainWindow::eventFilter(watched, event);
}

void MainWindow::setupShortcuts() {
    auto createOnce = [this](QShortcut *&ptr, const auto &slot) {
        if (!ptr) {
            ptr = new QShortcut(this);
            connect(ptr, &QShortcut::activated, this, slot);
        }
    };

    createOnce(m_scWorkspaceOverview, &MainWindow::toggleWorkspaceOverview);
    createOnce(m_scNewTab, &MainWindow::onTabAddRequested);
    createOnce(m_scCloseTab, [this]() {
        int idx = m_tabBar->currentIndex();
        if (idx >= 0)
            onTabCloseRequested(idx);
    });
    createOnce(m_scCloseOtherTabs, static_cast<void (MainWindow::*)()>(&MainWindow::closeOtherTabs));
    createOnce(m_scPrevTab, [this]() {
        int idx = m_tabBar->currentIndex();
        if (m_tabBar->count() > 1)
            m_tabBar->setCurrentIndex(idx > 0 ? idx - 1 : m_tabBar->count() - 1);
    });
    createOnce(m_scNextTab, [this]() {
        int idx = m_tabBar->currentIndex();
        if (m_tabBar->count() > 1)
            m_tabBar->setCurrentIndex(idx < m_tabBar->count() - 1 ? idx + 1 : 0);
    });
    createOnce(m_scVSplit, [this]() {
        if (auto *pane = currentPane())
            pane->splitCurrent(Qt::Vertical);
    });
    createOnce(m_scHSplit, [this]() {
        if (auto *pane = currentPane())
            pane->splitCurrent(Qt::Horizontal);
    });
    createOnce(m_scCloseWorkspace, [this]() {
        if (auto *pane = currentPane())
            pane->closeCurrentSplit();
    });
    createOnce(m_scCloseOtherWorkspaces, [this]() {
        if (auto *pane = currentPane())
            pane->closeOtherTerminals();
    });
    createOnce(m_scSelectUpper, [this]() {
        if (auto *pane = currentPane())
            pane->focusNavigation(Qt::TopEdge);
    });
    createOnce(m_scSelectLower, [this]() {
        if (auto *pane = currentPane())
            pane->focusNavigation(Qt::BottomEdge);
    });
    createOnce(m_scSelectLeft, [this]() {
        if (auto *pane = currentPane())
            pane->focusNavigation(Qt::LeftEdge);
    });
    createOnce(m_scSelectRight, [this]() {
        if (auto *pane = currentPane())
            pane->focusNavigation(Qt::RightEdge);
    });
    createOnce(m_scFullscreen, [this]() {
        if (isFullScreen())
            showNormal();
        else
            showFullScreen();
    });
    createOnce(m_scRenameTitle, &MainWindow::onShortcutRenameTitle);
    createOnce(m_scDisplayShortcuts, &MainWindow::onShortcutDisplayShortcuts);
    createOnce(m_scCustomCommand, &MainWindow::onShortcutCustomCommand);
    createOnce(m_scRemoteManagement, &MainWindow::onShortcutRemoteManagement);
    createOnce(m_scRestoreSession, &MainWindow::restorePreviousSession);

    // Create switch-to-tab shortcuts (1-9) once
    for (int i = 1; i <= 9; ++i) {
        bool exists = false;
        for (QShortcut *sc : findChildren<QShortcut *>()) {
            if (sc->property("tabIndex").toInt() == i) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            auto *sc = new QShortcut(this);
            connect(sc, &QShortcut::activated, this, [this, i]() { gotoTab(i - 1); });
            sc->setProperty("tabIndex", i);
        }
    }

    auto *settings = AppSettings::instance();
    if (!m_scWorkspaceOverview->property("settingsConnected").toBool()) {
        connect(settings->dsettings(), &Dtk::Core::DSettings::valueChanged, this,
                [this](const QString &key, const QVariant &) {
                    if (key.startsWith("shortcuts."))
                        setupShortcuts();
                });
        m_scWorkspaceOverview->setProperty("settingsConnected", true);
    }

    updateShortcut(m_scWorkspaceOverview, "workspace_overview");
    updateShortcut(m_scNewTab, "new_tab");
    updateShortcut(m_scCloseTab, "close_tab");
    updateShortcut(m_scCloseOtherTabs, "close_other_tabs");
    updateShortcut(m_scPrevTab, "previous_tab");
    updateShortcut(m_scNextTab, "next_tab");
    updateShortcut(m_scVSplit, "vertical_split");
    updateShortcut(m_scHSplit, "horionzal_split");
    updateShortcut(m_scCloseWorkspace, "close_workspace");
    updateShortcut(m_scCloseOtherWorkspaces, "close_other_workspaces");
    updateShortcut(m_scSelectUpper, "select_upper_workspace");
    updateShortcut(m_scSelectLower, "select_lower_workspace");
    updateShortcut(m_scSelectLeft, "select_left_workspace");
    updateShortcut(m_scSelectRight, "select_right_workspace");
    updateShortcut(m_scFullscreen, "switch_fullscreen");
    updateShortcut(m_scRenameTitle, "rename_title");
    updateShortcut(m_scDisplayShortcuts, "display_shortcuts");
    updateShortcut(m_scCustomCommand, "custom_command");
    updateShortcut(m_scRemoteManagement, "remote_management");
    updateShortcut(m_scRestoreSession, "restore_session");

    for (int i = 1; i <= 9; ++i) {
        for (QShortcut *sc : findChildren<QShortcut *>()) {
            if (sc->property("tabIndex").toInt() == i) {
                updateShortcut(sc, QString("switch_label_win_%1").arg(i));
                break;
            }
        }
    }
}

void MainWindow::updateShortcut(QShortcut *shortcut, const QString &name) {
    if (!shortcut)
        return;
    const QKeySequence sequence = AppSettings::instance()->shortcut(name);
    if (name == QStringLiteral("display_shortcuts") && sequence == QKeySequence(QStringLiteral("Ctrl+Shift+?"))) {
        shortcut->setKeys({sequence, QKeySequence(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_Slash)});
        return;
    }
    shortcut->setKey(sequence);
}

void MainWindow::closeOtherTabs() {
    closeOtherTabs(m_tabBar->currentIndex());
}

void MainWindow::closeOtherTabs(int keepIndex) {
    if (keepIndex < 0 || keepIndex >= m_tabs.size())
        return;

    auto *keepPane = qobject_cast<TermPane *>(m_tabs.at(keepIndex).pane.data());
    if (!keepPane)
        return;

    if (m_tabBar->currentIndex() != keepIndex)
        m_tabBar->setCurrentIndex(keepIndex);

    for (int i = m_tabBar->count() - 1; i >= 0; --i) {
        int stackIndex = m_tabBar->tabData(i).toInt();
        QWidget *page = m_stackWidget->widget(stackIndex);
        if (page == keepPane)
            continue;
        onTabCloseRequested(i);
    }
}

void MainWindow::gotoTab(int index) {
    if (index >= 0 && index < m_tabBar->count())
        m_tabBar->setCurrentIndex(index);
}

void MainWindow::onShortcutRenameTitle() {
    renameTabTitle(m_tabBar->currentIndex());
}

void MainWindow::renameTabTitle(int index) {
    if (index < 0 || index >= m_tabs.size())
        return;
    auto *pane = qobject_cast<TermPane *>(m_tabs.at(index).pane.data());
    if (!pane)
        return;

    DDialog dlg(tr("Rename title"), QString(), this);
    dlg.setAccessibleName(tr("Rename title"));

    auto *content = new QWidget(&dlg);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto *formatLabel = new QLabel(tr("Tab title format"), content);
    auto *formatEdit = new TabTitleFormatEdit(false, content);
    formatEdit->setText(pane->tabTitleFormat());
    formatEdit->lineEdit()->setPlaceholderText(AppSettings::instance()->tabTitleFormat());
    formatEdit->setMinimumWidth(320);
    formatLabel->setBuddy(formatEdit->lineEdit());

    auto *remoteLabel = new QLabel(tr("Remote tab title format"), content);
    auto *remoteEdit = new TabTitleFormatEdit(true, content);
    remoteEdit->setText(pane->remoteTabTitleFormat());
    remoteEdit->lineEdit()->setPlaceholderText(AppSettings::instance()->remoteTabTitleFormat());
    remoteLabel->setBuddy(remoteEdit->lineEdit());

    layout->addWidget(formatLabel);
    layout->addWidget(formatEdit);
    layout->addSpacing(6);
    layout->addWidget(remoteLabel);
    layout->addWidget(remoteEdit);

    dlg.addSpacing(8);
    dlg.addContent(content);
    dlg.addSpacing(8);
    dlg.addButton(tr("Cancel", "button"), false, DDialog::ButtonNormal);
    dlg.addButton(tr("Confirm", "button"), true, DDialog::ButtonRecommend);
    formatEdit->lineEdit()->lineEdit()->selectAll();
    formatEdit->lineEdit()->setFocus();

    if (dlg.exec() != QDialog::Accepted)
        return;

    auto *settings = AppSettings::instance();
    pane->setTabTitleFormats(tabTitleFormatOverride(formatEdit->text(), settings->tabTitleFormat()),
                             tabTitleFormatOverride(remoteEdit->text(), settings->remoteTabTitleFormat()));
}

void MainWindow::onShortcutDisplayShortcuts() {
    struct Item {
        QString name;
        QString key;
    };

    auto makeGroup = [](const QString &groupName, const QList<Item> &items) {
        QJsonArray groupItems;
        for (const Item &item : items) {
            QJsonObject object;
            object.insert(QStringLiteral("name"), item.name);
            object.insert(QStringLiteral("value"), item.key);
            groupItems.append(object);
        }

        QJsonObject group;
        group.insert(QStringLiteral("groupName"), groupName);
        group.insert(QStringLiteral("groupItems"), groupItems);
        return group;
    };

    auto *settings = AppSettings::instance();

    QList<Item> terminalItems;
    terminalItems << Item{tr("Copy"), settings->shortcut("copy").toString()};
    terminalItems << Item{tr("Paste"), settings->shortcut("paste").toString()};
    terminalItems << Item{tr("Find"), settings->shortcut("find").toString()};
    terminalItems << Item{tr("Zoom in"), settings->shortcut("zoom_in").toString()};
    terminalItems << Item{tr("Zoom out"), settings->shortcut("zoom_out").toString()};
    terminalItems << Item{tr("Default size"), settings->shortcut("default_size").toString()};
    terminalItems << Item{tr("Select all"), settings->shortcut("select_all").toString()};

    QList<Item> tabItems;
    tabItems << Item{tr("Workspace overview"), settings->shortcut("workspace_overview").toString()};
    tabItems << Item{tr("New tab"), settings->shortcut("new_tab").toString()};
    tabItems << Item{tr("Close tab"), settings->shortcut("close_tab").toString()};
    tabItems << Item{tr("Close other tabs"), settings->shortcut("close_other_tabs").toString()};
    tabItems << Item{tr("Previous tab"), settings->shortcut("previous_tab").toString()};
    tabItems << Item{tr("Next tab"), settings->shortcut("next_tab").toString()};
    tabItems << Item{tr("Vertical split"), settings->shortcut("vertical_split").toString()};
    tabItems << Item{tr("Horizontal split"), settings->shortcut("horionzal_split").toString()};
    tabItems << Item{tr("Select upper workspace"), settings->shortcut("select_upper_workspace").toString()};
    tabItems << Item{tr("Select lower workspace"), settings->shortcut("select_lower_workspace").toString()};
    tabItems << Item{tr("Select left workspace"), settings->shortcut("select_left_workspace").toString()};
    tabItems << Item{tr("Select right workspace"), settings->shortcut("select_right_workspace").toString()};
    tabItems << Item{tr("Close workspace"), settings->shortcut("close_workspace").toString()};
    tabItems << Item{tr("Close other workspaces"), settings->shortcut("close_other_workspaces").toString()};
    for (int i = 1; i <= 9; ++i)
        tabItems << Item{tr("Go to tab %1").arg(i),
                         settings->shortcut(QStringLiteral("switch_label_win_%1").arg(i)).toString()};

    QList<Item> advancedItems;
    advancedItems << Item{tr("Fullscreen"), settings->shortcut("switch_fullscreen").toString()};
    advancedItems << Item{tr("Rename title"), settings->shortcut("rename_title").toString()};
    advancedItems << Item{tr("Display shortcuts"), settings->shortcut("display_shortcuts").toString()};
    advancedItems << Item{tr("Custom commands"), settings->shortcut("custom_command").toString()};
    advancedItems << Item{tr("Remote management"), settings->shortcut("remote_management").toString()};

    QJsonArray groups;
    groups.append(makeGroup(tr("Terminal"), terminalItems));
    groups.append(makeGroup(tr("Tabs"), tabItems));
    groups.append(makeGroup(tr("Others"), advancedItems));

    QJsonObject root;
    root.insert(QStringLiteral("shortcut"), groups);

    const QPoint center = frameGeometry().center();
    QStringList arguments;
    arguments << QStringLiteral("-j=%1").arg(QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));
    arguments << QStringLiteral("-p=%1,%2").arg(center.x()).arg(center.y());

    if (!QProcess::startDetached(QStringLiteral("deepin-shortcut-viewer"), arguments)) {
        qCWarning(appLog) << "Failed to start deepin-shortcut-viewer";
    }
}

void MainWindow::onShortcutCustomCommand() {
    auto *pane = currentPane();
    if (!pane)
        return;

    bool ok = false;
    QString command =
        QInputDialog::getText(this, tr("Custom Command"), tr("Enter command:"), QLineEdit::Normal, QString(), &ok);
    if (ok && !command.isEmpty())
        pane->executeCommand(command);
}

void MainWindow::onShortcutRemoteManagement() {
    if (!m_remotePanel)
        return;

    if (m_remotePanel->isPanelVisible())
        m_remotePanel->hidePanel();
    else
        m_remotePanel->showPanel();
}

void MainWindow::onConnectRemoteServer(const ServerConfig &config) {
    auto *pane = currentPane();
    if (!pane)
        return;

    pane->connectToRemoteServer(config);
}

void MainWindow::initWindowEffects() {
    auto *wmHelper = DWindowManagerHelper::instance();
    m_compositorHasBlur = wmHelper->hasBlurWindow();

    connect(wmHelper, &DWindowManagerHelper::hasBlurWindowChanged, this, &MainWindow::onCompositorCapabilitiesChanged);

    auto *settings = AppSettings::instance();
    connect(settings, &AppSettings::opacityChanged, this, &MainWindow::applyOpacityToAll);
    connect(settings, &AppSettings::backgroundBlurChanged, this, &MainWindow::setWindowBlurEnabled);

    applyOpacityToAll();
    setWindowBlurEnabled(settings->backgroundBlur());
}

void MainWindow::applyOpacityToAll() {
    qreal opacity = AppSettings::instance()->opacity();
    if (!m_compositorHasBlur)
        opacity = 1.0;

    bool needsTranslucent = opacity < 1.0 || AppSettings::instance()->backgroundBlur();
    setAttribute(Qt::WA_TranslucentBackground, needsTranslucent && m_compositorHasBlur);

    for (int i = 0; i < m_stackWidget->count(); ++i) {
        if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i)))
            pane->setOpacity(opacity);
    }

    if (m_verticalSidebar)
        m_verticalSidebar->setOpacity(opacity);
}

void MainWindow::setWindowBlurEnabled(bool enabled) {
    if (!m_compositorHasBlur)
        enabled = false;

    setEnableBlurWindow(enabled);

    bool needsTranslucent = enabled || AppSettings::instance()->opacity() < 1.0;
    setAttribute(Qt::WA_TranslucentBackground, needsTranslucent && m_compositorHasBlur);
}

void MainWindow::onCompositorCapabilitiesChanged() {
    m_compositorHasBlur = DWindowManagerHelper::instance()->hasBlurWindow();

    if (!m_compositorHasBlur) {
        setWindowBlurEnabled(false);
    }

    applyOpacityToAll();

    auto *settings = AppSettings::instance();
    setWindowBlurEnabled(settings->backgroundBlur());
}

TerminalTheme MainWindow::resolveTheme(const QString &scheme) const {
    if (m_themes.isEmpty())
        const_cast<MainWindow *>(this)->m_themes = ThemeLoader::loadThemes();
    if (scheme == QStringLiteral("system")) {
        auto colorType = DGuiApplicationHelper::instance()->themeType();
        return ThemeLoader::findTheme(m_themes, colorType == DGuiApplicationHelper::DarkType ? QStringLiteral("dark")
                                                                                             : QStringLiteral("light"));
    }
    return ThemeLoader::findTheme(m_themes, scheme);
}

TerminalTheme MainWindow::resolveTheme() const {
    const QString scheme =
        m_previewColorScheme.isEmpty() ? AppSettings::instance()->colorScheme() : m_previewColorScheme;
    return resolveTheme(scheme);
}

void MainWindow::applyThemeToAll() {
    auto theme = resolveTheme();
    for (int i = 0; i < m_stackWidget->count(); ++i) {
        auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i));
        if (!pane)
            continue;
        for (auto *term : pane->findChildren<TerminalWidget *>())
            term->applyTheme(theme);
    }

    auto *helper = DGuiApplicationHelper::instance();
    const QString setting =
        m_previewColorScheme.isEmpty() ? AppSettings::instance()->colorScheme() : m_previewColorScheme;
    if (setting == QStringLiteral("system"))
        helper->setPaletteType(DGuiApplicationHelper::UnknownType);
    else
        helper->setPaletteType(theme.isDark ? DGuiApplicationHelper::DarkType : DGuiApplicationHelper::LightType);

    const QPalette palette = helper->applicationPalette();
    const QString dividerSheet =
        TermPane::splitterHandleStyleSheet(palette.color(QPalette::Window), palette.color(QPalette::WindowText));
    if (m_mainSplitter)
        m_mainSplitter->setStyleSheet(dividerSheet);
    for (int i = 0; i < m_stackWidget->count(); ++i) {
        if (auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(i)))
            pane->refreshDividerStyles(theme.background, theme.foreground);
    }
}

void MainWindow::previewThemeScheme(const QString &scheme) {
    if (scheme.isEmpty() || m_previewColorScheme == scheme)
        return;

    m_previewColorScheme = scheme;
    applyThemeToAll();
}

void MainWindow::clearThemePreview() {
    if (m_previewColorScheme.isEmpty())
        return;

    m_previewColorScheme.clear();
    applyThemeToAll();
}

void MainWindow::commitThemeScheme(const QString &scheme) {
    if (scheme.isEmpty())
        return;

    m_previewColorScheme.clear();
    auto *settings = AppSettings::instance();
    if (settings->colorScheme() == scheme) {
        applyThemeToAll();
        return;
    }

    settings->setColorScheme(scheme);
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    DMainWindow::resizeEvent(event);
    AppSettings::instance()->saveWindowSize(event->size());

    if (m_verticalTabsEnabled && m_verticalSidebar && !m_sidebarCollapsed)
        m_verticalSidebar->setMaximumWidth(event->size().width() / 2);

    if (m_remotePanel && m_remotePanel->isPanelVisible() && m_contentHost) {
        QRect hostRect = m_contentHost->rect();
        m_remotePanel->setGeometry(hostRect.width() - 260, 0, 260, hostRect.height());
    }
}

void MainWindow::showExitConfirmDialog(const QString &title, const QString &body, std::function<void()> onConfirm) {
    auto *dlg = new DDialog(title, body, this);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->addButton(QObject::tr("Cancel", "ExitConfirmDialog"), false, DDialog::ButtonNormal);
    dlg->addButton(QObject::tr("Close", "ExitConfirmDialog"), true, DDialog::ButtonWarning);
    QObject::connect(dlg, &DDialog::buttonClicked, dlg, [onConfirm = std::move(onConfirm)](int index) {
        if (index == 1)
            onConfirm();
    });
    connect(dlg, &QDialog::finished, this, [this]() {
        if (m_workspaceOverview && m_workspaceOverview->isVisible())
            m_workspaceOverview->focusSearch();
    });
    dlg->show();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    for (auto *terminal : findChildren<TerminalWidget *>()) {
        if (terminal->isTerminalBusy()) {
            event->ignore();
            connect(
                terminal, &TerminalWidget::terminalIdle, this, [this] { close(); }, Qt::SingleShotConnection);
            return;
        }
    }
    auto *app = qobject_cast<DApplication *>(qApp);
    if (app) {
        if (auto *aboutDialog = app->aboutDialog()) {
            disconnect(aboutDialog, &QObject::destroyed, nullptr, nullptr);
            connect(aboutDialog, &QObject::destroyed, this, [app]() { app->setAboutDialog(nullptr); });
        }
    }

    if (!m_hasConfirmedClose) {
        int runningCount = 0;
        for (const auto &rec : m_tabs) {
            if (rec.pane)
                runningCount += rec.pane->runningTerminalCount();
        }
        if (runningCount > 0) {
            event->ignore();
            if (isMinimized())
                setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);

            const bool singleTab = m_tabs.size() == 1;
            const QString dialogTitle = singleTab ? tr("Close this terminal?") : tr("Close this window?");
            const QString dialogBody =
                singleTab ? (runningCount == 1 ? tr("There is still a process running in this terminal. "
                                                    "Closing the terminal will kill it.")
                                               : tr("There are still %1 processes running in this terminal. "
                                                    "Closing the terminal will kill all of them.")
                                                     .arg(runningCount))
                          : tr("There are still processes running in this window. "
                               "Closing the window will kill all of them.");

            showExitConfirmDialog(dialogTitle, dialogBody, [this]() {
                m_hasConfirmedClose = true;
                close();
            });
            return;
        }
    }

    if (AppSettings::instance()->sessionRestore())
        saveSessionState();
    else
        SessionManager::instance().clearSnapshot();

    while (m_stackWidget->count() > 0) {
        QWidget *w = m_stackWidget->widget(0);
        m_stackWidget->removeWidget(w);
        w->deleteLater();
    }
    DMainWindow::closeEvent(event);
}

void MainWindow::saveSessionState() {
    if (m_tabs.isEmpty()) {
        SessionManager::instance().clearSnapshot();
        return;
    }

    WindowSnapshot snapshot;
    snapshot.width = width();
    snapshot.height = height();
    snapshot.isMaximized = isMaximized();

    QList<QPair<QString, TerminalWidget *>> allTerminals;

    for (const auto &rec : m_tabs) {
        if (!rec.pane)
            continue;
        TabSnapshot tabSnap;
        tabSnap.id = rec.id;
        tabSnap.title = rec.title;
        tabSnap.pane = rec.pane->buildSplitTree();
        snapshot.tabs.append(tabSnap);

        for (auto *term : rec.pane->findChildren<TerminalWidget *>()) {
            QString uuid = term->property("paneId").toUuid().toString(QUuid::WithoutBraces);
            if (!uuid.isEmpty())
                allTerminals.append({uuid, term});
        }
    }

    SessionManager::instance().save(snapshot, allTerminals);
}

void MainWindow::restoreSession() {
    auto &mgr = SessionManager::instance();
    if (!mgr.hasSnapshot())
        return;

    WindowSnapshot snapshot = mgr.loadSnapshot();
    if (snapshot.tabs.isEmpty())
        return;

    if (snapshot.isMaximized)
        showMaximized();
    else if (snapshot.width > 0 && snapshot.height > 0)
        resize(snapshot.width, snapshot.height);

    for (const auto &tabSnap : snapshot.tabs) {
        addTab(false, std::nullopt);
        auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(m_stackWidget->count() - 1));
        if (!pane)
            continue;

        QList<QPair<QString, TerminalWidget *>> terminals = pane->restoreFromSplitTree(tabSnap.pane);

        for (const auto &[uuid, term] : terminals) {
            QByteArray vtData = mgr.loadVtContent(uuid);
            if (!vtData.isEmpty())
                term->importVtContent(vtData);
        }

        if (auto *record = tabRecordForPane(pane)) {
            record->title = tabSnap.title;
        }
    }

    syncTabWidgetsFromRecords();
    if (m_tabBar && m_tabBar->count() > 0)
        m_tabBar->setCurrentIndex(0);
}

void MainWindow::restorePreviousSession() {
    if (!AppSettings::instance()->sessionRestore())
        return;

    auto &mgr = SessionManager::instance();
    if (!mgr.hasSnapshot()) {
        auto *dlg = new DDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setWindowTitle(tr("Restore Session"));
        dlg->setMessage(tr("No previous session found."));
        dlg->addButton(tr("OK"), true, DDialog::ButtonNormal);
        dlg->show();
        return;
    }

    WindowSnapshot snapshot = mgr.loadSnapshot();
    if (snapshot.tabs.isEmpty())
        return;

    int firstRestoredIndex = m_tabBar ? m_tabBar->count() : 0;

    for (const auto &tabSnap : snapshot.tabs) {
        addTab(false, std::nullopt);
        auto *pane = qobject_cast<TermPane *>(m_stackWidget->widget(m_stackWidget->count() - 1));
        if (!pane)
            continue;

        QList<QPair<QString, TerminalWidget *>> terminals = pane->restoreFromSplitTree(tabSnap.pane);

        for (const auto &[uuid, term] : terminals) {
            QByteArray vtData = mgr.loadVtContent(uuid);
            if (!vtData.isEmpty())
                term->importVtContent(vtData);
        }

        if (auto *record = tabRecordForPane(pane)) {
            record->title = tabSnap.title;
        }
    }

    syncTabWidgetsFromRecords();
    if (m_tabBar && m_tabBar->count() > 0)
        m_tabBar->setCurrentIndex(firstRestoredIndex);
}
