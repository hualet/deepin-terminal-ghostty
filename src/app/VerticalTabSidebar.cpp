#include "VerticalTabSidebar.h"

#include <DGuiApplicationHelper>
#include <DStyle>
#include <QAbstractAnimation>
#include <QAbstractButton>
#include <QAccessibleEvent>
#include <QApplication>
#include <QBitmap>
#include <QEasingCurve>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSet>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

DGUI_USE_NAMESPACE
DWIDGET_USE_NAMESPACE

namespace {

constexpr int kProcessBadgeSize = 24;
constexpr int kProcessIconSize = 16;
constexpr int kStatusDotSize = 8;
constexpr int kTabCloseButtonSize = 20;
constexpr int kTabCloseIconSize = 16;
constexpr int kReflowAnimationDurationMs = 120;
// Horizontal padding around a tab icon; collapsedWidth() is derived from
// these together with the badge size.
constexpr int kContentMargin = 6;
constexpr int kSectionHorizontalMargin = 4;
constexpr int kHeaderHorizontalPadding = 6;
// How far the status dot of a collapsed tab hangs over the badge corner.
constexpr int kStatusDotOverlap = 2;

QPushButton *createButton(const QString &objectName, const QString &text, QWidget *parent) {
    auto *button = new QPushButton(parent);
    button->setObjectName(objectName);
    button->setText(text);
    button->setFlat(true);
    button->setMinimumWidth(0);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    button->setProperty("_fullText", text);
    return button;
}

void allowHorizontalShrink(QWidget *widget) {
    if (!widget)
        return;

    widget->setMinimumWidth(0);
    QSizePolicy policy = widget->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    widget->setSizePolicy(policy);
}

QString resolveBadgeName(const QString &iconName) {
    if (iconName == QStringLiteral("github-copilot"))
        return QStringLiteral("copilot");
    return iconName;
}

QString resolveBadgeResourcePath(const QString &rawName) {
    static const QSet<QString> kWebpIcons = {
        QStringLiteral("claude"),   QStringLiteral("gemini"), QStringLiteral("codex"),   QStringLiteral("qwen"),
        QStringLiteral("opencode"), QStringLiteral("goose"),  QStringLiteral("copilot"), QStringLiteral("kimi"),
    };
    const QString name = rawName.isEmpty() ? QStringLiteral("terminal") : resolveBadgeName(rawName);
    const QString ext = kWebpIcons.contains(name) ? QStringLiteral("webp") : QStringLiteral("svg");
    return QStringLiteral(":/badges/process/%1.%2").arg(name, ext);
}

QPixmap applyCircleMask(const QPixmap &src, int size) {
    if (src.isNull())
        return src;

    const qreal dpr = src.devicePixelRatio();
    QSize sz(size, size);
    QPixmap dst(sz * dpr);
    dst.setDevicePixelRatio(dpr);
    dst.fill(Qt::transparent);

    QPainter p(&dst);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clip;
    clip.addEllipse(0, 0, size, size);
    p.setClipPath(clip);
    p.drawPixmap(0, 0, size, size, src);
    p.end();

    return dst;
}

QHash<QString, QPixmap> &badgeCache() {
    static QHash<QString, QPixmap> cache;
    return cache;
}

QPixmap cachedBadgePixmap(const QString &iconName) {
    const QString name = iconName.isEmpty() ? QStringLiteral("terminal") : resolveBadgeName(iconName);
    auto &cache = badgeCache();
    if (cache.contains(name))
        return cache.value(name);

    const QString resourcePath = resolveBadgeResourcePath(iconName);
    QIcon icon(resourcePath);
    if (icon.isNull())
        icon = QIcon(QStringLiteral(":/badges/process/terminal.svg"));
    QPixmap pm = applyCircleMask(icon.pixmap(kProcessIconSize, kProcessIconSize), kProcessIconSize);
    cache.insert(name, pm);
    return pm;
}

QLabel *createProcessBadge(const QString &objectName, QWidget *parent, const QString &iconName,
                           const QString &toneProperty) {
    auto *badge = new QLabel(parent);
    badge->setObjectName(objectName);
    const QString name = iconName.isEmpty() ? QStringLiteral("terminal") : resolveBadgeName(iconName);
    badge->setAccessibleName(QObject::tr("Process badge: %1").arg(name));
    badge->setAccessibleDescription(QObject::tr("Icon showing the process associated with this terminal."));
    badge->setProperty("tone", toneProperty);
    badge->setFixedSize(kProcessBadgeSize, kProcessBadgeSize);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(cachedBadgePixmap(iconName));
    return badge;
}

enum class StatusDotTone { Hidden, Success, Failure, Working, Attention };

// OSC 7501 program status wins over the shell's command result, since it is
// what the program itself says. Nothing shows on the current tab.
StatusDotTone statusDotTone(TerminalWidget::CommandState commandState,
                            const std::optional<ProgramStatus> &programStatus, bool isCurrent, bool hasPending) {
    if (isCurrent)
        return StatusDotTone::Hidden;

    if (programStatus) {
        switch (programStatus->state) {
            case ProgramStatus::State::Blocked:
                return StatusDotTone::Attention;
            case ProgramStatus::State::Error:
                return StatusDotTone::Failure;
            case ProgramStatus::State::Working:
                return StatusDotTone::Working;
            case ProgramStatus::State::Done:
                return StatusDotTone::Success;
            case ProgramStatus::State::Idle:
                break;
        }
    }

    if (!hasPending)
        return StatusDotTone::Hidden;
    if (commandState == TerminalWidget::CommandState::Succeeded)
        return StatusDotTone::Success;
    if (commandState == TerminalWidget::CommandState::Failed)
        return StatusDotTone::Failure;
    return StatusDotTone::Hidden;
}

using DotKey = QPair<StatusDotTone, QPair<bool, int>>;

QHash<DotKey, QPixmap> &statusDotCache() {
    static QHash<DotKey, QPixmap> cache;
    return cache;
}

QPixmap cachedStatusDotPixmap(StatusDotTone tone, qreal dpr) {
    const auto *helper = DGuiApplicationHelper::instance();
    const bool isDark = helper->themeType() == DGuiApplicationHelper::DarkType;
    const int dprKey = qRound(dpr * 1000);
    DotKey key(tone, qMakePair(isDark, dprKey));

    auto &cache = statusDotCache();
    if (cache.contains(key))
        return cache.value(key);

    QColor color;
    switch (tone) {
        case StatusDotTone::Success:
            color = isDark ? QColor(46, 213, 115) : QColor(34, 170, 91);
            break;
        case StatusDotTone::Failure:
            color = isDark ? QColor(255, 71, 87) : QColor(210, 55, 70);
            break;
        case StatusDotTone::Working:
            color = isDark ? QColor(64, 169, 255) : QColor(24, 125, 220);
            break;
        case StatusDotTone::Attention:
            color = isDark ? QColor(255, 176, 32) : QColor(224, 132, 0);
            break;
        case StatusDotTone::Hidden:
            return {};
    }

    QPixmap pixmap(static_cast<int>(kStatusDotSize * dpr), static_cast<int>(kStatusDotSize * dpr));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(color);
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(0, 0, kStatusDotSize, kStatusDotSize);
    painter.end();

    cache.insert(key, pixmap);
    return pixmap;
}

QString statusDotDescription(StatusDotTone tone) {
    switch (tone) {
        case StatusDotTone::Success:
            return QObject::tr("Finished successfully.");
        case StatusDotTone::Failure:
            return QObject::tr("Failed.");
        case StatusDotTone::Working:
            return QObject::tr("Working.");
        case StatusDotTone::Attention:
            return QObject::tr("Waiting for your input.");
        case StatusDotTone::Hidden:
            break;
    }
    return QObject::tr("Shows whether the last command succeeded or failed.");
}

void applyStatusDotTone(QLabel *dot, StatusDotTone tone) {
    dot->setProperty("statusTone", static_cast<int>(tone));
    dot->setAccessibleDescription(statusDotDescription(tone));
    if (tone == StatusDotTone::Hidden) {
        dot->setVisible(false);
        return;
    }
    dot->setPixmap(cachedStatusDotPixmap(tone, dot->devicePixelRatioF()));
}

QLabel *createCommandStatusDot(QWidget *parent, StatusDotTone tone) {
    auto *dot = new QLabel(parent);
    dot->setObjectName(QStringLiteral("commandStatusDot"));
    dot->setAccessibleName(QObject::tr("Command status"));
    dot->setFixedSize(kStatusDotSize, kStatusDotSize);
    applyStatusDotTone(dot, tone);
    return dot;
}

// The pane a tab's own badge and status dot stand for. That is the only pane,
// or for a multi-pane tab shown as a single icon the active one: its pane rows
// are hidden, and the tab title already follows the active pane.
const TermPane::PaneInfo *tabBadgePane(const QList<TermPane::PaneInfo> &panes) {
    if (panes.size() <= 1)
        return panes.isEmpty() ? nullptr : &panes.first();

    for (const auto &pane : panes) {
        if (pane.isActive)
            return &pane;
    }
    return &panes.first();
}

// A collapsed tab shows its badge on the icon-only tab button, which has no
// layout. The badge keeps the place it has in the expanded title row, so it
// does not slide while the sidebar folds into the rail; there the tile is as
// wide as the badge. The status dot is pinned to its corner.
void positionCollapsedBadge(QWidget *button) {
    auto *badge = button->findChild<QLabel *>(QStringLiteral("verticalTabBadge"), Qt::FindDirectChildrenOnly);
    if (!badge)
        return;

    badge->move(0, (button->height() - badge->height()) / 2);

    auto *dot = badge->findChild<QLabel *>(QStringLiteral("commandStatusDot"), Qt::FindDirectChildrenOnly);
    if (!dot)
        return;

    dot->move(badge->width() - dot->width() + kStatusDotOverlap, badge->height() - dot->height() + kStatusDotOverlap);
}

// Switches a tab header between its full row and the icon-only tile. The
// widgets are reused, so state updates keep finding them by name.
void applySectionMode(ClickableSection *section, bool collapsed) {
    section->setProperty("collapsed", collapsed);

    auto *header = section->findChild<QWidget *>(QStringLiteral("verticalTabHeader"), Qt::FindDirectChildrenOnly);
    auto *layout = header ? qobject_cast<QHBoxLayout *>(header->layout()) : nullptr;
    if (!layout)
        return;

    auto *badge = header->findChild<QLabel *>(QStringLiteral("verticalTabBadge"));
    auto *dot = header->findChild<QLabel *>(QStringLiteral("commandStatusDot"));
    auto *button = header->findChild<QPushButton *>(QStringLiteral("verticalTabButton"));
    auto *closeButton = header->findChild<QToolButton *>(QStringLiteral("verticalTabCloseButton"));
    if (!badge || !dot || !button || !closeButton)
        return;

    if (collapsed) {
        layout->removeWidget(dot);
        dot->setParent(badge);
        layout->removeWidget(badge);
        badge->setParent(button);
        // Without text the button has to claim the badge's room itself.
        button->setMinimumSize(kProcessBadgeSize, kProcessBadgeSize);
        positionCollapsedBadge(button);
        return;
    }

    dot->setParent(header);
    layout->insertWidget(layout->indexOf(closeButton), dot, 0, Qt::AlignVCenter);
    badge->setParent(header);
    layout->insertWidget(layout->indexOf(button), badge, 0, Qt::AlignVCenter);
    button->setMinimumSize(0, 0);
}

} // namespace

