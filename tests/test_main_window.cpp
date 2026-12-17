#include "AppSettings.h"
#include "ApplicationMetadata.h"
#include "MainWindow.h"
#include "OverviewTransition.h"
#include "PageSearchBar.h"
#include "PtySession.h"
#include "QuakeWindow.h"
#include "SessionManager.h"
#include "SessionSnapshot.h"
#include "SettingsDialog.h"
#include "StartupOptions.h"
#include "TabBar.h"
#include "TabTitleFormat.h"
#include "TermPane.h"
#include "TerminalControlService.h"
#include "TerminalScrollContainer.h"
#include "TerminalWidget.h"
#include "ThemeLoader.h"
#include "VerticalTabSidebar.h"
#include "logging/Logging.h"
#include "remote/RemoteManagementPanel.h"
#include "remote/ServerConfigOptDlg.h"

#include <DApplication>
#include <DDialog>
#include <DGuiApplicationHelper>
#include <DIconButton>
#include <DSettings>
#include <DSettingsOption>
#include <DTabBar>
#include <DTitlebar>
#include <QAbstractAnimation>
#include <QAbstractButton>
#include <QAccessible>
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QDBusConnection>
#include <QDir>
#include <QEasingCurve>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>
#include <QVariantAnimation>

#include <algorithm>

DWIDGET_USE_NAMESPACE

namespace {
void clearVerticalTabsSetting();
void clearWindowState();
} // namespace

class TestMainWindow : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        clearVerticalTabsSetting();
        clearWindowState();
        m_originalPaletteType = DGuiApplicationHelper::instance()->paletteType();
    }

    void cleanup() {
        AppSettings::releaseInstance();
        clearVerticalTabsSetting();
        clearWindowState();
        DGuiApplicationHelper::instance()->setPaletteType(m_originalPaletteType);
    }

    void testClipboardPermissionDialog();
    void testClipboardImagePreviewAndNestedRequest();
    void testClipboardConsentDefersWindowClose();
    void testPasteConfirmationDialog_data();
    void testPasteConfirmationDialog();
    void testPasteConfirmationDialogReplacementAndDestruction();
    void testPasteConfirmationDialogClosesOnRestore();
    void testTabTitleFormatExpandsVariables();
    void testTermPaneAppliesTabTitleFormats();
    void testOverviewMenuAndShortcutEntries_data();
    void testOverviewMenuAndShortcutEntries();
    void testOverviewActivatesTabAndRestoresFocus_data();
    void testOverviewActivatesTabAndRestoresFocus();
    void testOverviewHorizontalTabClickMatchesCard_data();
    void testOverviewHorizontalTabClickMatchesCard();
    void testOverviewFiltersAndNavigates();
    void testOverviewCloseTab();
    void testOverviewSurvivesReorderAndSessionExit();
    void testOverviewPreservesTerminalGeometry();
    void testOverviewTracksModeAndShortcutChanges();
    void testOverviewForegroundLaunchDismisses_data();
    void testOverviewForegroundLaunchDismisses();
    void testOverviewTabFocusStaysInside_data();
    void testOverviewTabFocusStaysInside();
    void testOverviewShortcutUpdatesAcrossWindows();
    void testOverviewHidesVerticalSidebar_data();
    void testOverviewHidesVerticalSidebar();
    void testOverviewScrollAreaEscape();
    void testOverviewCloseConfirmationUsesStableId();
    void testOverviewAnimatesEnterAndExit_data();
    void testOverviewAnimatesEnterAndExit();
    void testOverviewPreviewsAndLayout_data();
    void testOverviewPreviewsAndLayout();
    void testSingleTabCtrlDClosesWindow();
    void testClosedSessionRemovesOnlyCurrentTab();
    void testAltArrowWithKeypadModifierIsConsumedByPane();
    void testTermPaneReportsPaneSnapshotsAfterSplit();
    void testSplitSuppressesIntermediateRepaintWhileReparenting();
    void testCloseSplitSuppressesIntermediateRepaintWhileReparenting();
    void testNestedSplitDoesNotRepaintUnchangedSiblingTerminal();
    void testClosingCurrentSplitFocusesSiblingTerminal();
    void testClosingNestedSplitPreservesParentSplitterSizes();
    void testClosingRepeatedSameDirectionSplitsPreservesSiblings();
    void testCloseOtherTerminalsPublishesSingleStructureChange();
    void testTermPaneReportsProcessIconNames();
    void testAppTerminalsSetTerminalContentMargins();
    void testTermPaneWrapsTerminalWithFloatingScrollBar();
    void testTerminalProgressOverlayTracksReports();
    void testTermPaneForwardsDesktopNotifications();
    void testScrollBarPositionDoesNotFollowBottomAfterOutput();
    void testVerticalTabsActionReflectsAndUpdatesSettings();
    void testVerticalTabsActionTracksExternalSettingChanges();
    void testVerticalTabsActionReflectsStartupSetting();
    void testVerticalSidebarShowsTabsAndPanes();
    void testActivePaneTitleUpdatesTabAndWindowTitles();
    void testSidebarExpansionSurvivesModeSwitch();
    void testUnusedTitlebarWidgetDoesNotCoverTitlebar();
    void testVerticalSidebarBadgeTintFollowsCurrentTab();
    void testSidebarToggleFollowsDtkTitlebarDesign();
    void testSidebarCollapseShrinksToIconRailAndRestoresWidth();
    void testSidebarFoldsWithTheMotionOfTheRemotePanel();
    void testSidebarCollapsedTileKeepsStatusAndActivatesTab();
    void testSidebarCollapsedStateSurvivesModeSwitchAndRestart();
    void testSidebarCollapsedTabsStillDragToReorder();
    void testHorizontalTitlebarTabsSurviveModeSwitch();
    void testHorizontalTitlebarTabsDoNotCoverMenuButton();
    void testHorizontalTabBarAllowsDragging();
    void testHorizontalTabDragReordersTabs();
    void testHorizontalTabDragOutCreatesNewWindowWithExistingPane();
    void testHorizontalSingleTabDragOutClosesSourceWindow();
    void testVerticalSidebarTabClickSwitchesCurrentTab();
    void testVerticalSidebarSmallPressMovementStillSwitchesTab();
    void testVerticalSidebarPressedMoveDoesNotPropagateAsWindowDrag();
    void testVerticalSidebarTabClickRecoversFromStaleTabData();
    void testVerticalSidebarTabButtonDragReordersTabs();
    void testVerticalSidebarInactiveTabButtonDragKeepsCurrentTab();
    void testVerticalSidebarDragReordersTabs();
    void testVerticalSidebarIncludesDecorativeHierarchyElements();
    void testVerticalSidebarElidesLabelsWhenNarrow();
    void testCoreControlsExposeAccessibleLabels();
    void testVerticalSidebarExposesAccessibleLabels();
    void testSearchBarExposesAccessibleLabels();
    void testSettingsDialogExposesAccessibleLabels();
    void testShortcutViewerLaunchesFromDisplayShortcut();
    void testVerticalSidebarAccessibleLabelsTrackTitlesAndExpansion();
    void testRemoteManagementPanelExposesAccessibleLabels();
    void testServerConfigDialogExposesAccessibleLabels();
    void testAccessibleSearchControlsDriveFindActions();
    void testAccessibleVerticalSidebarButtonsActivateTargets();
    void testAccessibleRemoteAddButtonOpensConfigDialog();
    void testShortcutViewerPayloadListsConfiguredActions();
    void testProcessIconsAreAvailable();
    void testTerminalProcessBadgeHasVisibleColoredArtwork();
    void testLoggingCategoriesExposeExpectedNames();
    void testApplicationMetadataIsConfigured();
    void testStartupSessionFinishedEmitsExitCode();
    void testThemeLoaderLoadsAllThemes();
    void testThemeLoaderFindsThemeByName();
    void testThemeSettingDefaultIsSystem();
    void testThemeChangeAppliesToAllTerminals();
    void testThemeMenuHoverPreviewsAndRestoresTheme();
    void testNextTabShortcutSwitchesInVerticalMode();
    void testPrevTabShortcutSwitchesInVerticalMode();
    void testGotoTabShortcutSwitchesInVerticalMode();
    void testVerticalSidebarAddTabButtonCreatesNewTab();
    void testVerticalSidebarCloseButtonMatchesTabStyleAndClosesTab();
    void testHorizontalTabBarMiddleClickClosesTab();
    void testVerticalSidebarMiddleClickClosesTab();
    void testTabBarRightClickRequestsMenu();
    void testTabContextMenuCloseOtherTabsKeepsClickedTab();
    void testVerticalSidebarRightClickRequestsMenu();
    void testCommandStatusDotNotShownAfterSwitchingFromTabWhereCommandRan();
    void testCommandStatusDotShownWhenCommandFinishesInBackgroundTab();
    void testCommandStatusDotNotShownForInactivePaneInCurrentTab();
    void testProgramStatusDotShownForBackgroundTab();
    void testTabSwitchAcknowledgesProgramStatusInEveryPane();
    void testPaneActivationDoesNotClearCommandState();
    void testQuakeWindowUsesTopScreenGeometry();
    void testQuakeWindowPresentationFlags();
    void testQuakeWindowShowAndHideUseTargetGeometry();
    void testQuakeWindowFocusLossHideHonorsSetting();
    void testManualBehaviorOpensBlankWindow();
    void testRestoreSessionMenuActionDisabledWithoutSnapshot();
    void testRestoreSessionMenuActionEnabledWithSnapshot();
    void testRestoreSessionSwitchTabDoesNotCrash();
    void testRestoreSessionWithSplitsSwitchTabDoesNotCrash();
    void testRestoreFromSplitTreeDoesNotClosePaneWhenOldTerminalExits();
    void testControlServiceListsWindowTabsPanesAndContent();
    void testControlServiceCreatesTabAndSplit();
    void testControlServiceSendsTextAndExecutesCommand();
    void testControlServiceOpensTabWithWorkingDirectoryAndCommand();
    void testControlServiceOpenTabForwardsCallerEnvironment();
    void testControlServiceOpenTabFailsWithoutWindow();
    void testControlServiceOpenTabCreatesWindowViaFactory();
    void testControlServiceOpenTabWithEnvironmentSkipsSessionRestore();
    void testControlServiceOpenTabSkipsQuakeWindow();
    void testControlServiceReleasesNameWhenObjectRegistrationFails();
    void testPaneDividerColorsFollowTheme();

private:
    DGuiApplicationHelper::ColorType m_originalPaletteType;
};

namespace {

QString settingsStorePath() {
    return QString("%1/%2/%3.conf")
        .arg(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation), "deepin", "deepin-terminal-ghostty");
}

void clearVerticalTabsSetting() {
    QFile::remove(settingsStorePath());
}

QString windowStateStorePath() {
    return QString("%1/%2/%3-state.conf")
        .arg(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation), "deepin", "deepin-terminal-ghostty");
}

void clearWindowState() {
    QFile::remove(windowStateStorePath());
}

class ExposedTermPane : public TermPane {
public:
    using TermPane::eventFilter;
    using TermPane::TermPane;
};

TerminalWidget *currentTerminal(MainWindow &window) {
    auto *stack = window.findChild<QStackedWidget *>();
    if (!stack)
        return nullptr;
    auto *pane = qobject_cast<TermPane *>(stack->currentWidget());
    if (!pane)
        return nullptr;
    return pane->currentTerminal();
}

TermPane *currentPane(MainWindow &window) {
    auto *stack = window.findChild<QStackedWidget *>();
    if (!stack)
        return nullptr;
    return qobject_cast<TermPane *>(stack->currentWidget());
}

DTabBar *tabBar(MainWindow &window) {
    return window.findChild<DTabBar *>();
}

VerticalTabSidebar *sidebar(MainWindow &window) {
    return window.findChild<VerticalTabSidebar *>(QStringLiteral("verticalTabSidebar"));
}

QWidget *verticalTabSection(VerticalTabSidebar *sidebar, int tabId) {
    if (!sidebar)
        return nullptr;
    for (auto *section : sidebar->findChildren<QWidget *>(QStringLiteral("verticalTabSection"))) {
        if (section->property("tabId").toInt() == tabId)
            return section;
    }
    return nullptr;
}

QAbstractButton *verticalTabButton(VerticalTabSidebar *sidebar, int tabId) {
    auto *section = verticalTabSection(sidebar, tabId);
    if (!section)
        return nullptr;
    return section->findChild<QAbstractButton *>(QStringLiteral("verticalTabButton"));
}

DTitlebar *titlebar(MainWindow &window) {
    return window.findChild<DTitlebar *>();
}

DIconButton *sidebarToggle(MainWindow &window) {
    auto *tb = titlebar(window);
    return tb ? tb->findChild<DIconButton *>(QStringLiteral("sidebarToggleButton")) : nullptr;
}

// The fold of the sidebar that has not finished yet, or nullptr. A finished
// fold stays a child of the window until the event loop runs again.
QVariantAnimation *runningSidebarFold(MainWindow &window) {
    for (auto *animation : window.findChildren<QVariantAnimation *>(QStringLiteral("sidebarTransition"))) {
        if (animation->state() != QAbstractAnimation::Stopped)
            return animation;
    }
    return nullptr;
}

bool sidebarFoldFinished(MainWindow &window) {
    return !runningSidebarFold(window);
}

// Clicks the sidebar toggle and returns the fold it starts, paused so that a
// test can step through it without depending on timing.
QVariantAnimation *startPausedFold(QWidget *toggle, MainWindow &window) {
    QTest::mouseClick(toggle, Qt::LeftButton);
    auto *animation = runningSidebarFold(window);
    if (animation)
        animation->pause();
    return animation;
}

QAction *findMenuActionByText(QMenu *menu, const QString &text) {
    if (!menu)
        return nullptr;
    for (auto *action : menu->actions()) {
        if (action->text() == text)
            return action;
    }
    return nullptr;
}

bool waitForTabCount(DTabBar *tabs, int expectedCount, int timeoutMs = 5000) {
    if (!tabs)
        return false;

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (tabs->count() == expectedCount)
            return true;
        QTest::qWait(50);
    }

    return tabs->count() == expectedCount;
}

PtySession *ptySession(TerminalWidget *terminal) {
    if (!terminal)
        return nullptr;
    return terminal->findChild<PtySession *>();
}

QString accessibleText(QObject *object, QAccessible::Text textType) {
    auto *iface = QAccessible::queryAccessibleInterface(object);
    if (!iface)
        return {};
    return iface->text(textType);
}

QAccessible::Role accessibleRole(QObject *object) {
    auto *iface = QAccessible::queryAccessibleInterface(object);
    if (!iface)
        return QAccessible::NoRole;
    return iface->role();
}

// Color of the ring around a tab's badge icon. It follows the style rule of
// the tab, which depends on whether the tab is current.
QColor badgeTint(QWidget *section) {
    auto *badge = section->findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
    return badge ? badge->grab().toImage().pixelColor(1, 12) : QColor();
}

// Largest channel difference from the background of a grabbed icon-only
// widget: how readable its glyph is.
int glyphContrast(QWidget *widget) {
    const QImage image = widget->grab().toImage();
    const QColor background = image.pixelColor(0, 0);
    int contrast = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            contrast = qMax(
                contrast, qMax(qAbs(color.red() - background.red()),
                               qMax(qAbs(color.green() - background.green()), qAbs(color.blue() - background.blue()))));
        }
    }
    return contrast;
}

struct ShortcutViewerCapture {
    QTemporaryDir dir;
    QByteArray previousPath;
    QByteArray previousOutputPath;
    QString outputPath;
    bool installed = false;

    ~ShortcutViewerCapture() { restore(); }

    bool install() {
        if (!dir.isValid())
            return false;

        outputPath = dir.filePath(QStringLiteral("viewer-args.txt"));
        const QString scriptPath = dir.filePath(QStringLiteral("deepin-shortcut-viewer"));
        QFile script(scriptPath);
        if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        script.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$DEEPIN_SHORTCUT_VIEWER_ARGS\"\n");
        script.close();
        if (!script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
            return false;

        previousPath = qgetenv("PATH");
        previousOutputPath = qgetenv("DEEPIN_SHORTCUT_VIEWER_ARGS");
        qputenv("PATH", QFile::encodeName(dir.path()) + ":" + previousPath);
        qputenv("DEEPIN_SHORTCUT_VIEWER_ARGS", QFile::encodeName(outputPath));
        installed = true;
        return true;
    }

    void restore() {
        if (!installed)
            return;
        qputenv("PATH", previousPath);
        if (previousOutputPath.isEmpty())
            qunsetenv("DEEPIN_SHORTCUT_VIEWER_ARGS");
        else
            qputenv("DEEPIN_SHORTCUT_VIEWER_ARGS", previousOutputPath);
        installed = false;
    }
};

QStringList readShortcutViewerArguments(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QStringList arguments;
    const auto lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines)
        arguments.append(line);
    return arguments;
}

QJsonObject parseControlResponse(const QString &payload) {
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return {};
    return doc.object();
}

QString firstPaneIdFromControlResponse(const QJsonObject &response) {
    const QJsonArray windows = response.value(QStringLiteral("windows")).toArray();
    if (windows.isEmpty())
        return {};
    const QJsonArray tabs = windows.first().toObject().value(QStringLiteral("tabs")).toArray();
    if (tabs.isEmpty())
        return {};
    const QJsonArray panes = tabs.first().toObject().value(QStringLiteral("panes")).toArray();
    if (panes.isEmpty())
        return {};
    return panes.first().toObject().value(QStringLiteral("id")).toString();
}

bool paneContentContains(TerminalControlService &service, const QString &paneId, const QString &needle) {
    const QJsonArray windows = parseControlResponse(service.list()).value(QStringLiteral("windows")).toArray();
    for (const auto &windowValue : windows) {
        for (const auto &tabValue : windowValue.toObject().value(QStringLiteral("tabs")).toArray()) {
            for (const auto &paneValue : tabValue.toObject().value(QStringLiteral("panes")).toArray()) {
                const QJsonObject paneObject = paneValue.toObject();
                if (paneObject.value(QStringLiteral("id")).toString() == paneId
                    && paneObject.value(QStringLiteral("content")).toString().contains(needle))
                    return true;
            }
        }
    }
    return false;
}

QJsonObject shortcutViewerPayload(const QStringList &arguments) {
    for (const QString &argument : arguments) {
        if (!argument.startsWith(QStringLiteral("-j=")))
            continue;
        const QByteArray json = argument.mid(3).toUtf8();
        return QJsonDocument::fromJson(json).object();
    }
    return {};
}

template <typename T> T *findByAccessibleName(QObject *root, const QString &name) {
    if (!root)
        return nullptr;
    for (auto *child : root->findChildren<T *>()) {
        if (accessibleText(child, QAccessible::Name) == name)
            return child;
    }
    return nullptr;
}

template <typename T> T *findByAccessibleNameContaining(QObject *root, const QString &text) {
    if (!root)
        return nullptr;
    for (auto *child : root->findChildren<T *>()) {
        if (accessibleText(child, QAccessible::Name).contains(text))
            return child;
    }
    return nullptr;
}

TerminalWidget *terminalForPaneId(TermPane &pane, const QUuid &paneId) {
    const auto terminals = pane.findChildren<TerminalWidget *>();
    for (auto *terminal : terminals) {
        if (terminal->property("paneId").toUuid() == paneId)
            return terminal;
    }
    return nullptr;
}

class VisibilityEventCounter : public QObject {
public:
    explicit VisibilityEventCounter(QWidget *guardedWidget) : m_guardedWidget(guardedWidget) {}

    int hideCount = 0;
    int showCount = 0;
    int visibleHideUpdateCount = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        switch (event->type()) {
            case QEvent::Hide:
            case QEvent::HideToParent:
                ++hideCount;
                if (m_guardedWidget && m_guardedWidget->updatesEnabled())
                    ++visibleHideUpdateCount;
                break;
            case QEvent::Show:
            case QEvent::ShowToParent:
                ++showCount;
                break;
            default:
                break;
        }
        return false;
    }

private:
    QWidget *m_guardedWidget = nullptr;
};

class PaintEventCounter : public QObject {
public:
    int paintCount = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        Q_UNUSED(watched)
        if (event->type() == QEvent::Paint)
            ++paintCount;
        return false;
    }
};

} // namespace

void TestMainWindow::testSingleTabCtrlDClosesWindow() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    auto *session = ptySession(terminal);
    QVERIFY(session);
    QSignalSpy dataSpy(session, &PtySession::dataReceived);
    QVERIFY(dataSpy.isValid());

    (void)dataSpy.wait(2000);
    session->write("exit\n");

    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 5000);
}

void TestMainWindow::testLoggingCategoriesExposeExpectedNames() {
    QCOMPARE(QString::fromUtf8(appLog().categoryName()), QStringLiteral("org.deepin_terminal_ghostty.app"));
    QCOMPARE(QString::fromUtf8(ptyLog().categoryName()), QStringLiteral("org.deepin_terminal_ghostty.pty"));
    QCOMPARE(QString::fromUtf8(terminalLog().categoryName()), QStringLiteral("org.deepin_terminal_ghostty.terminal"));
}

void TestMainWindow::testApplicationMetadataIsConfigured() {
    MainWindow window;

    auto *app = qobject_cast<DApplication *>(qApp);
    QVERIFY(app);
    QCOMPARE(app->applicationName(), QStringLiteral("deepin-terminal-ghostty"));
    QCOMPARE(app->applicationDisplayName(), QStringLiteral("Deepin Terminal Ghostty"));
    QCOMPARE(app->organizationName(), QStringLiteral("deepin"));
    QVERIFY(!app->applicationVersion().isEmpty());
    QVERIFY(!app->applicationDescription().isEmpty());
    QVERIFY(!app->applicationLicense().isEmpty());
    QCOMPARE(app->applicationHomePage(), QStringLiteral("https://github.com/linuxdeepin/deepin-terminal-ghostty"));

    const QIcon expectedLogo(QStringLiteral(":/icons/app/deepin-terminal-ghostty.png"));
    QVERIFY(!expectedLogo.isNull());
    QVERIFY(!app->windowIcon().isNull());
    QCOMPARE(app->windowIcon().pixmap(64, 64).toImage(), expectedLogo.pixmap(64, 64).toImage());
    QVERIFY(!window.windowIcon().isNull());
    QCOMPARE(window.windowIcon().pixmap(64, 64).toImage(), expectedLogo.pixmap(64, 64).toImage());
}

void TestMainWindow::testStartupSessionFinishedEmitsExitCode() {
    StartupOptions options;
    options.execute = QStringLiteral("exit 17");
    options.waitForChild = true;
    options.propagateExitCode = true;

    MainWindow window(options);
    QSignalSpy finishedSpy(&window, &MainWindow::startupSessionFinished);
    QVERIFY(finishedSpy.isValid());

    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY2(finishedSpy.wait(5000), "Expected startupSessionFinished signal within 5 seconds");
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 17);

    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 5000);
}

