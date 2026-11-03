#include "TermPane.h"

#include "AppSettings.h"
#include "PageSearchBar.h"
#include "ProcessIcon.h"
#include "PtySession.h"
#include "TabTitleFormat.h"
#include "TerminalScrollContainer.h"
#include "TerminalWidget.h"
#include "ThemeLoader.h"
#include "logging/Logging.h"
#include "remote/ServerConfig.h"

#include <DDialog>
#include <DGuiApplicationHelper>
#include <QActionGroup>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDebug>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QScopeGuard>
#include <QScreen>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kTerminalContentPadding = 12;
constexpr qreal kDividerBlendRatio = 0.08;
constexpr int kForegroundProcessSettleMs = 250;

QColor blendedDividerColor(const QColor &background, const QColor &foreground) {
    const auto blendChannel = [](int backgroundChannel, int foregroundChannel) {
        return qRound(backgroundChannel * (1.0 - kDividerBlendRatio) + foregroundChannel * kDividerBlendRatio);
    };
    return QColor(blendChannel(background.red(), foreground.red()),
                  blendChannel(background.green(), foreground.green()),
                  blendChannel(background.blue(), foreground.blue()));
}

Qt::KeyboardModifiers normalizedModifiers(Qt::KeyboardModifiers modifiers) {
    return modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
}

bool matchesShortcut(const QKeyEvent *event, const QKeySequence &shortcut) {
    if (!event || shortcut.isEmpty())
        return false;

    const Qt::KeyboardModifiers eventModifiers = normalizedModifiers(event->modifiers());
    const auto eventKey = static_cast<Qt::Key>(event->key());

    for (qsizetype i = 0; i < shortcut.count(); ++i) {
        const QKeyCombination combination = shortcut[i];
        if (combination.key() != eventKey)
            continue;
        if (normalizedModifiers(combination.keyboardModifiers()) == eventModifiers)
            return true;
    }

    return false;
}

QUuid ensurePaneId(TerminalWidget *term) {
    const QVariant existing = term->property("paneId");
    if (existing.isValid())
        return existing.toUuid();

    const QUuid id = QUuid::createUuid();
    term->setProperty("paneId", id);
    return id;
}

QString paneTitle(TerminalWidget *term) {
    return term->property("currentTitle").toString();
}

constexpr auto kTabTitleFormatProperty = "tabTitleFormat";
constexpr auto kRemoteTabTitleFormatProperty = "remoteTabTitleFormat";

int nextSessionNumber() {
    static int sessionNumber = 0;
    return ++sessionNumber;
}

QString effectiveTabTitleFormat(const TerminalWidget *term, bool remote) {
    const QVariant value = term->property(remote ? kRemoteTabTitleFormatProperty : kTabTitleFormatProperty);
    if (value.isValid())
        return value.toString();
    auto *settings = AppSettings::instance();
    return remote ? settings->remoteTabTitleFormat() : settings->tabTitleFormat();
}

constexpr auto kRemoteSessionActiveProperty = "remoteSessionActive";
constexpr auto kRemoteSessionTimerName = "remoteSessionTimer";
constexpr int kRemoteSessionPollIntervalMs = 500;
constexpr int kRemoteSessionStartPolls = 20;

bool formatUses(const QString &format, char key) {
    return format.contains(QStringLiteral("%") + QLatin1Char(key));
}

QString computeTabTitle(const TerminalWidget *term) {
    const bool remote = term->property(kRemoteSessionActiveProperty).toBool();
    const QString format = effectiveTabTitleFormat(term, remote);

    // Only gather the values the format refers to; some need /proc or
    // passwd lookups and titles are recomputed on every shell event.
    TabTitleContext context;
    context.shellTitle = term->property("shellTitle").toString();
    context.sessionNumber = term->property("sessionNumber").toInt();
    if (remote) {
        context.userName = term->property("remoteUser").toString();
        context.hostName = term->property("remoteHost").toString();
    } else {
        if (formatUses(format, 'n'))
            context.programName = term->foregroundProcessName();
        if (formatUses(format, 'd') || formatUses(format, 'D'))
            context.workingDirectory = term->workingDirectory();
        if (formatUses(format, 'u') || formatUses(format, 'U'))
            context.userName = localUserName();
        if (formatUses(format, 'h'))
            context.hostName = localHostName();
    }

    const QString title = formatTabTitle(format, context);
    return title.trimmed().isEmpty() ? QString() : title;
}

void applySnapshotTitleFormats(TerminalWidget *term, const SplitNode &node) {
    if (node.tabTitleFormat)
        term->setProperty(kTabTitleFormatProperty, *node.tabTitleFormat);
    if (node.remoteTabTitleFormat)
        term->setProperty(kRemoteTabTitleFormatProperty, *node.remoteTabTitleFormat);
}

std::optional<QString> titleFormatOverride(const TerminalWidget *term, const char *property) {
    const QVariant value = term->property(property);
    return value.isValid() ? std::optional<QString>(value.toString()) : std::nullopt;
}

QString iconNameForPane(TerminalWidget *term) {
    if (!term)
        return QStringLiteral("terminal");

    const QString icon = processIconName(term->foregroundProcessName(), term->foregroundProcessArguments());
    return icon.isEmpty() ? QStringLiteral("terminal") : icon;
}

TerminalWidget *firstTerminalWidget(QWidget *widget) {
    if (!widget)
        return nullptr;

    if (auto *term = qobject_cast<TerminalWidget *>(widget))
        return term;

    if (auto *container = qobject_cast<TerminalScrollContainer *>(widget))
        return container->terminal();

    if (auto *splitter = qobject_cast<QSplitter *>(widget)) {
        for (int i = 0; i < splitter->count(); ++i) {
            if (auto *term = firstTerminalWidget(splitter->widget(i)))
                return term;
        }
    }

    return nullptr;
}

void collectTerminalWidgetsInVisualOrder(QWidget *widget, QList<TerminalWidget *> &terminals) {
    if (!widget)
        return;

    if (auto *term = qobject_cast<TerminalWidget *>(widget)) {
        terminals.append(term);
        return;
    }

    if (auto *container = qobject_cast<TerminalScrollContainer *>(widget)) {
        terminals.append(container->terminal());
        return;
    }

    if (auto *splitter = qobject_cast<QSplitter *>(widget)) {
        for (int i = 0; i < splitter->count(); ++i)
            collectTerminalWidgetsInVisualOrder(splitter->widget(i), terminals);
    }
}

TerminalScrollContainer *containerForTerminal(TerminalWidget *term) {
    return term ? qobject_cast<TerminalScrollContainer *>(term->parentWidget()) : nullptr;
}

QWidget *layoutWidgetForTerminal(TerminalWidget *term) {
    if (auto *container = containerForTerminal(term))
        return container;
    return term;
}