bool ClickableSection::eventFilter(QObject *watched, QEvent *event) {
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget)
        return QFrame::eventFilter(watched, event);

    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease: {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            const QPoint globalPos = mouseEvent->globalPosition().toPoint();
            const QPoint localPos = mapFromGlobal(globalPos);
            QMouseEvent forwarded(event->type(), localPos, localPos, globalPos, mouseEvent->button(),
                                  mouseEvent->buttons(), mouseEvent->modifiers());
            switch (event->type()) {
                case QEvent::MouseButtonPress:
                    mousePressEvent(&forwarded);
                    break;
                case QEvent::MouseMove:
                    mouseMoveEvent(&forwarded);
                    break;
                case QEvent::MouseButtonRelease:
                    mouseReleaseEvent(&forwarded);
                    break;
                default:
                    break;
            }
            return forwarded.isAccepted();
        }
        case QEvent::Resize:
            // Collapsed tabs place their badge by hand instead of via a layout.
            if (sidebar && sidebar->isCollapsed() && widget->objectName() == QStringLiteral("verticalTabButton"))
                positionCollapsedBadge(widget);
            break;
        default:
            break;
    }

    return QFrame::eventFilter(watched, event);
}

void ClickableSection::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && sidebar) {
        m_dragStartPos = event->pos();
        m_leftButtonPressed = true;
        m_dragging = false;
        event->accept();
        return;
    }

    if (event->button() == Qt::MiddleButton && sidebar) {
        sidebar->requestTabClose(tabId);
        event->accept();
        return;
    }

    if (event->button() == Qt::RightButton && sidebar) {
        sidebar->requestTabMenu(tabId);
        event->accept();
        return;
    }

    QFrame::mousePressEvent(event);
}