void TestMainWindow::testClosedSessionRemovesOnlyCurrentTab() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    tabs->setCurrentIndex(0);
    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    auto *session = ptySession(terminal);
    QVERIFY(session);
    QSignalSpy dataSpy(session, &PtySession::dataReceived);
    QVERIFY(dataSpy.isValid());

    (void)dataSpy.wait(2000);
    session->write("exit\n");

    QTRY_COMPARE_WITH_TIMEOUT(tabs->count(), 1, 5000);
    QVERIFY(window.isVisible());
}

void TestMainWindow::testAltArrowWithKeypadModifierIsConsumedByPane() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    pane.splitCurrent(Qt::Vertical);

    const QList<TerminalWidget *> terminals = pane.findChildren<TerminalWidget *>();
    QCOMPARE(terminals.count(), 2);

    auto *sourceTerminal = pane.currentTerminal();
    QVERIFY(sourceTerminal);

    QKeyEvent keyPress(QEvent::KeyPress, Qt::Key_Left, Qt::AltModifier | Qt::KeypadModifier);
    QVERIFY(pane.eventFilter(sourceTerminal, &keyPress));
}

void TestMainWindow::testClipboardPermissionDialog() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TermPane pane(options);
    pane.show();
    auto *term = pane.currentTerminal();
    QGuiApplication::clipboard()->setText(QStringLiteral("<b>literal preview</b>"));
    QSignalSpy written(term->findChild<PtySession *>(), &PtySession::dataWritten);
    bool inspected = false;
    QTimer::singleShot(30, &pane, [&] {
        auto *dialog = pane.findChild<DDialog *>("clipboardPermissionDialog");
        if (!dialog)
            return;
        auto *preview = dialog->findChild<QPlainTextEdit *>("clipboardTextPreview");
        auto *remember = dialog->findChild<QCheckBox *>("clipboardRemember");
        inspected = preview && preview->toPlainText() == QStringLiteral("<b>literal preview</b>") && remember
                    && !remember->isChecked() && remember->isVisible()
                    && qobject_cast<QPushButton *>(dialog->getButton(0))->isDefault() && term->isTerminalBusy();
        pane.closeCurrentSplit();
        QTest::mouseClick(dialog->getButton(0), Qt::LeftButton);
    });
    const QByteArray request("\033]5522;type=read:pw=c2Vzc2lvbg==:name=VGVzdA==;dGV4dC9wbGFpbg==\033\\");
    QVERIFY(QMetaObject::invokeMethod(term, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, request)));
    QTest::qWait(100);
    QVERIFY(inspected);
    QByteArray bytes;
    for (const auto &args : written)
        bytes += args.at(0).toByteArray();
    QVERIFY(bytes.contains("status=EPERM"));
}

void TestMainWindow::testClipboardImagePreviewAndNestedRequest() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TermPane first(options);
    TermPane second(options);
    first.show();
    auto *term = first.currentTerminal();
    auto *other = second.currentTerminal();
    QImage image(32, 16, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QGuiApplication::clipboard()->setImage(image);
    QSignalSpy written(other->findChild<PtySession *>(), &PtySession::dataWritten);
    bool inspected = false;
    QTimer::singleShot(30, &first, [&] {
        auto *dialog = first.findChild<DDialog *>("clipboardPermissionDialog");
        if (!dialog)
            return;
        auto *preview = dialog->findChild<QLabel *>("clipboardImagePreview");
        auto *remember = dialog->findChild<QCheckBox *>("clipboardRemember");
        inspected = preview && !preview->pixmap().isNull() && preview->pixmap().width() <= 480 && remember
                    && !remember->isVisible();
        const QByteArray request("\033]5522;type=read;aW1hZ2UvcG5n\033\\");
        QMetaObject::invokeMethod(other, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, request));
        QTest::qWait(20);
        inspected = inspected && second.findChildren<DDialog *>("clipboardPermissionDialog").isEmpty();
        QTest::mouseClick(dialog->getButton(0), Qt::LeftButton);
    });
    const QByteArray request("\033]5522;type=read;aW1hZ2UvcG5n\033\\");
    QVERIFY(QMetaObject::invokeMethod(term, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, request)));
    QTest::qWait(100);
    QVERIFY(inspected);
    QByteArray bytes;
    for (const auto &args : written)
        bytes += args.at(0).toByteArray();
    QVERIFY(bytes.contains("status=EBUSY"));
}

void TestMainWindow::testClipboardConsentDefersWindowClose() {
    MainWindow window;
    window.show();
    auto *term = window.findChild<TerminalWidget *>();
    QVERIFY(term);
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    bool inspected = false;
    QTimer::singleShot(30, &window, [&] {
        auto *dialog = window.findChild<DDialog *>("clipboardPermissionDialog");
        if (!dialog)
            return;
        window.close();
        QCoreApplication::processEvents();
        inspected = window.isVisible() && term->isTerminalBusy();
        QTest::mouseClick(dialog->getButton(0), Qt::LeftButton);
    });
    const QByteArray request("\033]52;c;?\a");
    QVERIFY(QMetaObject::invokeMethod(term, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, request)));
    QTRY_VERIFY(inspected);
    QTRY_VERIFY(!window.isVisible());
}

void TestMainWindow::testPasteConfirmationDialog_data() {
    QTest::addColumn<bool>("approve");
    QTest::newRow("cancel") << false;
    QTest::newRow("approve") << true;
}

void TestMainWindow::testPasteConfirmationDialog() {
    QFETCH(bool, approve);
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TermPane pane(options);
    pane.show();
    auto *term = pane.currentTerminal();
    QSignalSpy written(term->findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("<b>literal</b>\nsecond"));
    term->pasteFromClipboard();
    auto *dialog = pane.findChild<DDialog *>("pasteConfirmationDialog");
    QVERIFY(dialog);
    QVERIFY(dialog->isVisible());
    QCOMPARE(dialog->windowModality(), Qt::NonModal);
    auto *preview = dialog->findChild<QPlainTextEdit *>();
    QVERIFY(preview);
    QVERIFY(preview->isReadOnly());
    QCOMPARE(preview->toPlainText(), QStringLiteral("<b>literal</b>\nsecond"));
    QVERIFY(qobject_cast<QPushButton *>(dialog->getButton(0))->isDefault());
    QCOMPARE(written.count(), 0);
    QGuiApplication::clipboard()->setText(QStringLiteral("changed\n"));
    QTest::mouseClick(dialog->getButton(approve ? 1 : 0), Qt::LeftButton);
    QByteArray bytes;
    for (const auto &args : written)
        bytes += args.at(0).toByteArray();
    QCOMPARE(bytes, approve ? QByteArray("<b>literal</b>\rsecond") : QByteArray());
}

void TestMainWindow::testPasteConfirmationDialogReplacementAndDestruction() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    auto *pane = new TermPane(options);
    pane->show();
    auto *term = pane->currentTerminal();
    QSignalSpy written(term->findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("old\n"));
    term->pasteFromClipboard();
    QPointer<DDialog> old = pane->findChild<DDialog *>("pasteConfirmationDialog");
    QVERIFY(old);
    QGuiApplication::clipboard()->setText(QStringLiteral("new\n"));
    term->pasteFromClipboard();
    QVERIFY(!old || !old->isVisible());
    if (old)
        QTest::mouseClick(old->getButton(1), Qt::LeftButton);
    QCOMPARE(written.count(), 0);
    QPointer<DDialog> current;
    for (auto *dialog : pane->findChildren<DDialog *>("pasteConfirmationDialog"))
        if (dialog->isVisible())
            current = dialog;
    QVERIFY(current);
    QTest::mouseClick(current->getButton(1), Qt::LeftButton);
    QByteArray bytes;
    for (const auto &args : written)
        bytes += args.at(0).toByteArray();
    QCOMPARE(bytes, QByteArray("new\r"));
    written.clear();
    term->pasteFromClipboard();
    for (auto *dialog : pane->findChildren<DDialog *>("pasteConfirmationDialog"))
        if (dialog->isVisible())
            current = dialog;
    QGuiApplication::clipboard()->setText(QStringLiteral("safe"));
    term->pasteFromClipboard();
    QVERIFY(!current || !current->isVisible());
    if (current)
        QTest::mouseClick(current->getButton(1), Qt::LeftButton);
    bytes.clear();
    for (const auto &args : written)
        bytes += args.at(0).toByteArray();
    QCOMPARE(bytes, QByteArray("safe"));
    QGuiApplication::clipboard()->setText(QStringLiteral("unsafe\n"));
    term->pasteFromClipboard();
    QPointer<DDialog> remaining;
    for (auto *dialog : pane->findChildren<DDialog *>("pasteConfirmationDialog"))
        if (dialog->isVisible())
            remaining = dialog;
    QVERIFY(remaining);
    delete pane;
    QVERIFY(!remaining);
}

void TestMainWindow::testPasteConfirmationDialogClosesOnRestore() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TermPane pane(options);
    pane.show();
    auto *term = pane.currentTerminal();
    QGuiApplication::clipboard()->setText(QStringLiteral("unsafe\n"));
    term->pasteFromClipboard();
    QPointer<DDialog> dialog = pane.findChild<DDialog *>("pasteConfirmationDialog");
    QVERIFY(dialog && dialog->isVisible());
    term->importVtContent(QByteArray("restored"));
    QVERIFY(!dialog || !dialog->isVisible());
}

void TestMainWindow::testTabTitleFormatExpandsVariables() {
    TabTitleContext context;
    context.programName = QStringLiteral("vim");
    context.workingDirectory = QStringLiteral("/home/user/src/");
    context.shellTitle = QStringLiteral("100% done");
    context.userName = QStringLiteral("user");
    context.hostName = QStringLiteral("box");
    context.sessionNumber = 3;

    QCOMPARE(formatTabTitle(QStringLiteral("%n:%d"), context), QStringLiteral("vim:src"));
    QCOMPARE(formatTabTitle(QStringLiteral("%D"), context), QStringLiteral("/home/user/src/"));
    QCOMPARE(formatTabTitle(QStringLiteral("[%#] %U%h"), context), QStringLiteral("[3] user@box"));
    // Substituted values are not expanded again; unknown and escaped tokens stay literal.
    QCOMPARE(formatTabTitle(QStringLiteral("%w %x %%d %"), context), QStringLiteral("100% done %x %d %"));

    context.workingDirectory = QStringLiteral("/");
    context.userName.clear();
    QCOMPARE(formatTabTitle(QStringLiteral("%d|%U"), context), QStringLiteral("/|"));

    QCOMPARE(tabTitleFormatOverride(QStringLiteral("%w"), QStringLiteral("%w")), std::nullopt);
    QCOMPARE(tabTitleFormatOverride(QStringLiteral("  "), QStringLiteral("%w")), std::nullopt);
    QCOMPARE(tabTitleFormatOverride(QStringLiteral("%n"), QStringLiteral("%w")),
             std::optional<QString>(QStringLiteral("%n")));
}

void TestMainWindow::testTermPaneAppliesTabTitleFormats() {
    auto *settings = AppSettings::instance();
    QPointer<Dtk::Core::DSettingsOption> option =
        settings->dsettings()->option(QStringLiteral("basic.tab_title.tab_title_format"));
    QVERIFY(option);
    QCOMPARE(option->defaultValue().toString(), QStringLiteral("%w"));
    const auto restoreFormat = qScopeGuard([option]() { option->setValue(option->defaultValue()); });

    TermPane pane;
    pane.resize(800, 600);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const auto activeTitle = [&pane]() {
        for (const auto &info : pane.paneInfos()) {
            if (info.isActive)
                return info.title;
        }
        return QString();
    };

    pane.setTabTitleFormats(QStringLiteral("#%# %h"), std::nullopt);
    QCOMPARE(pane.tabTitleFormat(), QStringLiteral("#%# %h"));
    QVERIFY(QRegularExpression(QStringLiteral("^#[1-9][0-9]* ")).match(activeTitle()).hasMatch());
    QVERIFY(activeTitle().endsWith(localHostName()));

    // Clearing the per-tab override follows the global setting, including live changes.
    pane.setTabTitleFormats(std::nullopt, std::nullopt);
    QSignalSpy titleSpy(&pane, &TermPane::terminalTitleChanged);
    QVERIFY(titleSpy.isValid());
    option->setValue(QStringLiteral("global %%"));
    QCOMPARE(pane.tabTitleFormat(), QStringLiteral("global %%"));
    QTRY_COMPARE(activeTitle(), QStringLiteral("global %"));
    QVERIFY(!titleSpy.isEmpty());
    QCOMPARE(titleSpy.last().at(0).toString(), QStringLiteral("global %"));

    pane.setCustomTitle(QStringLiteral("50% %d"));
    QCOMPARE(activeTitle(), QStringLiteral("50% %d"));

    // Per-terminal overrides survive a snapshot round trip.
    const SplitNode snapshot = pane.buildSplitTree();
    QCOMPARE(snapshot.tabTitleFormat, std::optional<QString>(QStringLiteral("50%% %%d")));
    TermPane restored;
    restored.restoreFromSplitTree(snapshot);
    QCOMPARE(restored.tabTitleFormat(), QStringLiteral("50%% %%d"));
    QCOMPARE(restored.paneInfos().first().title, QStringLiteral("50% %d"));

    pane.setTabTitleFormats(std::nullopt, std::nullopt);
    QVERIFY(!pane.buildSplitTree().tabTitleFormat);
}

void TestMainWindow::testTermPaneReportsPaneSnapshotsAfterSplit() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid firstPaneId = pane.paneInfos().first().id;
    QCOMPARE(pane.paneInfos().size(), 1);
    QVERIFY(pane.paneInfos().first().isActive);
    QCOMPARE(pane.activePaneId(), firstPaneId);

    QSignalSpy structureSpy(&pane, &TermPane::paneStructureChanged);
    QVERIFY(structureSpy.isValid());

    pane.splitCurrent(Qt::Vertical);

    QTRY_COMPARE(structureSpy.count(), 1);

    const auto infos = pane.paneInfos();
    QCOMPARE(infos.size(), 2);

    int activeCount = 0;
    QUuid activeId;
    QUuid inactiveId;
    for (const auto &info : infos) {
        if (info.isActive) {
            ++activeCount;
            activeId = info.id;
        } else {
            inactiveId = info.id;
        }
        QVERIFY(!info.id.isNull());
    }
    QCOMPARE(activeCount, 1);
    QCOMPARE(pane.activePaneId(), activeId);
    QVERIFY(!inactiveId.isNull());

    QSignalSpy titleSpy(&pane, &TermPane::paneTitleChanged);
    QVERIFY(titleSpy.isValid());
    pane.setCustomTitle(QStringLiteral("Pane title"));
    QTRY_VERIFY(!titleSpy.isEmpty());
    QCOMPARE(titleSpy.last().at(0).toUuid(), activeId);
    QCOMPARE(titleSpy.last().at(1).toString(), QStringLiteral("Pane title"));

    QSignalSpy activeSpy(&pane, &TermPane::activePaneChanged);
    QVERIFY(activeSpy.isValid());
    QVERIFY(pane.focusPane(inactiveId));
    QTRY_COMPARE(activeSpy.count(), 1);
    QCOMPARE(activeSpy.last().at(0).toUuid(), inactiveId);
    QCOMPARE(pane.activePaneId(), inactiveId);

    pane.closeCurrentSplit();

    const auto remainingInfos = pane.paneInfos();
    QCOMPARE(remainingInfos.size(), 1);
    const QUuid remainingPaneId = remainingInfos.first().id;
    QCOMPARE(pane.activePaneId(), remainingPaneId);
    QVERIFY(remainingInfos.first().isActive);

    QVERIFY(pane.focusPane(remainingPaneId));
    pane.splitCurrent(Qt::Horizontal);

    const auto nestedInfos = pane.paneInfos();
    QCOMPARE(nestedInfos.size(), 2);
    const QUuid secondNestedPaneId = nestedInfos.at(1).id;

    pane.splitCurrent(Qt::Vertical);

    const auto mixedInfos = pane.paneInfos();
    QCOMPARE(mixedInfos.size(), 3);
    QCOMPARE(mixedInfos.at(0).id, remainingPaneId);
    QCOMPARE(mixedInfos.at(1).id, secondNestedPaneId);

    const QUuid promotedClosePaneId = mixedInfos.at(1).id;
    const QUuid expectedActiveAfterPromote = mixedInfos.at(2).id;
    QVERIFY(pane.focusPane(promotedClosePaneId));
    QCOMPARE(pane.activePaneId(), promotedClosePaneId);

    pane.closeCurrentSplit();

    const auto promotedInfos = pane.paneInfos();
    QCOMPARE(promotedInfos.size(), 2);
    QCOMPARE(promotedInfos.at(0).id, remainingPaneId);
    QCOMPARE(promotedInfos.at(1).id, expectedActiveAfterPromote);
    QCOMPARE(pane.activePaneId(), expectedActiveAfterPromote);

    QVERIFY(pane.focusPane(promotedInfos.last().id));
    pane.closeCurrentSplit();
    QCOMPARE(pane.paneInfos().size(), 1);

    pane.closeCurrentSplit();
    QCOMPARE(pane.paneInfos().size(), 0);
    QVERIFY(pane.activePaneId().isNull());
}

void TestMainWindow::testPaneDividerColorsFollowTheme() {
    const QColor themeBackground(32, 32, 32);
    const QColor themeForeground(240, 240, 240);
    const QString dividerSheet = TermPane::splitterHandleStyleSheet(themeBackground, themeForeground);

    QSplitter renderedSplitter(Qt::Horizontal);
    renderedSplitter.setAttribute(Qt::WA_DontShowOnScreen);
    renderedSplitter.resize(201, 80);
    renderedSplitter.setHandleWidth(1);
    renderedSplitter.setStyleSheet(
        QStringLiteral("QSplitter { background-color: rgb(250,250,250); } %1").arg(dividerSheet));
    auto *left = new QWidget;
    auto *right = new QWidget;
    left->setStyleSheet(QStringLiteral("background-color: rgb(250,250,250);"));
    right->setStyleSheet(QStringLiteral("background-color: rgb(250,250,250);"));
    renderedSplitter.addWidget(left);
    renderedSplitter.addWidget(right);
    renderedSplitter.setSizes({100, 100});
    renderedSplitter.show();
    QCoreApplication::processEvents();

    QImage image(renderedSplitter.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(250, 250, 250));
    renderedSplitter.render(&image);
    QCOMPARE(image.pixelColor(renderedSplitter.handle(1)->geometry().center()), QColor(49, 49, 49));

    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();

    const auto splitters = pane.findChildren<QSplitter *>();
    QVERIFY(!splitters.isEmpty());

    pane.refreshDividerStyles(themeBackground, themeForeground);
    for (auto *splitter : splitters)
        QCOMPARE(splitter->styleSheet(), dividerSheet);
}

void TestMainWindow::testSplitSuppressesIntermediateRepaintWhileReparenting() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    QVERIFY(terminal->isVisible());

    VisibilityEventCounter counter(&pane);
    terminal->installEventFilter(&counter);

    pane.splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();

    QVERIFY(counter.hideCount > 0 || counter.showCount > 0);
    QCOMPARE(counter.visibleHideUpdateCount, 0);
}

void TestMainWindow::testCloseSplitSuppressesIntermediateRepaintWhileReparenting() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid firstPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();
    QVERIFY(pane.focusPane(firstPaneId));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    QVERIFY(terminal->isVisible());

    VisibilityEventCounter counter(&pane);
    terminal->installEventFilter(&counter);

    pane.closeCurrentSplit();
    QCoreApplication::processEvents();

    QVERIFY(counter.hideCount > 0 || counter.showCount > 0);
    QCOMPARE(counter.visibleHideUpdateCount, 0);
}

void TestMainWindow::testNestedSplitDoesNotRepaintUnchangedSiblingTerminal() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid leftPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();

    auto *leftTerminal = terminalForPaneId(pane, leftPaneId);
    QVERIFY(leftTerminal);
    auto *rightTerminal = pane.currentTerminal();
    QVERIFY(rightTerminal);
    rightTerminal->setFocus();
    QCoreApplication::processEvents();

    PaintEventCounter counter;
    leftTerminal->installEventFilter(&counter);

    pane.splitCurrent(Qt::Horizontal);
    QCoreApplication::processEvents();

    QVERIFY2(counter.paintCount <= 1,
             qPrintable(QStringLiteral("unchanged sibling terminal repainted %1 times").arg(counter.paintCount)));
}

void TestMainWindow::testClosingCurrentSplitFocusesSiblingTerminal() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid firstPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Vertical);
    const QUuid secondPaneId = pane.activePaneId();
    QVERIFY(pane.focusPane(firstPaneId));
    pane.splitCurrent(Qt::Horizontal);
    const QUuid siblingPaneId = pane.activePaneId();

    QVERIFY(pane.focusPane(siblingPaneId));
    auto *siblingTerminal = terminalForPaneId(pane, siblingPaneId);
    QVERIFY(siblingTerminal);
    auto *closedTerminal = pane.currentTerminal();
    QVERIFY(closedTerminal);
    QCOMPARE(QApplication::focusWidget(), closedTerminal);

    pane.closeCurrentSplit();
    QCoreApplication::processEvents();

    QCOMPARE(pane.activePaneId(), firstPaneId);
    QCOMPARE(pane.currentTerminal(), terminalForPaneId(pane, firstPaneId));
    QCOMPARE(QApplication::focusWidget(), pane.currentTerminal());
    QVERIFY(terminalForPaneId(pane, secondPaneId));
}

void TestMainWindow::testClosingNestedSplitPreservesParentSplitterSizes() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid firstPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Horizontal);
    const QUuid secondPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Vertical);
    const QUuid thirdPaneId = pane.activePaneId();
    QVERIFY(!thirdPaneId.isNull());
    QCoreApplication::processEvents();

    auto *firstTerminal = terminalForPaneId(pane, firstPaneId);
    auto *secondTerminal = terminalForPaneId(pane, secondPaneId);
    QVERIFY(firstTerminal);
    QVERIFY(secondTerminal);

    const int firstWidthBeforeClose = firstTerminal->width();
    const int secondWidthBeforeClose = secondTerminal->width();

    pane.closeCurrentSplit();
    QCoreApplication::processEvents();

    QCOMPARE(pane.paneInfos().size(), 2);
    QCOMPARE(pane.activePaneId(), secondPaneId);
    QVERIFY2(qAbs(firstTerminal->width() - firstWidthBeforeClose) <= 2,
             qPrintable(QStringLiteral("first pane width changed from %1 to %2")
                            .arg(firstWidthBeforeClose)
                            .arg(firstTerminal->width())));
    QVERIFY2(qAbs(secondTerminal->width() - secondWidthBeforeClose) <= 2,
             qPrintable(QStringLiteral("second pane width changed from %1 to %2")
                            .arg(secondWidthBeforeClose)
                            .arg(secondTerminal->width())));
}