QSplitter *splitterContainingWidget(QWidget *root, QWidget *target) {
    if (!root || !target)
        return nullptr;

    auto *splitter = qobject_cast<QSplitter *>(root);
    if (!splitter)
        return nullptr;

    for (int i = 0; i < splitter->count(); ++i) {
        QWidget *child = splitter->widget(i);
        if (child == target)
            return splitter;
        if (auto *nested = splitterContainingWidget(child, target))
            return nested;
    }

    return nullptr;
}

class ScopedUpdatesBlocker {
public:
    explicit ScopedUpdatesBlocker(QWidget *widget) : m_widget(widget), m_wasUpdatesEnabled(widget->updatesEnabled()) {
        if (m_wasUpdatesEnabled)
            m_widget->setUpdatesEnabled(false);
    }

    ~ScopedUpdatesBlocker() {
        if (m_wasUpdatesEnabled)
            m_widget->setUpdatesEnabled(true);
    }

private:
    QWidget *m_widget = nullptr;
    bool m_wasUpdatesEnabled = false;
};

SplitNode buildSplitTreeFromWidget(QWidget *widget) {
    TerminalWidget *term = nullptr;
    if (auto *container = qobject_cast<TerminalScrollContainer *>(widget))
        term = container->terminal();
    else
        term = qobject_cast<TerminalWidget *>(widget);
    if (term) {
        SplitNode node = SplitNode::terminal(term->property("paneId").toUuid().toString(QUuid::WithoutBraces),
                                             term->workingDirectory(), term->property("currentTitle").toString());
        node.tabTitleFormat = titleFormatOverride(term, kTabTitleFormatProperty);
        node.remoteTabTitleFormat = titleFormatOverride(term, kRemoteTabTitleFormatProperty);
        return node;
    }
    if (auto *splitter = qobject_cast<QSplitter *>(widget)) {
        QList<SplitNode> children;
        for (int i = 0; i < splitter->count(); ++i)
            children.append(buildSplitTreeFromWidget(splitter->widget(i)));
        return SplitNode::split(splitter->orientation(), splitter->sizes(), children);
    }
    return SplitNode::terminal({}, {}, {});
}

void limitMenuHeightToScreen(QMenu *menu) {
    if (!menu)
        return;
    if (QScreen *screen = menu->screen()) {
        const int maxHeight = static_cast<int>(screen->availableGeometry().height() * 0.8);
        menu->setMaximumHeight(maxHeight);
    }
}

} // namespace

TermPane::TermPane(const std::optional<PtySession::StartOptions> &initialSessionOptions, QWidget *parent)
    : QWidget(parent), m_initialSessionOptions(initialSessionOptions) {
    m_layout = new QVBoxLayout(this);
    m_layout->setSpacing(0);
    m_layout->setContentsMargins(0, 0, 0, 0);

    auto *term = createTerminal();
    m_layout->addWidget(layoutWidgetForTerminal(term));
    m_rootWidget = layoutWidgetForTerminal(term);
    setCurrentTerminal(term);

    m_searchBar = new PageSearchBar(this);
    connect(m_searchBar, &PageSearchBar::findNext, this, &TermPane::onSearchFindNext);
    connect(m_searchBar, &PageSearchBar::findPrev, this, &TermPane::onSearchFindPrev);
    connect(m_searchBar, &PageSearchBar::keywordChanged, this, &TermPane::onSearchKeywordChanged);
    connect(m_searchBar, &PageSearchBar::closeSearchBar, this, &TermPane::hideSearchBar);

    connect(AppSettings::instance(), &AppSettings::tabTitleFormatChanged, this, [this]() {
        for (auto *term : findChildren<TerminalWidget *>())
            refreshTerminalTitle(term);
    });
}

namespace {

int programStatusUrgency(ProgramStatus::State state) {
    switch (state) {
        case ProgramStatus::State::Blocked:
            return 4;
        case ProgramStatus::State::Error:
            return 3;
        case ProgramStatus::State::Working:
            return 2;
        case ProgramStatus::State::Done:
            return 1;
        case ProgramStatus::State::Idle:
            break;
    }
    return 0;
}

std::optional<ProgramStatus> mostUrgentProgramStatus(const QList<ProgramStatus> &records) {
    std::optional<ProgramStatus> result;
    for (const ProgramStatus &record : records) {
        if (!result) {
            result = record;
            continue;
        }
        const int urgency = programStatusUrgency(record.state);
        const int currentUrgency = programStatusUrgency(result->state);
        if (urgency > currentUrgency || (urgency == currentUrgency && record.sequence > result->sequence))
            result = record;
    }
    return result;
}

void acknowledgeProgramStatusesIfSeen(TerminalWidget *term) {
    // done and error records only need to stay until the user has seen them.
    if (term && term->hasFocus() && term->isVisible())
        term->acknowledgeProgramStatuses();
}

} // namespace

QList<TermPane::PaneInfo> TermPane::paneInfos() const {
    QList<PaneInfo> infos;
    const QList<TerminalWidget *> terminals = terminalsInVisualOrder();
    infos.reserve(terminals.size());
    for (TerminalWidget *term : terminals) {
        PaneInfo info;
        info.id = term->property("paneId").toUuid();
        info.title = paneTitle(term);
        info.iconName = iconNameForPane(term);
        info.isActive = (term == m_currentTerm);
        info.commandState = static_cast<TerminalWidget::CommandState>(term->property("commandState").toInt());
        info.programStatus = mostUrgentProgramStatus(term->programStatuses());
        infos.append(info);
    }
    return infos;
}

QJsonArray TermPane::controlPaneSnapshots() const {
    QJsonArray panes;
    const QList<TerminalWidget *> terminals = terminalsInVisualOrder();
    for (TerminalWidget *term : terminals) {
        QJsonObject pane;
        pane.insert(QStringLiteral("id"), term->property("paneId").toUuid().toString(QUuid::WithoutBraces));
        pane.insert(QStringLiteral("title"), paneTitle(term));
        pane.insert(QStringLiteral("active"), term == m_currentTerm);
        pane.insert(QStringLiteral("cwd"), term->workingDirectory());
        pane.insert(QStringLiteral("command"), term->property("shellCommand").toString());
        pane.insert(QStringLiteral("content"), term->visibleText());
        panes.append(pane);
    }
    return panes;
}

QUuid TermPane::activePaneId() const {
    if (!m_currentTerm)
        return {};
    return m_currentTerm->property("paneId").toUuid();
}

bool TermPane::focusPane(const QUuid &paneId) {
    for (TerminalWidget *term : terminalsInVisualOrder()) {
        if (term->property("paneId").toUuid() != paneId)
            continue;
        setCurrentTerminal(term);
        term->setFocus();
        return true;
    }
    return false;
}