void ClickableSection::mouseMoveEvent(QMouseEvent *event) {
    if (m_leftButtonPressed && sidebar && (event->buttons() & Qt::LeftButton)) {
        const int dragStartDistance = qMax(QApplication::startDragDistance() * 2, 20);
        if (m_dragging || (event->pos() - m_dragStartPos).manhattanLength() >= dragStartDistance) {
            if (!m_dragging)
                sidebar->beginTabDrag(tabId, event->globalPosition().toPoint(), m_dragStartPos);
            m_dragging = true;
            sidebar->previewTabMove(tabId, event->globalPosition().toPoint());
        }

        event->accept();
        return;
    }
    QFrame::mouseMoveEvent(event);
}

void ClickableSection::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_leftButtonPressed && sidebar) {
        const bool wasDragging = m_dragging;
        m_leftButtonPressed = false;
        m_dragging = false;

        if (wasDragging) {
            const bool moved = sidebar->finishTabDrag(tabId, event->globalPosition().toPoint());
            if (!moved)
                Q_EMIT sidebar->tabActivated(tabId);
        } else {
            Q_EMIT sidebar->tabActivated(tabId);
        }

        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

VerticalTabSidebar::VerticalTabSidebar(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("verticalTabSidebar"));
    setAccessibleName(tr("Vertical terminal tabs"));
    setAccessibleDescription(tr("Navigate terminal tabs and panes in the vertical sidebar."));

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setObjectName(QStringLiteral("verticalTabSidebarScrollArea"));
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea = scrollArea;

    auto *content = new QWidget(scrollArea);
    content->setObjectName(QStringLiteral("verticalTabSidebarContent"));
    allowHorizontalShrink(content);
    m_layout = new QVBoxLayout(content);
    m_layout->setContentsMargins(kContentMargin, kContentMargin, kContentMargin, kContentMargin);
    m_layout->setSpacing(4);
    m_layout->addStretch(1);

    scrollArea->setWidget(content);
    outerLayout->addWidget(scrollArea);

    m_addTabButton = new QPushButton(this);
    m_addTabButton->setObjectName(QStringLiteral("verticalAddTabButton"));
    m_addTabButton->setAccessibleName(tr("New tab"));
    m_addTabButton->setAccessibleDescription(tr("Create a new terminal tab."));
    m_addTabButton->setText(QStringLiteral("+"));
    m_addTabButton->setFlat(true);
    m_addTabButton->setFixedHeight(32);
    connect(m_addTabButton, &QPushButton::clicked, this, &VerticalTabSidebar::addTabRequested);
    outerLayout->addWidget(m_addTabButton);

    applyStylesheet();
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::paletteTypeChanged, this,
            &VerticalTabSidebar::applyStylesheet);
}

static QColor blend(const QColor &a, const QColor &b, qreal ratio = 0.5) {
    return QColor(qMin(255, int(a.red() * (1 - ratio) + b.red() * ratio)),
                  qMin(255, int(a.green() * (1 - ratio) + b.green() * ratio)),
                  qMin(255, int(a.blue() * (1 - ratio) + b.blue() * ratio)));
}