void TestMainWindow::testClosingRepeatedSameDirectionSplitsPreservesSiblings() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    const QUuid firstPaneId = pane.activePaneId();
    pane.splitCurrent(Qt::Horizontal);
    const QUuid secondPaneId = pane.activePaneId();

    QVERIFY(pane.focusPane(firstPaneId));
    pane.splitCurrent(Qt::Horizontal);
    const QUuid thirdPaneId = pane.activePaneId();

    pane.splitCurrent(Qt::Horizontal);
    const QUuid fourthPaneId = pane.activePaneId();

    const auto beforeClose = pane.paneInfos();
    QCOMPARE(beforeClose.size(), 4);
    QCOMPARE(beforeClose.at(0).id, firstPaneId);
    QCOMPARE(beforeClose.at(1).id, thirdPaneId);
    QCOMPARE(beforeClose.at(2).id, fourthPaneId);
    QCOMPARE(beforeClose.at(3).id, secondPaneId);
    QCoreApplication::processEvents();

    auto *firstTerminal = terminalForPaneId(pane, firstPaneId);
    auto *secondTerminal = terminalForPaneId(pane, secondPaneId);
    auto *thirdTerminal = terminalForPaneId(pane, thirdPaneId);
    QVERIFY(firstTerminal);
    QVERIFY(secondTerminal);
    QVERIFY(thirdTerminal);

    const int firstWidthBeforeClose = firstTerminal->width();
    const int secondWidthBeforeClose = secondTerminal->width();
    const int thirdWidthBeforeClose = thirdTerminal->width();

    QVERIFY(pane.focusPane(fourthPaneId));
    pane.closeCurrentSplit();
    QCoreApplication::processEvents();

    const auto afterFourthClose = pane.paneInfos();
    QCOMPARE(afterFourthClose.size(), 3);
    QCOMPARE(afterFourthClose.at(0).id, firstPaneId);
    QCOMPARE(afterFourthClose.at(1).id, thirdPaneId);
    QCOMPARE(afterFourthClose.at(2).id, secondPaneId);
    QCOMPARE(pane.activePaneId(), thirdPaneId);
    QVERIFY(thirdTerminal->width() > thirdWidthBeforeClose);
    QVERIFY(firstTerminal->width() <= firstWidthBeforeClose + 1);

    pane.closeCurrentSplit();
    QCoreApplication::processEvents();

    const auto afterThirdClose = pane.paneInfos();
    QCOMPARE(afterThirdClose.size(), 2);
    QCOMPARE(afterThirdClose.at(0).id, firstPaneId);
    QCOMPARE(afterThirdClose.at(1).id, secondPaneId);
    QVERIFY2(secondTerminal->width() >= secondWidthBeforeClose - 1,
             qPrintable(QStringLiteral("second width changed from %1 to %2")
                            .arg(secondWidthBeforeClose)
                            .arg(secondTerminal->width())));
}

void TestMainWindow::testCloseOtherTerminalsPublishesSingleStructureChange() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    pane.splitCurrent(Qt::Vertical);
    pane.splitCurrent(Qt::Horizontal);
    QCOMPARE(pane.paneInfos().size(), 3);

    QSignalSpy structureSpy(&pane, &TermPane::paneStructureChanged);
    QVERIFY(structureSpy.isValid());

    pane.closeOtherTerminals();

    QCOMPARE(pane.paneInfos().size(), 1);
    QCOMPARE(structureSpy.count(), 1);
}

void TestMainWindow::testTermPaneReportsProcessIconNames() {
    // The icon follows the real foreground process, so run `sleep` under a
    // recognized program name instead of faking the typed command.
    const QString sleepPath = QStandardPaths::findExecutable(QStringLiteral("sleep"));
    QVERIFY(!sleepPath.isEmpty());
    QTemporaryDir binDir;
    QVERIFY(binDir.isValid());
    const QString dockerPath = binDir.filePath(QStringLiteral("docker"));
    QVERIFY(QFile::link(sleepPath, dockerPath));

    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    auto *session = ptySession(terminal);
    QVERIFY(session);
    QTRY_VERIFY_WITH_TIMEOUT(!session->hasRunningProcess(), 10000);
    QCOMPARE(pane.paneInfos().size(), 1);
    QCOMPARE(pane.paneInfos().first().iconName, QStringLiteral("terminal"));

    session->write(QStringLiteral("'%1' 60\n").arg(dockerPath).toUtf8());
    QTRY_COMPARE_WITH_TIMEOUT(pane.paneInfos().first().iconName, QStringLiteral("docker"), 10000);

    session->write("\x03");
    QTRY_COMPARE_WITH_TIMEOUT(pane.paneInfos().first().iconName, QStringLiteral("terminal"), 10000);
}

void TestMainWindow::testAppTerminalsSetTerminalContentMargins() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    QCOMPARE(terminal->contentsMargins(), QMargins(12, 12, 12, 12));
}

void TestMainWindow::testTermPaneWrapsTerminalWithFloatingScrollBar() {
    ExposedTermPane pane;
    pane.resize(360, 160);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);

    auto *container = qobject_cast<TerminalScrollContainer *>(terminal->parentWidget());
    QVERIFY(container);
    QCOMPARE(container->terminal(), terminal);

    auto *scrollBar = container->scrollBar();
    QVERIFY(scrollBar);
    QCOMPARE(scrollBar->orientation(), Qt::Vertical);
    QCOMPARE(scrollBar->contextMenuPolicy(), Qt::NoContextMenu);
    QVERIFY(scrollBar->styleSheet().contains(QStringLiteral("width: 15")));
    QCOMPARE(terminal->geometry(), container->rect());
    QVERIFY(terminal->isVisibleTo(container));

    QSignalSpy spy(terminal, &TerminalWidget::viewportScrollStateChanged);
    QVERIFY(spy.isValid());

    QByteArray lines;
    for (int i = 0; i < 200; ++i)
        lines += QByteArray::number(i) + '\n';
    const bool invoked =
        QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, lines));
    QVERIFY(invoked);
    QTRY_VERIFY(spy.count() > 0);

    const auto state = terminal->viewportScrollState();
    QVERIFY(state.canScroll());
    QTRY_VERIFY(scrollBar->parentWidget()->isVisibleTo(container));
    QCOMPARE(scrollBar->maximum(), state.maximumOffset());
    QCOMPARE(scrollBar->pageStep(), state.visibleRows);

    scrollBar->setValue(0);
    QTRY_COMPARE(terminal->viewportScrollState().offset, 0);
}

void TestMainWindow::testTerminalProgressOverlayTracksReports() {
    ExposedTermPane pane;
    pane.resize(360, 160);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    auto *container = qobject_cast<TerminalScrollContainer *>(terminal->parentWidget());
    QVERIFY(container);
    auto *progress = container->findChild<QProgressBar *>(QStringLiteral("terminalProgressBar"));
    QVERIFY(progress);
    QVERIFY(!progress->isVisibleTo(container));

    auto feed = [terminal](const QByteArray &data) {
        return QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, data));
    };

    QVERIFY(feed(QByteArray("\033]9;4;1;42\a")));
    QTRY_VERIFY(progress->isVisibleTo(container));
    QCOMPARE(progress->minimum(), 0);
    QCOMPARE(progress->maximum(), 100);
    QCOMPARE(progress->value(), 42);
    QCOMPARE(progress->property("progressState").toString(), QStringLiteral("set"));

    QVERIFY(feed(QByteArray("\033]9;4;3\033\\")));
    QTRY_COMPARE(progress->maximum(), 0);
    QCOMPARE(progress->property("progressState").toString(), QStringLiteral("indeterminate"));

    QVERIFY(feed(QByteArray("\033]9;4;4;75\033\\")));
    QTRY_COMPARE(progress->value(), 75);
    QCOMPARE(progress->property("progressState").toString(), QStringLiteral("pause"));

    QVERIFY(feed(QByteArray("\033]9;4;2;7\033\\")));
    QTRY_COMPARE(progress->value(), 7);
    QCOMPARE(progress->property("progressState").toString(), QStringLiteral("error"));

    QVERIFY(feed(QByteArray("\033]9;4;0;\033\\")));
    QTRY_VERIFY(!progress->isVisibleTo(container));
}

void TestMainWindow::testTermPaneForwardsDesktopNotifications() {
    ExposedTermPane pane;
    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);
    QSignalSpy spy(&pane, &TermPane::desktopNotificationRequested);
    QVERIFY(spy.isValid());

    const bool invoked =
        QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection,
                                  Q_ARG(QByteArray, QByteArray("\033]777;notify;Build;Needs attention\033\\")));
    QVERIFY(invoked);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("Build"));
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("Needs attention"));
}

void TestMainWindow::testScrollBarPositionDoesNotFollowBottomAfterOutput() {
    ExposedTermPane pane;
    pane.resize(360, 160);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    auto *terminal = pane.currentTerminal();
    QVERIFY(terminal);

    auto *container = qobject_cast<TerminalScrollContainer *>(terminal->parentWidget());
    QVERIFY(container);
    auto *scrollBar = container->scrollBar();
    QVERIFY(scrollBar);

    QSignalSpy spy(terminal, &TerminalWidget::viewportScrollStateChanged);
    QVERIFY(spy.isValid());

    QByteArray lines;
    for (int i = 0; i < 200; ++i)
        lines += QByteArray::number(i) + '\n';
    bool invoked =
        QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, lines));
    QVERIFY(invoked);
    QTRY_VERIFY(spy.count() > 0);

    const int bottomOffset = terminal->viewportScrollState().maximumOffset();
    QVERIFY(bottomOffset > 0);
    QCOMPARE(terminal->viewportScrollState().offset, bottomOffset);
    QCOMPARE(scrollBar->value(), bottomOffset);

    scrollBar->setValue(bottomOffset / 2);
    QTRY_COMPARE(terminal->viewportScrollState().offset, bottomOffset / 2);

    spy.clear();
    invoked =
        QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, "tail\n"));
    QVERIFY(invoked);
    QTRY_VERIFY(spy.count() > 0);

    QCOMPARE(terminal->viewportScrollState().offset, bottomOffset / 2);
    QCOMPARE(scrollBar->value(), bottomOffset / 2);
    QVERIFY(terminal->viewportScrollState().maximumOffset() > bottomOffset);
}

void TestMainWindow::testVerticalTabsActionReflectsAndUpdatesSettings() {
    auto *settings = AppSettings::instance();
    settings->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *action = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(action);
    QVERIFY(action->isCheckable());
    QCOMPARE(action->isChecked(), false);

    action->trigger();

    QCOMPARE(action->isChecked(), true);
    QCOMPARE(AppSettings::instance()->verticalTabsEnabled(), true);
}

void TestMainWindow::testVerticalTabsActionTracksExternalSettingChanges() {
    auto *settings = AppSettings::instance();
    settings->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *action = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(action);
    QCOMPARE(action->isChecked(), false);

    settings->dsettings()->setOption("basic.layout.verticalTabs", true);

    QTRY_VERIFY(action->isChecked());
    QTRY_VERIFY(AppSettings::instance()->verticalTabsEnabled());
}

void TestMainWindow::testVerticalTabsActionReflectsStartupSetting() {
    auto *settings = AppSettings::instance();
    settings->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *action = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(action);
    QVERIFY(action->isChecked());
}

namespace {
QWidget *openOverview(MainWindow &window) {
    auto *action = window.findChild<QAction *>(QStringLiteral("workspaceOverviewAction"));
    if (!action)
        return nullptr;
    action->trigger();
    return window.findChild<QWidget *>(QStringLiteral("workspaceOverview"));
}

QList<QAbstractButton *> overviewCards(QWidget *overview) {
    return overview->findChildren<QAbstractButton *>(QStringLiteral("workspaceOverviewCard"));
}
} // namespace

void TestMainWindow::testOverviewMenuAndShortcutEntries_data() {
    QTest::addColumn<bool>("vertical");
    QTest::newRow("horizontal") << false;
    QTest::newRow("vertical") << true;
}

void TestMainWindow::testOverviewMenuAndShortcutEntries() {
    QFETCH(bool, vertical);
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY2(window.findChildren<QAbstractButton *>(QStringLiteral("workspaceOverviewButton")).isEmpty(),
             "overview must only expose menu and shortcut entries");
    auto *host = vertical ? static_cast<QWidget *>(sidebar(window)) : static_cast<QWidget *>(tabBar(window));
    QVERIFY(host);
    auto *add = host->findChild<QAbstractButton *>(vertical ? QStringLiteral("verticalAddTabButton")
                                                            : QStringLiteral("AddButton"));
    QVERIFY(add && add->isVisible());
    auto *action = window.findChild<QAction *>(QStringLiteral("workspaceOverviewAction"));
    QVERIFY(action && action->isCheckable());
    QVERIFY(!action->isChecked());
    auto *term = currentTerminal(window);
    auto *overview = openOverview(window);
    QVERIFY(overview && overview->isVisible());
    QVERIFY(action->isChecked());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
    QVERIFY(!action->isChecked());
    QTRY_VERIFY(term->hasFocus());
    QCOMPARE(AppSettings::instance()->shortcut("workspace_overview"), QKeySequence("Ctrl+Shift+O"));
    QTest::keyClick(term, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(overview->isVisible());
    QVERIFY(action->isChecked());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(!overview->isVisible());
    QVERIFY(!action->isChecked());
    QTRY_VERIFY(term->hasFocus());
}

void TestMainWindow::testOverviewActivatesTabAndRestoresFocus_data() {
    QTest::addColumn<bool>("vertical");
    QTest::newRow("horizontal") << false;
    QTest::newRow("vertical") << true;
}

void TestMainWindow::testOverviewActivatesTabAndRestoresFocus() {
    QFETCH(bool, vertical);
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    first->splitCurrent(Qt::Horizontal);
    auto *activeTerm = first->currentTerminal();
    QVERIFY(window.controlNewTab());
    auto *overview = openOverview(window);
    QVERIFY(overview);
    QCOMPARE(overviewCards(overview).size(), 2);
    QTest::mouseClick(overviewCards(overview).first(), Qt::LeftButton);
    QTRY_VERIFY(!overview->isVisible());
    QCOMPARE(currentPane(window), first);
    QCOMPARE(first->currentTerminal(), activeTerm);
    QTRY_VERIFY(activeTerm->hasFocus());
}

void TestMainWindow::testOverviewFiltersAndNavigates() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    first->setCustomTitle("Build");
    QVERIFY(window.controlNewTab());
    currentPane(window)->setCustomTitle("Logs");
    auto *overview = openOverview(window);
    QVERIFY(overview);
    auto *search = overview->findChild<QLineEdit *>(QStringLiteral("workspaceOverviewSearch"));
    QVERIFY(search);
    search->setText("BUILD");
    int visible = 0;
    QAbstractButton *match = nullptr;
    for (auto *card : overviewCards(overview)) {
        if (card->isVisible()) {
            ++visible;
            match = card;
        }
    }
    QCOMPARE(visible, 1);
    QVERIFY(match->accessibleName().contains("Build"));
    search->setText("no such tab");
    auto *empty = overview->findChild<QLabel *>(QStringLiteral("workspaceOverviewEmpty"));
    QVERIFY(empty && empty->isVisible());
    search->clear();
    QTest::keyClick(search, Qt::Key_Down);
    auto *focused = qobject_cast<QAbstractButton *>(QApplication::focusWidget());
    QVERIFY(focused && focused->objectName() == "workspaceOverviewCard");
    QTest::keyClick(focused, Qt::Key_Left);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
    QTRY_VERIFY(!overview->isVisible());
    QCOMPARE(currentPane(window), first);
}

void TestMainWindow::testOverviewCloseTab() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.controlNewTab());
    auto *overview = openOverview(window);
    QVERIFY(overview);
    QVERIFY(!overview->findChild<QAbstractButton *>(QStringLiteral("workspaceOverviewNewTab")));
    const auto cards = overviewCards(overview);
    QCOMPARE(cards.size(), 2);
    auto *closeButton = cards.first()->findChild<QAbstractButton *>(QStringLiteral("workspaceOverviewCloseTab"));
    QVERIFY(closeButton);
    QTest::mouseClick(closeButton, Qt::LeftButton);
    QTRY_COMPARE(tabBar(window)->count(), 1);
    QTRY_COMPARE(overviewCards(overview).size(), 1);
    QVERIFY(overview->isVisible());
    QVERIFY(overview->isAncestorOf(QApplication::focusWidget()));
}

void TestMainWindow::testOverviewSurvivesReorderAndSessionExit() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    QVERIFY(window.controlNewTab());
    auto *second = currentPane(window);
    auto *overview = openOverview(window);
    QVERIFY(overview);
    QPointer<QAbstractButton> firstCard = overviewCards(overview).first();
    tabBar(window)->moveTab(0, 1);
    QTest::mouseClick(firstCard, Qt::LeftButton);
    QCOMPARE(currentPane(window), first);
    QVERIFY(openOverview(window));
    ptySession(second->currentTerminal())->write("exit\n");
    QTRY_COMPARE(tabBar(window)->count(), 1);
    QTRY_COMPARE(overviewCards(overview).size(), 1);
    QVERIFY(overview->isAncestorOf(QApplication::focusWidget()));
    QTest::mouseClick(overviewCards(overview).first(), Qt::LeftButton);
    QCOMPARE(currentPane(window), first);
}

void TestMainWindow::testOverviewPreservesTerminalGeometry() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    first->splitCurrent(Qt::Horizontal);
    QVERIFY(window.controlNewTab());
    QTest::qWait(100);
    const auto terminals = window.findChildren<TerminalWidget *>();
    QList<QSize> sizes;
    QList<QSize> grids;
    QList<PtySession *> sessions;
    for (auto *term : terminals) {
        sizes.append(term->size());
        grids.append(QSize(term->terminalColumns(), term->terminalRows()));
        sessions.append(ptySession(term));
    }
    auto *overview = openOverview(window);
    QVERIFY(overview);
    QTest::qWait(650);
    QCOMPARE(window.findChildren<TerminalWidget *>(), terminals);
    for (int i = 0; i < terminals.size(); ++i) {
        QCOMPARE(terminals[i]->size(), sizes[i]);
        QCOMPARE(QSize(terminals[i]->terminalColumns(), terminals[i]->terminalRows()), grids[i]);
        QCOMPARE(ptySession(terminals[i]), sessions[i]);
    }
    for (auto *card : overviewCards(overview))
        QVERIFY(!card->icon().isNull());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QTest::qWait(400);
    for (int i = 0; i < terminals.size(); ++i) {
        QCOMPARE(terminals[i]->size(), sizes[i]);
        QCOMPARE(QSize(terminals[i]->terminalColumns(), terminals[i]->terminalRows()), grids[i]);
    }
}

void TestMainWindow::testOverviewTracksModeAndShortcutChanges() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *overview = openOverview(window);
    QVERIFY(overview);
    AppSettings::instance()->setVerticalTabsEnabled(true);
    QTRY_VERIFY(overview->isVisible());
    QTRY_VERIFY(!sidebar(window)->isVisible());
    QCOMPARE(overview->geometry(), overview->parentWidget()->rect());
    QVERIFY(overview->isAncestorOf(QApplication::focusWidget()));
    QVERIFY(window.findChildren<QAbstractButton *>(QStringLiteral("workspaceOverviewButton")).isEmpty());
    QVERIFY(openOverview(window));
    QTRY_VERIFY(!overview->isVisible());
    AppSettings::instance()->setShortcut("workspace_overview", QKeySequence("Ctrl+Shift+U"));
    QTest::keyClick(currentTerminal(window), Qt::Key_U, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_VERIFY(overview->isVisible());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
}

void TestMainWindow::testOverviewForegroundLaunchDismisses_data() {
    QTest::addColumn<bool>("vertical");
    QTest::addColumn<QString>("route");
    for (bool vertical : {false, true}) {
        const QByteArray prefix = vertical ? "vertical-" : "horizontal-";
        for (const QString &route : {QStringLiteral("new"), QStringLiteral("open"), QStringLiteral("service")})
            QTest::newRow((prefix + route.toLatin1()).constData()) << vertical << route;
    }
}

void TestMainWindow::testOverviewForegroundLaunchDismisses() {
    QFETCH(bool, vertical);
    QFETCH(QString, route);
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    auto *overview = openOverview(window);
    QVERIFY(overview && overview->isVisible());
    if (route == QStringLiteral("new")) {
        QVERIFY(window.controlNewTab());
    } else if (route == QStringLiteral("open")) {
        QVERIFY(window.controlOpenTab(QString(), QString(), {}));
    } else {
        TerminalControlService service;
        const auto response = parseControlResponse(service.openTab(QString(), QString(), {}));
        QVERIFY(response.value(QStringLiteral("ok")).toBool());
        const auto activeId = currentPane(window)->activePaneId().toString(QUuid::WithoutBraces);
        QCOMPARE(response.value(QStringLiteral("paneId")).toString(), activeId);
    }
    QCOMPARE(tabBar(window)->count(), 2);
    QVERIFY(currentPane(window) != first);
    QVERIFY2(!overview->isVisible(), "foreground launches must dismiss the overview");
    auto *term = currentTerminal(window);
    QVERIFY(term && term->isVisible());
    QTRY_VERIFY(term->hasFocus());
    QVERIFY(!window.findChild<QAction *>("workspaceOverviewAction")->isChecked());
    if (vertical)
        QVERIFY(sidebar(window)->isVisible());
    auto *session = ptySession(term);
    QSignalSpy writes(session, &PtySession::dataWritten);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_X);
    QTRY_COMPARE(writes.count(), 1);
    QCOMPARE(writes.first().first().toByteArray(), QByteArray("x"));
}

void TestMainWindow::testOverviewTabFocusStaysInside_data() {
    QTest::addColumn<bool>("vertical");
    QTest::addColumn<bool>("forward");
    QTest::newRow("horizontal-tab") << false << true;
    QTest::newRow("horizontal-backtab") << false << false;
    QTest::newRow("vertical-tab") << true << true;
    QTest::newRow("vertical-backtab") << true << false;
}

void TestMainWindow::testOverviewTabFocusStaysInside() {
    QFETCH(bool, vertical);
    QFETCH(bool, forward);
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.controlNewTab());
    auto *overview = openOverview(window);
    QVERIFY(overview && overview->isVisible());
    auto *search = overview->findChild<QLineEdit *>("workspaceOverviewSearch");
    QVERIFY(search);
    QSignalSpy writes(ptySession(currentTerminal(window)), &PtySession::dataWritten);
    for (int i = 0; i < 32; ++i) {
        auto *focus = QApplication::focusWidget();
        QVERIFY(focus);
        QTest::keyClick(focus, Qt::Key_Tab, forward ? Qt::NoModifier : Qt::ShiftModifier);
        focus = QApplication::focusWidget();
        QVERIFY2(focus && overview->isAncestorOf(focus),
                 qPrintable(QStringLiteral("focus escaped at step %1 to %2 (%3)")
                                .arg(i)
                                .arg(focus ? focus->metaObject()->className() : "null")
                                .arg(focus ? focus->objectName() : QString())));
        QTest::keyClick(focus, Qt::Key_X);
        QCOMPARE(writes.count(), 0);
        QVERIFY(overview->isVisible());
        search->clear();
    }
    search->setFocus();
    search->setText("unmatched-overview-test-title");
    QTest::keyClick(search, Qt::Key_Return);
    QCOMPARE(writes.count(), 0);
    QVERIFY(overview->isVisible());
    QTest::keyClick(search, Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
    QTRY_VERIFY(currentTerminal(window)->hasFocus());
}