int TermPane::runningTerminalCount() const {
    int count = 0;
    for (TerminalWidget *term : findChildren<TerminalWidget *>()) {
        if (term->hasRunningProcess())
            ++count;
    }
    return count;
}

void TermPane::acknowledgeProgramStatuses() {
    for (auto *term : findChildren<TerminalWidget *>())
        term->acknowledgeProgramStatuses();
}

TerminalWidget *TermPane::currentTerminal() const {
    return m_currentTerm;
}

TerminalWidget *TermPane::createTerminal(const std::optional<PtySession::StartOptions> &options) {
    auto *container = new TerminalScrollContainer(this);
    auto *term = container->terminal();
    term->setContentsMargins(kTerminalContentPadding, kTerminalContentPadding, kTerminalContentPadding,
                             kTerminalContentPadding);

    ensurePaneId(term);
    if (m_initialSessionOptions) {
        term->setStartOptions(*m_initialSessionOptions);
        m_startupTerminal = term;
        m_initialSessionOptions.reset();
    } else if (options) {
        term->setStartOptions(*options);
    }
    term->initialize();
    term->setProperty("sessionNumber", nextSessionNumber());
    term->setProperty("currentTitle", computeTabTitle(term));

    auto *settings = AppSettings::instance();
    term->setTerminalFont(settings->terminalFont());
    term->setCursorShape(settings->cursorShape());
    term->setCursorBlinkEnabled(settings->cursorBlink());
    term->setScrollbackLines(settings->scrollbackLines());

    auto themes = ThemeLoader::loadThemes();
    QString scheme = settings->colorScheme();
    if (scheme == QStringLiteral("system")) {
        auto colorType = DGuiApplicationHelper::instance()->themeType();
        scheme = colorType == DGuiApplicationHelper::DarkType ? QStringLiteral("dark") : QStringLiteral("light");
    }
    const TerminalTheme theme = ThemeLoader::findTheme(themes, scheme);
    term->applyTheme(theme);
    if (m_splitterHandleStyleSheet.isEmpty())
        m_splitterHandleStyleSheet = splitterHandleStyleSheet(theme.background, theme.foreground);

    term->installEventFilter(this);
    setupTerminalConnections(term);

    if (m_currentTerm)
        term->setOpacity(m_currentTerm->opacity());

    return term;
}

void TermPane::showPasteConfirmation(TerminalWidget *term, quint64 requestId, const QString &preview) {
    for (auto *previous : term->findChildren<Dtk::Widget::DDialog *>(QStringLiteral("pasteConfirmationDialog"),
                                                                     Qt::FindDirectChildrenOnly))
        previous->close();
    auto *dialog = new Dtk::Widget::DDialog(tr("Confirm paste"),
                                            tr("This text may execute commands. Paste it into the terminal?"), term);
    dialog->setObjectName(QStringLiteral("pasteConfirmationDialog"));
    dialog->setWindowModality(Qt::NonModal);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setTextFormat(Qt::PlainText);
    auto *text = new QPlainTextEdit(dialog);
    text->setReadOnly(true);
    text->setPlainText(preview);
    dialog->addContent(text);
    dialog->addButton(tr("Cancel"), true, Dtk::Widget::DDialog::ButtonNormal);
    dialog->addButton(tr("Paste"), false, Dtk::Widget::DDialog::ButtonWarning);
    const QPointer<Dtk::Widget::DDialog> guardedDialog(dialog);
    const QPointer<TerminalWidget> guardedTerminal(term);
    connect(dialog, &Dtk::Widget::DDialog::buttonClicked, term, [guardedTerminal, guardedDialog, requestId](int index) {
        if (guardedTerminal && guardedDialog && guardedDialog->isVisible())
            guardedTerminal->confirmPaste(requestId, index == 1);
    });
    connect(dialog, &QDialog::finished, term, [guardedTerminal, requestId]() {
        if (guardedTerminal)
            guardedTerminal->confirmPaste(requestId, false);
    });
    connect(term, &TerminalWidget::pasteConfirmationFinished, dialog, [guardedDialog, requestId](quint64 finishedId) {
        if (guardedDialog && requestId == finishedId)
            guardedDialog->close();
    });
    connect(term, &TerminalWidget::sessionClosed, dialog, &QDialog::close);
    dialog->show();
}