void VerticalTabSidebar::applyStylesheet() {
    const auto *helper = DGuiApplicationHelper::instance();
    const QPalette pal = helper->applicationPalette();
    const bool isDark = helper->themeType() == DGuiApplicationHelper::DarkType;

    const auto c = [](int r, int g, int b, int a) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(r).arg(g).arg(b).arg(a / 255.0, 0, 'f', 3);
    };
    QColor sidebarBg = pal.color(QPalette::Window);
    QColor sectionBg = pal.color(QPalette::Button);
    QColor text = pal.color(QPalette::WindowText);
    QColor highlight = pal.color(QPalette::Highlight);
    QColor highlightedText = pal.color(QPalette::HighlightedText);
    QColor sectionHover = isDark ? sectionBg.lighter(110) : sectionBg.darker(110);
    QColor sectionBorder = isDark ? QColor(text.red(), text.green(), text.blue(), qRound(text.alpha() * 0.10))
                                  : QColor(text.red(), text.green(), text.blue(), qRound(text.alpha() * 0.05));

    int ta = text.alpha();

    setStyleSheet(
        QStringLiteral(R"(
        #verticalTabSidebar {
            background: transparent;
        }
        #verticalTabSidebarScrollArea {
            border: none;
            background: transparent;
        }
        #verticalTabSidebarContent {
            background: transparent;
        }
        #verticalTabSection {
            border: 1px solid %1;
            border-radius: 8px;
            background-color: %2;
        }
        #verticalTabSection:hover {
            background-color: %3;
        }
        #verticalTabSection[dragPlaceholder="true"] {
            background-color: transparent;
            border-color: transparent;
        }
        #verticalTabSection[isCurrent="true"] {
            border: 1px solid %4;
            background-color: %5;
        }
        #verticalTabHeader {
            background: transparent;
        }
        #verticalTabSection[isCurrent="true"] #verticalTabButton {
            color: %6;
        }
        #verticalTabExpandButton {
            border: none;
            background: transparent;
            padding: 0px 1px;
            margin: 0px;
            color: %7;
        }
        #verticalTabExpandButton:hover {
            background-color: %8;
            border-radius: 6px;
        }
        #verticalTabButton {
            border: none;
            background: transparent;
            padding: 6px 0px;
            margin: 0px;
            color: %9;
            text-align: left;
            font-size: 15px;
        }
        #verticalTabCloseButton {
            border: none;
            background: transparent;
            padding: 0px;
            margin: 0px;
        }
        #verticalTabCloseButton:hover {
            background-color: %8;
            border-radius: 4px;
        }
        #verticalTabButton:checked {
            font-weight: 600;
        }
        #verticalTabBadge,
        #verticalPaneBadge {
            border-radius: 12px;
            background-color: %10;
            color: %11;
        }
        #verticalTabSection[isCurrent="true"] #verticalTabBadge {
            background-color: %12;
        }
        #verticalPaneList {
            background: transparent;
        }
        #verticalPaneGuide {
            min-width: 1px;
            max-width: 1px;
            background-color: %13;
            margin-top: 2px;
            margin-bottom: 4px;
        }
        #verticalPaneButton {
            border: none;
            background: transparent;
            padding: 5px 0px;
            margin: 0px;
            color: %14;
            text-align: left;
            font-size: 14px;
        }
        #verticalPaneButton[active="true"] {
            color: %15;
        }
        #verticalPaneButton:checked {
            font-weight: 500;
        }
        #verticalAddTabButton {
            border: none;
            background: transparent;
            color: %14;
            font-size: 18px;
            text-align: center;
        }
        #verticalAddTabButton:hover {
            background-color: %8;
            border-radius: 6px;
        }
    )")
            .arg(c(sectionBorder.red(), sectionBorder.green(), sectionBorder.blue(), sectionBorder.alpha()),
                 c(sectionBg.red(), sectionBg.green(), sectionBg.blue(), sectionBg.alpha()),
                 c(sectionHover.red(), sectionHover.green(), sectionHover.blue(), sectionHover.alpha()),
                 c(sectionBorder.red(), sectionBorder.green(), sectionBorder.blue(), sectionBorder.alpha()),
                 c(highlight.red(), highlight.green(), highlight.blue(), highlight.alpha()),
                 c(highlightedText.red(), highlightedText.green(), highlightedText.blue(), highlightedText.alpha()),
                 c(text.red(), text.green(), text.blue(), qRound(ta * 0.7)),
                 c(text.red(), text.green(), text.blue(), qRound(ta * 0.08)),
                 c(text.red(), text.green(), text.blue(), ta),
                 c(text.red(), text.green(), text.blue(), qRound(ta * 0.08)),
                 c(text.red(), text.green(), text.blue(), ta),
                 c(highlight.red(), highlight.green(), highlight.blue(), qRound(highlight.alpha() * 0.18)),
                 c(text.red(), text.green(), text.blue(), qRound(ta * (isDark ? 0.12 : 0.18))),
                 c(text.red(), text.green(), text.blue(), qRound(ta * 0.75)),
                 c(text.red(), text.green(), text.blue(), qRound(ta * 0.92))));
}

void VerticalTabSidebar::setItems(const QList<TabItem> &items) {
    m_items = items;
    m_dragTabId = 0;
    m_dragOriginalIndex = -1;
    m_dragMoved = false;
    rebuild();
}

QList<VerticalTabSidebar::TabItem> VerticalTabSidebar::items() const {
    return m_items;
}

bool VerticalTabSidebar::isTabDragActive() const {
    return m_dragTabId != 0;
}

void VerticalTabSidebar::requestTabMove(int tabId, const QPoint &globalPos) {
    auto *section = sectionForTabId(tabId);
    const QPoint hotSpot = section ? section->rect().center() : QPoint();
    beginTabDrag(tabId, globalPos, hotSpot);
    previewTabMove(tabId, globalPos);
    finishTabDrag(tabId, globalPos);
}

void VerticalTabSidebar::requestTabClose(int tabId) {
    Q_EMIT tabCloseRequested(tabId);
}

void VerticalTabSidebar::requestTabMenu(int tabId) {
    Q_EMIT tabMenuRequested(tabId);
}