void TestMainWindow::testOverviewShortcutUpdatesAcrossWindows() {
    MainWindow first;
    MainWindow second;
    first.show();
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));
    AppSettings::instance()->setShortcut("workspace_overview", QKeySequence("Ctrl+Shift+U"));
    for (auto *window : {&first, &second}) {
        window->activateWindow();
        currentTerminal(*window)->setFocus();
        QTRY_VERIFY(currentTerminal(*window)->hasFocus());
        QTest::keyClick(currentTerminal(*window), Qt::Key_U, Qt::ControlModifier | Qt::ShiftModifier);
        auto *overview = window->findChild<QWidget *>(QStringLiteral("workspaceOverview"));
        QVERIFY(overview && overview->isVisible());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        QTRY_VERIFY(!overview->isVisible());
    }
}

void TestMainWindow::testOverviewHidesVerticalSidebar_data() {
    QTest::addColumn<int>("windowWidth");
    QTest::newRow("normal") << 960;
    QTest::newRow("narrow") << 480;
}

void TestMainWindow::testOverviewHidesVerticalSidebar() {
    QFETCH(int, windowWidth);
    AppSettings::instance()->setVerticalTabsEnabled(true);
    MainWindow window;
    window.resize(windowWidth, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *verticalSidebar = sidebar(window);
    auto *splitter = window.findChild<QSplitter *>("verticalTabsSplitter");
    auto *term = currentTerminal(window);
    QVERIFY(verticalSidebar && splitter && term);
    QVERIFY(verticalSidebar->isVisible());
    QTest::qWait(100);
    const auto splitterSizes = splitter->sizes();
    const QSize terminalSize = term->size();
    const QSize gridSize(term->terminalColumns(), term->terminalRows());
    auto *overview = openOverview(window);
    QVERIFY(overview && overview->isVisible());
    QTest::qWait(650);
    QVERIFY2(!verticalSidebar->isVisible(), "vertical navigation must be hidden during overview");
    QCOMPARE(overview->geometry(), overview->parentWidget()->rect());
    QCOMPARE(term->size(), terminalSize);
    QCOMPARE(QSize(term->terminalColumns(), term->terminalRows()), gridSize);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
    QTRY_VERIFY(verticalSidebar->isVisible());
    QCOMPARE(splitter->sizes(), splitterSizes);
    QCOMPARE(term->size(), terminalSize);
    QTRY_VERIFY(term->hasFocus());
    QVERIFY(AppSettings::instance()->verticalTabsEnabled());
}

void TestMainWindow::testOverviewHorizontalTabClickMatchesCard_data() {
    QTest::addColumn<bool>("clickCurrent");
    QTest::addColumn<bool>("reorder");
    QTest::newRow("different-tab") << false << false;
    QTest::newRow("current-tab") << true << false;
    QTest::newRow("reordered-tab") << false << true;
}

void TestMainWindow::testOverviewHorizontalTabClickMatchesCard() {
    QFETCH(bool, clickCurrent);
    QFETCH(bool, reorder);
    AppSettings::instance()->setVerticalTabsEnabled(false);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    first->splitCurrent(Qt::Horizontal);
    auto *firstTerm = first->currentTerminal();
    QVERIFY(window.controlNewTab());
    auto *second = currentPane(window);
    auto *secondTerm = second->currentTerminal();
    auto *overview = openOverview(window);
    QVERIFY(overview);
    auto *tabs = tabBar(window);
    if (reorder) {
        tabs->moveTab(0, 1);
        QVERIFY(overview->isVisible());
    }
    const int targetIndex = clickCurrent ? tabs->currentIndex() : (reorder ? 1 : 0);
    auto *innerTabs = tabs->findChild<QTabBar *>();
    QVERIFY(innerTabs);
    QSignalSpy clicks(tabs, &DTabBar::tabBarClicked);
    QTest::mouseClick(innerTabs, Qt::LeftButton, Qt::NoModifier, innerTabs->tabRect(targetIndex).center());
    QCOMPARE(clicks.count(), 1);
    QTRY_VERIFY(!overview->isVisible());
    QCOMPARE(currentPane(window), clickCurrent ? second : first);
    QCOMPARE(currentTerminal(window), clickCurrent ? secondTerm : firstTerm);
    QTRY_VERIFY(currentTerminal(window)->hasFocus());
    QVERIFY(!window.findChild<QAction *>("workspaceOverviewAction")->isChecked());
}

void TestMainWindow::testOverviewScrollAreaEscape() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *overview = openOverview(window);
    QVERIFY(overview);
    auto *area = overview->findChild<QScrollArea *>();
    QVERIFY(area);
    area->setFocus();
    QTRY_VERIFY(area->hasFocus());
    QTest::keyClick(area, Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
    QTRY_VERIFY(currentTerminal(window)->hasFocus());
}

void TestMainWindow::testOverviewCloseConfirmationUsesStableId() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QPointer<TermPane> first = currentPane(window);
    QTRY_VERIFY(!first->currentTerminal()->hasRunningProcess());
    first->executeCommand("sleep 30");
    QTRY_VERIFY(first->currentTerminal()->visibleText().contains("sleep 30"));
    QTest::qWait(150);
    QTRY_VERIFY(first->runningTerminalCount() > 0);
    QVERIFY(window.controlNewTab());
    auto *second = currentPane(window);
    auto *overview = openOverview(window);
    QVERIFY(overview);
    auto *close = overviewCards(overview).first()->findChild<QAbstractButton *>("workspaceOverviewCloseTab");
    QVERIFY(close);
    QTest::mouseClick(close, Qt::LeftButton);
    auto *dialog = window.findChild<DDialog *>();
    QVERIFY(dialog);
    tabBar(window)->moveTab(0, 1);
    QTest::mouseClick(dialog->getButton(1), Qt::LeftButton);
    QTRY_COMPARE(tabBar(window)->count(), 1);
    QTRY_VERIFY(first.isNull());
    QCOMPARE(currentPane(window), second);
    window.activateWindow();
    QTRY_VERIFY(overview->isAncestorOf(QApplication::focusWidget()));
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QTRY_VERIFY(!overview->isVisible());
    QTRY_VERIFY(currentTerminal(window)->hasFocus());
}

void TestMainWindow::testOverviewAnimatesEnterAndExit_data() {
    QTest::addColumn<bool>("vertical");
    QTest::newRow("horizontal") << false;
    QTest::newRow("vertical") << true;
}

void TestMainWindow::testOverviewAnimatesEnterAndExit() {
    QFETCH(bool, vertical);
    if (!DGuiApplicationHelper::isSpecialEffectsEnvironment())
        QSKIP("special effects are disabled");
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.controlNewTab());
    auto *term = currentTerminal(window);
    const QString outputDir = qEnvironmentVariable("OVERVIEW_QA_DIR");
    const auto saveFrame = [&](const QString &name) {
        if (!outputDir.isEmpty()) {
            QVERIFY(QDir().mkpath(outputDir));
            QVERIFY(window.grab().save(outputDir + "/transition-" + QTest::currentDataTag() + "-" + name + ".png"));
        }
    };

    auto *overview = openOverview(window);
    QVERIFY(overview && overview->isVisible());
    QVERIFY(overview->isAncestorOf(QApplication::focusWidget()));
    auto *transition = window.findChild<OverviewTransition *>(QStringLiteral("workspaceOverviewTransition"));
    QVERIFY(transition && transition->isVisible());
    QVERIFY(transition->testAttribute(Qt::WA_TransparentForMouseEvents));
    QTRY_VERIFY(transition->progress() > 0.2 && transition->progress() < 0.8);
    saveFrame("enter");
    QTRY_VERIFY(!transition->isVisible());

    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QVERIFY(!overview->isVisible());
    QVERIFY(transition->isVisible());
    QTRY_VERIFY(term->hasFocus());
    QTRY_VERIFY(transition->progress() > 0.2 && transition->progress() < 0.8);
    saveFrame("exit");
    QTRY_VERIFY(!transition->isVisible());

    openOverview(window);
    QVERIFY(transition->isVisible());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    QVERIFY(!overview->isVisible());
    QTRY_VERIFY(!transition->isVisible());
    QVERIFY(term->hasFocus());
}

void TestMainWindow::testOverviewPreviewsAndLayout_data() {
    QTest::addColumn<bool>("dark");
    QTest::addColumn<int>("windowWidth");
    QTest::addColumn<bool>("vertical");
    QTest::newRow("light") << false << 960 << false;
    QTest::newRow("dark") << true << 960 << false;
    QTest::newRow("narrow") << false << 480 << false;
    QTest::newRow("vertical") << true << 960 << true;
}

void TestMainWindow::testOverviewPreviewsAndLayout() {
    QFETCH(bool, dark);
    QFETCH(int, windowWidth);
    QFETCH(bool, vertical);
    QTranslator qaTranslator;
    const QString qaLanguage = qEnvironmentVariable("OVERVIEW_QA_LANGUAGE");
    if (!qaLanguage.isEmpty()) {
        QVERIFY(qaTranslator.load(QCoreApplication::applicationDirPath()
                                  + QStringLiteral("/../deepin-terminal-ghostty_%1.qm").arg(qaLanguage)));
        QVERIFY(qApp->installTranslator(&qaTranslator));
    }
    const auto removeTranslator = qScopeGuard([&qaTranslator]() { qApp->removeTranslator(&qaTranslator); });
    AppSettings::instance()->setColorScheme(dark ? QStringLiteral("dark") : QStringLiteral("light"));
    AppSettings::instance()->setVerticalTabsEnabled(vertical);
    MainWindow window;
    window.resize(windowWidth, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *first = currentPane(window);
    first->splitCurrent(Qt::Horizontal);
    QTest::qWait(150);
    const auto splitTerminals = first->findChildren<TerminalWidget *>();
    QCOMPARE(splitTerminals.size(), 2);
    for (int i = 0; i < splitTerminals.size(); ++i) {
        const QByteArray output =
            i == 0 ? "\033[2J\033[H\033[41m BUILD PREVIEW \033[K\r\n" : "\033[2J\033[H\033[42m LOG PREVIEW \033[K\r\n";
        QVERIFY(QMetaObject::invokeMethod(ptySession(splitTerminals[i]), "dataReceived", Qt::DirectConnection,
                                          Q_ARG(QByteArray, output)));
    }
    QTRY_VERIFY(splitTerminals.first()->visibleText().contains("PREVIEW"));
    first->setCustomTitle("Build and logs");
    QVERIFY(window.controlNewTab());
    QTest::qWait(100);
    currentPane(window)->setCustomTitle("Server");
    const QSize sourceSize = first->size();
    const auto preview = first->renderPreview(sourceSize.scaled(QSize(640, 400), Qt::KeepAspectRatio)).toImage();
    QVERIFY(!preview.isNull());
    bool hasRed = false;
    bool hasGreen = false;
    for (int y = 0; y < preview.height(); ++y) {
        for (int x = 0; x < preview.width(); ++x) {
            const QColor color = preview.pixelColor(x, y);
            hasRed |= color.red() > color.green() * 1.5 && color.red() > color.blue() * 1.5;
            hasGreen |= color.green() > color.red() * 1.5 && color.green() > color.blue() * 1.5;
        }
    }
    QVERIFY2(hasRed && hasGreen, "hidden split preview must contain output from both terminals");
    auto *overview = openOverview(window);
    QVERIFY(overview);
    if (vertical)
        QVERIFY(!sidebar(window)->isVisible());
    QTest::qWait(100);
    const auto cards = overviewCards(overview);
    QCOMPARE(cards.size(), 2);
    QCOMPARE(overview->palette().color(QPalette::Window),
             DGuiApplicationHelper::instance()->applicationPalette().color(QPalette::Window));
    QCOMPARE(currentTerminal(window)->debugAppliedIsDark(), dark);
    cards.first()->setFocus();
    QTest::qWait(650);
    QVERIFY(cards.first()->hasFocus());
    auto *area = overview->findChild<QScrollArea *>();
    QVERIFY(area);
    QCOMPARE(area->horizontalScrollBar()->maximum(), 0);
    for (auto *card : cards)
        QVERIFY(card->width() <= area->viewport()->width());
    if (windowWidth < 600)
        QVERIFY(cards.first()->mapTo(overview, QPoint()).y() < cards.last()->mapTo(overview, QPoint()).y());
    const QString outputDir = qEnvironmentVariable("OVERVIEW_QA_DIR");
    if (!outputDir.isEmpty()) {
        QVERIFY(QDir().mkpath(outputDir));
        QVERIFY(window.grab().save(outputDir + "/overview-" + QTest::currentDataTag() + ".png"));
        QVERIFY(preview.save(outputDir + "/split-preview-" + QTest::currentDataTag() + ".png"));
    }
}

void TestMainWindow::testVerticalSidebarShowsTabsAndPanes() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QVERIFY(verticalSidebar->isVisible());

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    QTRY_VERIFY(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalTabButton")).size() >= 2);
    QTRY_VERIFY(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size() >= 2);
}

void TestMainWindow::testActivePaneTitleUpdatesTabAndWindowTitles() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    const auto infos = pane->paneInfos();
    QVERIFY(infos.size() >= 2);
    QVERIFY(pane->focusPane(infos.last().id));
    pane->setCustomTitle(QStringLiteral("Logs"));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("Logs"));
    QTRY_COMPARE(window.windowTitle(), QStringLiteral("Logs"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    bool hasLogsPane = false;
    for (auto *button : verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton"))) {
        if (button->text() == QStringLiteral("Logs") && button->property("active").toBool()) {
            hasLogsPane = true;
            break;
        }
    }
    QVERIFY(hasLogsPane);
}

void TestMainWindow::testSidebarExpansionSurvivesModeSwitch() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    QTRY_VERIFY(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size() >= 2);

    auto *expandButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"));
    QVERIFY(expandButton);
    QTest::mouseClick(expandButton, Qt::LeftButton);
    QTRY_COMPARE(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size(), 0);

    auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(verticalAction);
    verticalAction->setChecked(false);
    verticalAction->setChecked(true);

    verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size(), 0);
}

void TestMainWindow::testUnusedTitlebarWidgetDoesNotCoverTitlebar() {
    // The titlebar widget of the other tab mode is not in the titlebar
    // layout. Shown anyway, it would float unseen over the top-left corner
    // and take the clicks meant for the titlebar.
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tb = titlebar(window);
    auto *tabTitlebar = window.findChild<QWidget *>(QStringLiteral("tabTitlebarWidget"));
    auto *compactTitlebar = window.findChild<QWidget *>(QStringLiteral("compactTitlebarWidget"));
    QVERIFY(tb);
    QVERIFY(tabTitlebar);
    QVERIFY(compactTitlebar);

    QVERIFY(compactTitlebar->isVisible());
    QVERIFY(!tabTitlebar->isVisible());
    QVERIFY(QApplication::widgetAt(tb->mapToGlobal(QPoint(40, 10))) != tabTitlebar);

    auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(verticalAction);
    verticalAction->setChecked(false);
    QTRY_VERIFY(tabTitlebar->isVisible());
    QVERIFY(!compactTitlebar->isVisible());
    QVERIFY(QApplication::widgetAt(tb->mapToGlobal(QPoint(60, 10))) != compactTitlebar);

    verticalAction->setChecked(true);
    QTRY_VERIFY(compactTitlebar->isVisible());
    QVERIFY(!tabTitlebar->isVisible());
}

void TestMainWindow::testVerticalSidebarBadgeTintFollowsCurrentTab() {
    VerticalTabSidebar verticalSidebar;

    VerticalTabSidebar::TabItem first;
    first.id = 1;
    first.title = QStringLiteral("One");
    first.isCurrent = true;
    VerticalTabSidebar::TabItem second;
    second.id = 2;
    second.title = QStringLiteral("Two");

    verticalSidebar.setItems({first, second});
    verticalSidebar.resize(240, 300);
    verticalSidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&verticalSidebar));

    QWidget *firstSection = verticalTabSection(&verticalSidebar, 1);
    QWidget *secondSection = verticalTabSection(&verticalSidebar, 2);
    QVERIFY(firstSection);
    QVERIFY(secondSection);

    // The ring of the current tab is tinted. Its style rule depends on the
    // tab, so the tint has to move with the current tab instead of staying
    // on the tab that lost it.
    const QColor plainTint = badgeTint(secondSection);
    QVERIFY(badgeTint(firstSection) != plainTint);

    // Checked without processing events: a pending font or palette change
    // makes the sidebar apply its stylesheet again, which hides a stale rule.
    first.isCurrent = false;
    second.isCurrent = true;
    verticalSidebar.setItems({first, second});
    QCOMPARE(badgeTint(firstSection), plainTint);
    QVERIFY(badgeTint(secondSection) != plainTint);
}

void TestMainWindow::testSidebarToggleFollowsDtkTitlebarDesign() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tb = titlebar(window);
    QVERIFY(tb);
    auto *toggle = sidebarToggle(window);
    QVERIFY(toggle);

    // Like the DTK titlebar sidebar button: a flat checkable icon button
    // that sits right after the application icon and is checked while the
    // sidebar is expanded.
    QVERIFY(toggle->isVisible());
    QVERIFY(toggle->isFlat());
    QVERIFY(toggle->isCheckable());
    QVERIFY(toggle->isChecked());
    QVERIFY(!toggle->dciIcon().isNull());
    QCOMPARE(accessibleText(toggle, QAccessible::Name), QStringLiteral("Toggle sidebar"));
    // Nothing is stacked on top of the toggle.
    QCOMPARE(QApplication::widgetAt(toggle->mapToGlobal(toggle->rect().center())), toggle);

    // The toggle sits right after the application icon. The icon is hidden
    // in embed mode, which is what the offscreen platform gets.
    QWidget *appIcon = nullptr;
    for (auto *child : tb->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (accessibleText(child, QAccessible::Name) == QStringLiteral("DTitlebarIconLabel"))
            appIcon = child;
    }
    QVERIFY(appIcon);
    const int iconRight = appIcon->isVisible() ? appIcon->mapTo(tb, QPoint(0, 0)).x() + appIcon->width() : 0;
    QVERIFY(toggle->mapTo(tb, QPoint(0, 0)).x() >= iconRight);
    const QRect toggleRect(toggle->mapTo(tb, QPoint(0, 0)), toggle->size());
    QVERIFY2(tb->rect().contains(toggleRect), qPrintable(QString::fromUtf8("%1x%2 at %3,%4 in %5x%6")
                                                             .arg(toggleRect.width())
                                                             .arg(toggleRect.height())
                                                             .arg(toggleRect.x())
                                                             .arg(toggleRect.y())
                                                             .arg(tb->width())
                                                             .arg(tb->height())));

    // DTK would paint a checked flat icon button in the highlighted-text
    // color, which vanishes on the titlebar. The glyph must stay readable
    // whether the sidebar is expanded or collapsed.
    QTRY_VERIFY(glyphContrast(toggle) > 64);

    // The sidebar only exists in vertical mode, so the toggle follows it.
    auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(verticalAction);
    verticalAction->setChecked(false);
    QTRY_VERIFY(!toggle->isVisible());
    verticalAction->setChecked(true);
    QTRY_VERIFY(toggle->isVisible());

    QTest::mouseClick(toggle, Qt::LeftButton);
    QVERIFY(!toggle->isChecked());
    // The tab list switches to tiles halfway through the fold, once faded out.
    QTRY_VERIFY(sidebar(window)->isCollapsed());
    QTRY_VERIFY(glyphContrast(toggle) > 64);

    QTest::mouseClick(toggle, Qt::LeftButton);
    QVERIFY(toggle->isChecked());
    QTRY_VERIFY(!sidebar(window)->isCollapsed());
    QTRY_VERIFY(glyphContrast(toggle) > 64);
}

void TestMainWindow::testSidebarCollapseShrinksToIconRailAndRestoresWidth() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(960, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    auto *splitter = window.findChild<QSplitter *>(QStringLiteral("verticalTabsSplitter"));
    QVERIFY(splitter);
    auto *toggle = sidebarToggle(window);
    QVERIFY(toggle);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabBar(window), 2));
    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);
    QTRY_VERIFY(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size() >= 2);

    // The user widens the sidebar with the splitter handle.
    splitter->setSizes({260, splitter->width() - 260});
    QTRY_COMPARE(verticalSidebar->width(), 260);

    QTest::mouseClick(toggle, Qt::LeftButton);
    QTRY_VERIFY(verticalSidebar->isCollapsed());
    QCOMPARE(verticalSidebar->collapsedWidth(), 56);
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
    // The width reaches the rail just before the fold has finished.
    QTRY_VERIFY(sidebarFoldFinished(window));
    QCOMPARE(verticalSidebar->minimumWidth(), verticalSidebar->collapsedWidth());
    QCOMPARE(verticalSidebar->maximumWidth(), verticalSidebar->collapsedWidth());
    // The splitter gives the sidebar the width of a tile and nothing more:
    // the scroll area inside asks for extra room for scroll bars it never
    // shows there, which would leave an empty strip before the terminals.
    QCOMPARE(verticalSidebar->minimumSizeHint().width(), verticalSidebar->collapsedWidth());
    QTRY_COMPARE(splitter->sizes().constFirst(), verticalSidebar->collapsedWidth());
    auto *stack = window.findChild<QStackedWidget *>();
    QVERIFY(stack);
    QTRY_COMPARE(stack->mapTo(splitter, QPoint(0, 0)).x(), splitter->handleWidth() + verticalSidebar->width());

    // Only the tab icons remain: no titles, close buttons or pane rows.
    const auto sections = verticalSidebar->findChildren<QWidget *>(QStringLiteral("verticalTabSection"));
    QVERIFY(sections.size() >= 2);
    QCoreApplication::processEvents();
    for (auto *section : sections) {
        auto *badge = section->findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
        auto *button = section->findChild<QAbstractButton *>(QStringLiteral("verticalTabButton"));
        auto *closeButton = section->findChild<QAbstractButton *>(QStringLiteral("verticalTabCloseButton"));
        auto *expandButton = section->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"));
        QVERIFY(badge && button && closeButton && expandButton);
        QVERIFY(badge->isVisible());
        QVERIFY(button->isVisible());
        QVERIFY(!closeButton->isVisible());
        QVERIFY(!expandButton->isVisible());
        QCOMPARE(button->text(), QString());
        QVERIFY(!button->toolTip().isEmpty());
        QCOMPARE(button->accessibleName(), QStringLiteral("Terminal tab: ") + button->toolTip());

        // The icon stays fully inside its tile.
        const QRect badgeRect(badge->mapTo(section, QPoint(0, 0)), badge->size());
        QVERIFY(section->rect().contains(badgeRect));
    }
    QTRY_COMPARE(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size(), 0);

    // The rail keeps its width when the window or the splitter changes.
    window.resize(700, 500);
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
    // ...and when the splitter handle is dragged.
    auto *handle = splitter->handle(1);
    QVERIFY(handle);
    const QPoint dragTarget = handle->mapFromGlobal(handle->mapToGlobal(handle->rect().center()) + QPoint(150, 0));
    QTest::mousePress(handle, Qt::LeftButton, Qt::NoModifier, handle->rect().center());
    QTest::mouseMove(handle, dragTarget);
    QTest::mouseRelease(handle, Qt::LeftButton, Qt::NoModifier, dragTarget);
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
    QTRY_COMPARE(splitter->sizes().constFirst(), verticalSidebar->collapsedWidth());
    QTRY_COMPARE(stack->mapTo(splitter, QPoint(0, 0)).x(), splitter->handleWidth() + verticalSidebar->width());

    const QString outputDir = qEnvironmentVariable("SIDEBAR_QA_DIR");
    if (!outputDir.isEmpty()) {
        QVERIFY(QDir().mkpath(outputDir));
        QVERIFY(window.grab().save(outputDir + "/window-collapsed.png"));
        QVERIFY(verticalSidebar->grab().save(outputDir + "/sidebar-collapsed.png"));
        QVERIFY(toggle->grab().save(outputDir + "/sidebar-toggle-unchecked.png"));
    }

    // Expanding hands back the width the sidebar had before.
    QTest::mouseClick(toggle, Qt::LeftButton);
    QTRY_VERIFY(!verticalSidebar->isCollapsed());
    QTRY_COMPARE(verticalSidebar->width(), 260);
    QTRY_VERIFY(sidebarFoldFinished(window));
    QCOMPARE(verticalSidebar->minimumWidth(), 150);
    QTRY_VERIFY(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size() >= 2);
    QTRY_VERIFY([&]() {
        for (auto *button : verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalTabButton"))) {
            if (button->text().isEmpty() || !button->toolTip().isEmpty())
                return false;
        }
        return true;
    }());
    QTRY_VERIFY([&]() {
        for (auto *button :
             verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalTabCloseButton"))) {
            if (button->isVisible())
                return true;
        }
        return false;
    }());

    if (!outputDir.isEmpty()) {
        // Let the button's state transition animation finish before capturing.
        QTest::qWait(500);
        QVERIFY(window.grab().save(outputDir + "/window-expanded.png"));
        QVERIFY(verticalSidebar->grab().save(outputDir + "/sidebar-expanded.png"));
        QVERIFY(toggle->grab().save(outputDir + "/sidebar-toggle-checked.png"));
    }
}