void TermPane::setupTerminalConnections(TerminalWidget *term) {
    term->setClipboardPermissionProvider([term](TerminalWidget::ClipboardPermissionRequest request) {
        static bool activeDialog = false;
        if (activeDialog)
            return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Busy, false};
        activeDialog = true;
        auto guard = qScopeGuard([] { activeDialog = false; });
        Dtk::Widget::DDialog dialog(TermPane::tr("Allow clipboard access?"),
                                    TermPane::tr("A program in this terminal wants to read the clipboard."), term);
        dialog.setObjectName(QStringLiteral("clipboardPermissionDialog"));
        dialog.setTextFormat(Qt::PlainText);
        auto *text = new QPlainTextEdit(&dialog);
        text->setObjectName(QStringLiteral("clipboardTextPreview"));
        text->setReadOnly(true);
        text->setPlainText(QString::fromUtf8(request.contents.value(QStringLiteral("text/plain")).left(4096)));
        dialog.addContent(text);
        const auto png = request.contents.value(QStringLiteral("image/png"));
        if (!png.isEmpty()) {
            QBuffer buffer;
            buffer.setData(png);
            buffer.open(QIODevice::ReadOnly);
            QImageReader reader(&buffer, "PNG");
            const QSize size = reader.size();
            if (size.isValid() && size.width() <= 8192 && size.height() <= 8192
                && qint64(size.width()) * size.height() <= 16 * 1024 * 1024) {
                reader.setScaledSize(size.scaled(QSize(480, 240), Qt::KeepAspectRatio));
                const QImage image = reader.read();
                if (!image.isNull()) {
                    auto *preview = new QLabel(&dialog);
                    preview->setObjectName(QStringLiteral("clipboardImagePreview"));
                    preview->setPixmap(QPixmap::fromImage(image));
                    dialog.addContent(preview);
                }
            }
        }
        auto *remember = new QCheckBox(TermPane::tr("Remember for this terminal session"), &dialog);
        remember->setObjectName(QStringLiteral("clipboardRemember"));
        remember->setChecked(false);
        remember->setVisible(request.canRemember);
        if (request.canRemember)
            dialog.addContent(remember);
        dialog.addButton(TermPane::tr("Cancel"), true, Dtk::Widget::DDialog::ButtonNormal);
        dialog.addButton(TermPane::tr("Allow"), false, Dtk::Widget::DDialog::ButtonRecommend);
        const bool allowed = dialog.exec() == 1;
        return TerminalWidget::ClipboardPermissionResponse{allowed ? TerminalWidget::ClipboardDecision::Allow
                                                                   : TerminalWidget::ClipboardDecision::Deny,
                                                           allowed && request.canRemember && remember->isChecked()};
    });
    connect(
        term, &TerminalWidget::pasteConfirmationRequested, this,
        [this, term](quint64 requestId, const QString &preview) { showPasteConfirmation(term, requestId, preview); });
    connect(term, &TerminalWidget::terminalTitleChanged, this, [this, term](const QString &title) {
        term->setProperty("shellTitle", title);
        refreshTerminalTitle(term);
    });
    connect(term, &TerminalWidget::workingDirectoryChanged, this,
            [this, term](const QString &) { refreshTerminalTitle(term); });
    connect(term, &TerminalWidget::sessionExited, this, [this, term](int exitCode) {
        if (term == m_startupTerminal) {
            m_startupTerminal = nullptr;
            Q_EMIT startupSessionExited(exitCode);
        }
    });
    connect(term, &TerminalWidget::shellCommandChanged, this, [this, term](const QString &command) {
        // Notify the pane even when the title is unchanged so its icon
        // follows the new command.
        const auto notifyPane = [this, term]() {
            if (!refreshTerminalTitle(term))
                Q_EMIT paneTitleChanged(ensurePaneId(term), paneTitle(term));
        };
        notifyPane();
        // The shell reports a command before forking it; look again once the
        // program owns the foreground so the icon and %n title catch up.
        if (!command.isEmpty())
            QTimer::singleShot(kForegroundProcessSettleMs, term, notifyPane);
    });
    connect(term, &TerminalWidget::commandStateChanged, this, [this, term](TerminalWidget::CommandState state) {
        refreshTerminalTitle(term);
        Q_EMIT paneCommandStateChanged(ensurePaneId(term), state);
    });
    connect(term, &TerminalWidget::programStatusChanged, this, [this, term]() {
        acknowledgeProgramStatusesIfSeen(term);
        Q_EMIT paneProgramStatusChanged(ensurePaneId(term));
    });
    connect(term, &TerminalWidget::desktopNotificationRequested, this,
            [this, term](const QString &title, const QString &body) {
                QString summary = title;
                if (summary.isEmpty())
                    summary = paneTitle(term);
                if (summary.isEmpty())
                    summary = tr("Terminal");
                Q_EMIT desktopNotificationRequested(summary, body);
            });
    connect(term, &TerminalWidget::sessionClosed, this, [this, term]() { removeTerminal(term); });
    connect(term, &TerminalWidget::focusGained, this, [this, term]() {
        setCurrentTerminal(term);
        term->acknowledgeProgramStatuses();
    });
    connect(term, &TerminalWidget::linkActivated, this,
            [](const QString &uri) { QDesktopServices::openUrl(QUrl::fromUserInput(uri)); });
}

void TermPane::setCurrentTerminal(TerminalWidget *term) {
    if (m_currentTerm == term)
        return;
    m_currentTerm = term;
    Q_EMIT currentTerminalChanged(term);
    Q_EMIT activePaneChanged(activePaneId());
}

void TermPane::splitCurrent(Qt::Orientation orientation) {
    if (!m_currentTerm)
        return;

    std::optional<PtySession::StartOptions> options;
    QString cwd = m_currentTerm->workingDirectory();
    if (!cwd.isEmpty())
        options = PtySession::StartOptions{{}, cwd};

    TerminalWidget *newTerm = createTerminal(options);
    splitTerminal(m_currentTerm, newTerm, orientation);
    setCurrentTerminal(newTerm);
    notifyPaneStructureChanged();
}

void TermPane::closeCurrentSplit() {
    removeTerminal(m_currentTerm);
}

void TermPane::removeTerminal(TerminalWidget *term) {
    if (!term)
        return;

    if (term->isTerminalBusy()) {
        const QPointer<TerminalWidget> guarded(term);
        connect(
            term, &TerminalWidget::terminalIdle, this,
            [this, guarded] {
                if (guarded)
                    removeTerminal(guarded);
            },
            Qt::SingleShotConnection);
        return;
    }
    const bool removedTermWasCurrent = (m_currentTerm == term);
    QWidget *termWidget = layoutWidgetForTerminal(term);
    auto *splitter = splitterContainingWidget(m_rootWidget, termWidget);
    if (!splitter) {
        if (m_rootWidget != termWidget) {
            qCInfo(appLog) << "Ignoring removeTerminal for terminal not in pane widget tree";
            return;
        }

        if (removedTermWasCurrent)
            m_currentTerm = nullptr;
        m_rootWidget = nullptr;
        m_layout->removeWidget(termWidget);
        termWidget->deleteLater();
        Q_EMIT sessionClosed();
        if (!m_currentTerm)
            Q_EMIT activePaneChanged({});
        notifyPaneStructureChanged();
        return;
    }

    ScopedUpdatesBlocker updatesBlocker(this);
    int index = splitter->indexOf(termWidget);
    if (index < 0)
        return;
    QList<int> sizes = splitter->sizes();
    const int removedSize = sizes.value(index, 0);
    TerminalWidget *replacementTerm = nullptr;
    if (removedTermWasCurrent) {
        QList<QWidget *> remainingWidgets;
        for (int i = 0; i < splitter->count(); ++i) {
            QWidget *child = splitter->widget(i);
            if (child != termWidget)
                remainingWidgets.append(child);
        }

        if (!remainingWidgets.isEmpty()) {
            const int replacementIndex = index > 0 ? index - 1 : 0;
            replacementTerm = firstTerminalWidget(remainingWidgets.at(replacementIndex));
        }
    }

    termWidget->setParent(nullptr);
    termWidget->deleteLater();

    sizes.removeAt(index);
    if (!sizes.isEmpty()) {
        const int recipientIndex = qMax(0, index - 1);
        sizes[recipientIndex] += removedSize;
        splitter->setSizes(sizes);
    }

    promoteSingleChildSplitter(splitter);

    // Update current terminal if the removed one was current
    if (removedTermWasCurrent) {
        if (replacementTerm && replacementTerm != term) {
            setCurrentTerminal(replacementTerm);
            replacementTerm->setFocus();
        } else {
            QList<TerminalWidget *> remainingTerminals = terminalsInVisualOrder();
            remainingTerminals.removeAll(term);
            if (!remainingTerminals.isEmpty()) {
                TerminalWidget *newCurrentTerm = remainingTerminals.first();
                setCurrentTerminal(newCurrentTerm);
                newCurrentTerm->setFocus();
            } else {
                m_currentTerm = nullptr;
                Q_EMIT activePaneChanged({});
            }
        }
    }

    notifyPaneStructureChanged();
}

QSplitter *TermPane::createPaneSplitter(Qt::Orientation orientation) {
    auto *splitter = new QSplitter(orientation, this);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(1);
    splitter->setStyleSheet(m_splitterHandleStyleSheet);
    return splitter;
}