void VerticalTabSidebar::beginTabDrag(int tabId, const QPoint &globalPos, const QPoint &hotSpot) {
    if (m_dragTabId == tabId)
        return;

    m_dragTabId = tabId;
    m_dragOriginalIndex = indexOfItemId(tabId);
    m_dragHotSpot = hotSpot;
    m_dragMoved = false;

    auto *section = sectionForTabId(tabId);
    if (!section)
        return;

    QPixmap pixmap(section->size() * section->devicePixelRatioF());
    pixmap.setDevicePixelRatio(section->devicePixelRatioF());
    pixmap.fill(Qt::transparent);
    section->render(&pixmap);

    section->setProperty("dragPlaceholder", true);
    auto *placeholderEffect = new QGraphicsOpacityEffect(section);
    placeholderEffect->setOpacity(0.0);
    section->setGraphicsEffect(placeholderEffect);
    section->style()->unpolish(section);
    section->style()->polish(section);
    section->update();

    if (!m_dragProxy) {
        m_dragProxy = new QLabel(this);
        m_dragProxy->setObjectName(QStringLiteral("verticalTabDragProxy"));
        m_dragProxy->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    m_dragProxy->setPixmap(pixmap);
    m_dragProxy->resize(section->size());
    m_dragProxy->raise();
    m_dragProxy->show();
    moveDragProxy(globalPos);
}

void VerticalTabSidebar::previewTabMove(int tabId, const QPoint &globalPos) {
    if (m_dragTabId != tabId)
        beginTabDrag(tabId, globalPos, sectionForTabId(tabId) ? sectionForTabId(tabId)->rect().center() : QPoint());
    moveDragProxy(globalPos);

    int sourceIndex = -1;
    sourceIndex = indexOfItemId(tabId);
    if (sourceIndex < 0)
        return;

    const int targetIndex = targetIndexForPosition(tabId, globalPos);
    if (targetIndex < 0 || targetIndex == sourceIndex)
        return;

    QHash<ClickableSection *, QPoint> oldPositions;
    for (auto *section : findChildren<ClickableSection *>(QString(), Qt::FindChildrenRecursively))
        oldPositions.insert(section, section->pos());

    auto *section = sectionForTabId(tabId);
    m_items.move(sourceIndex, targetIndex);
    m_dragMoved = true;
    if (section && m_layout) {
        m_layout->removeWidget(section);
        m_layout->insertWidget(targetIndex, section);
        m_layout->invalidate();
        m_layout->activate();
        for (auto it = oldPositions.cbegin(); it != oldPositions.cend(); ++it) {
            auto *movedSection = it.key();
            const QPoint oldPos = it.value();
            const QPoint newPos = movedSection->pos();
            if (oldPos == newPos)
                continue;

            for (auto *animation :
                 movedSection->findChildren<QPropertyAnimation *>(QStringLiteral("verticalTabReflowAnimation"))) {
                animation->stop();
                animation->deleteLater();
            }

            auto *animation = new QPropertyAnimation(movedSection, "pos", movedSection);
            animation->setObjectName(QStringLiteral("verticalTabReflowAnimation"));
            animation->setDuration(kReflowAnimationDurationMs);
            animation->setEasingCurve(QEasingCurve::OutCubic);
            animation->setStartValue(oldPos);
            animation->setEndValue(newPos);
            animation->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }

    QTimer::singleShot(0, this, &VerticalTabSidebar::updateButtonElisions);
}

bool VerticalTabSidebar::finishTabDrag(int tabId, const QPoint &globalPos) {
    if (m_dragTabId != tabId)
        beginTabDrag(tabId, globalPos, sectionForTabId(tabId) ? sectionForTabId(tabId)->rect().center() : QPoint());

    previewTabMove(tabId, globalPos);

    const int finalIndex = indexOfItemId(tabId);
    const int originalIndex = m_dragOriginalIndex;
    const bool moved = m_dragMoved && finalIndex >= 0 && originalIndex >= 0 && finalIndex != originalIndex;
    clearDragProxy();
    m_dragTabId = 0;
    m_dragOriginalIndex = -1;
    m_dragHotSpot = QPoint();
    m_dragMoved = false;

    if (moved)
        Q_EMIT tabMoveRequested(tabId, finalIndex);
    Q_EMIT tabDragFinished();
    return moved;
}

int VerticalTabSidebar::indexOfItemId(int tabId) const {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == tabId)
            return i;
    }
    return -1;
}

int VerticalTabSidebar::targetIndexForPosition(int tabId, const QPoint &globalPos) const {
    const int sourceIndex = indexOfItemId(tabId);
    if (sourceIndex < 0)
        return -1;

    int insertionIndex = m_items.size();
    auto sections = findChildren<ClickableSection *>(QString(), Qt::FindChildrenRecursively);
    std::sort(sections.begin(), sections.end(), [](const ClickableSection *a, const ClickableSection *b) {
        return a->mapToGlobal(QPoint(0, 0)).y() < b->mapToGlobal(QPoint(0, 0)).y();
    });
    for (auto *section : sections) {
        const int sectionTabId = section->property("tabId").toInt();
        if (sectionTabId == tabId)
            continue;

        int sectionIndex = -1;
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).id == sectionTabId) {
                sectionIndex = i;
                break;
            }
        }
        if (sectionIndex < 0)
            continue;

        const QPoint localPos = section->mapFromGlobal(globalPos);
        if (localPos.y() < section->height() / 2) {
            insertionIndex = sectionIndex;
            break;
        }
    }

    int targetIndex = insertionIndex;
    if (sourceIndex < targetIndex)
        --targetIndex;
    return qBound(0, targetIndex, m_items.size() - 1);
}

ClickableSection *VerticalTabSidebar::sectionForTabId(int tabId) const {
    for (auto *section : findChildren<ClickableSection *>(QString(), Qt::FindChildrenRecursively)) {
        if (section->property("tabId").toInt() == tabId)
            return section;
    }
    return nullptr;
}

void VerticalTabSidebar::moveDragProxy(const QPoint &globalPos) {
    if (!m_dragProxy)
        return;

    m_dragProxy->move(mapFromGlobal(globalPos) - m_dragHotSpot);
    m_dragProxy->raise();
}

void VerticalTabSidebar::clearDragProxy() {
    if (auto *section = sectionForTabId(m_dragTabId)) {
        section->setProperty("dragPlaceholder", false);
        section->setGraphicsEffect(nullptr);
        section->style()->unpolish(section);
        section->style()->polish(section);
        section->update();
    }

    if (m_dragProxy) {
        m_dragProxy->hide();
        m_dragProxy->deleteLater();
        m_dragProxy = nullptr;
    }
}

void VerticalTabSidebar::updateButtonElisions() {
    for (auto *btn : findChildren<QAbstractButton *>()) {
        const QString fullText = btn->property("_fullText").toString();
        if (fullText.isEmpty())
            continue;
        // A collapsed tab is icon-only; updateSectionHeader() clears its text.
        if (m_collapsed && btn->objectName() == QStringLiteral("verticalTabButton"))
            continue;

        QFontMetrics fm(btn->font());
        int pad = 2;
        const int available = qMax(btn->width() - pad, 20);
        btn->setText(fm.elidedText(fullText, Qt::ElideRight, available));
    }
}

void VerticalTabSidebar::syncAddTabButtonHeight() {
    if (!m_addTabButton)
        return;

    for (auto *section : findChildren<ClickableSection *>(QString(), Qt::FindChildrenRecursively)) {
        auto *header = section->findChild<QWidget *>(QStringLiteral("verticalTabHeader"), Qt::FindDirectChildrenOnly);
        if (!header || header->height() <= 0)
            continue;
        // Section vertical overhead: layout margins (2+2) + stylesheet border (1+1) = 6
        m_addTabButton->setFixedHeight(header->height() + 6);
        return;
    }
}

void VerticalTabSidebar::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    QTimer::singleShot(0, this, [this]() {
        syncAddTabButtonHeight();
        updateButtonElisions();
    });
}