void TestMainWindow::testSidebarFoldsWithTheMotionOfTheRemotePanel() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(960, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    auto *splitter = window.findChild<QSplitter *>(QStringLiteral("verticalTabsSplitter"));
    QVERIFY(splitter);
    auto *stack = window.findChild<QStackedWidget *>();
    QVERIFY(stack);
    auto *toggle = sidebarToggle(window);
    QVERIFY(toggle);
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabBar(window), 2));

    splitter->setSizes({260, splitter->width() - 260});
    QTRY_COMPARE(verticalSidebar->width(), 260);
    const int expandedWidth = 260;
    const int railWidth = verticalSidebar->collapsedWidth();

    // The reference: how the remote management panel slides in.
    auto *remoteAction = window.findChild<QAction *>(QStringLiteral("remoteManagementAction"));
    QVERIFY(remoteAction);
    remoteAction->trigger();
    auto *remotePanel = window.findChild<RemoteManagementPanel *>();
    QVERIFY(remotePanel);
    auto *remoteMotion = remotePanel->findChild<QVariantAnimation *>();
    QVERIFY(remoteMotion);
    const QEasingCurve remoteCurve = remoteMotion->easingCurve();
    const int remoteDuration = remoteMotion->duration();
    remotePanel->hidePanel();
    QTRY_VERIFY(!remotePanel->isVisible());

    // Folded: stepped through in time order, the width follows the curve of
    // the panel and the terminals take back exactly what the sidebar gives
    // up. The list fades out in its old shape and is switched only once it
    // is invisible.
    QPointer<QVariantAnimation> fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    QCOMPARE(fold->duration(), remoteDuration);
    QCOMPARE(fold->easingCurve().type(), remoteCurve.type());

    const qreal switchShare = 0.5;
    for (const int ms : {remoteDuration / 5, remoteDuration / 2, 4 * remoteDuration / 5}) {
        fold->setCurrentTime(ms);
        const qreal progress = remoteCurve.valueForProgress(qreal(ms) / remoteDuration);
        QCOMPARE(verticalSidebar->width(), qRound(expandedWidth + progress * (railWidth - expandedWidth)));
        QCOMPARE(splitter->sizes().constFirst(), verticalSidebar->width());
        QCOMPARE(stack->mapTo(splitter, QPoint(0, 0)).x(), splitter->handleWidth() + verticalSidebar->width());

        const bool tiles = progress >= switchShare;
        QCOMPARE(verticalSidebar->isCollapsed(), tiles);
        const qreal expectedOpacity =
            tiles ? (progress - switchShare) / (1.0 - switchShare) : 1.0 - progress / switchShare;
        QVERIFY(qAbs(verticalSidebar->transitionOpacity() - expectedOpacity) < 0.001);

        // Halfway through its time, the fold has already covered three
        // quarters of the way, which is what sets the curve apart from a
        // linear one.
        if (ms == remoteDuration / 2)
            QCOMPARE(verticalSidebar->width(), expandedWidth - 3 * (expandedWidth - railWidth) / 4);
    }

    fold->resume();
    QTRY_COMPARE(verticalSidebar->width(), railWidth);
    QTRY_VERIFY(fold.isNull());
    QCOMPARE(verticalSidebar->minimumWidth(), railWidth);
    QCOMPARE(verticalSidebar->maximumWidth(), railWidth);
    QCOMPARE(splitter->sizes().constFirst(), railWidth);
    // Fading leaves nothing behind.
    QCOMPARE(verticalSidebar->transitionOpacity(), 1.0);
    auto *tabList = verticalSidebar->findChild<QScrollArea *>(QStringLiteral("verticalTabSidebarScrollArea"));
    QVERIFY(tabList && !tabList->graphicsEffect());

    // Unfolded the same way, back to the width the sidebar had before.
    fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    fold->setCurrentTime(remoteDuration / 2);
    QVERIFY(!verticalSidebar->isCollapsed());
    QCOMPARE(verticalSidebar->width(), railWidth + 3 * (expandedWidth - railWidth) / 4);
    fold->resume();
    QTRY_COMPARE(verticalSidebar->width(), expandedWidth);
    QTRY_VERIFY(fold.isNull());
    QCOMPARE(verticalSidebar->minimumWidth(), 150);
    QCOMPARE(verticalSidebar->transitionOpacity(), 1.0);

    // Toggled back halfway through a fold, the sidebar still returns to the
    // width it had before the fold, not to the half-folded width.
    fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    fold->setCurrentTime(remoteDuration / 2);
    QVERIFY(verticalSidebar->isCollapsed());
    fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    fold->resume();
    QTRY_COMPARE(verticalSidebar->width(), expandedWidth);
    QTRY_VERIFY(fold.isNull());
    QCOMPARE(verticalSidebar->transitionOpacity(), 1.0);

    // Toggled back before the list had faded out, the list comes straight
    // back instead of being faded in from nothing.
    fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    fold->setCurrentTime(remoteDuration / 10);
    QVERIFY(!verticalSidebar->isCollapsed());
    const qreal faded = verticalSidebar->transitionOpacity();
    QVERIFY(faded > 0.0 && faded < 1.0);
    fold = startPausedFold(toggle, window);
    QVERIFY(fold);
    fold->setCurrentTime(remoteDuration / 10);
    QVERIFY(!verticalSidebar->isCollapsed());
    QVERIFY(verticalSidebar->transitionOpacity() > faded);
    fold->resume();
    QTRY_COMPARE(verticalSidebar->width(), expandedWidth);
    QTRY_VERIFY(fold.isNull());
    QCOMPARE(verticalSidebar->transitionOpacity(), 1.0);
}

void TestMainWindow::testSidebarCollapsedTileKeepsStatusAndActivatesTab() {
    VerticalTabSidebar verticalSidebar;

    VerticalTabSidebar::TabItem build;
    build.id = 1;
    build.title = QStringLiteral("build");
    TermPane::PaneInfo buildPane;
    buildPane.id = QUuid::createUuid();
    buildPane.title = QStringLiteral("build");
    buildPane.iconName = QStringLiteral("vim");
    buildPane.isActive = true;
    buildPane.commandState = TerminalWidget::CommandState::Failed;
    build.panes.append(buildPane);
    build.hasPendingCommandResult = true;

    VerticalTabSidebar::TabItem shell;
    shell.id = 2;
    shell.title = QStringLiteral("shell");
    shell.isCurrent = true;
    TermPane::PaneInfo shellPane;
    shellPane.id = QUuid::createUuid();
    shellPane.title = QStringLiteral("shell");
    shellPane.isActive = true;
    shell.panes.append(shellPane);

    // A multi-pane tab has no icon of its own; collapsed it shows its active
    // pane's icon and status, like the title already follows that pane.
    VerticalTabSidebar::TabItem split;
    split.id = 3;
    split.title = QStringLiteral("editor");
    TermPane::PaneInfo editorPane;
    editorPane.id = QUuid::createUuid();
    editorPane.title = QStringLiteral("editor");
    editorPane.iconName = QStringLiteral("vim");
    editorPane.isActive = true;
    editorPane.commandState = TerminalWidget::CommandState::Succeeded;
    split.panes.append(editorPane);
    TermPane::PaneInfo logPane;
    logPane.id = QUuid::createUuid();
    logPane.title = QStringLiteral("logs");
    split.panes.append(logPane);
    split.hasPendingCommandResult = true;

    verticalSidebar.setItems({build, shell, split});
    verticalSidebar.resize(verticalSidebar.collapsedWidth(), 300);
    verticalSidebar.setCollapsed(true);
    verticalSidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&verticalSidebar));
    QCoreApplication::processEvents();

    // A background tab keeps its command status on the icon.
    QWidget *tile = verticalTabSection(&verticalSidebar, 1);
    QVERIFY(tile);
    auto *badge = tile->findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
    auto *dot = tile->findChild<QLabel *>(QStringLiteral("commandStatusDot"));
    auto *button = tile->findChild<QAbstractButton *>(QStringLiteral("verticalTabButton"));
    QVERIFY(badge && dot && button);
    QVERIFY(badge->isVisible());
    QVERIFY(dot->isVisible());
    QCOMPARE(dot->parentWidget(), badge);
    QCOMPARE(button->toolTip(), QStringLiteral("build"));
    const QRect badgeRect(badge->mapTo(tile, QPoint(0, 0)), badge->size());
    const QRect dotRect(dot->mapTo(tile, QPoint(0, 0)), dot->size());
    QVERIFY(tile->rect().contains(badgeRect));
    QVERIFY(tile->rect().contains(dotRect));
    QVERIFY(dotRect.right() > badgeRect.right());
    QVERIFY(dotRect.bottom() > badgeRect.bottom());

    // The current tab never shows a status dot, but still shows its icon.
    QWidget *currentTile = verticalTabSection(&verticalSidebar, 2);
    QVERIFY(currentTile);
    QVERIFY(currentTile->findChild<QLabel *>(QStringLiteral("verticalTabBadge"))->isVisible());
    QVERIFY(!currentTile->findChild<QLabel *>(QStringLiteral("commandStatusDot"))->isVisible());

    QWidget *splitTile = verticalTabSection(&verticalSidebar, 3);
    QVERIFY(splitTile);
    QCOMPARE(accessibleText(splitTile->findChild<QLabel *>(QStringLiteral("verticalTabBadge")), QAccessible::Name),
             QStringLiteral("Process badge: vim"));
    QVERIFY(splitTile->findChild<QLabel *>(QStringLiteral("commandStatusDot"))->isVisible());

    // The ring of the current tab is tinted. Its style rule depends on the
    // tab, so the tint has to move with the current tab instead of staying
    // on the tab that lost it.
    auto setCurrent = [&](VerticalTabSidebar::TabItem *current) {
        build.isCurrent = current == &build;
        shell.isCurrent = current == &shell;
        split.isCurrent = current == &split;
        verticalSidebar.setItems({build, shell, split});
        QCoreApplication::processEvents();
    };
    const QColor plainTint = badgeTint(tile);
    QCOMPARE(badgeTint(splitTile), plainTint);
    QVERIFY(badgeTint(currentTile) != plainTint);

    setCurrent(&build);
    QVERIFY(badgeTint(tile) != plainTint);
    QCOMPARE(badgeTint(currentTile), plainTint);
    QCOMPARE(badgeTint(splitTile), plainTint);
    setCurrent(&shell);
    QCOMPARE(badgeTint(tile), plainTint);
    QVERIFY(badgeTint(currentTile) != plainTint);

    // Clicking the icon is a click on the tab.
    QSignalSpy activationSpy(&verticalSidebar, &VerticalTabSidebar::tabActivated);
    QVERIFY(activationSpy.isValid());
    QTest::mouseClick(badge, Qt::LeftButton, Qt::NoModifier, badge->rect().center());
    QCOMPARE(activationSpy.count(), 1);
    QCOMPARE(activationSpy.first().first().toInt(), 1);

    // Expanding moves the icon and the dot back into the header row.
    verticalSidebar.resize(240, 300);
    verticalSidebar.setCollapsed(false);
    QCoreApplication::processEvents();
    auto *header = tile->findChild<QWidget *>(QStringLiteral("verticalTabHeader"));
    QVERIFY(header);
    QCOMPARE(badge->parentWidget(), header);
    QCOMPARE(dot->parentWidget(), header);
    QVERIFY(badge->isVisible());
    QVERIFY(dot->isVisible());
    QVERIFY(button->toolTip().isEmpty());
    QTRY_VERIFY(!button->text().isEmpty());

    // Expanded, the multi-pane tab goes back to pane rows instead of an icon.
    QTRY_VERIFY(verticalSidebar.findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size() >= 2);
    QVERIFY(!splitTile->findChild<QLabel *>(QStringLiteral("verticalTabBadge"))->isVisible());
    QVERIFY(!splitTile->findChild<QLabel *>(QStringLiteral("commandStatusDot"))->isVisible());
    QVERIFY(splitTile->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"))->isVisible());
}

void TestMainWindow::testSidebarCollapsedTabsStillDragToReorder() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(700, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Two"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 2);
    QTest::mouseClick(sidebarToggle(window), Qt::LeftButton);
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());

    // Dragging the second icon tile onto the upper half of the first one
    // moves the tab, exactly like dragging a title row.
    const int firstTabId = verticalSidebar->items().at(0).id;
    const int secondTabId = verticalSidebar->items().at(1).id;
    QWidget *firstSection = verticalTabSection(verticalSidebar, firstTabId);
    QWidget *secondSection = verticalTabSection(verticalSidebar, secondTabId);
    QVERIFY(firstSection);
    QVERIFY(secondSection);

    // Drop on the upper half of the first tile, and release where the mouse
    // is: the reflow animation moves the tiles under the cursor afterwards.
    const QPoint dropTarget = secondSection->mapToGlobal(secondSection->mapFrom(
        verticalSidebar, firstSection->geometry().topLeft() + QPoint(firstSection->width() / 2, 8)));

    QTest::mousePress(secondSection, Qt::LeftButton, Qt::NoModifier, secondSection->rect().center());
    QTest::mouseMove(secondSection, secondSection->mapFromGlobal(dropTarget));
    QVERIFY(verticalSidebar->isTabDragActive());
    // Until the drop, only the sidebar previews the new order.
    QTRY_COMPARE(verticalSidebar->items().at(0).title, QStringLiteral("Two"));
    QTRY_COMPARE(verticalSidebar->items().at(1).title, tabs->tabText(0));

    verticalSidebar->finishTabDrag(secondTabId, dropTarget);
    QTRY_VERIFY(!verticalSidebar->isTabDragActive());
    QTRY_COMPARE(tabs->tabText(0), QStringLiteral("Two"));
    QTRY_COMPARE(verticalSidebar->items().at(1).title, tabs->tabText(1));
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
}

void TestMainWindow::testSidebarCollapsedStateSurvivesModeSwitchAndRestart() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QTest::mouseClick(sidebarToggle(window), Qt::LeftButton);
        auto *verticalSidebar = sidebar(window);
        QVERIFY(verticalSidebar);
        QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());

        // Leaving and re-entering vertical mode keeps the sidebar collapsed.
        auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
        QVERIFY(verticalAction);
        verticalAction->setChecked(false);
        QTRY_VERIFY(!verticalSidebar->isVisible());
        verticalAction->setChecked(true);
        QTRY_VERIFY(verticalSidebar->isVisible());
        QVERIFY(verticalSidebar->isCollapsed());
        QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
        QVERIFY(!sidebarToggle(window)->isChecked());
    }

    // So does opening a new window.
    QVERIFY(AppSettings::instance()->sidebarCollapsed());
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalSidebar = sidebar(window);
    QTRY_VERIFY(verticalSidebar && verticalSidebar->isVisible());
    QVERIFY(verticalSidebar->isCollapsed());
    QTRY_COMPARE(verticalSidebar->width(), verticalSidebar->collapsedWidth());
    QVERIFY(!sidebarToggle(window)->isChecked());
}

void TestMainWindow::testHorizontalTitlebarTabsSurviveModeSwitch() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(verticalAction);

    auto *tb = titlebar(window);
    QVERIFY(tb);
    QVERIFY(tb->customWidget());

    QPointer<DTabBar> initialTabs = tb->customWidget()->findChild<DTabBar *>();
    QVERIFY(initialTabs);
    QCOMPARE(initialTabs->count(), 1);

    verticalAction->setChecked(true);
    QTRY_VERIFY(tb->customWidget());
    QVERIFY(!tb->customWidget()->findChild<DTabBar *>());

    QVERIFY(initialTabs);
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(initialTabs, 2));

    verticalAction->setChecked(false);
    QTRY_VERIFY(tb->customWidget());

    auto *restoredTabs = tb->customWidget()->findChild<DTabBar *>();
    QVERIFY(restoredTabs);
    QCOMPARE(restoredTabs, initialTabs.data());
    QCOMPARE(restoredTabs->count(), 2);
}

void TestMainWindow::testHorizontalTitlebarTabsDoNotCoverMenuButton() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.resize(640, 420);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    auto *tb = titlebar(window);
    QVERIFY(tb);
    auto *optionButton = tb->findChild<QWidget *>(QStringLiteral("DTitlebarDWindowOptionButton"));
    QVERIFY(optionButton);

    const QRect tabsRect(tabs->mapToGlobal(QPoint(0, 0)), tabs->size());
    const QRect optionRect(optionButton->mapToGlobal(QPoint(0, 0)), optionButton->size());
    auto rectString = [](const QRect &rect) {
        return QStringLiteral("(%1,%2 %3x%4)").arg(rect.x()).arg(rect.y()).arg(rect.width()).arg(rect.height());
    };
    QVERIFY2(!tabsRect.intersects(optionRect), qPrintable(QStringLiteral("tabbar %1 overlaps titlebar menu button %2")
                                                              .arg(rectString(tabsRect), rectString(optionRect))));
}

void TestMainWindow::testHorizontalTabBarAllowsDragging() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QVERIFY(tabs->isMovable());
}