QString TermPane::splitterHandleStyleSheet(const QColor &background, const QColor &foreground) {
    const QColor divider = blendedDividerColor(background, foreground);
    return QStringLiteral("QSplitter::handle { background-color: %1; }").arg(divider.name(QColor::HexRgb));
}

void TermPane::refreshDividerStyles(const QColor &background, const QColor &foreground) {
    m_splitterHandleStyleSheet = splitterHandleStyleSheet(background, foreground);
    for (auto *splitter : findChildren<QSplitter *>())
        splitter->setStyleSheet(m_splitterHandleStyleSheet);
}

QList<TerminalWidget *> TermPane::terminalsInVisualOrder() const {
    QList<TerminalWidget *> terminals;
    collectTerminalWidgetsInVisualOrder(m_rootWidget, terminals);
    return terminals;
}

void TermPane::splitTerminal(TerminalWidget *term, TerminalWidget *newTerm, Qt::Orientation orientation) {
    QWidget *termWidget = layoutWidgetForTerminal(term);
    QWidget *newTermWidget = layoutWidgetForTerminal(newTerm);
    auto *splitter = splitterContainingWidget(m_rootWidget, termWidget);
    ScopedUpdatesBlocker updatesBlocker(splitter ? static_cast<QWidget *>(splitter) : static_cast<QWidget *>(this));

    auto *newSplitter = createPaneSplitter(orientation);
    if (splitter) {
        const int index = splitter->indexOf(termWidget);
        if (index < 0)
            return;
        const QList<int> sizes = splitter->sizes();
        newSplitter->setGeometry(termWidget->geometry());
        splitter->replaceWidget(index, newSplitter);
        newSplitter->addWidget(termWidget);
        newSplitter->addWidget(newTermWidget);
        newSplitter->setSizes({1, 1});
        splitter->setSizes(sizes);
        return;
    }

    m_layout->removeWidget(termWidget);
    termWidget->setParent(nullptr);
    newSplitter->addWidget(termWidget);
    newSplitter->addWidget(newTermWidget);
    newSplitter->setSizes({1, 1});

    m_layout->addWidget(newSplitter);
    m_rootWidget = newSplitter;
}

void TermPane::promoteSingleChildSplitter(QSplitter *splitter) {
    if (!splitter || splitter->count() != 1)
        return;

    QWidget *remaining = splitter->widget(0);

    auto *parentSplitter = qobject_cast<QSplitter *>(splitter->parentWidget());
    if (parentSplitter) {
        const int parentIndex = parentSplitter->indexOf(splitter);
        QList<int> sizes = parentSplitter->sizes();
        parentSplitter->replaceWidget(parentIndex, remaining);
        parentSplitter->setSizes(sizes);
    } else {
        remaining->setParent(nullptr);
        m_layout->removeWidget(splitter);
        m_layout->addWidget(remaining);
        m_rootWidget = remaining;
    }

    splitter->deleteLater();
}

void TermPane::notifyPaneStructureChanged() {
    if (m_deferPaneStructureChanged) {
        m_pendingPaneStructureChanged = true;
        return;
    }

    Q_EMIT paneStructureChanged();
}

void TermPane::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (m_searchBar && m_searchBar->isVisible())
        m_searchBar->move(width() - m_searchBar->width(), 0);
}

bool TermPane::eventFilter(QObject *watched, QEvent *event) {
    auto *term = qobject_cast<TerminalWidget *>(watched);
    if (!term)
        return false;

    if (event->type() == QEvent::ContextMenu) {
        auto *contextMenuEvent = static_cast<QContextMenuEvent *>(event);
        setCurrentTerminal(term);
        showTerminalContextMenu(term, contextMenuEvent->globalPos());
        return true;
    }

    if (event->type() != QEvent::KeyPress)
        return false;

    auto *keyEvent = static_cast<QKeyEvent *>(event);
    auto *settings = AppSettings::instance();

    if (matchesShortcut(keyEvent, settings->shortcut("find"))) {
        showSearchBar();
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("copy"))) {
        term->copyToClipboard();
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("paste"))) {
        term->pasteFromClipboard();
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("select_all"))) {
        term->selectAll();
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("zoom_in"))) {
        term->zoomIn();
        settings->setTerminalFont(term->terminalFont());
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("zoom_out"))) {
        term->zoomOut();
        settings->setTerminalFont(term->terminalFont());
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("default_size"))) {
        const QFont defaultFont = settings->defaultTerminalFont();
        term->setTerminalFont(defaultFont);
        settings->resetFontSize();
        return true;
    }

    // Workspace navigation and close — intercept before TerminalWidget sends to PTY
    if (matchesShortcut(keyEvent, settings->shortcut("select_upper_workspace"))) {
        focusNavigation(Qt::TopEdge);
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("select_lower_workspace"))) {
        focusNavigation(Qt::BottomEdge);
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("select_left_workspace"))) {
        focusNavigation(Qt::LeftEdge);
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("select_right_workspace"))) {
        focusNavigation(Qt::RightEdge);
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("close_workspace"))) {
        closeCurrentSplit();
        return true;
    }
    if (matchesShortcut(keyEvent, settings->shortcut("close_other_workspaces"))) {
        closeOtherTerminals();
        return true;
    }
    if (keyEvent->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
        auto *settings = AppSettings::instance();
        if (keyEvent->key() == Qt::Key_Up) {
            qreal current = settings->opacity();
            settings->setOpacity(qMin(1.0, current + 0.05));
            return true;
        }
        if (keyEvent->key() == Qt::Key_Down) {
            qreal current = settings->opacity();
            settings->setOpacity(qMax(0.2, current - 0.05));
            return true;
        }
    }

    return false;
}