void removeOldPaneList(ClickableSection *section) {
    auto oldList = section->findChildren<QWidget *>(QStringLiteral("verticalPaneList"), Qt::FindDirectChildrenOnly);
    for (auto *w : oldList) {
        // Hide at once; deleteLater() only takes effect on the next loop.
        w->hide();
        w->deleteLater();
    }
}

void buildPaneList(ClickableSection *section, const VerticalTabSidebar::TabItem &tab, bool collapsed) {
    removeOldPaneList(section);

    const bool isMultiPane = tab.panes.size() > 1;
    // A collapsed sidebar is only wide enough for the tab icons.
    if (!tab.expanded || !isMultiPane || collapsed)
        return;

    auto *paneList = new QWidget(section);
    paneList->setObjectName(QStringLiteral("verticalPaneList"));
    paneList->setAccessibleName(VerticalTabSidebar::tr("Terminal panes"));
    paneList->setAccessibleDescription(VerticalTabSidebar::tr("Panes inside the expanded terminal tab."));
    paneList->setProperty("tabId", tab.id);
    paneList->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    allowHorizontalShrink(paneList);

    auto *paneListLayout = new QHBoxLayout(paneList);
    paneListLayout->setContentsMargins(10, 0, 4, 0);
    paneListLayout->setSpacing(8);

    auto *paneGuide = new QFrame(paneList);
    paneGuide->setObjectName(QStringLiteral("verticalPaneGuide"));
    paneGuide->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    paneListLayout->addWidget(paneGuide);

    auto *paneColumn = new QWidget(paneList);
    allowHorizontalShrink(paneColumn);
    auto *paneLayout = new QVBoxLayout(paneColumn);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(2);

    for (int paneIndex = 0; paneIndex < tab.panes.size(); ++paneIndex) {
        const auto &pane = tab.panes.at(paneIndex);
        const QString paneTitle = pane.title.isEmpty() ? VerticalTabSidebar::tr("Terminal") : pane.title;
        auto *paneRow = new QWidget(paneColumn);
        paneRow->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        allowHorizontalShrink(paneRow);
        auto *paneRowLayout = new QHBoxLayout(paneRow);
        paneRowLayout->setContentsMargins(6, 3, 4, 3);
        paneRowLayout->setSpacing(6);

        auto *paneBadge = createProcessBadge(QStringLiteral("verticalPaneBadge"), paneRow, pane.iconName,
                                             pane.isActive ? QStringLiteral("bright") : QStringLiteral("muted"));
        paneBadge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto *paneButton = createButton(QStringLiteral("verticalPaneButton"), paneTitle, paneRow);
        paneButton->setAccessibleName(VerticalTabSidebar::tr("Terminal pane: %1").arg(paneTitle));
        paneButton->setAccessibleDescription(VerticalTabSidebar::tr("Activate this terminal pane."));
        paneButton->setCheckable(true);
        paneButton->setChecked(pane.isActive);
        paneButton->setProperty("tabId", tab.id);
        paneButton->setProperty("paneId", pane.id);
        paneButton->setProperty("active", pane.isActive);
        paneButton->setAttribute(Qt::WA_TransparentForMouseEvents, true);

        auto *paneStatusDot = createCommandStatusDot(
            paneRow, statusDotTone(pane.commandState, pane.programStatus, tab.isCurrent, tab.hasPendingCommandResult));
        paneStatusDot->setAttribute(Qt::WA_TransparentForMouseEvents, true);

        paneRowLayout->addWidget(paneBadge, 0, Qt::AlignVCenter);
        paneRowLayout->addWidget(paneButton, 1);
        paneRowLayout->addWidget(paneStatusDot, 0, Qt::AlignVCenter);
        paneLayout->addWidget(paneRow);
    }

    paneListLayout->addWidget(paneColumn, 1);

    auto *sectionLayout = qobject_cast<QVBoxLayout *>(section->layout());
    if (sectionLayout)
        sectionLayout->addWidget(paneList);
}

