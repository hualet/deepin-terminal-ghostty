#pragma once

#include <QFont>
#include <QKeySequence>
#include <QObject>
#include <QSize>
#include <QString>

class QTimer;

namespace Dtk::Core {
class DSettings;
class QSettingBackend;
} // namespace Dtk::Core

class AppSettings : public QObject {
    Q_OBJECT

public:
    static AppSettings *instance();
    static void releaseInstance();

    Dtk::Core::DSettings *dsettings() const;

    QFont terminalFont() const;
    QFont defaultTerminalFont() const;
    void resetFontSize();
    void setTerminalFont(const QFont &font);

    int cursorShape() const;
    void setCursorShape(int shape);

    bool cursorBlink() const;
    void setCursorBlink(bool blink);

    int scrollbackLines() const;
    void setScrollbackLines(int lines);

    bool verticalTabsEnabled() const;
    void setVerticalTabsEnabled(bool enabled);

    QString tabTitleFormat() const;
    QString remoteTabTitleFormat() const;

    QString colorScheme() const;
    void setColorScheme(const QString &scheme);

    qreal opacity() const;
    bool backgroundBlur() const;
    void setOpacity(qreal opacity);

    bool sessionRestore() const;
    QString sessionRestoreBehavior() const;
    bool hideQuakeOnFocusLoss() const;
    bool reuseWindow() const;

    QSize windowSize() const;
    void saveWindowSize(const QSize &size);

    // Vertical sidebar window state, stored next to the window size. A width
    // of 0 means no width has been saved yet.
    bool sidebarCollapsed() const;
    void saveSidebarCollapsed(bool collapsed);
    int sidebarWidth() const;
    void saveSidebarWidth(int width);

    QKeySequence shortcut(const QString &name) const;
    void setShortcut(const QString &name, const QKeySequence &seq);

signals:
    void terminalFontChanged(const QFont &font);
    void cursorShapeChanged(int shape);
    void cursorBlinkChanged(bool blink);
    void scrollbackLinesChanged(int lines);
    void verticalTabsEnabledChanged(bool enabled);
    void tabTitleFormatChanged();
    void colorSchemeChanged(const QString &scheme);
    void opacityChanged(qreal opacity);
    void backgroundBlurChanged(bool enabled);

private:
    explicit AppSettings(QObject *parent = nullptr);
    void init();
    QTimer *stateTimer();

    Dtk::Core::DSettings *m_dsettings = nullptr;
    Dtk::Core::QSettingBackend *m_backend = nullptr;
    QString m_configPath;
    QTimer *m_stateTimer = nullptr;
    QSize m_pendingWindowSize;
    int m_pendingSidebarWidth = 0;
    static AppSettings *s_instance;
};