void TermPane::showTerminalContextMenu(TerminalWidget *term, const QPoint &globalPos) {
    if (!term)
        return;

    QMenu menu(this);

    if (term->hasSelection())
        menu.addAction(tr("Copy"), term, &TerminalWidget::copyToClipboard);

    auto *pasteAction = menu.addAction(tr("Paste"), term, &TerminalWidget::pasteFromClipboard);
    pasteAction->setEnabled(term->canPasteClipboard());

    QPoint localPos = term->mapFromGlobal(globalPos);
    QString hyperlinkUri = term->linkUriAtPosition(localPos);
    if (!hyperlinkUri.isEmpty()) {
        menu.addSeparator();
        auto *copyLinkAction = menu.addAction(tr("Copy Link"));
        auto *openLinkAction = menu.addAction(tr("Open Link"));

        connect(copyLinkAction, &QAction::triggered, this,
                [hyperlinkUri]() { QGuiApplication::clipboard()->setText(hyperlinkUri); });

        connect(openLinkAction, &QAction::triggered, this,
                [hyperlinkUri]() { QDesktopServices::openUrl(QUrl::fromUserInput(hyperlinkUri)); });
    }

    menu.addSeparator();
    auto *searchAction = menu.addAction(tr("Search"));
    menu.addSeparator();
    auto *hSplitAction = menu.addAction(tr("Horizontal Split"));
    auto *vSplitAction = menu.addAction(tr("Vertical Split"));
    menu.addSeparator();
    auto *closeSplitAction = menu.addAction(tr("Close Split"));
    menu.addSeparator();

    auto *themeMenu = menu.addMenu(tr("Theme"));
    QString currentScheme = AppSettings::instance()->colorScheme();

    connect(themeMenu, &QMenu::aboutToShow, this, [this, themeMenu]() { limitMenuHeightToScreen(themeMenu); });

    auto *themeGroup = new QActionGroup(themeMenu);
    themeGroup->setExclusive(true);

    auto *lightAction = themeMenu->addAction(tr("Light"));
    lightAction->setCheckable(true);
    lightAction->setChecked(currentScheme == QStringLiteral("light"));
    lightAction->setData(QStringLiteral("light"));
    themeGroup->addAction(lightAction);

    auto *darkAction = themeMenu->addAction(tr("Dark"));
    darkAction->setCheckable(true);
    darkAction->setChecked(currentScheme == QStringLiteral("dark"));
    darkAction->setData(QStringLiteral("dark"));
    themeGroup->addAction(darkAction);

    auto *systemAction = themeMenu->addAction(tr("System"));
    systemAction->setCheckable(true);
    systemAction->setChecked(currentScheme == QStringLiteral("system"));
    systemAction->setData(QStringLiteral("system"));
    themeGroup->addAction(systemAction);

    themeMenu->addSeparator();

    auto themes = ThemeLoader::loadThemes();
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

    QList<QAction *> extraActions;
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
        extraActions.append(act);
    }

    menu.addSeparator();
    auto *settingsAction = menu.addAction(tr("Settings"));

    auto *action = menu.exec(globalPos);
    if (action == searchAction)
        showSearchBar();
    else if (action == hSplitAction)
        splitCurrent(Qt::Horizontal);
    else if (action == vSplitAction)
        splitCurrent(Qt::Vertical);
    else if (action == closeSplitAction)
        closeCurrentSplit();
    else if (action == lightAction)
        AppSettings::instance()->setColorScheme(QStringLiteral("light"));
    else if (action == darkAction)
        AppSettings::instance()->setColorScheme(QStringLiteral("dark"));
    else if (action == systemAction)
        AppSettings::instance()->setColorScheme(QStringLiteral("system"));
    else if (extraActions.contains(action))
        AppSettings::instance()->setColorScheme(action->data().toString());
    else if (action == settingsAction)
        Q_EMIT requestSettings();
}

void TermPane::showSearchBar() {
    if (!m_searchBar)
        return;
    m_searchBar->raise();
    m_searchBar->show();
    m_searchBar->move(width() - m_searchBar->width(), 0);
    m_searchBar->setFocusOnEdit();
}

void TermPane::hideSearchBar() {
    if (!m_searchBar)
        return;
    m_searchBar->hide();
    if (m_currentTerm)
        m_currentTerm->clearSearch();
    if (m_currentTerm)
        m_currentTerm->setFocus();
}

void TermPane::onSearchKeywordChanged(const QString &keyword) {
    if (!m_currentTerm)
        return;
    m_currentTerm->performSearch(keyword);
    m_searchBar->setNoMatchAlert(!keyword.isEmpty() && !m_currentTerm->hasSearchMatches());
}

void TermPane::onSearchFindNext() {
    if (!m_currentTerm)
        return;
    m_currentTerm->findNext();
    m_searchBar->setNoMatchAlert(!m_currentTerm->hasSearchMatches());
}

void TermPane::onSearchFindPrev() {
    if (!m_currentTerm)
        return;
    m_currentTerm->findPrevious();
    m_searchBar->setNoMatchAlert(!m_currentTerm->hasSearchMatches());
}

void TermPane::focusNavigation(Qt::Edge dir) {
    if (!m_currentTerm)
        return;

    auto getComparePoint = [](TerminalWidget *term, Qt::Edge edge) -> QPoint {
        QPoint leftTop = term->mapTo(term->window(), QPoint(0, 0));
        QPoint leftBottom = term->mapTo(term->window(), QPoint(0, term->height()));
        QPoint rightTop = term->mapTo(term->window(), QPoint(term->width(), 0));
        switch (edge) {
            case Qt::LeftEdge:
                return leftTop + QPoint(-1, 1);
            case Qt::RightEdge:
                return rightTop + QPoint(1, 1);
            case Qt::TopEdge:
                return leftTop + QPoint(1, -1);
            case Qt::BottomEdge:
                return leftBottom + QPoint(1, 1);
            default:
                return leftTop;
        }
    };

    auto getTermRect = [](TerminalWidget *term) -> QRect {
        QPoint leftTop = term->mapTo(term->window(), QPoint(0, 0));
        QPoint rightBottom = term->mapTo(term->window(), QPoint(term->width(), term->height()));
        return QRect(leftTop, rightBottom);
    };

    QPoint comparPoint = getComparePoint(m_currentTerm, dir);
    for (TerminalWidget *term : findChildren<TerminalWidget *>()) {
        if (term == m_currentTerm)
            continue;
        if (getTermRect(term).contains(comparPoint)) {
            setCurrentTerminal(term);
            term->setFocus();
            return;
        }
    }
}

void TermPane::closeOtherTerminals() {
    QList<TerminalWidget *> terms = terminalsInVisualOrder();
    if (terms.count() < 2)
        return;

    QList<TerminalWidget *> toRemove;
    for (TerminalWidget *term : terms) {
        if (term != m_currentTerm)
            toRemove.append(term);
    }
    ScopedUpdatesBlocker updatesBlocker(this);
    m_deferPaneStructureChanged = true;
    for (TerminalWidget *term : toRemove)
        removeTerminal(term);
    m_deferPaneStructureChanged = false;

    if (m_pendingPaneStructureChanged) {
        m_pendingPaneStructureChanged = false;
        notifyPaneStructureChanged();
    }
}

void TermPane::executeCommand(const QString &command) {
    if (!m_currentTerm || command.isEmpty())
        return;
    m_currentTerm->writeUserInput(command.toUtf8() + QByteArrayLiteral("\n"));
}

bool TermPane::controlSplitPane(const QUuid &paneId, Qt::Orientation orientation, QUuid *newPaneId) {
    if (!focusPane(paneId))
        return false;
    splitCurrent(orientation);
    if (newPaneId)
        *newPaneId = activePaneId();
    return !activePaneId().isNull();
}