void TestMainWindow::testHorizontalTabDragReordersTabs() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Three"));

    tabs->setCurrentIndex(1);
    tabs->moveTab(0, 2);

    QTRY_COMPARE(tabs->tabText(0), QStringLiteral("Two"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Three"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("One"));
    QCOMPARE(tabs->currentIndex(), 0);

    const QJsonArray snapshotTabs = window.controlSnapshot().value(QStringLiteral("tabs")).toArray();
    QCOMPARE(snapshotTabs.size(), 3);
    QCOMPARE(snapshotTabs.at(0).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Two"));
    QCOMPARE(snapshotTabs.at(1).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Three"));
    QCOMPARE(snapshotTabs.at(2).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("One"));
    QVERIFY(snapshotTabs.at(0).toObject().value(QStringLiteral("active")).toBool());
}

void TestMainWindow::testHorizontalTabDragOutCreatesNewWindowWithExistingPane() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *firstPane = currentPane(window);
    QVERIFY(firstPane);
    firstPane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *secondPane = currentPane(window);
    QVERIFY(secondPane);
    secondPane->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabReleaseRequested", Qt::DirectConnection, Q_ARG(int, 0)));

    QTRY_COMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabText(0), QStringLiteral("Two"));
    QCOMPARE(currentPane(window), secondPane);

    MainWindow *detachedWindow = nullptr;
    QTRY_VERIFY([&]() {
        for (auto *widget : QApplication::topLevelWidgets()) {
            auto *candidate = qobject_cast<MainWindow *>(widget);
            if (candidate && candidate != &window) {
                detachedWindow = candidate;
                return true;
            }
        }
        return false;
    }());

    auto *detachedTabs = tabBar(*detachedWindow);
    QVERIFY(detachedTabs);
    QCOMPARE(detachedTabs->count(), 1);
    QCOMPARE(detachedTabs->tabText(0), QStringLiteral("One"));
    QCOMPARE(currentPane(*detachedWindow), firstPane);

    delete detachedWindow;
}

void TestMainWindow::testHorizontalSingleTabDragOutClosesSourceWindow() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *sourcePane = currentPane(window);
    QVERIFY(sourcePane);
    sourcePane->setCustomTitle(QStringLiteral("Solo"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabReleaseRequested", Qt::DirectConnection, Q_ARG(int, 0)));
    QTRY_VERIFY(!window.isVisible());

    MainWindow *detachedWindow = nullptr;
    QTRY_VERIFY([&]() {
        for (auto *widget : QApplication::topLevelWidgets()) {
            auto *candidate = qobject_cast<MainWindow *>(widget);
            if (candidate && candidate != &window) {
                detachedWindow = candidate;
                return true;
            }
        }
        return false;
    }());

    auto *detachedTabs = tabBar(*detachedWindow);
    QVERIFY(detachedTabs);
    QCOMPARE(detachedTabs->count(), 1);
    QCOMPARE(detachedTabs->tabText(0), QStringLiteral("Solo"));
    QCOMPARE(currentPane(*detachedWindow), sourcePane);

    delete detachedWindow;
}

void TestMainWindow::testVerticalSidebarTabClickSwitchesCurrentTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    tabs->setCurrentIndex(0);
    auto *stack = window.findChild<QStackedWidget *>();
    QVERIFY(stack);
    QCOMPARE(stack->currentIndex(), 0);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    QTRY_COMPARE(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalTabButton")).size(), 2);
    const auto buttons = verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalTabButton"));
    QVERIFY(buttons.size() >= 2);

    QTest::mouseClick(buttons.at(1), Qt::LeftButton);

    QTRY_COMPARE(tabs->currentIndex(), 1);
    QTRY_COMPARE(stack->currentIndex(), 1);
}

void TestMainWindow::testVerticalSidebarSmallPressMovementStillSwitchesTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    tabs->setCurrentIndex(0);
    auto *stack = window.findChild<QStackedWidget *>();
    QVERIFY(stack);
    QCOMPARE(stack->currentIndex(), 0);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 2);

    const int targetTabId = verticalSidebar->items().at(1).id;
    QWidget *targetSection = verticalTabSection(verticalSidebar, targetTabId);
    QVERIFY(targetSection);
    QSignalSpy activationSpy(verticalSidebar, &VerticalTabSidebar::tabActivated);
    QVERIFY(activationSpy.isValid());

    const QPoint startPos = targetSection->rect().center();
    const QPoint endPos = startPos + QPoint(QApplication::startDragDistance(), 0);
    const QPoint startGlobal = targetSection->mapToGlobal(startPos);
    const QPoint endGlobal = targetSection->mapToGlobal(endPos);
    QMouseEvent pressEvent(QEvent::MouseButtonPress, startPos, startPos, startGlobal, Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(targetSection, &pressEvent);
    QMouseEvent moveEvent(QEvent::MouseMove, endPos, endPos, endGlobal, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(targetSection, &moveEvent);
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, endPos, endPos, endGlobal, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(targetSection, &releaseEvent);

    QCOMPARE(activationSpy.count(), 1);
    QTRY_COMPARE(tabs->currentIndex(), 1);
    QTRY_COMPARE(stack->currentIndex(), 1);
}

void TestMainWindow::testVerticalSidebarPressedMoveDoesNotPropagateAsWindowDrag() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 2);

    const int targetTabId = verticalSidebar->items().at(1).id;
    QWidget *targetSection = verticalTabSection(verticalSidebar, targetTabId);
    QVERIFY(targetSection);

    const QPoint startPos = targetSection->rect().center();
    const QPoint movePos = startPos + QPoint(QApplication::startDragDistance() + 1, 0);
    const QPoint startGlobal = targetSection->mapToGlobal(startPos);
    const QPoint moveGlobal = targetSection->mapToGlobal(movePos);

    QMouseEvent pressEvent(QEvent::MouseButtonPress, startPos, startPos, startGlobal, Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    pressEvent.setAccepted(false);
    QApplication::sendEvent(targetSection, &pressEvent);
    QVERIFY(pressEvent.isAccepted());

    QMouseEvent moveEvent(QEvent::MouseMove, movePos, movePos, moveGlobal, Qt::NoButton, Qt::LeftButton,
                          Qt::NoModifier);
    moveEvent.setAccepted(false);
    QApplication::sendEvent(targetSection, &moveEvent);
    QVERIFY(moveEvent.isAccepted());
    QVERIFY(!verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy")));

    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, movePos, movePos, moveGlobal, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(targetSection, &releaseEvent);

    QTRY_COMPARE(tabs->currentIndex(), 1);
}

void TestMainWindow::testVerticalSidebarTabClickRecoversFromStaleTabData() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *stack = window.findChild<QStackedWidget *>();
    QVERIFY(stack);

    tabs->setCurrentIndex(0);
    QCOMPARE(stack->currentIndex(), 0);

    tabs->setTabData(1, -1);
    tabs->setCurrentIndex(1);

    QTRY_COMPARE(tabs->currentIndex(), 1);
    QTRY_COMPARE(stack->currentIndex(), 1);
}

void TestMainWindow::testVerticalSidebarTabButtonDragReordersTabs() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Three"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 3);

    const int firstTabId = verticalSidebar->items().at(0).id;
    const int lastTabId = verticalSidebar->items().at(2).id;
    auto *button = verticalTabButton(verticalSidebar, firstTabId);
    auto *lastSection = verticalTabSection(verticalSidebar, lastTabId);
    QVERIFY(button);
    QVERIFY(lastSection);

    const QPoint startPos = button->rect().center();
    const QPoint dragGlobal = lastSection->mapToGlobal(lastSection->rect().bottomLeft() + QPoint(10, 8));
    const QPoint dragPos = button->mapFromGlobal(dragGlobal);
    const QPoint startGlobal = button->mapToGlobal(startPos);

    QMouseEvent pressEvent(QEvent::MouseButtonPress, startPos, startPos, startGlobal, Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(button, &pressEvent);
    QVERIFY(pressEvent.isAccepted());

    QMouseEvent moveEvent(QEvent::MouseMove, dragPos, dragPos, dragGlobal, Qt::NoButton, Qt::LeftButton,
                          Qt::NoModifier);
    QApplication::sendEvent(button, &moveEvent);
    QVERIFY(moveEvent.isAccepted());

    auto *dragProxy = verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy"));
    QVERIFY(dragProxy);
    QVERIFY(dragProxy->isVisibleTo(verticalSidebar));
    QVERIFY(verticalSidebar->items().at(0).title != QStringLiteral("One"));

    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, dragPos, dragPos, dragGlobal, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(button, &releaseEvent);

    QTRY_COMPARE(verticalSidebar->items().at(2).title, QStringLiteral("One"));
    QCOMPARE(tabs->tabText(0), QStringLiteral("Two"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Three"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("One"));
}

void TestMainWindow::testVerticalSidebarInactiveTabButtonDragKeepsCurrentTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Three"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 4));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Four"));

    tabs->setCurrentIndex(0);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 4);

    const int draggedTabId = verticalSidebar->items().at(2).id;
    const int firstTabId = verticalSidebar->items().at(0).id;
    auto *button = verticalTabButton(verticalSidebar, draggedTabId);
    auto *firstSection = verticalTabSection(verticalSidebar, firstTabId);
    QVERIFY(button);
    QVERIFY(firstSection);

    const QPoint startPos = button->rect().center();
    const QPoint dragGlobal = firstSection->mapToGlobal(firstSection->rect().topLeft() + QPoint(10, 2));
    const QPoint dragPos = button->mapFromGlobal(dragGlobal);
    const QPoint startGlobal = button->mapToGlobal(startPos);

    QMouseEvent pressEvent(QEvent::MouseButtonPress, startPos, startPos, startGlobal, Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(button, &pressEvent);
    QVERIFY(pressEvent.isAccepted());

    QMouseEvent moveEvent(QEvent::MouseMove, dragPos, dragPos, dragGlobal, Qt::NoButton, Qt::LeftButton,
                          Qt::NoModifier);
    QApplication::sendEvent(button, &moveEvent);
    QVERIFY(moveEvent.isAccepted());
    QVERIFY(verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy")));

    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, dragPos, dragPos, dragGlobal, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(button, &releaseEvent);

    QTRY_COMPARE(tabs->tabText(0), QStringLiteral("One"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Three"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("Two"));
    QCOMPARE(tabs->tabText(3), QStringLiteral("Four"));
    QCOMPARE(tabs->currentIndex(), 0);
}

void TestMainWindow::testVerticalSidebarDragReordersTabs() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Three"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 3);

    const int firstTabId = verticalSidebar->items().at(0).id;
    QWidget *firstSection = verticalTabSection(verticalSidebar, firstTabId);
    QWidget *lastSection = verticalTabSection(verticalSidebar, verticalSidebar->items().at(2).id);
    QVERIFY(firstSection);
    QVERIFY(lastSection);

    QTest::mousePress(firstSection, Qt::LeftButton, Qt::NoModifier, firstSection->rect().center());
    QTest::mouseMove(firstSection,
                     firstSection->mapFrom(verticalSidebar, lastSection->geometry().bottomLeft() + QPoint(10, 8)));
    auto *dragProxy = verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy"));
    QVERIFY(dragProxy);
    QVERIFY(dragProxy->isVisibleTo(verticalSidebar));
    QVERIFY(firstSection->property("dragPlaceholder").toBool());
    QTRY_COMPARE(verticalSidebar->items().at(0).title, QStringLiteral("Two"));
    QCOMPARE(verticalSidebar->items().at(1).title, QStringLiteral("Three"));
    QCOMPARE(verticalSidebar->items().at(2).title, QStringLiteral("One"));
    QCOMPARE(tabs->tabText(0), QStringLiteral("One"));

    pane->setCustomTitle(QStringLiteral("Three done"));
    QCoreApplication::processEvents();
    dragProxy = verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy"));
    QVERIFY(dragProxy);
    QVERIFY(dragProxy->isVisibleTo(verticalSidebar));
    QCOMPARE(verticalSidebar->items().at(0).title, QStringLiteral("Two"));
    QCOMPARE(verticalSidebar->items().at(1).title, QStringLiteral("Three"));
    QCOMPARE(verticalSidebar->items().at(2).title, QStringLiteral("One"));

    verticalSidebar->finishTabDrag(firstTabId, firstSection->mapToGlobal(firstSection->rect().center()));
    QTRY_VERIFY(!verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabDragProxy")));
    QWidget *releasedSection = verticalTabSection(verticalSidebar, firstTabId);
    QVERIFY(releasedSection);
    QVERIFY(!releasedSection->property("dragPlaceholder").toBool());

    QTRY_COMPARE(tabs->tabText(0), QStringLiteral("Two"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Three done"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("One"));

    const QJsonArray snapshotTabs = window.controlSnapshot().value(QStringLiteral("tabs")).toArray();
    QCOMPARE(snapshotTabs.size(), 3);
    QCOMPARE(snapshotTabs.at(0).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Two"));
    QCOMPARE(snapshotTabs.at(1).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Three done"));
    QCOMPARE(snapshotTabs.at(2).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("One"));
    QCOMPARE(tabs->currentIndex(), 1);
    QVERIFY(snapshotTabs.at(1).toObject().value(QStringLiteral("active")).toBool());
}

void TestMainWindow::testVerticalSidebarIncludesDecorativeHierarchyElements() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    QTRY_VERIFY(verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalTabBadge")));
    QTRY_VERIFY(verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalPaneGuide")));
    QTRY_VERIFY(verticalSidebar->findChild<QWidget *>(QStringLiteral("verticalPaneBadge")));
}

void TestMainWindow::testVerticalSidebarElidesLabelsWhenNarrow() {
    VerticalTabSidebar sidebar;
    sidebar.resize(110, 400);

    VerticalTabSidebar::TabItem item;
    item.id = 1;
    item.title = QStringLiteral("Very long terminal tab label that must be elided");
    item.isCurrent = true;
    item.expanded = true;

    TermPane::PaneInfo pane;
    pane.id = QUuid::createUuid();
    pane.title = QStringLiteral("Very long pane title that must not overflow the sidebar");
    pane.isActive = true;
    item.panes.append(pane);

    TermPane::PaneInfo pane2;
    pane2.id = QUuid::createUuid();
    pane2.title = QStringLiteral("Second pane");
    pane2.isActive = false;
    item.panes.append(pane2);

    sidebar.setItems({item});
    sidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&sidebar));
    QCoreApplication::processEvents();

    auto *scrollArea = sidebar.findChild<QScrollArea *>(QStringLiteral("verticalTabSidebarScrollArea"));
    QVERIFY(scrollArea);
    QVERIFY(scrollArea->widget());
    QVERIFY(scrollArea->widget()->width() <= scrollArea->viewport()->width());

    auto *tabButton = sidebar.findChild<QAbstractButton *>(QStringLiteral("verticalTabButton"));
    auto *paneButton = sidebar.findChild<QAbstractButton *>(QStringLiteral("verticalPaneButton"));
    QVERIFY(tabButton);
    QVERIFY(paneButton);
    QVERIFY(tabButton->text().contains(QChar(0x2026)));
    QVERIFY(paneButton->text().contains(QChar(0x2026)));
}

void TestMainWindow::testCoreControlsExposeAccessibleLabels() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(accessibleText(&window, QAccessible::Name), QStringLiteral("Deepin Terminal Ghostty"));
    QVERIFY(accessibleText(&window, QAccessible::Description).contains(QStringLiteral("terminal emulator")));
    QVERIFY(accessibleRole(&window) != QAccessible::NoRole);

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(accessibleText(tabs, QAccessible::Name), QStringLiteral("Terminal tabs"));
    QVERIFY(accessibleText(tabs, QAccessible::Description).contains(QStringLiteral("terminal tabs")));
    QVERIFY(accessibleRole(tabs) != QAccessible::NoRole);

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    QCOMPARE(accessibleText(terminal, QAccessible::Name), QStringLiteral("Terminal pane"));
    QVERIFY(accessibleText(terminal, QAccessible::Description).contains(QStringLiteral("terminal input and output")));
    QVERIFY(accessibleRole(terminal) != QAccessible::NoRole);

    auto *verticalTabsAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    auto *remoteAction = window.findChild<QAction *>(QStringLiteral("remoteManagementAction"));
    auto *settingsAction = window.findChild<QAction *>(QStringLiteral("settingsAction"));
    QVERIFY(verticalTabsAction);
    QVERIFY(remoteAction);
    QVERIFY(settingsAction);
    QCOMPARE(verticalTabsAction->toolTip(), QStringLiteral("Toggle vertical tab navigation"));
    QCOMPARE(remoteAction->toolTip(), QStringLiteral("Open remote server management"));
    QCOMPARE(settingsAction->toolTip(), QStringLiteral("Open application settings"));
}

void TestMainWindow::testVerticalSidebarExposesAccessibleLabels() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    auto *verticalAction = window.findChild<QAction *>(QStringLiteral("verticalTabsAction"));
    QVERIFY(verticalAction);
    verticalAction->setChecked(true);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_VERIFY(verticalSidebar->isVisible());

    QCOMPARE(accessibleText(verticalSidebar, QAccessible::Name), QStringLiteral("Vertical terminal tabs"));
    QVERIFY(accessibleText(verticalSidebar, QAccessible::Description).contains(QStringLiteral("tabs and panes")));
    QVERIFY(accessibleRole(verticalSidebar) != QAccessible::NoRole);

    auto *expandButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"));
    auto *tabButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalTabButton"));
    const auto paneButtons = verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton"));
    auto *tabBadge = verticalSidebar->findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
    auto *paneBadge = verticalSidebar->findChild<QLabel *>(QStringLiteral("verticalPaneBadge"));
    QVERIFY(expandButton);
    QVERIFY(tabButton);
    QVERIFY(paneButtons.size() >= 2);
    QVERIFY(tabBadge);
    QVERIFY(paneBadge);

    QVERIFY(accessibleText(expandButton, QAccessible::Name).contains(QStringLiteral("panes")));
    QVERIFY(accessibleText(tabButton, QAccessible::Name).contains(QStringLiteral("Terminal tab")));
    QVERIFY(accessibleText(paneButtons.first(), QAccessible::Name).contains(QStringLiteral("Terminal pane")));
    QVERIFY(accessibleText(tabBadge, QAccessible::Name).contains(QStringLiteral("Process")));
    QVERIFY(accessibleText(paneBadge, QAccessible::Name).contains(QStringLiteral("Process")));
}

void TestMainWindow::testSearchBarExposesAccessibleLabels() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    terminal->setFocus();
    QTest::keyClick(terminal, Qt::Key_F, Qt::ControlModifier | Qt::AltModifier);

    auto *searchBar = window.findChild<QWidget *>(QStringLiteral("pageSearchBar"));
    QVERIFY(searchBar);
    QTRY_VERIFY(searchBar->isVisible());
    QCOMPARE(accessibleText(searchBar, QAccessible::Name), QStringLiteral("Terminal search"));
    QVERIFY(accessibleText(searchBar, QAccessible::Description).contains(QStringLiteral("Search text")));
    QVERIFY(accessibleRole(searchBar) != QAccessible::NoRole);

    auto *searchEdit = searchBar->findChild<QWidget *>(QStringLiteral("terminalSearchEdit"));
    auto *previousButton = searchBar->findChild<QAbstractButton *>(QStringLiteral("findPreviousButton"));
    auto *nextButton = searchBar->findChild<QAbstractButton *>(QStringLiteral("findNextButton"));
    QVERIFY(searchEdit);
    QVERIFY(previousButton);
    QVERIFY(nextButton);
    QCOMPARE(accessibleText(searchEdit, QAccessible::Name), QStringLiteral("Search text"));
    QCOMPARE(accessibleText(previousButton, QAccessible::Name), QStringLiteral("Find previous"));
    QCOMPARE(accessibleText(nextButton, QAccessible::Name), QStringLiteral("Find next"));
}

void TestMainWindow::testSettingsDialogExposesAccessibleLabels() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *settingsAction = window.findChild<QAction *>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction);
    settingsAction->trigger();

    auto *dialog = window.findChild<SettingsDialog *>();
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->isVisible());
    QCOMPARE(accessibleText(dialog, QAccessible::Name), QStringLiteral("Settings"));
    QVERIFY(accessibleText(dialog, QAccessible::Description).contains(QStringLiteral("Configure terminal")));
    QVERIFY(accessibleRole(dialog) != QAccessible::NoRole);
}

void TestMainWindow::testShortcutViewerLaunchesFromDisplayShortcut() {
    ShortcutViewerCapture capture;
    QVERIFY(capture.install());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    QTest::keyClick(&window, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier);

    QTRY_VERIFY(QFile::exists(capture.outputPath));
    const QStringList arguments = readShortcutViewerArguments(capture.outputPath);
    capture.restore();

    QCOMPARE(arguments.size(), 2);
    QVERIFY(arguments.at(0).startsWith(QStringLiteral("-j=")));
    QVERIFY(arguments.at(1).startsWith(QStringLiteral("-p=")));
}

void TestMainWindow::testVerticalSidebarAccessibleLabelsTrackTitlesAndExpansion() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    const auto infos = pane->paneInfos();
    QVERIFY(infos.size() >= 2);
    QVERIFY(pane->focusPane(infos.last().id));
    pane->setCustomTitle(QStringLiteral("Build Logs"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_VERIFY(verticalSidebar->isVisible());

    bool foundBuildLogsPane = false;
    for (auto *button : verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton"))) {
        if (accessibleText(button, QAccessible::Name).contains(QStringLiteral("Build Logs"))) {
            foundBuildLogsPane = true;
            break;
        }
    }
    QVERIFY(foundBuildLogsPane);

    auto *expandButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"));
    QVERIFY(expandButton);
    QVERIFY(accessibleText(expandButton, QAccessible::Name).contains(QStringLiteral("Collapse panes")));

    QTest::mouseClick(expandButton, Qt::LeftButton);
    QTRY_COMPARE(verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton")).size(), 0);

    QCoreApplication::processEvents();
    expandButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalTabExpandButton"));
    QVERIFY(expandButton);
    QVERIFY(accessibleText(expandButton, QAccessible::Name).contains(QStringLiteral("Expand panes")));
}

void TestMainWindow::testRemoteManagementPanelExposesAccessibleLabels() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *remoteAction = window.findChild<QAction *>(QStringLiteral("remoteManagementAction"));
    QVERIFY(remoteAction);
    remoteAction->trigger();

    auto *panel = window.findChild<RemoteManagementPanel *>();
    QVERIFY(panel);
    QTRY_VERIFY(panel->isVisible());
    QCOMPARE(accessibleText(panel, QAccessible::Name), QStringLiteral("Remote management"));
    QVERIFY(accessibleText(panel, QAccessible::Description).contains(QStringLiteral("remote servers")));

    auto *emptyLabel = panel->findChild<QLabel *>(QStringLiteral("remoteEmptyLabel"));
    auto *addButton = panel->findChild<QAbstractButton *>(QStringLiteral("addRemoteServerButton"));
    QVERIFY(emptyLabel);
    QVERIFY(addButton);
    QCOMPARE(accessibleText(emptyLabel, QAccessible::Name), QStringLiteral("No remote servers configured"));
    QCOMPARE(accessibleText(addButton, QAccessible::Name), QStringLiteral("Add remote server"));
    QVERIFY(accessibleText(addButton, QAccessible::Description).contains(QStringLiteral("Create a remote server")));
}

void TestMainWindow::testServerConfigDialogExposesAccessibleLabels() {
    ServerConfigOptDlg dialog(ServerConfigOptDlg::SCT_ADD);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QCOMPARE(accessibleText(&dialog, QAccessible::Name), QStringLiteral("Add remote server"));
    QVERIFY(accessibleText(&dialog, QAccessible::Description).contains(QStringLiteral("remote server connection")));

    auto *serverName = dialog.findChild<QWidget *>(QStringLiteral("serverNameEdit"));
    auto *address = dialog.findChild<QWidget *>(QStringLiteral("serverAddressEdit"));
    auto *port = dialog.findChild<QWidget *>(QStringLiteral("serverPortSpinBox"));
    auto *userName = dialog.findChild<QWidget *>(QStringLiteral("serverUserNameEdit"));
    auto *advanced = dialog.findChild<QAbstractButton *>(QStringLiteral("advancedServerOptionsButton"));
    auto *cancel = dialog.findChild<QAbstractButton *>(QStringLiteral("cancelServerConfigButton"));
    auto *add = dialog.findChild<QAbstractButton *>(QStringLiteral("saveServerConfigButton"));
    QVERIFY(serverName);
    QVERIFY(address);
    QVERIFY(port);
    QVERIFY(userName);
    QVERIFY(advanced);
    QVERIFY(cancel);
    QVERIFY(add);

    QCOMPARE(accessibleText(serverName, QAccessible::Name), QStringLiteral("Server name"));
    QCOMPARE(accessibleText(address, QAccessible::Name), QStringLiteral("Address"));
    QCOMPARE(accessibleText(port, QAccessible::Name), QStringLiteral("Port"));
    QCOMPARE(accessibleText(userName, QAccessible::Name), QStringLiteral("Username"));
    QCOMPARE(accessibleText(advanced, QAccessible::Name), QStringLiteral("Advanced options"));
    QCOMPARE(accessibleText(cancel, QAccessible::Name), QStringLiteral("Cancel"));
    QCOMPARE(accessibleText(add, QAccessible::Name), QStringLiteral("Add remote server"));
}

void TestMainWindow::testAccessibleSearchControlsDriveFindActions() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    terminal->setFocus();
    QTest::keyClick(terminal, Qt::Key_F, Qt::ControlModifier | Qt::AltModifier);

    auto *searchBar =
        qobject_cast<PageSearchBar *>(findByAccessibleName<QWidget>(&window, QStringLiteral("Terminal search")));
    QVERIFY(searchBar);
    QTRY_VERIFY(searchBar->isVisible());

    auto *lineEdit = searchBar->findChild<QLineEdit *>();
    auto *previousButton = findByAccessibleName<QAbstractButton>(searchBar, QStringLiteral("Find previous"));
    auto *nextButton = findByAccessibleName<QAbstractButton>(searchBar, QStringLiteral("Find next"));
    QVERIFY(lineEdit);
    QVERIFY(previousButton);
    QVERIFY(nextButton);

    QSignalSpy keywordSpy(searchBar, &PageSearchBar::keywordChanged);
    QSignalSpy nextSpy(searchBar, &PageSearchBar::findNext);
    QSignalSpy previousSpy(searchBar, &PageSearchBar::findPrev);
    QVERIFY(keywordSpy.isValid());
    QVERIFY(nextSpy.isValid());
    QVERIFY(previousSpy.isValid());

    QTest::keyClicks(lineEdit, QStringLiteral("build"));
    QTRY_COMPARE(searchBar->searchText(), QStringLiteral("build"));
    QVERIFY(keywordSpy.count() > 0);

    QTest::mouseClick(nextButton, Qt::LeftButton);
    QCOMPARE(nextSpy.count(), 1);

    QTest::mouseClick(previousButton, Qt::LeftButton);
    QCOMPARE(previousSpy.count(), 1);
}