ClickableSection *buildSection(VerticalTabSidebar *sidebar, const VerticalTabSidebar::TabItem &tab) {
    auto *section = new ClickableSection(sidebar);
    section->setObjectName(QStringLiteral("verticalTabSection"));
    section->setAccessibleName(VerticalTabSidebar::tr("Terminal tab section: %1").arg(tab.title));
    section->setAccessibleDescription(VerticalTabSidebar::tr("A terminal tab and its panes."));
    section->setProperty("tabId", tab.id);
    section->setProperty("isCurrent", tab.isCurrent);
    section->tabId = tab.id;
    section->sidebar = sidebar;
    allowHorizontalShrink(section);

    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(kSectionHorizontalMargin, 2, kSectionHorizontalMargin, 2);
    sectionLayout->setSpacing(2);

    auto *header = new QWidget(section);
    header->setObjectName(QStringLiteral("verticalTabHeader"));
    header->setAccessibleName(VerticalTabSidebar::tr("Terminal tab header: %1").arg(tab.title));
    header->setProperty("tabId", tab.id);
    allowHorizontalShrink(header);
    header->installEventFilter(section);

    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(kHeaderHorizontalPadding, 4, kHeaderHorizontalPadding, 4);
    headerLayout->setSpacing(6);

    auto *expandButton = new QToolButton(section);
    expandButton->setObjectName(QStringLiteral("verticalTabExpandButton"));
    expandButton->setAccessibleName(VerticalTabSidebar::tr("Expand panes for terminal tab"));
    expandButton->setAccessibleDescription(VerticalTabSidebar::tr("Show or hide the pane list for this terminal tab."));
    expandButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    expandButton->setAutoRaise(true);
    expandButton->setFixedSize(16, 16);
    expandButton->setProperty("tabId", tab.id);
    QObject::connect(expandButton, &QToolButton::clicked, sidebar,
                     [sidebar, tab]() { Q_EMIT sidebar->tabExpansionToggled(tab.id); });

    auto *tabBadge = createProcessBadge(QStringLiteral("verticalTabBadge"), header, QString(),
                                        tab.isCurrent ? QStringLiteral("bright") : QStringLiteral("muted"));
    tabBadge->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *tabStatusDot = createCommandStatusDot(header, StatusDotTone::Hidden);
    tabStatusDot->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    auto *tabButton = createButton(QStringLiteral("verticalTabButton"), tab.title, header);
    tabButton->setAccessibleName(VerticalTabSidebar::tr("Terminal tab: %1").arg(tab.title));
    tabButton->setAccessibleDescription(VerticalTabSidebar::tr("Activate this terminal tab."));
    tabButton->setCheckable(true);
    tabButton->setProperty("tabId", tab.id);
    tabButton->installEventFilter(section);
    QObject::connect(tabButton, &QPushButton::clicked, sidebar,
                     [sidebar, tab]() { Q_EMIT sidebar->tabActivated(tab.id); });

    auto *closeButton = new QToolButton(header);
    closeButton->setObjectName(QStringLiteral("verticalTabCloseButton"));
    closeButton->setAccessibleName(VerticalTabSidebar::tr("Close tab"));
    closeButton->setAccessibleDescription(VerticalTabSidebar::tr("Close this terminal tab."));
    closeButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    closeButton->setIcon(DStyle::standardIcon(sidebar->style(), DStyle::SP_CloseButton));
    closeButton->setIconSize(QSize(kTabCloseIconSize, kTabCloseIconSize));
    closeButton->setAutoRaise(true);
    closeButton->setFixedSize(kTabCloseButtonSize, kTabCloseButtonSize);
    closeButton->setProperty("tabId", tab.id);
    QObject::connect(closeButton, &QToolButton::clicked, sidebar,
                     [sidebar, tab]() { Q_EMIT sidebar->tabCloseRequested(tab.id); });

    headerLayout->addWidget(expandButton, 0, Qt::AlignVCenter);
    headerLayout->addWidget(tabBadge, 0, Qt::AlignVCenter);
    headerLayout->addWidget(tabButton, 1);
    headerLayout->addWidget(tabStatusDot, 0, Qt::AlignVCenter);
    headerLayout->addWidget(closeButton, 0, Qt::AlignVCenter);

    sectionLayout->addWidget(header);

    buildPaneList(section, tab, sidebar->isCollapsed());

    return section;
}

QByteArray paneListFingerprint(const QList<TermPane::PaneInfo> &panes, bool expanded, bool isCurrent, bool hasPending,
                               bool collapsed) {
    QByteArray fp;
    fp.reserve(panes.size() * 64);
    for (const auto &p : panes) {
        fp.append(p.id.toByteArray());
        fp.append(p.title.toUtf8());
        fp.append(p.iconName.toUtf8());
        fp.append(reinterpret_cast<const char *>(&p.commandState), sizeof(p.commandState));
        fp.append(static_cast<char>(p.programStatus ? static_cast<int>(p.programStatus->state) + 1 : 0));
        fp.append(static_cast<char>(p.isActive ? 1 : 0));
    }
    fp.append(static_cast<char>(expanded ? 1 : 0));
    fp.append(static_cast<char>(isCurrent ? 1 : 0));
    fp.append(static_cast<char>(hasPending ? 1 : 0));
    fp.append(static_cast<char>(collapsed ? 1 : 0));
    return fp;
}

void updateSectionHeader(ClickableSection *section, const VerticalTabSidebar::TabItem &tab) {
    const bool isMultiPane = tab.panes.size() > 1;
    const bool collapsed = section->sidebar && section->sidebar->isCollapsed();
    if (section->property("collapsed").toBool() != collapsed)
        applySectionMode(section, collapsed);

    const bool wasCurrent = section->property("isCurrent").toBool();
    section->setProperty("isCurrent", tab.isCurrent);
    if (wasCurrent != tab.isCurrent) {
        // Style rules of the tab's own widgets key on isCurrent as well, and
        // only pick up the new value once they are polished again.
        for (auto *widget : section->findChildren<QWidget *>()) {
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
            widget->update();
        }
        section->style()->unpolish(section);
        section->style()->polish(section);
    }

    auto expandButtons =
        section->findChildren<QToolButton *>(QStringLiteral("verticalTabExpandButton"), Qt::FindChildrenRecursively);
    if (!expandButtons.isEmpty()) {
        auto *btn = expandButtons.first();
        btn->setAccessibleName(tab.expanded ? VerticalTabSidebar::tr("Collapse panes for terminal tab")
                                            : VerticalTabSidebar::tr("Expand panes for terminal tab"));
        QAccessibleEvent nameEvent(btn, QAccessible::NameChanged);
        QAccessible::updateAccessibility(&nameEvent);
        btn->setArrowType(tab.expanded ? Qt::DownArrow : Qt::RightArrow);
        btn->setProperty("expanded", tab.expanded);
        btn->setVisible(isMultiPane && !collapsed);
    }

    // Expanded, a multi-pane tab lists its panes instead of showing a badge.
    const bool hasBadge = tab.panes.size() <= 1 || collapsed;
    const auto *badgePane = hasBadge ? tabBadgePane(tab.panes) : nullptr;
    const QString iconName = badgePane ? badgePane->iconName : QString();
    const QString badgeName = iconName.isEmpty() ? QStringLiteral("terminal") : resolveBadgeName(iconName);

    auto badges = section->findChildren<QLabel *>(QStringLiteral("verticalTabBadge"), Qt::FindChildrenRecursively);
    if (!badges.isEmpty()) {
        auto *badge = badges.first();
        badge->setAccessibleName(QObject::tr("Process badge: %1").arg(badgeName));
        badge->setPixmap(cachedBadgePixmap(iconName));
        badge->setProperty("tone", tab.isCurrent ? QStringLiteral("bright") : QStringLiteral("muted"));
        badge->setVisible(hasBadge);
    }

    StatusDotTone tabTone = StatusDotTone::Hidden;
    if (badgePane)
        tabTone = statusDotTone(badgePane->commandState, badgePane->programStatus, tab.isCurrent,
                                tab.hasPendingCommandResult);

    auto dots = section->findChildren<QLabel *>(QStringLiteral("commandStatusDot"), Qt::FindChildrenRecursively);
    if (!dots.isEmpty()) {
        auto *dot = dots.first();
        applyStatusDotTone(dot, tabTone);
        dot->setVisible(tabTone != StatusDotTone::Hidden);
    }

    auto buttons =
        section->findChildren<QPushButton *>(QStringLiteral("verticalTabButton"), Qt::FindChildrenRecursively);
    if (!buttons.isEmpty()) {
        auto *btn = buttons.first();
        btn->setAccessibleName(VerticalTabSidebar::tr("Terminal tab: %1").arg(tab.title));
        QAccessibleEvent nameEvent(btn, QAccessible::NameChanged);
        QAccessible::updateAccessibility(&nameEvent);
        btn->setProperty("_fullText", tab.title);
        btn->setChecked(tab.isCurrent);
        btn->setProperty("active", tab.isCurrent);
        // The icon stands in for the title while collapsed; keep the title
        // reachable as a tooltip.
        btn->setToolTip(collapsed ? tab.title : QString());
        if (collapsed)
            btn->setText(QString());
    }

    auto closeButtons =
        section->findChildren<QToolButton *>(QStringLiteral("verticalTabCloseButton"), Qt::FindChildrenRecursively);
    if (!closeButtons.isEmpty()) {
        auto *btn = closeButtons.first();
        btn->setIcon(DStyle::standardIcon(section->style(), DStyle::SP_CloseButton));
        btn->setVisible(tab.isCurrent && !collapsed);
    }
}