bool TermPane::sendTextToPane(const QUuid &paneId, const QString &text) {
    if (text.isEmpty())
        return false;
    for (TerminalWidget *term : terminalsInVisualOrder()) {
        if (term->property("paneId").toUuid() != paneId)
            continue;
        term->writeUserInput(text.toUtf8());
        return true;
    }
    return false;
}

bool TermPane::executeCommandInPane(const QUuid &paneId, const QString &command) {
    if (command.isEmpty())
        return false;
    return sendTextToPane(paneId, command + QLatin1Char('\n'));
}

bool TermPane::refreshTerminalTitle(TerminalWidget *term, bool forceNotify) {
    if (!term)
        return false;
    const QString title = computeTabTitle(term);
    if (!forceNotify && term->property("currentTitle").toString() == title)
        return false;
    term->setProperty("currentTitle", title);
    Q_EMIT paneTitleChanged(ensurePaneId(term), title);
    if (m_currentTerm == term)
        Q_EMIT terminalTitleChanged(title);
    return true;
}

void TermPane::trackRemoteSession(TerminalWidget *term, const QString &user, const QString &host) {
    if (!term)
        return;
    delete term->findChild<QTimer *>(QLatin1String(kRemoteSessionTimerName), Qt::FindDirectChildrenOnly);

    term->setProperty("remoteUser", user);
    term->setProperty("remoteHost", host);
    term->setProperty(kRemoteSessionActiveProperty, false);

    // The login runs through an expect script that stays in the PTY
    // foreground for the whole remote session. Watch it so the remote title
    // format applies exactly while that session is alive.
    auto *timer = new QTimer(term);
    timer->setObjectName(QLatin1String(kRemoteSessionTimerName));
    timer->setInterval(kRemoteSessionPollIntervalMs);
    connect(timer, &QTimer::timeout, this, [this, term, timer, pendingPolls = kRemoteSessionStartPolls]() mutable {
        const bool running = term->foregroundProcessName() == QStringLiteral("expect");
        const bool active = term->property(kRemoteSessionActiveProperty).toBool();
        if (running) {
            if (!active) {
                term->setProperty(kRemoteSessionActiveProperty, true);
                refreshTerminalTitle(term);
            }
            return;
        }
        if (!active && --pendingPolls > 0)
            return;

        timer->stop();
        timer->deleteLater();
        term->setProperty("remoteUser", QVariant());
        term->setProperty("remoteHost", QVariant());
        term->setProperty(kRemoteSessionActiveProperty, false);
        refreshTerminalTitle(term);
    });
    timer->start();
}

void TermPane::setTabTitleFormats(const std::optional<QString> &format, const std::optional<QString> &remoteFormat) {
    if (!m_currentTerm)
        return;
    m_currentTerm->setProperty(kTabTitleFormatProperty, format ? QVariant(*format) : QVariant());
    m_currentTerm->setProperty(kRemoteTabTitleFormatProperty, remoteFormat ? QVariant(*remoteFormat) : QVariant());
    refreshTerminalTitle(m_currentTerm, true);
}

QString TermPane::tabTitleFormat() const {
    return m_currentTerm ? effectiveTabTitleFormat(m_currentTerm, false) : AppSettings::instance()->tabTitleFormat();
}

QString TermPane::remoteTabTitleFormat() const {
    return m_currentTerm ? effectiveTabTitleFormat(m_currentTerm, true)
                         : AppSettings::instance()->remoteTabTitleFormat();
}

void TermPane::setCustomTitle(const QString &title) {
    QString format = title;
    format.replace(QLatin1Char('%'), QStringLiteral("%%"));
    setTabTitleFormats(format, format);
}

void TermPane::setOpacity(qreal opacity) {
    for (auto *term : findChildren<TerminalWidget *>())
        term->setOpacity(opacity);
}

void TermPane::connectToRemoteServer(const ServerConfig &config) {
    if (!m_currentTerm)
        return;

    // Read the expect script template from resources
    QFile sourceFile(":/other/ssh_login.sh");
    QString fileString;
    if (sourceFile.open(QIODevice::ReadOnly)) {
        fileString = sourceFile.readAll();
        sourceFile.close();
    } else {
        qWarning() << "Failed to open ssh_login.sh resource";
        return;
    }

    // Build arguments string
    QString strArgs = QString(" '%1' %2 %3 '%4' '%5'")
                          .arg(config.m_userName, config.m_address.trimmed(), config.m_port,
                               config.m_privateKey.isEmpty() ? "NoPrivateKeyPath" : config.m_privateKey,
                               config.m_password.toLatin1().toHex());

    // Replace placeholders in script
    if (config.m_privateKey.isEmpty()) {
        fileString.replace("<<AUTHENTICATION>>", "no");
    } else {
        fileString.replace("<<AUTHENTICATION>>", "yes");
    }

    QString remoteCommand;
    if (!config.m_path.isEmpty())
        remoteCommand += "cd " + config.m_path + " && ";
    if (!config.m_command.isEmpty())
        remoteCommand += config.m_command + " && ";

    fileString.replace("<<REMOTE_COMMAND>>", remoteCommand);

    // Write temporary script
    QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QString toFileStr =
        tmpDir + "/deepin-terminal-ghostty-" + QString::number(QRandomGenerator::global()->bounded(100000, 999999));
    QFile toFile(toFileStr);
    if (!toFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Failed to create temporary expect script";
        return;
    }
    toFile.write(fileString.toUtf8());
    toFile.close();
    toFile.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    // Execute expect command
    QString expectCmd = QString("expect -f %1 %2\n").arg(toFileStr, strArgs);
    executeCommand(expectCmd.trimmed());

    trackRemoteSession(m_currentTerm, config.m_userName, config.m_address.trimmed());
}

QPixmap TermPane::renderPreview(const QSize &size) const {
    if (!m_rootWidget || size.isEmpty())
        return {};
    QPixmap preview(size);
    preview.fill(palette().color(QPalette::Window));
    QPainter painter(&preview);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto paintNode = [&](auto &&self, QWidget *widget, const QRect &target) -> void {
        if (target.isEmpty())
            return;
        if (auto *splitter = qobject_cast<QSplitter *>(widget)) {
            const auto sizes = splitter->sizes();
            int total = 0;
            for (int value : sizes)
                total += value;
            const bool horizontal = splitter->orientation() == Qt::Horizontal;
            const int length = horizontal ? target.width() : target.height();
            int position = 0;
            int cumulative = 0;
            for (int i = 0; i < splitter->count(); ++i) {
                cumulative += total > 0 ? sizes.value(i) : 1;
                const int end = i == splitter->count() - 1
                                    ? length
                                    : qRound(qreal(length) * cumulative / (total > 0 ? total : splitter->count()));
                QRect childTarget = target;
                if (horizontal) {
                    childTarget.setLeft(target.left() + position);
                    childTarget.setWidth(qMax(0, end - position));
                } else {
                    childTarget.setTop(target.top() + position);
                    childTarget.setHeight(qMax(0, end - position));
                }
                self(self, splitter->widget(i), childTarget);
                if (i > 0) {
                    painter.setPen(palette().color(QPalette::Mid));
                    if (horizontal)
                        painter.drawLine(childTarget.topLeft(), childTarget.bottomLeft());
                    else
                        painter.drawLine(childTarget.topLeft(), childTarget.topRight());
                }
                position = end;
            }
        } else if (auto *term = firstTerminalWidget(widget)) {
            const auto image = term->renderSnapshot(target.size());
            if (!image.isNull())
                painter.drawImage(target, image);
        }
    };
    paintNode(paintNode, m_rootWidget, preview.rect());
    return preview;
}