void TestMainWindow::testAccessibleVerticalSidebarButtonsActivateTargets() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->setCustomTitle(QStringLiteral("Second Tab"));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_VERIFY(verticalSidebar->isVisible());

    auto *firstTabButton =
        findByAccessibleName<QAbstractButton>(verticalSidebar, QStringLiteral("Terminal tab: Terminal"));
    QVERIFY(firstTabButton);
    QTest::mouseClick(firstTabButton, Qt::LeftButton);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    auto *secondTabButton =
        findByAccessibleName<QAbstractButton>(verticalSidebar, QStringLiteral("Terminal tab: Second Tab"));
    QVERIFY(secondTabButton);
    QTest::mouseClick(secondTabButton, Qt::LeftButton);
    QTRY_COMPARE(tabs->currentIndex(), 1);

    pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);

    const auto paneInfos = pane->paneInfos();
    QVERIFY(paneInfos.size() >= 2);
    pane->setCustomTitle(QStringLiteral("Build Pane"));
    QVERIFY(pane->focusPane(paneInfos.first().id));

    auto *firstTabButtonAgain =
        findByAccessibleName<QAbstractButton>(verticalSidebar, QStringLiteral("Terminal tab: Terminal"));
    QVERIFY(firstTabButtonAgain);
    QTest::mouseClick(firstTabButtonAgain, Qt::LeftButton);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    const auto paneList = verticalSidebar->findChildren<QAbstractButton *>(QStringLiteral("verticalPaneButton"));
    QVERIFY(paneList.size() >= 2);
}

void TestMainWindow::testAccessibleRemoteAddButtonOpensConfigDialog() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *remoteAction = window.findChild<QAction *>(QStringLiteral("remoteManagementAction"));
    QVERIFY(remoteAction);
    remoteAction->trigger();

    auto *panel = findByAccessibleName<RemoteManagementPanel>(&window, QStringLiteral("Remote management"));
    QVERIFY(panel);
    QTRY_VERIFY(panel->isVisible());

    auto *addButton = findByAccessibleName<QAbstractButton>(panel, QStringLiteral("Add remote server"));
    QVERIFY(addButton);

    bool sawDialog = false;
    QString dialogName;
    QString serverNameField;
    QTimer::singleShot(50, &window, [&]() {
        auto *dialog = window.findChild<ServerConfigOptDlg *>();
        if (!dialog)
            return;
        sawDialog = true;
        dialogName = accessibleText(dialog, QAccessible::Name);
        if (auto *serverName = dialog->findChild<QWidget *>(QStringLiteral("serverNameEdit")))
            serverNameField = accessibleText(serverName, QAccessible::Name);
        dialog->reject();
    });

    QTest::mouseClick(addButton, Qt::LeftButton);

    QVERIFY(sawDialog);
    QCOMPARE(dialogName, QStringLiteral("Add remote server"));
    QCOMPARE(serverNameField, QStringLiteral("Server name"));
}

void TestMainWindow::testShortcutViewerPayloadListsConfiguredActions() {
    ShortcutViewerCapture capture;
    QVERIFY(capture.install());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    QTest::keyClick(&window, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier);

    QTRY_VERIFY(QFile::exists(capture.outputPath));
    const QJsonObject payload = shortcutViewerPayload(readShortcutViewerArguments(capture.outputPath));
    capture.restore();

    const QJsonArray groups = payload.value(QStringLiteral("shortcut")).toArray();
    QCOMPARE(groups.size(), 3);

    QStringList groupNames;
    QStringList actions;
    for (const QJsonValue &groupValue : groups) {
        const QJsonObject group = groupValue.toObject();
        groupNames.append(group.value(QStringLiteral("groupName")).toString());
        const QJsonArray items = group.value(QStringLiteral("groupItems")).toArray();
        for (const QJsonValue &itemValue : items)
            actions.append(itemValue.toObject().value(QStringLiteral("name")).toString());
    }

    QVERIFY(groupNames.contains(QStringLiteral("Terminal")));
    QVERIFY(groupNames.contains(QStringLiteral("Tabs")));
    QVERIFY(groupNames.contains(QStringLiteral("Others")));
    QVERIFY(actions.contains(QStringLiteral("Copy")));
    QVERIFY(actions.contains(QStringLiteral("Paste")));
    QVERIFY(actions.contains(QStringLiteral("Find")));
    QVERIFY(actions.contains(QStringLiteral("New tab")));
    QVERIFY(actions.contains(QStringLiteral("Display shortcuts")));
    QVERIFY(actions.contains(QStringLiteral("Remote management")));
}

void TestMainWindow::testProcessIconsAreAvailable() {
    const QSet<QString> webpIcons = {
        QStringLiteral("claude"),   QStringLiteral("gemini"), QStringLiteral("codex"),   QStringLiteral("qwen"),
        QStringLiteral("opencode"), QStringLiteral("goose"),  QStringLiteral("copilot"), QStringLiteral("kimi"),
    };
    const QStringList iconNames = {
        QStringLiteral("codex"),          QStringLiteral("claude"),   QStringLiteral("gemini"),
        QStringLiteral("aider"),          QStringLiteral("opencode"), QStringLiteral("goose"),
        QStringLiteral("github-copilot"), QStringLiteral("qwen"),     QStringLiteral("shell"),
        QStringLiteral("docker"),         QStringLiteral("podman"),   QStringLiteral("kubernetes"),
        QStringLiteral("helm"),           QStringLiteral("vim"),      QStringLiteral("nvim"),
        QStringLiteral("nano"),           QStringLiteral("emacs"),    QStringLiteral("htop"),
        QStringLiteral("terminal"),
    };

    for (const QString &iconName : iconNames) {
        const QString badgeName = iconName == QStringLiteral("github-copilot") ? QStringLiteral("copilot") : iconName;
        const QString ext = webpIcons.contains(badgeName) ? QStringLiteral("webp") : QStringLiteral("svg");
        const QString path = QStringLiteral(":/badges/process/%1.%2").arg(badgeName, ext);
        QVERIFY2(!QIcon(path).isNull(), qPrintable(path));
    }
}

void TestMainWindow::testTerminalProcessBadgeHasVisibleColoredArtwork() {
    VerticalTabSidebar sidebar;
    VerticalTabSidebar::TabItem item;
    item.id = 1;
    item.title = QStringLiteral("Terminal");
    item.isCurrent = true;

    TermPane::PaneInfo pane;
    pane.id = QUuid::createUuid();
    pane.title = QStringLiteral("Terminal");
    pane.isActive = true;
    item.panes.append(pane);

    sidebar.setItems({item});
    sidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&sidebar));
    QCoreApplication::processEvents();

    auto *badge = sidebar.findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
    QVERIFY(badge);

    const QImage image = badge->pixmap().toImage();
    QVERIFY(!image.isNull());

    QSet<QRgb> colors;
    int opaquePixels = 0;
    int whitePixels = 0;
    bool hasDarkGlyph = false;
    bool hasGreenAccent = false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() > 0) {
                colors.insert(color.rgb());
                ++opaquePixels;
                if (color.red() > 235 && color.green() > 235 && color.blue() > 235)
                    ++whitePixels;
                if (color.value() < 100)
                    hasDarkGlyph = true;
                if (color.green() > color.red() + 40 && color.green() > color.blue() + 20)
                    hasGreenAccent = true;
            }
        }
    }

    QVERIFY(colors.size() > 2);
    QVERIFY(whitePixels * 2 > opaquePixels);
    QVERIFY(hasDarkGlyph);
    QVERIFY(hasGreenAccent);
    QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(image.pixelColor(image.width() - 1, 0).alpha(), 0);
    QCOMPARE(image.pixelColor(0, image.height() - 1).alpha(), 0);
    QCOMPARE(image.pixelColor(image.width() - 1, image.height() - 1).alpha(), 0);
}

void TestMainWindow::testThemeLoaderLoadsAllThemes() {
    auto themes = ThemeLoader::loadThemes();
    const auto themeFiles = QDir(QStringLiteral(":/themes")).entryList({QStringLiteral("*.json")}, QDir::Files);
    QCOMPARE(themes.size(), themeFiles.size());

    QStringList names;
    for (const auto &t : themes)
        names.append(t.name);

    QCOMPARE(names.removeDuplicates(), 0);
    QVERIFY(names.contains(QStringLiteral("dark")));
    QVERIFY(names.contains(QStringLiteral("light")));
    QVERIFY(names.contains(QStringLiteral("bim")));
    QVERIFY(names.contains(QStringLiteral("tomorrow-night-blue")));
    QVERIFY(names.contains(QStringLiteral("ocean-dark")));
    QVERIFY(names.contains(QStringLiteral("hybrid")));
    QVERIFY(names.contains(QStringLiteral("one-light")));
    QVERIFY(names.contains(QStringLiteral("classic-dark")));
}

void TestMainWindow::testThemeLoaderFindsThemeByName() {
    auto themes = ThemeLoader::loadThemes();

    auto bim = ThemeLoader::findTheme(themes, QStringLiteral("bim"));
    QCOMPARE(bim.name, QStringLiteral("bim"));
    QCOMPARE(bim.displayName, QStringLiteral("Bim"));
    QVERIFY(bim.isDark);
    QCOMPARE(bim.foreground, QColor(255, 213, 0));
    QCOMPARE(bim.background, QColor(1, 40, 73));

    auto light = ThemeLoader::findTheme(themes, QStringLiteral("one-light"));
    QVERIFY(!light.isDark);

    auto fallback = ThemeLoader::findTheme(themes, QStringLiteral("nonexistent"));
    QCOMPARE(fallback.name, QStringLiteral("dark"));
}

void TestMainWindow::testThemeSettingDefaultIsSystem() {
    auto *settings = AppSettings::instance();
    QCOMPARE(settings->colorScheme(), QStringLiteral("system"));
}

void TestMainWindow::testThemeChangeAppliesToAllTerminals() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *settings = AppSettings::instance();
    QSignalSpy spy(settings, &AppSettings::colorSchemeChanged);
    QVERIFY(spy.isValid());

    settings->setColorScheme(QStringLiteral("bim"));
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(settings->colorScheme(), QStringLiteral("bim"));

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    QTRY_COMPARE(terminal->debugAppliedForeground(), QColor(255, 213, 0));
    QTRY_COMPARE(terminal->debugAppliedBackground(), QColor(1, 40, 73));

    settings->setColorScheme(QStringLiteral("system"));
    QTRY_COMPARE(settings->colorScheme(), QStringLiteral("system"));
}

void TestMainWindow::testThemeMenuHoverPreviewsAndRestoresTheme() {
    auto *settings = AppSettings::instance();
    settings->setColorScheme(QStringLiteral("light"));

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *terminal = currentTerminal(window);
    QVERIFY(terminal);
    QTRY_COMPARE(terminal->debugAppliedForeground(), QColor(0, 0, 0));
    QTRY_COMPARE(terminal->debugAppliedBackground(), QColor(248, 248, 248));

    auto *tb = titlebar(window);
    QVERIFY(tb);
    auto *rootMenu = tb->menu();
    QVERIFY(rootMenu);
    auto *themeAction = findMenuActionByText(rootMenu, QStringLiteral("Theme"));
    QVERIFY(themeAction);
    auto *themeMenu = themeAction->menu();
    QVERIFY(themeMenu);

    auto *bimAction = findMenuActionByText(themeMenu, QStringLiteral("Bim"));
    QVERIFY(bimAction);
    QMetaObject::invokeMethod(themeMenu, "hovered", Qt::DirectConnection, Q_ARG(QAction *, bimAction));

    QCOMPARE(settings->colorScheme(), QStringLiteral("light"));
    QTRY_COMPARE(terminal->debugAppliedForeground(), QColor(255, 213, 0));
    QTRY_COMPARE(terminal->debugAppliedBackground(), QColor(1, 40, 73));

    QMetaObject::invokeMethod(themeMenu, "aboutToHide", Qt::DirectConnection);
    QTRY_COMPARE(terminal->debugAppliedForeground(), QColor(0, 0, 0));
    QTRY_COMPARE(terminal->debugAppliedBackground(), QColor(248, 248, 248));
    QCOMPARE(settings->colorScheme(), QStringLiteral("light"));

    QMetaObject::invokeMethod(themeMenu, "hovered", Qt::DirectConnection, Q_ARG(QAction *, bimAction));
    bimAction->trigger();
    QCOMPARE(settings->colorScheme(), QStringLiteral("bim"));
    QTRY_COMPARE(terminal->debugAppliedForeground(), QColor(255, 213, 0));
    QTRY_COMPARE(terminal->debugAppliedBackground(), QColor(1, 40, 73));
}

void TestMainWindow::testNextTabShortcutSwitchesInVerticalMode() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    QCOMPARE(tabs->currentIndex(), 1);

    QTest::keyClick(&window, Qt::Key_Tab, Qt::ControlModifier);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    QTest::keyClick(&window, Qt::Key_Tab, Qt::ControlModifier);
    QTRY_COMPARE(tabs->currentIndex(), 1);
}

void TestMainWindow::testPrevTabShortcutSwitchesInVerticalMode() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    QCOMPARE(tabs->currentIndex(), 1);

    QTest::keyClick(&window, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    QTest::keyClick(&window, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    QTRY_COMPARE(tabs->currentIndex(), 1);
}

void TestMainWindow::testGotoTabShortcutSwitchesInVerticalMode() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    QCOMPARE(tabs->currentIndex(), 2);

    QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
    QTRY_COMPARE(tabs->currentIndex(), 0);

    QTest::keyClick(&window, Qt::Key_2, Qt::AltModifier);
    QTRY_COMPARE(tabs->currentIndex(), 1);
}

void TestMainWindow::testVerticalSidebarAddTabButtonCreatesNewTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    auto *addButton = verticalSidebar->findChild<QAbstractButton *>(QStringLiteral("verticalAddTabButton"));
    QVERIFY(addButton);
    QVERIFY(addButton->isVisible());

    QTest::mouseClick(addButton, Qt::LeftButton);
    QVERIFY(waitForTabCount(tabs, 2));
}

void TestMainWindow::testVerticalSidebarCloseButtonMatchesTabStyleAndClosesTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    QToolButton *closeButton = nullptr;
    QTRY_VERIFY([&]() {
        for (auto *button : verticalSidebar->findChildren<QToolButton *>(QStringLiteral("verticalTabCloseButton"))) {
            if (button->isVisibleTo(verticalSidebar)) {
                closeButton = button;
                return true;
            }
        }
        return false;
    }());
    QVERIFY(closeButton);
    QCOMPARE(closeButton->iconSize(), QSize(16, 16));

    const QPoint globalCenter = closeButton->mapToGlobal(closeButton->rect().center());
    QCOMPARE(QApplication::widgetAt(globalCenter), closeButton);

    QTest::mouseClick(closeButton, Qt::LeftButton);
    QVERIFY(waitForTabCount(tabs, 1));
}

void TestMainWindow::testHorizontalTabBarMiddleClickClosesTab() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = qobject_cast<TabBar *>(tabBar(window));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    QSignalSpy closeSpy(tabs, &DTabBar::tabCloseRequested);
    QVERIFY(closeSpy.isValid());

    const int currentIndex = tabs->currentIndex();
    QTest::mousePress(tabs, Qt::MiddleButton, Qt::NoModifier, tabs->tabRect(currentIndex).center());

    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(closeSpy.first().first().toInt(), currentIndex);
    QVERIFY(waitForTabCount(tabs, 1));
}

void TestMainWindow::testVerticalSidebarMiddleClickClosesTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QTRY_COMPARE(verticalSidebar->items().size(), 2);

    const auto items = verticalSidebar->items();
    auto currentItem = std::find_if(items.cbegin(), items.cend(),
                                    [](const VerticalTabSidebar::TabItem &item) { return item.isCurrent; });
    QVERIFY(currentItem != items.cend());
    QWidget *currentSection = verticalTabSection(verticalSidebar, currentItem->id);
    QVERIFY(currentSection);

    QSignalSpy closeSpy(verticalSidebar, &VerticalTabSidebar::tabCloseRequested);
    QVERIFY(closeSpy.isValid());

    QTest::mouseClick(currentSection, Qt::MiddleButton, Qt::NoModifier, currentSection->rect().center());

    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(closeSpy.first().first().toInt(), currentItem->id);
    QVERIFY(waitForTabCount(tabs, 1));
}

void TestMainWindow::testTabBarRightClickRequestsMenu() {
    TabBar bar;
    bar.resize(400, 36);
    bar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&bar));
    bar.addTab(QStringLiteral("One"));
    bar.addTab(QStringLiteral("Two"));
    QCOMPARE(bar.count(), 2);

    QSignalSpy menuSpy(&bar, &TabBar::tabMenuRequested);
    QVERIFY(menuSpy.isValid());

    QTest::mousePress(&bar, Qt::RightButton, Qt::NoModifier, bar.tabRect(0).center());
    QCOMPARE(menuSpy.count(), 1);
    QCOMPARE(menuSpy.first().first().toInt(), 0);

    menuSpy.clear();
    QTest::mousePress(&bar, Qt::RightButton, Qt::NoModifier, bar.tabRect(1).center());
    QCOMPARE(menuSpy.count(), 1);
    QCOMPARE(menuSpy.first().first().toInt(), 1);
}

void TestMainWindow::testTabContextMenuCloseOtherTabsKeepsClickedTab() {
    AppSettings::instance()->setVerticalTabsEnabled(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *firstPane = currentPane(window);
    QVERIFY(firstPane);
    firstPane->setCustomTitle(QStringLiteral("One"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    currentPane(window)->setCustomTitle(QStringLiteral("Two"));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    currentPane(window)->setCustomTitle(QStringLiteral("Three"));

    QVERIFY(QMetaObject::invokeMethod(&window, "closeOtherTabs", Qt::DirectConnection, Q_ARG(int, 0)));
    QVERIFY(waitForTabCount(tabs, 1));
    QCOMPARE(tabs->tabText(0), QStringLiteral("One"));
    QCOMPARE(currentPane(window), firstPane);
}

void TestMainWindow::testVerticalSidebarRightClickRequestsMenu() {
    VerticalTabSidebar sidebar;
    QList<VerticalTabSidebar::TabItem> items;
    VerticalTabSidebar::TabItem item1;
    item1.id = 1;
    item1.title = QStringLiteral("One");
    items << item1;
    VerticalTabSidebar::TabItem item2;
    item2.id = 2;
    item2.title = QStringLiteral("Two");
    items << item2;
    sidebar.setItems(items);
    sidebar.resize(220, 600);
    sidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&sidebar));

    QWidget *section = verticalTabSection(&sidebar, 2);
    QVERIFY(section);

    QSignalSpy menuSpy(&sidebar, &VerticalTabSidebar::tabMenuRequested);
    QVERIFY(menuSpy.isValid());

    QTest::mousePress(section, Qt::RightButton, Qt::NoModifier, section->rect().center());
    QCOMPARE(menuSpy.count(), 1);
    QCOMPARE(menuSpy.first().first().toInt(), 2);
}

void triggerCommandSucceeded(TerminalWidget *terminal) {
    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\");
    QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, command));
    QCoreApplication::processEvents();

    const QByteArray result = "\033]777;ShellCommandResult=0\033\\";
    QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, result));

    const QByteArray clear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(terminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, clear));
    QCoreApplication::processEvents();
}

int visibleCommandStatusDotCount(QWidget *root) {
    int count = 0;
    for (auto *dot : root->findChildren<QLabel *>(QStringLiteral("commandStatusDot"))) {
        if (dot->isVisibleTo(root))
            ++count;
    }
    return count;
}

void TestMainWindow::testCommandStatusDotNotShownAfterSwitchingFromTabWhereCommandRan() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);

    auto *pane = currentPane(window);
    QVERIFY(pane);

    triggerCommandSucceeded(pane->currentTerminal());
    QTRY_COMPARE(pane->currentTerminal()->property("commandState").toInt(),
                 static_cast<int>(TerminalWidget::CommandState::Succeeded));

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    QCoreApplication::processEvents();

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    const auto items = verticalSidebar->items();
    QCOMPARE(items.size(), 2);
    QVERIFY(!items.at(0).isCurrent);
    QVERIFY(!items.at(0).hasPendingCommandResult);
}

void TestMainWindow::testCommandStatusDotShownWhenCommandFinishesInBackgroundTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);

    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    int firstTabIndex = tabs->currentIndex() == 0 ? 0 : 1;
    tabs->setCurrentIndex(firstTabIndex);
    QCoreApplication::processEvents();

    auto *pane = currentPane(window);
    QVERIFY(pane);

    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\");
    QMetaObject::invokeMethod(pane->currentTerminal(), "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, command));
    QCoreApplication::processEvents();

    int secondTabIndex = firstTabIndex == 0 ? 1 : 0;
    tabs->setCurrentIndex(secondTabIndex);
    QCoreApplication::processEvents();

    auto *firstPane = qobject_cast<TermPane *>(window.findChild<QStackedWidget *>()->widget(firstTabIndex));
    QVERIFY(firstPane);
    auto *firstTerminal = firstPane->currentTerminal();
    QVERIFY(firstTerminal);

    const QByteArray result = "\033]777;ShellCommandResult=0\033\\";
    QMetaObject::invokeMethod(firstTerminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, result));
    const QByteArray clear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(firstTerminal, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, clear));
    QCoreApplication::processEvents();

    QTRY_VERIFY_WITH_TIMEOUT(verticalSidebar->items().size() > static_cast<int>(firstTabIndex)
                                 && verticalSidebar->items().at(firstTabIndex).hasPendingCommandResult,
                             1000);
}

namespace {

QList<int> visibleStatusDotTones(VerticalTabSidebar *sidebar) {
    QList<int> tones;
    for (auto *dot : sidebar->findChildren<QLabel *>(QStringLiteral("commandStatusDot"))) {
        if (dot->isVisible())
            tones.append(dot->property("statusTone").toInt());
    }
    return tones;
}

} // namespace