void VerticalTabSidebar::rebuild() {
    if (!m_layout)
        return;

    QSet<int> liveIds;
    for (const auto &tab : m_items)
        liveIds.insert(tab.id);

    QSet<int> existingIds;
    auto sections = findChildren<ClickableSection *>(QString(), Qt::FindChildrenRecursively);
    for (auto *section : sections)
        existingIds.insert(section->tabId);

    for (auto *section : sections) {
        if (!liveIds.contains(section->tabId)) {
            m_layout->removeWidget(section);
            section->deleteLater();
        }
    }

    for (int i = 0; i < m_items.size(); ++i) {
        const auto &tab = m_items.at(i);
        auto *existing = sectionForTabId(tab.id);

        if (existing) {
            updateSectionHeader(existing, tab);

            QByteArray newFp =
                paneListFingerprint(tab.panes, tab.expanded, tab.isCurrent, tab.hasPendingCommandResult, m_collapsed);
            QByteArray oldFp = existing->property("_paneFp").toByteArray();
            if (newFp != oldFp) {
                buildPaneList(existing, tab, m_collapsed);
                existing->setProperty("_paneFp", newFp);
            }

            int currentIdx = -1;
            for (int j = 0; j < m_layout->count(); ++j) {
                if (auto *w = m_layout->itemAt(j)->widget()) {
                    if (auto *cs = qobject_cast<ClickableSection *>(w)) {
                        if (cs->tabId == tab.id) {
                            currentIdx = j;
                            break;
                        }
                    }
                }
            }
            if (currentIdx >= 0 && currentIdx != i) {
                QLayoutItem *item = m_layout->takeAt(currentIdx);
                m_layout->insertWidget(i, item->widget());
                delete item;
            }

        } else {
            auto *section = buildSection(this, tab);
            updateSectionHeader(section, tab);
            QByteArray fp =
                paneListFingerprint(tab.panes, tab.expanded, tab.isCurrent, tab.hasPendingCommandResult, m_collapsed);
            section->setProperty("_paneFp", fp);
            m_layout->insertWidget(i, section);
        }
    }

    bool hasStretch = false;
    for (int i = 0; i < m_layout->count(); ++i) {
        if (m_layout->itemAt(i)->spacerItem()) {
            if (!hasStretch) {
                hasStretch = true;
            } else {
                QLayoutItem *item = m_layout->takeAt(i);
                delete item;
                --i;
            }
        }
    }
    if (!hasStretch)
        m_layout->addStretch(1);

    QTimer::singleShot(0, this, [this]() {
        syncAddTabButtonHeight();
        updateButtonElisions();
    });
}

void VerticalTabSidebar::setOpacity(qreal opacity) {
    m_opacity = opacity;
    setAttribute(Qt::WA_TranslucentBackground, m_opacity < 1.0);
    update();
}

void VerticalTabSidebar::setTransitionOpacity(qreal opacity) {
    opacity = qBound(0.0, opacity, 1.0);
    if (opacity >= 1.0) {
        // The effect repaints the whole list through a pixmap, so it stays
        // installed only while a transition runs.
        if (m_scrollArea->graphicsEffect())
            m_scrollArea->setGraphicsEffect(nullptr);
        return;
    }

    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(m_scrollArea->graphicsEffect());
    if (!effect) {
        effect = new QGraphicsOpacityEffect(m_scrollArea);
        m_scrollArea->setGraphicsEffect(effect);
    }
    effect->setOpacity(opacity);
}

qreal VerticalTabSidebar::transitionOpacity() const {
    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(m_scrollArea->graphicsEffect());
    return effect ? effect->opacity() : 1.0;
}

void VerticalTabSidebar::setCollapsed(bool collapsed) {
    if (m_collapsed == collapsed)
        return;

    m_collapsed = collapsed;
    rebuild();
}

bool VerticalTabSidebar::isCollapsed() const {
    return m_collapsed;
}

QSize VerticalTabSidebar::minimumSizeHint() const {
    QSize size = QWidget::minimumSizeHint();
    // The scroll area asks for room it never uses: the rail is exactly as
    // wide as a tab tile, and the scroll bars overlay the content.
    if (m_collapsed)
        size.setWidth(collapsedWidth());
    return size;
}

int VerticalTabSidebar::collapsedWidth() const {
    return kProcessBadgeSize + 2 * (kContentMargin + kSectionHorizontalMargin + kHeaderHorizontalPadding);
}

void VerticalTabSidebar::paintEvent(QPaintEvent *) {
    const auto *helper = DGuiApplicationHelper::instance();
    QColor bg = helper->applicationPalette().color(QPalette::Window);
    bg.setAlpha(qRound(m_opacity * 255));

    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), bg);
}