SplitNode TermPane::buildSplitTree() const {
    if (!m_rootWidget)
        return SplitNode::terminal({}, {}, {});
    return buildSplitTreeFromWidget(m_rootWidget);
}

TerminalWidget *TermPane::createTerminalFromNode(const SplitNode &node,
                                                 const std::optional<PtySession::StartOptions> &options) {
    auto *container = new TerminalScrollContainer(this);
    auto *term = container->terminal();
    term->setContentsMargins(kTerminalContentPadding, kTerminalContentPadding, kTerminalContentPadding,
                             kTerminalContentPadding);

    term->setProperty("paneId", QUuid(node.uuid));
    if (options) {
        term->setStartOptions(*options);
    }
    term->initialize();
    term->setProperty("sessionNumber", nextSessionNumber());
    applySnapshotTitleFormats(term, node);
    term->setProperty("currentTitle", computeTabTitle(term));

    auto *settings = AppSettings::instance();
    term->setTerminalFont(settings->terminalFont());
    term->setCursorShape(settings->cursorShape());
    term->setCursorBlinkEnabled(settings->cursorBlink());
    term->setScrollbackLines(settings->scrollbackLines());

    auto themes = ThemeLoader::loadThemes();
    QString scheme = settings->colorScheme();
    if (scheme == QStringLiteral("system")) {
        auto colorType = DGuiApplicationHelper::instance()->themeType();
        scheme = colorType == DGuiApplicationHelper::DarkType ? QStringLiteral("dark") : QStringLiteral("light");
    }
    term->applyTheme(ThemeLoader::findTheme(themes, scheme));

    term->installEventFilter(this);
    setupTerminalConnections(term);

    if (m_currentTerm)
        term->setOpacity(m_currentTerm->opacity());

    return term;
}

QList<QPair<QString, TerminalWidget *>> TermPane::restoreFromSplitTree(const SplitNode &node) {
    QList<QPair<QString, TerminalWidget *>> result;
    for (auto *terminal : findChildren<TerminalWidget *>()) {
        if (terminal->isTerminalBusy()) {
            connect(
                terminal, &TerminalWidget::terminalIdle, this, [this, node] { restoreFromSplitTree(node); },
                Qt::SingleShotConnection);
            return result;
        }
    }

    if (m_rootWidget) {
        QWidget *old = m_rootWidget;
        m_layout->removeWidget(old);
        old->deleteLater();
        m_rootWidget = nullptr;
        m_currentTerm = nullptr;
        m_startupTerminal = nullptr;
    }

    if (node.type == SplitNode::Type::Terminal) {
        std::optional<PtySession::StartOptions> opts;
        if (!node.workingDirectory.isEmpty())
            opts = PtySession::StartOptions{{}, node.workingDirectory};
        auto *term = createTerminalFromNode(node, opts);
        m_layout->addWidget(layoutWidgetForTerminal(term));
        m_rootWidget = layoutWidgetForTerminal(term);
        setCurrentTerminal(term);
        result.append({node.uuid, term});
        return result;
    }

    if (node.children.isEmpty())
        return result;

    auto firstChild = node.children.first();
    if (firstChild.type == SplitNode::Type::Split) {
        result.append(restoreFromSplitTree(firstChild));
    } else {
        std::optional<PtySession::StartOptions> firstOpts;
        if (!firstChild.workingDirectory.isEmpty())
            firstOpts = PtySession::StartOptions{{}, firstChild.workingDirectory};
        auto *firstTerm = createTerminalFromNode(firstChild, firstOpts);
        m_layout->addWidget(layoutWidgetForTerminal(firstTerm));
        m_rootWidget = layoutWidgetForTerminal(firstTerm);
        setCurrentTerminal(firstTerm);
        result.append({firstChild.uuid, firstTerm});
    }

    for (int i = 1; i < node.children.size(); ++i)
        result.append(rebuildTreeRecursive(node.children[i], m_currentTerm, node.orientation));

    if (auto *splitter = qobject_cast<QSplitter *>(m_rootWidget))
        splitter->setSizes(node.sizes);

    return result;
}

QList<QPair<QString, TerminalWidget *>> TermPane::rebuildTreeRecursive(const SplitNode &node, TerminalWidget *sibling,
                                                                       Qt::Orientation parentOrientation) {
    QList<QPair<QString, TerminalWidget *>> result;

    if (node.type == SplitNode::Type::Terminal) {
        std::optional<PtySession::StartOptions> opts;
        if (!node.workingDirectory.isEmpty())
            opts = PtySession::StartOptions{{}, node.workingDirectory};
        auto *term = createTerminalFromNode(node, opts);
        splitTerminal(sibling, term, parentOrientation);
        result.append({node.uuid, term});
        return result;
    }

    if (node.children.isEmpty())
        return result;

    auto firstChild = node.children.first();
    TerminalWidget *firstTerm = nullptr;
    if (firstChild.type == SplitNode::Type::Split) {
        auto nested = rebuildTreeRecursive(firstChild, sibling, parentOrientation);
        result.append(nested);
        if (!nested.isEmpty())
            firstTerm = nested.last().second;
    } else {
        std::optional<PtySession::StartOptions> firstOpts;
        if (!firstChild.workingDirectory.isEmpty())
            firstOpts = PtySession::StartOptions{{}, firstChild.workingDirectory};
        firstTerm = createTerminalFromNode(firstChild, firstOpts);
        splitTerminal(sibling, firstTerm, parentOrientation);
        result.append({firstChild.uuid, firstTerm});
    }

    for (int i = 1; i < node.children.size(); ++i)
        result.append(rebuildTreeRecursive(node.children[i], firstTerm, node.orientation));

    if (firstTerm) {
        QWidget *termWidget = layoutWidgetForTerminal(firstTerm);
        if (auto *splitter = qobject_cast<QSplitter *>(termWidget->parentWidget()))
            splitter->setSizes(node.sizes);
    }

    return result;
}