void TestMainWindow::testProgramStatusDotShownForBackgroundTab() {
    // Matches the order of StatusDotTone in VerticalTabSidebar.cpp.
    constexpr int kSuccessTone = 1;
    constexpr int kAttentionTone = 4;

    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *backgroundPane = currentPane(window);
    QVERIFY(backgroundPane);
    auto *backgroundTerminal = backgroundPane->currentTerminal();
    QVERIFY(backgroundTerminal);
    // Let the shell draw its first prompt, which would clear blocked records.
    QTRY_VERIFY_WITH_TIMEOUT(!backgroundTerminal->visibleText().trimmed().isEmpty(), 5000);
    QTest::qWait(200);

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));
    QVERIFY(currentPane(window) != backgroundPane);

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);

    const QByteArray blocked = "\033]7501;state=blocked:kind=permission:app=claude\033\\";
    QVERIFY(QMetaObject::invokeMethod(backgroundTerminal, "onPtyDataReceived", Qt::DirectConnection,
                                      Q_ARG(QByteArray, blocked)));
    QTRY_COMPARE_WITH_TIMEOUT(visibleStatusDotTones(verticalSidebar), QList<int>{kAttentionTone}, 1000);

    const QByteArray done = "\033]7501;state=done:app=claude\033\\";
    QVERIFY(QMetaObject::invokeMethod(backgroundTerminal, "onPtyDataReceived", Qt::DirectConnection,
                                      Q_ARG(QByteArray, done)));
    QTRY_COMPARE_WITH_TIMEOUT(visibleStatusDotTones(verticalSidebar), QList<int>{kSuccessTone}, 1000);

    // Viewing the tab hides the dot and acknowledges the finished record.
    const int backgroundIndex = window.findChild<QStackedWidget *>()->indexOf(backgroundPane);
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabData(i).toInt() == backgroundIndex)
            tabs->setCurrentIndex(i);
    }
    QTRY_COMPARE_WITH_TIMEOUT(currentPane(window), backgroundPane, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(visibleStatusDotTones(verticalSidebar).isEmpty(), 1000);
    // Switching to the tab is enough; it must not wait for a focus event,
    // which never arrives while the window is inactive or the overview is up.
    QVERIFY(backgroundTerminal->programStatuses().isEmpty());

    // Leaving the tab again must not bring the finished dot back.
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 3));
    QCoreApplication::processEvents();
    QVERIFY(visibleStatusDotTones(verticalSidebar).isEmpty());
}

void TestMainWindow::testTabSwitchAcknowledgesProgramStatusInEveryPane() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *agentPane = currentPane(window);
    QVERIFY(agentPane);
    auto *agentTerminal = agentPane->currentTerminal();
    QVERIFY(agentTerminal);
    QTRY_VERIFY_WITH_TIMEOUT(!agentTerminal->visibleText().trimmed().isEmpty(), 5000);
    agentPane->splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();
    QVERIFY(agentPane->currentTerminal() != agentTerminal);

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QVERIFY(QMetaObject::invokeMethod(&window, "onTabAddRequested", Qt::DirectConnection));
    QVERIFY(waitForTabCount(tabs, 2));

    const QByteArray reports = "\033]7501;state=done:app=claude\033\\"
                               "\033]7501;state=working:id=subagent:app=claude\033\\";
    QVERIFY(QMetaObject::invokeMethod(agentTerminal, "onPtyDataReceived", Qt::DirectConnection,
                                      Q_ARG(QByteArray, reports)));
    QTRY_COMPARE_WITH_TIMEOUT(agentTerminal->programStatuses().size(), 2, 1000);

    // The finished agent runs in the pane that does not take focus, yet
    // switching to its tab shows it, so the record is acknowledged. Work
    // still in progress is not a result and must survive.
    const int agentStackIndex = window.findChild<QStackedWidget *>()->indexOf(agentPane);
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabData(i).toInt() == agentStackIndex)
            tabs->setCurrentIndex(i);
    }
    QTRY_COMPARE_WITH_TIMEOUT(currentPane(window), agentPane, 1000);
    const QList<ProgramStatus> remaining = agentTerminal->programStatuses();
    QCOMPARE(remaining.size(), 1);
    QCOMPARE(remaining.first().id, QStringLiteral("subagent"));
    QCOMPARE(remaining.first().state, ProgramStatus::State::Working);
}

void TestMainWindow::testCommandStatusDotNotShownForInactivePaneInCurrentTab() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();

    const auto panes = pane->paneInfos();
    QCOMPARE(panes.size(), 2);

    const QUuid shellPaneId = pane->activePaneId();
    auto *shellTerminal = pane->currentTerminal();
    QVERIFY(shellTerminal);

    triggerCommandSucceeded(shellTerminal);
    QTRY_COMPARE(shellTerminal->property("commandState").toInt(),
                 static_cast<int>(TerminalWidget::CommandState::Succeeded));

    const QUuid otherPaneId = panes.first().id == shellPaneId ? panes.last().id : panes.first().id;
    QVERIFY(pane->focusPane(otherPaneId));
    QCoreApplication::processEvents();

    auto *verticalSidebar = sidebar(window);
    QVERIFY(verticalSidebar);
    QCOMPARE(verticalSidebar->items().size(), 1);
    QVERIFY(verticalSidebar->items().first().isCurrent);
    QTRY_COMPARE(visibleCommandStatusDotCount(verticalSidebar), 0);
}

void TestMainWindow::testPaneActivationDoesNotClearCommandState() {
    AppSettings::instance()->setVerticalTabsEnabled(true);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *pane = currentPane(window);
    QVERIFY(pane);
    pane->splitCurrent(Qt::Vertical);
    QCoreApplication::processEvents();

    const auto panes = pane->paneInfos();
    QCOMPARE(panes.size(), 2);

    const QUuid shellPaneId = pane->activePaneId();
    auto *shellTerminal = pane->currentTerminal();
    QVERIFY(shellTerminal);

    triggerCommandSucceeded(shellTerminal);
    QTRY_COMPARE(shellTerminal->property("commandState").toInt(),
                 static_cast<int>(TerminalWidget::CommandState::Succeeded));

    const QUuid otherPaneId = panes.first().id == shellPaneId ? panes.last().id : panes.first().id;
    QVERIFY(pane->focusPane(otherPaneId));
    QCoreApplication::processEvents();

    QSignalSpy commandStateSpy(shellTerminal, &TerminalWidget::commandStateChanged);
    QVERIFY(commandStateSpy.isValid());

    QVERIFY(pane->focusPane(shellPaneId));
    QCoreApplication::processEvents();

    QCOMPARE(commandStateSpy.count(), 0);
    QCOMPARE(shellTerminal->property("commandState").toInt(),
             static_cast<int>(TerminalWidget::CommandState::Succeeded));
}

void TestMainWindow::testQuakeWindowUsesTopScreenGeometry() {
    QuakeWindow window;
    const QRect target = window.targetGeometry();
    const QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);

    const QRect available = screen->availableGeometry();
    QCOMPARE(target.x(), available.x());
    QCOMPARE(target.y(), available.y());
    QCOMPARE(target.width(), available.width());
    QCOMPARE(target.height(), qMax(1, available.height() * 2 / 5));
}

void TestMainWindow::testQuakeWindowPresentationFlags() {
    QuakeWindow window;

    QVERIFY(window.isQuakeMode());
    QVERIFY(window.windowFlags() & Qt::WindowStaysOnTopHint);
    QVERIFY(titlebar(window));
    QCOMPARE(titlebar(window)->height(), 0);
}

void TestMainWindow::testQuakeWindowShowAndHideUseTargetGeometry() {
    QuakeWindow window;
    window.debugSetAnimationDuration(0);

    window.hide();
    window.showQuake();
    QTRY_VERIFY(window.isVisible());
    QCOMPARE(window.geometry(), window.targetGeometry());

    window.hideQuake();
    QTRY_VERIFY(!window.isVisible());
}

void TestMainWindow::testQuakeWindowFocusLossHideHonorsSetting() {
    QuakeWindow window;
    window.debugSetAnimationDuration(0);
    window.showQuake();
    QTRY_VERIFY(window.isVisible());

    window.debugHandleActivationChange(false);
    QTRY_VERIFY(!window.isVisible());

    AppSettings::instance()->dsettings()->setOption(QStringLiteral("advanced.window.hideQuakeOnFocusLoss"), false);
    window.showQuake();
    QTRY_VERIFY(window.isVisible());

    window.debugHandleActivationChange(false);
    QVERIFY(window.isVisible());
}

void TestMainWindow::testManualBehaviorOpensBlankWindow() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestore", true);
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("manual"));

    SessionManager::instance().clearSnapshot();

    WindowSnapshot snap;
    snap.width = 800;
    snap.height = 600;
    snap.tabs.append(TabSnapshot{1, QStringLiteral("Saved tab"), SplitNode{}});
    QList<QPair<QString, TerminalWidget *>> noTerminals;
    SessionManager::instance().save(snap, noTerminals);
    QVERIFY2(SessionManager::instance().hasSnapshot(), "SessionManager::save() failed — snapshot not written");

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    SessionManager::instance().clearSnapshot();
}

void TestMainWindow::testRestoreSessionMenuActionDisabledWithoutSnapshot() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("manual"));

    SessionManager::instance().clearSnapshot();

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *action = window.findChild<QAction *>(QStringLiteral("restoreSessionAction"));
    QVERIFY(action);
    QCOMPARE(action->text(), QStringLiteral("Restore Previous Session"));
    QVERIFY(!action->isEnabled());
}

void TestMainWindow::testRestoreSessionMenuActionEnabledWithSnapshot() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestore", true);
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("manual"));

    SessionManager::instance().clearSnapshot();

    WindowSnapshot snap;
    snap.width = 800;
    snap.height = 600;
    snap.tabs.append(TabSnapshot{1, QStringLiteral("Saved tab"), SplitNode{}});
    QList<QPair<QString, TerminalWidget *>> noTerminals;
    SessionManager::instance().save(snap, noTerminals);
    QVERIFY2(SessionManager::instance().hasSnapshot(), "SessionManager::save() failed — snapshot not written");

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *action = window.findChild<QAction *>(QStringLiteral("restoreSessionAction"));
    QVERIFY(action);
    QVERIFY(action->isEnabled());

    SessionManager::instance().clearSnapshot();
}

void TestMainWindow::testRestoreSessionSwitchTabDoesNotCrash() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestore", true);
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("auto"));

    SessionManager::instance().clearSnapshot();

    WindowSnapshot snap;
    snap.width = 800;
    snap.height = 600;
    snap.tabs.append({1, QStringLiteral("Tab A"), SplitNode::terminal("aaa-aaa", "/tmp", "sh")});
    snap.tabs.append({2, QStringLiteral("Tab B"), SplitNode::terminal("bbb-bbb", "/tmp", "sh")});
    snap.tabs.append({3, QStringLiteral("Tab C"), SplitNode::terminal("ccc-ccc", "/tmp", "sh")});
    QList<QPair<QString, TerminalWidget *>> noTerminals;
    SessionManager::instance().save(snap, noTerminals);
    QVERIFY(SessionManager::instance().hasSnapshot());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 3);

    QTest::qWait(500);

    for (int i = 0; i < tabs->count(); ++i) {
        tabs->setCurrentIndex(i);
        QTest::qWait(50);
    }
    for (int i = tabs->count() - 1; i >= 0; --i) {
        tabs->setCurrentIndex(i);
        QTest::qWait(50);
    }

    auto *term = currentTerminal(window);
    QVERIFY(term);

    SessionManager::instance().clearSnapshot();
}

void TestMainWindow::testRestoreSessionWithSplitsSwitchTabDoesNotCrash() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestore", true);
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("auto"));

    SessionManager::instance().clearSnapshot();

    WindowSnapshot snap;
    snap.width = 800;
    snap.height = 600;
    snap.tabs.append({1, QStringLiteral("Single"), SplitNode::terminal("s1-s1s1", "/tmp", "sh")});
    snap.tabs.append({2, QStringLiteral("Split"),
                      SplitNode::split(Qt::Horizontal, {400, 400},
                                       {SplitNode::terminal("sp1-sp1", "/tmp", "sh"),
                                        SplitNode::terminal("sp2-sp2", "/tmp", "sh")})});
    snap.tabs.append(
        {3, QStringLiteral("Triple"),
         SplitNode::split(Qt::Vertical, {300, 300, 300},
                          {SplitNode::terminal("t1-t1t1", "/tmp", "sh"), SplitNode::terminal("t2-t2t2", "/tmp", "sh"),
                           SplitNode::terminal("t3-t3t3", "/tmp", "sh")})});
    QList<QPair<QString, TerminalWidget *>> noTerminals;
    SessionManager::instance().save(snap, noTerminals);
    QVERIFY(SessionManager::instance().hasSnapshot());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 3);

    QTest::qWait(500);

    for (int i = 0; i < tabs->count(); ++i) {
        tabs->setCurrentIndex(i);
        QTest::qWait(50);
    }
    for (int i = tabs->count() - 1; i >= 0; --i) {
        tabs->setCurrentIndex(i);
        QTest::qWait(50);
    }

    auto *term = currentTerminal(window);
    QVERIFY(term);

    SessionManager::instance().clearSnapshot();
}

void TestMainWindow::testRestoreFromSplitTreeDoesNotClosePaneWhenOldTerminalExits() {
    ExposedTermPane pane;
    pane.resize(1200, 800);
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));

    TerminalWidget *initialTerm = pane.currentTerminal();
    QVERIFY(initialTerm);

    QSignalSpy sessionClosedSpy(&pane, &TermPane::sessionClosed);
    QVERIFY(sessionClosedSpy.isValid());

    pane.restoreFromSplitTree(SplitNode::terminal("restored-uuid", "/tmp", "restored"));

    QCOMPARE(pane.paneInfos().size(), 1);
    QVERIFY(pane.currentTerminal() != initialTerm);
    QVERIFY(pane.currentTerminal() != nullptr);

    QVERIFY(QMetaObject::invokeMethod(initialTerm, "sessionClosed", Qt::DirectConnection));

    QCOMPARE(sessionClosedSpy.count(), 0);
    QCOMPARE(pane.paneInfos().size(), 1);
    QVERIFY(pane.currentTerminal() != nullptr);
}

void TestMainWindow::testControlServiceListsWindowTabsPanesAndContent() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *term = currentTerminal(window);
    QVERIFY(term);
    term->importVtContent(QByteArrayLiteral("agent-visible-content\n"));

    TerminalControlService service;
    const QJsonObject response = parseControlResponse(service.list());
    QVERIFY(response.value(QStringLiteral("ok")).toBool());

    const QJsonArray windows = response.value(QStringLiteral("windows")).toArray();
    QVERIFY(!windows.isEmpty());
    const QJsonObject windowObject = windows.first().toObject();
    QVERIFY(!windowObject.value(QStringLiteral("id")).toString().isEmpty());

    const QJsonArray tabs = windowObject.value(QStringLiteral("tabs")).toArray();
    QCOMPARE(tabs.size(), 1);
    const QJsonObject tabObject = tabs.first().toObject();
    QCOMPARE(tabObject.value(QStringLiteral("active")).toBool(), true);

    const QJsonArray panes = tabObject.value(QStringLiteral("panes")).toArray();
    QCOMPARE(panes.size(), 1);
    const QJsonObject paneObject = panes.first().toObject();
    QVERIFY(!paneObject.value(QStringLiteral("id")).toString().isEmpty());
    QCOMPARE(paneObject.value(QStringLiteral("active")).toBool(), true);
    QVERIFY(paneObject.value(QStringLiteral("content")).toString().contains(QStringLiteral("agent-visible-content")));
}

void TestMainWindow::testControlServiceCreatesTabAndSplit() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TerminalControlService service;
    QJsonObject response = parseControlResponse(service.list());
    const QString windowId =
        response.value(QStringLiteral("windows")).toArray().first().toObject().value(QStringLiteral("id")).toString();
    QVERIFY(!windowId.isEmpty());

    response = parseControlResponse(service.newTab(windowId));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);

    const QString paneId = firstPaneIdFromControlResponse(parseControlResponse(service.list()));
    response = parseControlResponse(service.split(paneId, QStringLiteral("horizontal")));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());

    response = parseControlResponse(service.list());
    const QJsonArray tabsAfterSplit =
        response.value(QStringLiteral("windows")).toArray().first().toObject().value(QStringLiteral("tabs")).toArray();
    bool foundSplitTab = false;
    for (const auto &tabValue : tabsAfterSplit) {
        if (tabValue.toObject().value(QStringLiteral("panes")).toArray().size() == 2) {
            foundSplitTab = true;
            break;
        }
    }
    QVERIFY(foundSplitTab);
}

void TestMainWindow::testControlServiceSendsTextAndExecutesCommand() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TerminalControlService service;
    const QString paneId = firstPaneIdFromControlResponse(parseControlResponse(service.list()));
    auto *pane = currentPane(window);
    QVERIFY(pane);
    auto *term = terminalForPaneId(*pane, QUuid::fromString(QStringLiteral("{%1}").arg(paneId)));
    QVERIFY(term);
    auto *session = ptySession(term);
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);

    QJsonObject response = parseControlResponse(service.send(paneId, QStringLiteral("typed text")));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 500);
    QCOMPARE(spy.takeFirst().at(0).toByteArray(), QByteArrayLiteral("typed text"));

    response = parseControlResponse(service.exec(paneId, QStringLiteral("printf control-ok")));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 500);
    QCOMPARE(spy.takeFirst().at(0).toByteArray(), QByteArrayLiteral("printf control-ok\n"));
}

void TestMainWindow::testControlServiceOpensTabWithWorkingDirectoryAndCommand() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TerminalControlService service;
    const QJsonObject response = parseControlResponse(service.openTab(dir.path(), QStringLiteral("sleep 30")));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    QVERIFY(!response.value(QStringLiteral("windowId")).toString().isEmpty());
    QVERIFY(!response.value(QStringLiteral("paneId")).toString().isEmpty());

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->currentIndex(), 1);

    bool paneListed = false;
    const QJsonArray windows = parseControlResponse(service.list()).value(QStringLiteral("windows")).toArray();
    for (const auto &windowValue : windows) {
        for (const auto &tabValue : windowValue.toObject().value(QStringLiteral("tabs")).toArray()) {
            for (const auto &paneValue : tabValue.toObject().value(QStringLiteral("panes")).toArray()) {
                if (paneValue.toObject().value(QStringLiteral("id")).toString()
                    == response.value(QStringLiteral("paneId")).toString())
                    paneListed = true;
            }
        }
    }
    QVERIFY(paneListed);

    auto *term = currentTerminal(window);
    QVERIFY(term);
    auto *session = ptySession(term);
    QVERIFY(session);
    QTRY_COMPARE(session->workingDirectory(), dir.path());
}

void TestMainWindow::testControlServiceOpenTabFailsWithoutWindow() {
    TerminalControlService service;
    const QJsonObject response = parseControlResponse(service.openTab(QString(), QString()));
    QVERIFY(!response.value(QStringLiteral("ok")).toBool());
    QCOMPARE(response.value(QStringLiteral("error")).toString(), QStringLiteral("no terminal window available"));
}

void TestMainWindow::testControlServiceOpenTabForwardsCallerEnvironment() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TerminalControlService service;
    const QJsonObject response = parseControlResponse(
        service.openTab(QString(), QStringLiteral("printf '%s' \"$QTGHOSTTY_ENV_MARKER\"; sleep 30"),
                        QStringList{QStringLiteral("QTGHOSTTY_ENV_MARKER=forwarded-env-value")}));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());

    const QString paneId = response.value(QStringLiteral("paneId")).toString();
    QVERIFY(!paneId.isEmpty());

    // The command runs inside the pane; its output must come from the
    // forwarded environment rather than this process's (unset) one.
    QTRY_VERIFY_WITH_TIMEOUT(paneContentContains(service, paneId, QStringLiteral("forwarded-env-value")), 5000);
}

void TestMainWindow::testControlServiceOpenTabCreatesWindowViaFactory() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QPointer<MainWindow> createdWindow;
    TerminalControlService service([&](const StartupOptions &options) {
        auto *window = new MainWindow(options);
        window->setAttribute(Qt::WA_DeleteOnClose);
        createdWindow = window;
        return window;
    });

    const QJsonObject response = parseControlResponse(service.openTab(dir.path(), QString(), QStringList{}));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    QVERIFY(!createdWindow.isNull());
    QVERIFY(!response.value(QStringLiteral("windowId")).toString().isEmpty());

    // The requested session becomes the window's initial tab, not a second one.
    auto *tabs = tabBar(*createdWindow);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    auto *term = currentTerminal(*createdWindow);
    QVERIFY(term);
    auto *session = ptySession(term);
    QVERIFY(session);
    QTRY_COMPARE(session->workingDirectory(), dir.path());

    delete createdWindow;
}

void TestMainWindow::testControlServiceOpenTabWithEnvironmentSkipsSessionRestore() {
    auto *settings = AppSettings::instance();
    settings->dsettings()->setOption("advanced.session.sessionRestore", true);
    settings->dsettings()->setOption("advanced.session.sessionRestoreBehavior", QStringLiteral("auto"));

    SessionManager::instance().clearSnapshot();
    WindowSnapshot snap;
    snap.width = 800;
    snap.height = 600;
    snap.tabs.append({1, QStringLiteral("Tab A"), SplitNode::terminal("aaa-aaa", "/tmp", "sh")});
    snap.tabs.append({2, QStringLiteral("Tab B"), SplitNode::terminal("bbb-bbb", "/tmp", "sh")});
    QList<QPair<QString, TerminalWidget *>> noTerminals;
    SessionManager::instance().save(snap, noTerminals);
    QVERIFY(SessionManager::instance().hasSnapshot());

    QPointer<MainWindow> createdWindow;
    TerminalControlService service([&](const StartupOptions &options) {
        auto *window = new MainWindow(options);
        createdWindow = window;
        return window;
    });

    // Environment-only forwarded request: the requested terminal must open
    // as the single initial tab instead of restoring the two-tab snapshot.
    const QJsonObject response = parseControlResponse(
        service.openTab(QString(), QString(), QStringList{QStringLiteral("QTGHOSTTY_ENV_ONLY=1")}));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());
    QVERIFY(!createdWindow.isNull());

    auto *tabs = tabBar(*createdWindow);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 1);

    SessionManager::instance().clearSnapshot();
    delete createdWindow;
}

void TestMainWindow::testControlServiceOpenTabSkipsQuakeWindow() {
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QuakeWindow quakeWindow;

    TerminalControlService service;
    const QJsonObject response = parseControlResponse(service.openTab(QString(), QString()));
    QVERIFY(response.value(QStringLiteral("ok")).toBool());

    auto *tabs = tabBar(window);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);

    auto *quakeStack = quakeWindow.findChild<QStackedWidget *>();
    QVERIFY(quakeStack);
    QCOMPARE(quakeStack->count(), 1);
}

void TestMainWindow::testControlServiceReleasesNameWhenObjectRegistrationFails() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        QSKIP("A session D-Bus is required for this test");
    // When another process owns the name, service registration fails before
    // the object-registration path under test is ever reached.
    if (TerminalControlService::serviceNameOwned())
        QSKIP("The control service name is owned by another process");

    QObject pathBlocker;
    const QString objectPath = QStringLiteral("/org/deepin/TerminalGhostty/Control");
    QVERIFY(bus.registerObject(objectPath, &pathBlocker));
    const auto unregisterObject = qScopeGuard([&] { bus.unregisterObject(objectPath); });

    TerminalControlService service;
    QString error;
    QVERIFY(!service.registerOnSessionBus(&error));
    QVERIFY(!TerminalControlService::serviceNameOwned());
}

int main(int argc, char *argv[]) {
    DApplication app(argc, argv);
    applyApplicationMetadata(app);
    TestMainWindow tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "test_main_window.moc"
