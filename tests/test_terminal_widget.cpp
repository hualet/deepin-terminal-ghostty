#include "TerminalTheme.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QImage>
#include <QInputMethodEvent>
#include <QInputMethodQueryEvent>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>
#include <QWheelEvent>

// Undefine Qt's emit macro before Ghostty headers (same workaround as TerminalWidget.h)
#ifdef emit
#undef emit
#endif

#include "PtySession.h"
#include "TerminalWidget.h"

#include <ghostty/vt.h>

#include <unistd.h>

#include <memory>

class TestTerminalWidget : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {}
    void cleanupTestCase() {}

    void testBundledEngineBuild();
    void testEnginePasteSafety_data();
    void testEnginePasteSafety();
    void testInitialize();
    void testInputMethodSupport();
    void testAltLetterSendsEscapePrefix();
    void testUnicodeGraphemeWidths();
    void testTerminalReportedWorkingDirectory();
    void testNoAppSpecificSignals();
    void testSizeReport();
    void testTitleChanged();
    void testDesktopNotificationCallbacks();
    void testProgressReportCallbacks();
    void testProgramStatusReports();
    void testProgramStatusClearedAtShellPrompt();
    void testProgramStatusStripsFormatCharacters();
    void testProgramStatusStoreEvictsOldestRecord();
    void testProgramStatusAnswersSupportQuery();
    void testNormalOutputDoesNotReportVtProcessingError();
    void testShellIntegrationCommandDetection();
    void testGridSize();
    void testIgnoresTransientTinyResize();
    void testSetTerminalFont();
    void testSetCursorShape();
    void testSetCursorBlink();
    void testContentsMarginsInsetTerminalGridAndCursorRect();
    void testRendersSupplementaryPlaneCharacters();
    void testRendersLongGraphemeCells();
    void testRendersPreeditTextAcrossMultipleCells();
    void testFocusOutClearsPreeditText();
    void testRendersWideCharactersAcrossTwoCells();
    void testEmojiFallbackRendererCanBeForced();
    void testEmojiFallbackRendererShapesMultiCodepointEmoji();
    void testEmojiFallbackRendererShapesKeycapEmoji();
    void testEmojiFallbackRendererLeavesPlainDigitsAsText();
    void testEmojiFallbackRendererSizesVariationEmoji();
    void testEmojiFallbackRendererKeepsNarrowEmojiInOneCell();
    void testEmojiFallbackRendererSizedRelativeToCell();
    void testEmojiFallbackDoesNotOverlapFollowingCjkText();
    void testWarningEmojiVariationDoesNotAddExtraGapBeforeText();
    void testEmojiFallbackClusterPreservesBackgroundColor();
    void testEmojiFallbackClusterPreservesTextDecorations();
    void testSetTerminalFontInvalidatesEmojiModeDetection();
    void testFallbackGlyphDoesNotOverlapNextCell();
    void testSingleCodepointFallbackGlyphDoesNotClip();
    void testOverflowingSingleCodepointGlyphFitsCell();
    void testSymbolGlyphUsesBlankNeighborCell();
    void testBrailleSpinnerKeepsStableDotGeometry();
    void testKimiBlockLogoKeepsCellFillingGeometry();
    void testZoomedAsciiNotReshapedPerCharacter();
    void testRendersAnsiForegroundColors();
    void testRendersInverseTextWithDefaultColors();
    void testRendersInlineKittyPngImage();
    void testKittyImageCacheSurvivesUnrelatedOutput();
    void testKittyImageGenerationInvalidatesReplacement();
    void testKittyVirtualAndRelativePlacements();
    void testKittyPlaceholderPreservesBackgroundAndDecorations();
    void testKittyPlacementCropLayersAndClipping();
    void testKittyImageLayersAndAlpha();
    void testKittyImageDeletionAndAlternateScreen();
    void testKittyImageCacheSurvivesOtherImageMutation();
    void testKittyAnimationScheduling();
    void testKittyAnimationHonorsSynchronizedOutput();
    void testKittyAnimationFiniteLoopAndLifecycle();
    void testRendersTextDecorations();
    void testStyledTextKeepsCharactersOnCellGrid();
    void testConcealedTextDoesNotRenderGlyphs();
    void testRendersBoxDrawingCharactersWithoutTextShaping();
    void testCoalescesPlainTextIntoRenderRuns();
    void testCursorOnlyUpdatesUseNarrowRepaint();
    void testCoalescesBurstRepaintsWithoutLosingFinalFrame();
    void testCoalescesSmallPtyBurstsIntoSingleFlush();
    void testSynchronizedOutputDefersIncompleteFrame();
    void testSynchronizedOutputTimeoutPublishesFrame();
    void testIncrementalUpdatesRenderDirtyRowsOnly();
    void testCoalescesRapidResizeOperations();
    void testMouseTrackingEnabledSendsSGREvents();
    void testMouseTrackingDisabledDoesNotSendEvents();
    void testMouseTrackingReleaseSendsSGR();
    void testMouseTrackingClickStaysPressThenRelease();
    void testMouseTrackingWheelSendsSGR();

    void testCellInSelectionSameRow();
    void testCellInSelectionTopLeftToBottomRight();
    void testCellInSelectionBottomRightToTopLeft();
    void testCellInSelectionTopRightToBottomLeft();
    void testCellInSelectionBottomLeftToTopRight();
    void testSelectedTextTopLeftToBottomRight();
    void testSelectedTextBottomRightToTopLeft();
    void testApplyThemeSetsColors();
    void testThemeGeneratesHarmoniousExtendedPalette();

    void testCommandStateRunning();
    void testCommandStateSucceeded();
    void testCommandStateFailed();
    void testCommandStateIdleWhenNoResult();
    void testCommandStateTransitionSequence();

    void testDoubleClickSelectsWord();
    void testDoubleClickSelectsWordWithDots();
    void testDoubleClickSelectsWrappedFilename();
    void testDoubleClickSelectsWordWithHyphens();
    void testDoubleClickSelectsWordWithUnderscores();
    void testDoubleClickSelectsWordWithMixedPunctuation();
    void testDoubleClickStopsAtParentheses();
    void testDoubleClickStopsAtColon();
    void testDoubleClickStopsAtFullwidthComma();
    void testDoubleClickStopsAtAmpersand();
    void testDoubleClickStopsAtPlus();
    void testDoubleClickStopsAtHash();
    void testDoubleClickStopsAtExclamation();
    void testDoubleClickStopsAtGlob();
    void testDoubleClickSelectsPath();
    void testSingleClickDoesNotSelectCell();
    void testDoubleClickSetsSelectionClipboard();
    void testTripleClickSetsSelectionClipboard();
    void testTripleClickSelectsLine();
    void testDoubleClickDragExtendsByWord();
    void testTripleClickDragExtendsByLine();
    void testSelectionDragAboveViewportAutoScrollsUp();
    void testSelectionDragBelowViewportAutoScrollsDown();

    void testZoomInIncreasesFontSize();
    void testZoomOutDecreasesFontSize();
    void testZoomInClampsAtMaximum();
    void testZoomOutClampsAtMinimum();
    void testSetScrollbackLines();
    void testScrollbackLineCountMapsToByteBudget();
    void testLiveScrollbackLimitsReachGhostty();
    void testScrollbackCompressionWaitsForIdle();
    void testScrollbackCompressionRestartsIdleDelay();
    void testScrollbackCompressionPreservesContent();
    void testViewportScrollStateAndAbsoluteScroll();
    void testOutputDoesNotFollowBottomWhenViewportScrolledBack();
    void testOutputDoesNotRepaintScrolledBackViewportContent();
    void testContinuousOutputDoesNotMoveScrolledBackViewportContent();
    void testContinuousOutputDoesNotFollowBottomWhenScrollbackPrunes();
    void testOutputDoesNotFollowBottomAfterMouseWheelScrollback();
    void testPendingOutputDoesNotFollowBottomAfterMouseWheelScrollback();
    void testKeyInputFollowsBottomWhenViewportScrolledBack();
    void testInputMethodCommitFollowsBottomWhenViewportScrolledBack();
    void testPasteFollowsBottomWhenViewportScrolledBack();
    void testSetOpacity();
    void testSetOpacityRepaintsCachedBackground();
    void testSetOpacityFullDisablesTranslucentBackground();
    void testSetOpacityPartialEnablesTranslucentBackground();
    void testHasRunningProcessReturnsFalseForShell();
    void testHasRunningProcessIgnoresForgedShellCommandClear();
    void testSelectAllCreatesSelection();
    void testSelectAllThenCopyToClipboard();
    void testPasteFromClipboardSendsToPty();
    void testUnsafePasteWritesNothing_data();
    void testUnsafePasteWritesNothing();
    void testPasteConfirmationSnapshotAndStaleIds();
    void testSafeBracketedMultilinePaste();
    void testPasteAuthorizationCleared_data();
    void testPasteAuthorizationCleared();
    void testUnsafeFileDropRequiresConfirmation_data();
    void testUnsafeFileDropRequiresConfirmation();
    void testMiddleClickPasteRequiresConfirmation();
    void testDropLocalFileWritesEscapedPathToPty();
    void testRichClipboardWriteAck();
    void testRichClipboardList();
    void testClipboardWriteBounds_data();
    void testClipboardWriteBounds();
    void testClipboardWritePreservesMimeAndEmptyData();
    void testClipboardGrantsAreDirectional();
    void testClipboardReadBounds_data();
    void testClipboardReadBounds();
    void testClipboardOwnerReplacement_data();
    void testClipboardOwnerReplacement();
    void testClipboardProviderReplacementKeepsInvocationAlive();
    void testImageOnlyPaste();
    void testImageOnlyPrimaryPasteUsesSelectionFormats();
    void testClipboardCallbackReentryWindows();
    void testOuterEngineSignalReentry();
    void testPendingResizeObserverSeesBusy();
    void testCopyDuringEngineSignalUsesNoSelectionData();
    void testClipboardConsentDefersSessionClose();
    void testPasteReplyObserverSeesBusy();
    void testClipboardConsentDefersChildExit();
    void testRichClipboardBinaryRead_data();
    void testRichClipboardBinaryRead();
    void testRichClipboardRememberIsolation();
    void testRichClipboardPrimaryUnsupported();
    void testRichClipboardConsentSnapshot();
    void testRichClipboardPasteEvent();
    void testOsc52WritesClipboard();
    void testOsc52WritesClipboardAcrossChunks();
    void testOsc52ReadRequestDoesNotChangeClipboard();
    void testIterm2CopyWritesClipboard();
    void testSearchFindsMatchInTerminalContent();
    void testSearchNoMatch();
    void testSearchEmptyQueryClears();
    void testClearSearch();
    void testFindNextCycles();
    void testFindPreviousCycles();
    void testFindNextOnEmptyMatchesIsNoop();
    void testFindPreviousOnEmptyMatchesIsNoop();
    void testImportVtContentDropsPendingPtyOutput();
    void testImportVtContentClearsStaleShellIntegrationState();
    void testImportVtContentKeepsFuturePtyOutputAfterRestoredScreen();
    void testImportVtContentClearsStaleMouseTracking();

    void testBareLinkUriAtPositionDetectsHttp();
    void testHyperlinkUriAtPositionIgnoresBareLink();
    void testBareLinkCtrlClickActivatesLink();
    void testBareLinkUriAtPositionDetectsSupportedSchemes_data();
    void testBareLinkUriAtPositionDetectsSupportedSchemes();
    void testBareLinkTrimsTrailingPunctuationAndKeepsBalancedParentheses();
    void testBareLinkScanCacheReusesRowsAndPaintDoesNotScan();
    void testBareLinkHoverWorksWithoutMouseButton();
    void testBareLinkCachedRowDoesNotRefetchText();
    void testBareLinkHoverClearsOnScroll();
    void testBareLinkUnderlineAlignsWithLinkAfterWideCharacters();
    void testBareLinkUnderlinePixelsFollowLinkAfterWideCharacters();
    void testSelectionDragAcrossBareLinkSelectsText();
    void testBareLinkDetectsIpAddresses_data();
    void testBareLinkDetectsIpAddresses();
    void testBareLinkDoesNotDetectNumbersOrVersionsAsIp();
    void testBareLinkIpInsideSchemeUrlIsNotSplit();
    void testLinkUriAtPositionPrefersOsc8OverBareText();
    void testHyperlinkHoverDetection();
    void testHyperlinkCtrlClick();
    void testHyperlinkCursorChange();
    void testHyperlinkLeaveEvent();
    void testHyperlinkUnderlinePixels();
    void testHyperlinkHoverWithMouseTracking();
};

namespace {

class CountingTerminalWidget : public TerminalWidget {
    Q_OBJECT

public:
    using TerminalWidget::TerminalWidget;

    int paintCount() const { return m_paintCount; }

protected:
    void paintEvent(QPaintEvent *event) override {
        ++m_paintCount;
        TerminalWidget::paintEvent(event);
    }

private:
    int m_paintCount = 0;
};

class RecordingTerminalWidget : public CountingTerminalWidget {
    Q_OBJECT

public:
    using CountingTerminalWidget::CountingTerminalWidget;

    QString capturedSelectionClipboardText() const { return m_capturedSelectionClipboardText; }

protected:
    void setSelectionClipboardText(const QString &text) override { m_capturedSelectionClipboardText = text; }

private:
    QString m_capturedSelectionClipboardText;
};

QByteArray collectedPtyOutput(const QSignalSpy &spy) {
    QByteArray output;
    for (const QList<QVariant> &arguments : spy) {
        if (!arguments.isEmpty())
            output.append(arguments.at(0).toByteArray());
    }
    return output;
}

QImage renderWidgetImage(QWidget &widget) {
    QImage image(widget.size() * widget.devicePixelRatioF(), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(widget.devicePixelRatioF());
    image.fill(Qt::transparent);

    QPainter painter(&image);
    widget.render(&painter);
    return image;
}

QRect changedBounds(const QImage &before, const QImage &after) {
    if (before.size() != after.size()) {
        return {};
    }

    QRect bounds;
    for (int y = 0; y < before.height(); ++y) {
        for (int x = 0; x < before.width(); ++x) {
            if (before.pixel(x, y) != after.pixel(x, y)) {
                bounds |= QRect(x, y, 1, 1);
            }
        }
    }

    return bounds;
}

int countChangedPixels(const QImage &before, const QImage &after, const QRect &rect) {
    if (before.size() != after.size()) {
        return 0;
    }

    int count = 0;
    const QRect bounded = rect.intersected(before.rect());
    for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
        for (int x = bounded.left(); x <= bounded.right(); ++x) {
            if (before.pixel(x, y) != after.pixel(x, y)) {
                ++count;
            }
        }
    }

    return count;
}

qint64 residentSetBytes() {
    QFile statm(QStringLiteral("/proc/self/statm"));
    if (!statm.open(QIODevice::ReadOnly))
        return -1;

    const QList<QByteArray> fields = statm.readAll().simplified().split(' ');
    if (fields.size() < 2)
        return -1;

    bool ok = false;
    const qint64 residentPages = fields.at(1).toLongLong(&ok);
    return ok ? residentPages * sysconf(_SC_PAGESIZE) : -1;
}

void waitForNextPtyFlush(CountingTerminalWidget &widget, int previousFlushCount, int timeoutMs = 100) {
    QTRY_COMPARE_WITH_TIMEOUT(widget.debugPtyFlushCount(), previousFlushCount + 1, timeoutMs);
    QApplication::processEvents();
}

void feedClipboardOutput(CountingTerminalWidget &widget, const QByteArray &data) {
    const int previous = widget.debugPtyFlushCount();
    QVERIFY(QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, data)));
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugPtyFlushCount() > previous, 100);
    QApplication::processEvents();
}

bool initializeIdleTerminal(TerminalWidget &widget) {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    return widget.initialize();
}

void feedTerminalOutput(CountingTerminalWidget &widget, const QByteArray &data) {
    const int previousFlushCount = widget.debugPtyFlushCount();
    const bool invoked =
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, data));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
}

void populateAndScrollBack(CountingTerminalWidget &widget) {
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setFocus();
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("one\ntwo\nthree\nfour\nfive\nsix\n"));

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    widget.scrollViewportToOffset(0);
    QCOMPARE(widget.viewportScrollState().offset, 0);
}

int firstScreenRowContaining(const CountingTerminalWidget &widget, QStringView text) {
    for (int row = 0; row < 200; ++row) {
        if (widget.debugTextForScreenRow(row).contains(text))
            return row;
    }

    return -1;
}

QColor dominantChangedColor(const QImage &before, const QImage &after, const QRect &rect) {
    QColor bestColor;
    int bestDistance = -1;
    const QRect bounded = rect.intersected(before.rect());
    for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
        for (int x = bounded.left(); x <= bounded.right(); ++x) {
            if (before.pixel(x, y) == after.pixel(x, y))
                continue;

            const QColor color = QColor::fromRgba(after.pixel(x, y));
            const int distance = qAbs(color.red() - color.green()) + qAbs(color.red() - color.blue())
                                 + qAbs(color.green() - color.blue());
            if (distance > bestDistance) {
                bestDistance = distance;
                bestColor = color;
            }
        }
    }

    return bestColor;
}

int countRedPixels(const QImage &image, const QRect &rect) {
    int count = 0;
    const QRect bounded = rect.intersected(image.rect());
    for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
        for (int x = bounded.left(); x <= bounded.right(); ++x) {
            const QColor color = QColor::fromRgba(image.pixel(x, y));
            if (color.red() > 180 && color.green() < 80 && color.blue() < 80 && color.alpha() > 180)
                ++count;
        }
    }

    return count;
}

int countPixelsNear(const QImage &image, const QRect &rect, const QColor &target, int tolerance) {
    int count = 0;
    const QRect bounded = rect.intersected(image.rect());
    for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
        for (int x = bounded.left(); x <= bounded.right(); ++x) {
            const QColor color = QColor::fromRgba(image.pixel(x, y));
            if (qAbs(color.red() - target.red()) <= tolerance && qAbs(color.green() - target.green()) <= tolerance
                && qAbs(color.blue() - target.blue()) <= tolerance && color.alpha() > 180) {
                ++count;
            }
        }
    }

    return count;
}

int countColorfulPixels(const QImage &image, const QRect &rect) {
    int count = 0;
    const QRect bounded = rect.intersected(image.rect());
    for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
        for (int x = bounded.left(); x <= bounded.right(); ++x) {
            const QColor color = QColor::fromRgba(image.pixel(x, y));
            const int maxChannel = qMax(color.red(), qMax(color.green(), color.blue()));
            const int minChannel = qMin(color.red(), qMin(color.green(), color.blue()));
            if (color.alpha() > 20 && maxChannel - minChannel > 30)
                ++count;
        }
    }

    return count;
}

int firstPaintedColumnInCell(const QImage &image, const QRect &cellRect, const QColor &background) {
    const QRect bounded = cellRect.intersected(image.rect());
    for (int x = bounded.left(); x <= bounded.right(); ++x) {
        for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
            const QColor pixel = QColor::fromRgba(image.pixel(x, y));
            if (qAbs(pixel.red() - background.red()) > 8 || qAbs(pixel.green() - background.green()) > 8
                || qAbs(pixel.blue() - background.blue()) > 8) {
                return x;
            }
        }
    }

    return -1;
}

int lastPaintedColumn(const QImage &image, const QRect &rect, const QColor &background) {
    const QRect bounded = rect.intersected(image.rect());
    for (int x = bounded.right(); x >= bounded.left(); --x) {
        for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
            const QColor pixel = QColor::fromRgba(image.pixel(x, y));
            if (qAbs(pixel.red() - background.red()) > 8 || qAbs(pixel.green() - background.green()) > 8
                || qAbs(pixel.blue() - background.blue()) > 8) {
                return x;
            }
        }
    }

    return -1;
}

int lastColorfulColumn(const QImage &image, const QRect &rect) {
    const QRect bounded = rect.intersected(image.rect());
    for (int x = bounded.right(); x >= bounded.left(); --x) {
        for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
            const QColor color = QColor::fromRgba(image.pixel(x, y));
            const int maxChannel = qMax(color.red(), qMax(color.green(), color.blue()));
            const int minChannel = qMin(color.red(), qMin(color.green(), color.blue()));
            if (color.alpha() > 20 && maxChannel - minChannel > 30)
                return x;
        }
    }

    return -1;
}

} // namespace

void TestTerminalWidget::testBundledEngineBuild() {
    // The headers and the library are bundled as one set. A release build
    // reports exactly the header version, without a "-dev+hash" suffix.
    QCOMPARE(QByteArray(GHOSTTY_VT_VERSION), QByteArray("1.1.0"));
    QCOMPARE(QByteArray(ghostty_version()), QByteArray(GHOSTTY_VT_VERSION));

    GhosttyString version{};
    QCOMPARE(ghostty_build_info(GHOSTTY_BUILD_INFO_VERSION_STRING, &version), GHOSTTY_SUCCESS);
    QCOMPARE(QByteArray(reinterpret_cast<const char *>(version.ptr), static_cast<qsizetype>(version.len)),
             QByteArray(GHOSTTY_VT_VERSION));

    GhosttyOptimizeMode optimize{};
    QCOMPARE(ghostty_build_info(GHOSTTY_BUILD_INFO_OPTIMIZE, &optimize), GHOSTTY_SUCCESS);
    QCOMPARE(optimize, GHOSTTY_OPTIMIZE_RELEASE_FAST);

    bool enabled = false;
    QCOMPARE(ghostty_build_info(GHOSTTY_BUILD_INFO_SIMD, &enabled), GHOSTTY_SUCCESS);
    QVERIFY(enabled);
    QCOMPARE(ghostty_build_info(GHOSTTY_BUILD_INFO_KITTY_GRAPHICS, &enabled), GHOSTTY_SUCCESS);
    QVERIFY(enabled);
    QCOMPARE(ghostty_build_info(GHOSTTY_BUILD_INFO_TMUX_CONTROL_MODE, &enabled), GHOSTTY_SUCCESS);
    QVERIFY(!enabled);
}

void TestTerminalWidget::testEnginePasteSafety_data() {
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<bool>("safe");

    QTest::newRow("plain-text") << QByteArray("printf hello") << true;
    QTest::newRow("tab") << QByteArray("hello\tworld") << true;
    QTest::newRow("line-feed") << QByteArray("printf hello\nid") << false;
    QTest::newRow("carriage-return") << QByteArray("printf hello\rid") << false;
    QTest::newRow("crlf") << QByteArray("printf hello\r\nid") << false;
    QTest::newRow("bracketed-paste-end") << QByteArray("\x1b[201~id") << false;
}

void TestTerminalWidget::testEnginePasteSafety() {
    QFETCH(QByteArray, text);
    QFETCH(bool, safe);
    QCOMPARE(ghostty_paste_is_safe(text.constData(), static_cast<size_t>(text.size())), safe);
}

void TestTerminalWidget::testInitialize() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
}

void TestTerminalWidget::testInputMethodSupport() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setFocus();
    QVERIFY(widget.hasFocus());

    QVERIFY(widget.testAttribute(Qt::WA_InputMethodEnabled));

    QInputMethodQueryEvent queryEvent(Qt::ImEnabled);
    QApplication::sendEvent(&widget, &queryEvent);
    QVERIFY(queryEvent.value(Qt::ImEnabled).toBool());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataReceived);
    QVERIFY(spy.isValid());

    QTest::qWait(100);
    spy.clear();

    QInputMethodEvent imeEvent;
    imeEvent.setCommitString(QStringLiteral("中文"));
    QApplication::sendEvent(&widget, &imeEvent);
    QTest::keyClick(&widget, Qt::Key_Return);

    QTRY_VERIFY_WITH_TIMEOUT(collectedPtyOutput(spy).contains(QStringLiteral("中文").toUtf8()), 2000);
}

void TestTerminalWidget::testAltLetterSendsEscapePrefix() {
    // Alt+<printable> must be written to the PTY as ESC-prefixed text (M-b in
    // readline terms). Observe PtySession::dataWritten so the assertion checks
    // the widget's own output bytes and does not depend on the spawned shell
    // or on process-wide environment state.
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    widget.setFocus();

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    QKeyEvent altB(QEvent::KeyPress, Qt::Key_B, Qt::AltModifier, QStringLiteral("b"));
    QApplication::sendEvent(&widget, &altB);

    const auto wroteEscapePrefixedB = [&spy] {
        for (const auto &args : spy)
            if (args.at(0).toByteArray().contains(QByteArray("\x1b"
                                                             "b")))
                return true;
        return false;
    };
    QTRY_VERIFY_WITH_TIMEOUT(wroteEscapePrefixedB(), 2000);
}

void TestTerminalWidget::testUnicodeGraphemeWidths() {
    TerminalWidget widget;

    QCOMPARE(widget.debugUnicodeTextCellWidth(QStringLiteral("A")), 1);
    QCOMPARE(widget.debugUnicodeTextCellWidth(QString::fromUtf8("中")), 2);
    QCOMPARE(widget.debugUnicodeTextCellWidth(QString(QChar('e')) + QChar(0x0301)), 1);
    QCOMPARE(widget.debugUnicodeTextCellWidth(QString(QChar(0x2764)) + QChar(0xFE0E)), 1);
    QCOMPARE(widget.debugUnicodeTextCellWidth(QString(QChar(0x2764)) + QChar(0xFE0F)), 2);

    const char32_t familyCodepoints[] = {0x1F468, 0x200D, 0x1F469, 0x200D, 0x1F467};
    const QString family = QString::fromUcs4(familyCodepoints, std::size(familyCodepoints));
    QCOMPARE(widget.debugUnicodeTextCellWidth(family), 2);
}

void TestTerminalWidget::testTerminalReportedWorkingDirectory() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());
    const QString ptyWorkingDirectory = widget.workingDirectory();
    QSignalSpy spy(&widget, &TerminalWidget::workingDirectoryChanged);
    QVERIFY(spy.isValid());

    feedTerminalOutput(widget, QByteArray("\033]7;file://localhost/tmp/project%20dir\033\\"));
    QCOMPARE(widget.workingDirectory(), QStringLiteral("/tmp/project dir"));
    QCOMPARE(spy.count(), 1);

    feedTerminalOutput(widget, QByteArray("\033]1337;CurrentDir=/var/tmp\033\\"));
    QCOMPARE(widget.workingDirectory(), QStringLiteral("/var/tmp"));
    QCOMPARE(spy.count(), 2);

    feedTerminalOutput(widget, QByteArray("\033]7;file://remote.example/srv/project\033\\"));
    QCOMPARE(widget.workingDirectory(), ptyWorkingDirectory);
    QCOMPARE(spy.count(), 3);
}

void TestTerminalWidget::testNoAppSpecificSignals() {
    TerminalWidget widget;

    const QMetaObject *metaObject = widget.metaObject();
    QVERIFY(metaObject);

    QCOMPARE(metaObject->indexOfSignal("requestHorizontalSplit()"), -1);
    QCOMPARE(metaObject->indexOfSignal("requestVerticalSplit()"), -1);
    QCOMPARE(metaObject->indexOfSignal("requestCloseSplit()"), -1);
    QCOMPARE(metaObject->indexOfSignal("requestSearch()"), -1);
    QCOMPARE(metaObject->indexOfSignal("requestSettings()"), -1);
}

void TestTerminalWidget::testSizeReport() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    // Resize the widget to trigger grid size calculation
    widget.resize(960, 640);

    // The widget should have non-zero cell dimensions after resize
    // We verify this indirectly by checking that initialize succeeded
    // and the widget accepts the resize without crashing
    QVERIFY(true);
}

void TestTerminalWidget::testTitleChanged() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::terminalTitleChanged);
    QVERIFY(spy.isValid());

    // Feed an OSC sequence that sets the window title
    // ESC ] 0 ; title BEL  ->  \033]0;MyTestTitle\007
    QByteArray titleSequence = "\033]0;MyTestTitle\007";

    // Use the PtySession to feed data indirectly
    // Since TerminalWidget::onPtyDataReceived is private, we test via
    // the public interface by accessing PtySession through the widget
    // Actually, onPtyDataReceived is a private slot, but we can use
    // QMetaObject::invokeMethod to call it for testing
    bool invoked =
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, titleSequence));
    QVERIFY(invoked);

    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);
    QCOMPARE(spy.at(0).at(0).toString(), QString("MyTestTitle"));
}

void TestTerminalWidget::testDesktopNotificationCallbacks() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QSignalSpy spy(&widget, &TerminalWidget::desktopNotificationRequested);
    QVERIFY(spy.isValid());

    feedTerminalOutput(widget, QByteArray("\033]777;notify;Build;Needs "));
    QCOMPARE(spy.count(), 0);
    feedTerminalOutput(widget, QByteArray("attention\033\\"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("Build"));
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("Needs attention"));

    feedTerminalOutput(widget, QByteArray("\033]9;Complete\a"));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toString(), QString());
    QCOMPARE(spy.at(1).at(1).toString(), QStringLiteral("Complete"));
}

void TestTerminalWidget::testProgressReportCallbacks() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());
    QSignalSpy spy(&widget, &TerminalWidget::progressChanged);
    QVERIFY(spy.isValid());

    const QList<QByteArray> sequences = {
        QByteArray("\033]9;4;1;42\a"),    QByteArray("\033]9;4;3\033\\"),  QByteArray("\033]9;4;4;75\033\\"),
        QByteArray("\033]9;4;2;7\033\\"), QByteArray("\033]9;4;0;\033\\"),
    };
    for (const QByteArray &sequence : sequences)
        feedTerminalOutput(widget, sequence);

    QCOMPARE(spy.count(), 5);
    QCOMPARE(spy.at(0).at(0).value<TerminalWidget::ProgressState>(), TerminalWidget::ProgressState::Set);
    QCOMPARE(spy.at(0).at(1).toInt(), 42);
    QCOMPARE(spy.at(1).at(0).value<TerminalWidget::ProgressState>(), TerminalWidget::ProgressState::Indeterminate);
    QCOMPARE(spy.at(1).at(1).toInt(), -1);
    QCOMPARE(spy.at(2).at(0).value<TerminalWidget::ProgressState>(), TerminalWidget::ProgressState::Pause);
    QCOMPARE(spy.at(2).at(1).toInt(), 75);
    QCOMPARE(spy.at(3).at(0).value<TerminalWidget::ProgressState>(), TerminalWidget::ProgressState::Error);
    QCOMPARE(spy.at(3).at(1).toInt(), 7);
    QCOMPARE(spy.at(4).at(0).value<TerminalWidget::ProgressState>(), TerminalWidget::ProgressState::Remove);
    QCOMPARE(spy.at(4).at(1).toInt(), -1);
}

namespace {

QByteArray programStatusSequence(const QByteArray &body) {
    return QByteArray("\033]7501;") + body + QByteArray("\033\\");
}

// Keeps a live shell's own prompts from clearing the records under test.
bool initializeQuietTerminal(TerminalWidget &widget) {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");
    widget.setStartOptions(options);
    return widget.initialize();
}

} // namespace

void TestTerminalWidget::testProgramStatusReports() {
    CountingTerminalWidget widget;
    QVERIFY(initializeQuietTerminal(widget));
    QSignalSpy spy(&widget, &TerminalWidget::programStatusChanged);
    QVERIFY(spy.isValid());

    feedTerminalOutput(widget,
                       programStatusSequence("state=blocked:kind=permission:app=terraform:progress=40:msg=QXBwbHk/"));
    QCOMPARE(spy.count(), 1);
    QList<ProgramStatus> records = widget.programStatuses();
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).id, QString());
    QCOMPARE(records.at(0).state, ProgramStatus::State::Blocked);
    QCOMPARE(records.at(0).kind, ProgramStatus::Kind::Permission);
    QCOMPARE(records.at(0).progress, 40);
    QCOMPARE(records.at(0).app, QStringLiteral("terraform"));
    QCOMPARE(records.at(0).message, QStringLiteral("Apply?"));

    // A report replaces the whole record; omitted keys are dropped.
    feedTerminalOutput(widget, programStatusSequence("state=working"));
    records = widget.programStatuses();
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).state, ProgramStatus::State::Working);
    QCOMPARE(records.at(0).kind, ProgramStatus::Kind::None);
    QCOMPARE(records.at(0).progress, -1);
    QCOMPARE(records.at(0).app, QString());
    QCOMPARE(records.at(0).message, QString());

    feedTerminalOutput(widget, programStatusSequence("state=working:id=build"));
    feedTerminalOutput(widget, programStatusSequence("state=error:id=build/test"));
    feedTerminalOutput(widget, programStatusSequence("state=done:id=builder"));
    QCOMPARE(widget.programStatuses().size(), 4);

    // Clearing a record also clears its children, but not ids that only
    // share a prefix.
    feedTerminalOutput(widget, programStatusSequence("state=clear:id=build"));
    records = widget.programStatuses();
    QCOMPARE(records.size(), 2);
    QCOMPARE(records.at(0).id, QString());
    QCOMPARE(records.at(1).id, QStringLiteral("builder"));

    // A full reset removes every record.
    const int signalsBeforeReset = spy.count();
    feedTerminalOutput(widget, QByteArray("\033c"));
    QVERIFY(widget.programStatuses().isEmpty());
    QCOMPARE(spy.count(), signalsBeforeReset + 1);
}

void TestTerminalWidget::testProgramStatusClearedAtShellPrompt() {
    CountingTerminalWidget widget;
    QVERIFY(initializeQuietTerminal(widget));

    // The report and the prompt arrive in one chunk: the report must still
    // be applied before the prompt clears it.
    feedTerminalOutput(widget, programStatusSequence("state=working") + programStatusSequence("state=blocked:id=ask")
                                   + programStatusSequence("state=done:id=result")
                                   + QByteArray("\033]777;ShellCommand=\033\\$ "));
    QList<ProgramStatus> records = widget.programStatuses();
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).id, QStringLiteral("result"));
    QCOMPARE(records.at(0).state, ProgramStatus::State::Done);

    // Reports sent after the prompt in the same chunk survive it.
    const bool invoked = QMetaObject::invokeMethod(
        &widget, "onPtyDataReceived", Qt::DirectConnection,
        Q_ARG(QByteArray, QByteArray("\033]777;ShellCommand=\033\\") + programStatusSequence("state=working")));
    QVERIFY(invoked);
    QTRY_COMPARE_WITH_TIMEOUT(widget.programStatuses().size(), 2, 500);

    // OSC 133 prompts from other shell integrations clear active records too.
    feedTerminalOutput(widget, QByteArray("\033]133;A\007"));
    records = widget.programStatuses();
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).id, QStringLiteral("result"));

    QSignalSpy spy(&widget, &TerminalWidget::programStatusChanged);
    widget.acknowledgeProgramStatuses();
    QVERIFY(widget.programStatuses().isEmpty());
    QCOMPARE(spy.count(), 1);
    widget.acknowledgeProgramStatuses();
    QCOMPARE(spy.count(), 1);
}

void TestTerminalWidget::testProgramStatusStripsFormatCharacters() {
    CountingTerminalWidget widget;
    QVERIFY(initializeQuietTerminal(widget));

    const QByteArray message = QStringLiteral("Approve\u202Eexe.txt\u200B?").toUtf8().toBase64();
    feedTerminalOutput(widget, programStatusSequence("state=blocked:kind=question:msg=" + message));

    const QList<ProgramStatus> records = widget.programStatuses();
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).kind, ProgramStatus::Kind::Question);
    QCOMPARE(records.at(0).message, QStringLiteral("Approveexe.txt?"));
}

void TestTerminalWidget::testProgramStatusStoreEvictsOldestRecord() {
    ProgramStatusStore store;
    for (int i = 0; i < ProgramStatusStore::kMaxRecords; ++i) {
        ProgramStatus status;
        status.id = QStringLiteral("r%1").arg(i);
        status.state = ProgramStatus::State::Working;
        QVERIFY(store.apply(status));
    }

    // Updating r0 makes r1 the least recently updated record.
    ProgramStatus refreshed;
    refreshed.id = QStringLiteral("r0");
    refreshed.state = ProgramStatus::State::Done;
    QVERIFY(store.apply(refreshed));
    QVERIFY(!store.apply(refreshed));

    ProgramStatus extra;
    extra.id = QStringLiteral("extra");
    QVERIFY(store.apply(extra));
    QCOMPARE(store.size(), ProgramStatusStore::kMaxRecords);

    QStringList ids;
    for (const ProgramStatus &record : store.records())
        ids.append(record.id);
    QVERIFY(ids.contains(QStringLiteral("r0")));
    QVERIFY(!ids.contains(QStringLiteral("r1")));
    QVERIFY(ids.contains(QStringLiteral("extra")));
}

void TestTerminalWidget::testProgramStatusAnswersSupportQuery() {
    // Read the complete BEL-terminated capability reply rather than a fixed byte count.
    PtySession::StartOptions options;
    options.command = QStringLiteral("stty raw -echo; printf '\\033]7501;?\\007'; "
                                     "reply=; bell=$(printf '\\007'); "
                                     "while :; do byte=$(dd bs=1 count=1 2>/dev/null); "
                                     "[ \"$byte\" = \"$bell\" ] && break; reply=$reply$byte; done; "
                                     "stty sane; printf 'REPLY:%s:END\\n' \"$reply\" | tr -d '\\033'; sleep 5");

    CountingTerminalWidget widget;
    widget.resize(1600, 640);
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    QTRY_VERIFY_WITH_TIMEOUT(
        widget.visibleText().contains(
            QStringLiteral("REPLY:]7501;?:states=idle,working,done,blocked,error:kinds=permission,question,auth:END")),
        5000);
}

void TestTerminalWidget::testNormalOutputDoesNotReportVtProcessingError() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());
    QSignalSpy spy(&widget, &TerminalWidget::vtProcessingErrorDetected);
    QVERIFY(spy.isValid());

    feedTerminalOutput(widget, QByteArray("normal output\r\n\033[31mcolored\033[0m\r\n"));

    QVERIFY(!widget.hasVtProcessingError());
    QCOMPARE(spy.count(), 0);
}

void TestTerminalWidget::testShellIntegrationCommandDetection() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::shellCommandChanged);
    QVERIFY(spy.isValid());

    const QByteArray vscodeCommand = "\033]633;E;python -m aider\\x3b echo done\007";
    bool invoked =
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, vscodeCommand));
    QVERIFY(invoked);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);
    QCOMPARE(widget.property("shellCommand").toString(), QStringLiteral("python -m aider; echo done"));

    const QByteArray weztermCommand = QByteArray("\033]1337;SetUserVar=WEZTERM_PROG=")
                                      + QByteArray("Y29kZXggLiAteSAtLW1vZGVsIGc1Cg==") + QByteArray("\033\\");
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, weztermCommand));
    QVERIFY(invoked);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 100);
    QCOMPARE(widget.property("shellCommand").toString(), QStringLiteral("codex . -y --model g5"));

    const QByteArray qtGhosttyCommand = QByteArray("\033]777;ShellCommand=")
                                        + QByteArray("Y2xhdWRlIC0tc2tpcC1wZXJtaXNzaW9ucw==") + QByteArray("\033\\");
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, qtGhosttyCommand));
    QVERIFY(invoked);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 3, 100);
    QCOMPARE(widget.property("shellCommand").toString(), QStringLiteral("claude --skip-permissions"));

    const QByteArray qtGhosttyClearCommand = "\033]777;ShellCommand=\033\\";
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, qtGhosttyClearCommand));
    QVERIFY(invoked);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 4, 100);
    QCOMPARE(widget.property("shellCommand").toString(), QString());
}

void TestTerminalWidget::testGridSize() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    // Test different sizes
    widget.resize(640, 480);
    // Grid should be recalculated on next paint/resize event

    widget.resize(1920, 1080);
    // Should not crash

    QVERIFY(true);
}

void TestTerminalWidget::testIgnoresTransientTinyResize() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    widget.resize(960, 640);
    QApplication::processEvents();

    const int originalCols = widget.terminalColumns();
    const int originalRows = widget.terminalRows();
    QVERIFY(originalCols > 1);
    QVERIFY(originalRows > 1);

    widget.resize(1, 1);
    QApplication::processEvents();

    QCOMPARE(widget.terminalColumns(), originalCols);
    QCOMPARE(widget.terminalRows(), originalRows);
}

void TestTerminalWidget::testSetTerminalFont() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QFont font("Courier New", 16);
    widget.setTerminalFont(font);
    // Verify the font was applied by triggering a resize
    widget.resize(800, 600);
    QVERIFY(true);
}

void TestTerminalWidget::testSetCursorShape() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.setCursorShape(1); // Bar
    widget.setCursorShape(2); // Underline
    widget.setCursorShape(0); // Block
    QVERIFY(true);
}

void TestTerminalWidget::testSetCursorBlink() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.setCursorBlinkEnabled(false);
    widget.setCursorBlinkEnabled(true);
    QVERIFY(true);
}

void TestTerminalWidget::testRendersSupplementaryPlaneCharacters() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    const QByteArray emojiLine = QStringLiteral("hello 🌍\n").toUtf8();
    const bool invoked =
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, emojiLine));
    QVERIFY(invoked);

    widget.repaint();
    QApplication::processEvents();

    QVERIFY(true);
}

void TestTerminalWidget::testRendersLongGraphemeCells() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    QString longGrapheme = QStringLiteral("a");
    for (int i = 0; i < 32; ++i)
        longGrapheme.append(QChar(0x0301));
    longGrapheme.append(QChar(u'\n'));

    const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, longGrapheme.toUtf8()));
    QVERIFY(invoked);

    widget.repaint();
    QApplication::processEvents();

    QVERIFY(true);
}

void TestTerminalWidget::testContentsMarginsInsetTerminalGridAndCursorRect() {
    TerminalWidget baselineWidget;
    QVERIFY(baselineWidget.initialize());
    baselineWidget.resize(960, 640);

    TerminalWidget paddedWidget;
    paddedWidget.setContentsMargins(4, 4, 4, 4);
    QVERIFY(paddedWidget.initialize());
    paddedWidget.resize(960, 640);
    paddedWidget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&paddedWidget));
    QApplication::processEvents();

    QVERIFY(paddedWidget.terminalColumns() < baselineWidget.terminalColumns());

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&paddedWidget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QCOMPARE(cursorRect.topLeft(), QPoint(4, 4));
}

void TestTerminalWidget::testRendersPreeditTextAcrossMultipleCells() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setFocus();
    QVERIFY(widget.hasFocus());
    widget.setCursorBlinkEnabled(false);
    QApplication::processEvents();

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);

    QInputMethodEvent imeEvent(QStringLiteral("中文"), {});
    QApplication::sendEvent(&widget, &imeEvent);
    QApplication::processEvents();

    const QImage after = renderWidgetImage(widget);
    const QRect diff = changedBounds(before, after);
    QVERIFY2(diff.isValid(), "preedit text should change the rendered output");
    QVERIFY2(diff.width() > cursorRect.width(), "preedit text should render wider than a single terminal cell");
}

void TestTerminalWidget::testFocusOutClearsPreeditText() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setFocus();
    QVERIFY(widget.hasFocus());
    widget.setCursorBlinkEnabled(false);
    QApplication::processEvents();

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);

    QInputMethodEvent imeEvent(QStringLiteral("中文"), {});
    QApplication::sendEvent(&widget, &imeEvent);
    QApplication::processEvents();

    QFocusEvent focusOut(QEvent::FocusOut, Qt::OtherFocusReason);
    QApplication::sendEvent(&widget, &focusOut);
    QApplication::processEvents();

    const QImage afterFocusOut = renderWidgetImage(widget);
    const QRect diff = changedBounds(before, afterFocusOut);
    QVERIFY2(!diff.isValid() || diff.width() <= cursorRect.width(),
             "focus loss should remove preedit text instead of leaving multi-cell composition visible");
}

void TestTerminalWidget::testRendersWideCharactersAcrossTwoCells() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);
    const int previousFlushCount = widget.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QStringLiteral("中\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect diff = changedBounds(before, after);
    const QRect firstCellRect(cursorRect.topLeft(), cursorRect.size());
    const QRect secondCellRect(cursorRect.topLeft() + QPoint(cursorRect.width(), 0), cursorRect.size());
    const int secondCellChanges = countChangedPixels(before, after, secondCellRect);
    QVERIFY2(diff.isValid(), "wide character should change the rendered output");
    QVERIFY2(diff.width() > cursorRect.width(), "wide character should render wider than a single terminal cell");
    QVERIFY2(secondCellChanges > cursorRect.width() * 3,
             "wide character should visibly paint a meaningful portion of the second terminal cell");
}

void TestTerminalWidget::testEmojiFallbackRendererCanBeForced() {
    CountingTerminalWidget widget;
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QStringLiteral("⚠\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect firstCellRect(cursorRect.topLeft(), cursorRect.size());
    QVERIFY2(widget.debugLastFrameEmojiFallbackDrawCount() > 0, "forced fallback mode should use emoji fallback draws");
    QVERIFY2(countChangedPixels(before, after, firstCellRect) > 0, "emoji fallback should paint the emoji cell");
}

void TestTerminalWidget::testEmojiFallbackRendererShapesMultiCodepointEmoji() {
    CountingTerminalWidget widget;
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QStringLiteral("🇨🇳\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect firstCellRect(cursorRect.topLeft(), QSize(cursorRect.width() * 2, cursorRect.height()));
    QCOMPARE(widget.debugLastFrameEmojiFallbackDrawCount(), 1);
    QVERIFY2(countChangedPixels(before, after, firstCellRect) > 0, "emoji fallback should paint the shaped emoji cell");
}

void TestTerminalWidget::testEmojiFallbackRendererShapesKeycapEmoji() {
    CountingTerminalWidget widget;
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QStringLiteral("1️⃣\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect firstCellRect(cursorRect.topLeft(), QSize(cursorRect.width() * 2, cursorRect.height()));
    QVERIFY2(widget.debugLastFrameEmojiFallbackDrawCount() > 0, "keycap emoji should use the fallback renderer");
    QVERIFY2(countChangedPixels(before, after, firstCellRect) > 0, "keycap emoji fallback should paint the cell");
}

void TestTerminalWidget::testEmojiFallbackRendererLeavesPlainDigitsAsText() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(
        &widget, "onPtyDataReceived", Qt::DirectConnection,
        Q_ARG(QByteArray, QStringLiteral("K2.7 Code is ready higher end-to-end coding task success rates\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    renderWidgetImage(widget);
    QCOMPARE(widget.visibleText().trimmed(),
             QStringLiteral("K2.7 Code is ready higher end-to-end coding task success rates"));
    QCOMPARE(widget.debugLastFrameEmojiFallbackDrawCount(), 0);
}

void TestTerminalWidget::testEmojiFallbackRendererSizesVariationEmoji() {
    CountingTerminalWidget widget;
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QStringLiteral("✌️\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    QVERIFY2(widget.debugLastFrameEmojiFallbackDrawCount() > 0, "variation emoji should use the fallback renderer");
    QVERIFY2(countChangedPixels(before, after, cursorRect) > 0,
             "variation emoji fallback should paint its terminal cell");
    QVERIFY2(!widget.visibleText().contains(QStringLiteral("<fe0f>"), Qt::CaseInsensitive),
             "variation selector placeholders should not leak into visible terminal text");
}

void TestTerminalWidget::testEmojiFallbackRendererKeepsNarrowEmojiInOneCell() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QStringLiteral("©️\n").toUtf8()));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect secondCellRect(cursorRect.topLeft() + QPoint(cursorRect.width(), 0), cursorRect.size());
    QVERIFY2(widget.debugLastFrameEmojiFallbackDrawCount() > 0, "copyright sign should use emoji fallback");
    QCOMPARE(countChangedPixels(before, after, secondCellRect), 0);
}

void TestTerminalWidget::testEmojiFallbackRendererSizedRelativeToCell() {
    // Regression test: a 4px horizontal inset used to shrink single-cell custom-fallback
    // emoji to a small fraction of the cell width (e.g. 3px in an 11px cell at 14pt), so
    // every emoji looked far smaller than the surrounding text. The fallback bitmap must
    // keep a reasonable size relative to its terminal cell.
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    const QImage before = renderWidgetImage(widget);
    feedTerminalOutput(widget, QStringLiteral("☀️\n").toUtf8());
    const QImage after = renderWidgetImage(widget);

    QVERIFY2(widget.debugLastFrameEmojiFallbackDrawCount() > 0, "sun emoji should use the fallback renderer");
    QVERIFY2(countColorfulPixels(after, cursorRect) > 0, "fallback emoji should paint color pixels in its cell");

    const QRect cellRect(cursorRect.topLeft(), cursorRect.size());
    int firstColorful = -1;
    int lastColorful = -1;
    for (int x = cellRect.left(); x <= cellRect.right(); ++x) {
        for (int yy = cellRect.top(); yy <= cellRect.bottom(); ++yy) {
            const QColor color = QColor::fromRgba(after.pixel(x, yy));
            const int maxChannel = qMax(color.red(), qMax(color.green(), color.blue()));
            const int minChannel = qMin(color.red(), qMin(color.green(), color.blue()));
            if (color.alpha() > 20 && maxChannel - minChannel > 30) {
                if (firstColorful < 0)
                    firstColorful = x;
                lastColorful = x;
                break;
            }
        }
    }
    QVERIFY2(firstColorful >= 0 && lastColorful >= 0, "fallback emoji should leave a colorful footprint in its cell");

    const int renderedWidth = lastColorful - firstColorful + 1;
    const int cellWidth = cursorRect.width();
    // With a 1.5px horizontal inset, the fallback image gains roughly one pixel at
    // common terminal cell widths. Require at least 60% so the current 2px inset
    // fails while leaving room for rasterization differences across environments.
    QVERIFY2(renderedWidth * 100 >= cellWidth * 60,
             qPrintable(QStringLiteral("fallback emoji rendered %1px wide in a %2px cell (cellWidth=%3); "
                                       "it should fill most of the cell, not a small fraction")
                            .arg(renderedWidth)
                            .arg(cellWidth)
                            .arg(cellWidth)));
}

void TestTerminalWidget::testEmojiFallbackDoesNotOverlapFollowingCjkText() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    feedTerminalOutput(widget, QStringLiteral("今天是个好日子 ☀️，早上喝了杯咖啡 ☕，\n"
                                              "然后开始写代码 💻。中午和朋友约了饭 🍜，\n"
                                              "聊了很多有趣的话题 🗣️。下午去公园散步 🌳，\n")
                                   .toUtf8());

    const QImage frame = renderWidgetImage(widget);
    const QColor background = widget.debugAppliedBackground();
    const QFontMetrics fm(widget.terminalFont());
    const int expectedFirstLineCjkCell = 16;
    const int expectedFirstLineEmojiCell = 15;
    const QRect emojiCells(expectedFirstLineEmojiCell * fm.horizontalAdvance('M'), 0, fm.horizontalAdvance('M'),
                           fm.height());
    const QRect followingCjkCell(expectedFirstLineCjkCell * fm.horizontalAdvance('M'), 0, fm.horizontalAdvance('M'),
                                 fm.height());

    QCOMPARE(countColorfulPixels(frame, followingCjkCell), 0);
    const int emojiRight = lastColorfulColumn(frame, emojiCells);
    QVERIFY2(emojiRight <= followingCjkCell.left() - 2,
             qPrintable(QStringLiteral("emoji fallback should leave a gap before following Chinese punctuation; "
                                       "right=%1 limit=%2")
                            .arg(emojiRight)
                            .arg(followingCjkCell.left() - 2)));
}

void TestTerminalWidget::testWarningEmojiVariationDoesNotAddExtraGapBeforeText() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    feedTerminalOutput(widget, QStringLiteral("⚠️ 需要 agent 各自写 tool 定义（mem0 SDK 减量但不包扩展）\n").toUtf8());

    const QImage frame = renderWidgetImage(widget);
    const QColor background = widget.debugAppliedBackground();
    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance('M');
    const int cellHeight = fm.height();
    const QRect warningCell(cursorRect.topLeft(), QSize(cellWidth, cellHeight));
    const QRect followingSpaceCell(cursorRect.topLeft() + QPoint(cellWidth, 0), QSize(cellWidth, cellHeight));
    const QRect firstChineseCell(cursorRect.topLeft() + QPoint(2 * cellWidth, 0), QSize(cellWidth, cellHeight));

    QVERIFY2(countColorfulPixels(frame, warningCell) > 0,
             "warning emoji variation fallback must remain a color emoji in the first terminal cell");
    QVERIFY2(countColorfulPixels(frame, followingSpaceCell) > 0,
             "warning emoji variation fallback should use the explicit following blank cell for normal size");
    QCOMPARE(countColorfulPixels(frame, firstChineseCell), 0);
    QVERIFY2(firstPaintedColumnInCell(frame, firstChineseCell, background) >= 0,
             "variation selector fallback must not create an extra blank cell before following text");
    QCOMPARE(widget.debugTextForScreenRow(0),
             QStringLiteral("⚠️ 需要 agent 各自写 tool 定义（mem0 SDK 减量但不包扩展）"));
}

void TestTerminalWidget::testEmojiFallbackClusterPreservesBackgroundColor() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    feedTerminalOutput(widget, QStringLiteral("\033[48;2;40;90;160m👨‍👩‍👧‍👦\033[0m\n").toUtf8());

    const QImage frame = renderWidgetImage(widget);
    const QFontMetrics fm(widget.terminalFont());
    const QRect firstTwoCells(0, 0, fm.horizontalAdvance('M') * 2, fm.height());
    const QColor customBackground(40, 90, 160);
    QVERIFY2(countPixelsNear(frame, firstTwoCells, customBackground, 6) > firstTwoCells.width(),
             "emoji cluster overlay should preserve the cell background it clears before repainting");
}

void TestTerminalWidget::testEmojiFallbackClusterPreservesTextDecorations() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    feedTerminalOutput(widget, QStringLiteral("\033[4;58;2;255;0;0m👨‍👩‍👧‍👦\033[0m\n").toUtf8());

    const QImage frame = renderWidgetImage(widget);
    const QFontMetrics fm(widget.terminalFont());
    const QRect underlineBand(0, qMin(fm.height() - 1, fm.ascent() + 1), fm.horizontalAdvance('M') * 2, 3);
    QVERIFY2(countPixelsNear(frame, underlineBand, QColor(255, 0, 0), 12) > 0,
             "emoji cluster overlay should redraw underline decorations after clearing cells");
}

void TestTerminalWidget::testSetTerminalFontInvalidatesEmojiModeDetection() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());
    QVERIFY(!widget.debugHasDetectedEmojiRenderMode());

    (void)widget.debugEmojiRenderMode();
    QVERIFY(widget.debugHasDetectedEmojiRenderMode());

    QFont font = widget.terminalFont();
    font.setPointSize(font.pointSize() + 1);
    widget.setTerminalFont(font);
    QVERIFY(!widget.debugHasDetectedEmojiRenderMode());
}

void TestTerminalWidget::testFallbackGlyphDoesNotOverlapNextCell() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::QtNative);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    const QByteArray output = QStringLiteral("⚠️\n").toUtf8();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, output));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect firstCellRect(cursorRect.topLeft(), cursorRect.size());
    const QRect nextCellRect(cursorRect.topLeft() + QPoint(cursorRect.width(), 0), cursorRect.size());
    QCOMPARE(countChangedPixels(before, after, nextCellRect), 0);
}

void TestTerminalWidget::testSingleCodepointFallbackGlyphDoesNotClip() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::QtNative);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?25l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    QVERIFY(cursorRect.width() > 0);

    const QImage before = renderWidgetImage(widget);
    previousFlushCount = widget.debugPtyFlushCount();
    const QByteArray output = QStringLiteral("⚠\n").toUtf8();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, output));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect firstCellRect(cursorRect.topLeft(), cursorRect.size());
    const QRect nextCellRect(cursorRect.topLeft() + QPoint(cursorRect.width(), 0), cursorRect.size());
    const QRect rightEdgeRect(firstCellRect.right(), firstCellRect.top(), 1, firstCellRect.height());
    QVERIFY2(countChangedPixels(before, after, rightEdgeRect) <= 1,
             "single-codepoint fallback glyph should be fitted inside the cell instead of being cut");
    QCOMPARE(countChangedPixels(before, after, nextCellRect), 0);
}

void TestTerminalWidget::testOverflowingSingleCodepointGlyphFitsCell() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    widget.debugSetEmojiRenderModeForTesting(TerminalWidget::EmojiRenderMode::CustomFallback);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());

    const QImage before = renderWidgetImage(widget);
    feedTerminalOutput(widget, QStringLiteral("※ recap").toUtf8());
    const QImage after = renderWidgetImage(widget);

    const QRect markCell(cursorRect.topLeft(), cursorRect.size());
    const QRect followingCell(cursorRect.topLeft() + QPoint(cursorRect.width(), 0), cursorRect.size());
    const QRect glyphBounds = changedBounds(before.copy(markCell), after.copy(markCell));

    QVERIFY(glyphBounds.isValid());
    QVERIFY(glyphBounds.left() > 0);
    QVERIFY(glyphBounds.right() < markCell.width() - 1);
    QVERIFY2(qAbs(glyphBounds.left() - (markCell.width() - 1 - glyphBounds.right())) <= 1,
             "overflowing single-codepoint glyph should be fitted and centered instead of clipped");
    QCOMPARE(countChangedPixels(before, after, followingCell), 0);
    QCOMPARE(widget.debugLastFrameEmojiFallbackDrawCount(), 0);
}

void TestTerminalWidget::testSymbolGlyphUsesBlankNeighborCell() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const QString circledOne = QStringLiteral("\u2460");
    const QFontMetricsF metrics(widget.terminalFont());
    if (metrics.tightBoundingRect(circledOne).width() <= metrics.horizontalAdvance(QLatin1Char('M')))
        QSKIP("the resolved fallback font draws U+2460 within one cell");

    feedTerminalOutput(widget, QByteArray("\033[?25l"));

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect cursorRect = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(cursorRect.isValid());
    const int cellWidth = cursorRect.width();
    const QRect firstLineSpan(cursorRect.topLeft(), QSize(cellWidth * 2, cursorRect.height()));
    const QRect secondLineCell = cursorRect.translated(0, cursorRect.height());

    const QImage before = renderWidgetImage(widget);
    feedTerminalOutput(widget,
                       (circledOne + QStringLiteral(" x\r\n") + circledOne + QStringLiteral("\uFF1A")).toUtf8());
    const QImage after = renderWidgetImage(widget);

    // A blank following cell lets the symbol keep its natural size across two cells.
    const QRect spanBounds = changedBounds(before.copy(firstLineSpan), after.copy(firstLineSpan));
    QVERIFY(spanBounds.isValid());
    QVERIFY2(spanBounds.width() > cellWidth, "symbol before a blank cell should extend into that cell");

    // An occupied following cell constrains it to one cell, but it should fill that cell.
    const QRect cellBounds = changedBounds(before.copy(secondLineCell), after.copy(secondLineCell));
    QVERIFY(cellBounds.isValid());
    QVERIFY2(cellBounds.width() >= cellWidth - 1, "one-cell symbol should use the full cell width");
}

void TestTerminalWidget::testBrailleSpinnerKeepsStableDotGeometry() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QFont brailleFont(QStringLiteral("DejaVu Sans Mono"));
    brailleFont.setStyleHint(QFont::Monospace);
    brailleFont.setFixedPitch(true);
    brailleFont.setPointSize(12);
    widget.debugSetRawTerminalFont(brailleFont);
    QVERIFY(widget.initialize());
    widget.resize(320, 100);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    const QImage blankFrame = renderWidgetImage(widget);

    const QStringList frames = {
        QStringLiteral("⠋"), QStringLiteral("⠙"), QStringLiteral("⠹"), QStringLiteral("⠸"), QStringLiteral("⠼"),
        QStringLiteral("⠴"), QStringLiteral("⠦"), QStringLiteral("⠧"), QStringLiteral("⠇"), QStringLiteral("⠏"),
    };
    const QList<int> dotCounts = {3, 3, 4, 3, 4, 3, 3, 4, 3, 4};
    const QFontMetricsF metrics(widget.terminalFont());
    const QString fitReference(QChar(0x28FF));
    QVERIFY2(metrics.horizontalAdvance(fitReference) > metrics.horizontalAdvance(QLatin1Char('M'))
                 || metrics.tightBoundingRect(fitReference).width() > metrics.horizontalAdvance(QLatin1Char('M')),
             "test font must exercise the overflowing-glyph fit path");

    QInputMethodQueryEvent queryEvent(Qt::ImCursorRectangle);
    QApplication::sendEvent(&widget, &queryEvent);
    const QRect logicalCell = queryEvent.value(Qt::ImCursorRectangle).toRect();
    QVERIFY(logicalCell.isValid());
    const qreal devicePixelRatio = blankFrame.devicePixelRatio();
    const QRect imageCell(qFloor(logicalCell.x() * devicePixelRatio), qFloor(logicalCell.y() * devicePixelRatio),
                          qCeil((logicalCell.x() + logicalCell.width()) * devicePixelRatio)
                              - qFloor(logicalCell.x() * devicePixelRatio),
                          qCeil((logicalCell.y() + logicalCell.height()) * devicePixelRatio)
                              - qFloor(logicalCell.y() * devicePixelRatio));
    const QRect nextImageCell = imageCell.translated(imageCell.width(), 0);

    feedTerminalOutput(widget, QByteArray("\r\033[2K") + fitReference.toUtf8());
    const QImage referenceFrame = renderWidgetImage(widget);
    const int referencePixels = countChangedPixels(blankFrame, referenceFrame, imageCell);
    QVERIFY2(referencePixels > 0, "the all-dots Braille fitting reference should be visible");

    for (int i = 0; i < frames.size(); ++i) {
        feedTerminalOutput(widget, QByteArray("\r\033[2K") + frames.at(i).toUtf8());
        const QImage spinnerFrame = renderWidgetImage(widget);
        const int paintedPixels = countChangedPixels(blankFrame, spinnerFrame, imageCell);
        QVERIFY2(paintedPixels > 0, "every spinner frame should paint its Braille dots");

        int pixelsOutsideReference = 0;
        for (int y = imageCell.top(); y <= imageCell.bottom(); ++y) {
            for (int x = imageCell.left(); x <= imageCell.right(); ++x) {
                const bool spinnerPainted = spinnerFrame.pixel(x, y) != blankFrame.pixel(x, y);
                const bool referencePainted = referenceFrame.pixel(x, y) != blankFrame.pixel(x, y);
                if (spinnerPainted && !referencePainted)
                    ++pixelsOutsideReference;
            }
        }

        QVERIFY2(pixelsOutsideReference == 0,
                 qPrintable(QStringLiteral("Braille frame %1 moved %2 pixels outside the shared dot grid")
                                .arg(frames.at(i))
                                .arg(pixelsOutsideReference)));

        const int expectedPixels = referencePixels * dotCounts.at(i) / 8;
        QVERIFY2(qAbs(paintedPixels - expectedPixels) * 100 <= expectedPixels * 20,
                 qPrintable(QStringLiteral("Braille frame %1 paints %2 pixels; shared dot geometry expects %3")
                                .arg(frames.at(i))
                                .arg(paintedPixels)
                                .arg(expectedPixels)));

        QCOMPARE(countChangedPixels(blankFrame, spinnerFrame, nextImageCell), 0);
    }
}

void TestTerminalWidget::testKimiBlockLogoKeepsCellFillingGeometry() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QFont font(QStringLiteral("DejaVu Sans Mono"));
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    font.setPointSize(12);
    widget.debugSetRawTerminalFont(font);
    QVERIFY(widget.initialize());
    widget.resize(320, 100);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\033[?25l"));
    feedTerminalOutput(widget, QStringLiteral("\033[38;2;80;160;240m▐█▛█▛█▌\r\n▐█████▌\033[0m").toUtf8());
    const QImage frame = renderWidgetImage(widget);

    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance(QLatin1Char('M'));
    const int cellHeight = fm.height();
    for (int column = 1; column <= 5; ++column) {
        const QRect cell(column * cellWidth, cellHeight, cellWidth, cellHeight);
        const int blockPixels = countPixelsNear(frame, cell, QColor(80, 160, 240), 24);
        const int minimumPixels = cell.width() * cell.height() * 80 / 100;
        QVERIFY2(blockPixels >= minimumPixels, qPrintable(QStringLiteral("full block cell %1 covers only %2/%3 pixels")
                                                              .arg(column)
                                                              .arg(blockPixels)
                                                              .arg(cell.width() * cell.height())));
    }
}

void TestTerminalWidget::testZoomedAsciiNotReshapedPerCharacter() {
    // Regression test: a too-wide cell-fit predicate used to pull plain ASCII into the
    // per-character rescale branch, so a zoomed (non-default) line was drawn with each
    // letter at a different pointSize and looked distorted. This reproduces that by
    // zooming the font and checking that each rendered glyph keeps its native ink width
    // instead of an arbitrary per-character rescale.
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    // A non-default point size mirrors what zoomIn/zoomOut produces. 13pt is known to
    // trip the old subpixel-overflow predicate for most of these ASCII glyphs.
    QFont zoomed(QStringLiteral("DejaVu Sans Mono"));
    zoomed.setStyleHint(QFont::Monospace);
    zoomed.setFixedPitch(true);
    zoomed.setPointSize(13);
    widget.debugSetRawTerminalFont(zoomed);
    QVERIFY(widget.initialize());
    widget.resize(480, 120);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance(QLatin1Char('M'));
    const int cellHeight = fm.height();
    const QColor background = widget.debugAppliedBackground();

    // Characters known to trigger the old predicate at this size, including narrow ink
    // glyphs that the old branch would have *enlarged* (scale > 1, e.g. '.', '!').
    const QString line = QStringLiteral("W.H!");
    feedTerminalOutput(widget, QByteArray("\r\033[2K") + line.toUtf8());
    const QImage frame = renderWidgetImage(widget);

    for (int i = 0; i < line.size(); ++i) {
        const QRect cellRect(cellWidth * i, 0, cellWidth, cellHeight);
        const QRectF nativeInk = fm.tightBoundingRect(line.at(i));
        const int nativeInkWidth = qRound(nativeInk.width());

        const int left = firstPaintedColumnInCell(frame, cellRect, background);
        const int right = lastPaintedColumn(frame, cellRect, background);
        QVERIFY2(left >= 0, "each zoomed character should paint in its own cell");
        QVERIFY2(right >= 0, "each zoomed character should paint in its own cell");

        const int renderedInkWidth = right - left + 1;
        // With the fix, glyphs are drawn at their native size (only the cellRect clip
        // guards overflow), so the rendered ink width tracks the native metrics. The
        // old rescale path shrank wide glyphs and enlarged narrow ones far outside this
        // tolerance.
        QVERIFY2(qAbs(renderedInkWidth - nativeInkWidth) <= 2,
                 qPrintable(QStringLiteral("zoomed '%1' ink width %2 diverged from native %3; "
                                           "glyph was reshaped instead of drawn at native size")
                                .arg(line.at(i))
                                .arg(renderedInkWidth)
                                .arg(nativeInkWidth)));
    }
}

void TestTerminalWidget::testRendersAnsiForegroundColors() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const QImage before = renderWidgetImage(widget);
    const int previousFlushCount = widget.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QByteArray("\x1b[31mR\x1b[0m\n")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    const QImage after = renderWidgetImage(widget);
    const QRect diff = changedBounds(before, after);
    QVERIFY2(diff.isValid(), "ANSI foreground colors should affect the rendered output");

    const QColor dominantColor = dominantChangedColor(before, after, diff);
    QVERIFY2(dominantColor.isValid(), "rendered ANSI text should produce visible colored pixels");
    QVERIFY2(dominantColor.red() > dominantColor.green() + 20 && dominantColor.red() > dominantColor.blue() + 20,
             "ANSI red foreground should render as a red-dominant color instead of grayscale");
}

void TestTerminalWidget::testRendersInverseTextWithDefaultColors() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    TerminalTheme theme;
    theme.name = QStringLiteral("inverse-test");
    theme.displayName = QStringLiteral("Inverse Test");
    theme.isDark = true;
    theme.foreground = QColor(240, 240, 240);
    theme.background = QColor(5, 5, 5);
    theme.cursor = QColor(240, 240, 240);
    for (QColor &color : theme.ansi)
        color = QColor(128, 128, 128);
    widget.applyTheme(theme);

    widget.resize(240, 120);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("\x1b[7mX\x1b[0m"));
    const QImage frame = renderWidgetImage(widget);

    const QFontMetrics fm(widget.terminalFont());
    const QRect firstCell(0, 0, fm.horizontalAdvance('M'), fm.height());
    QVERIFY2(countPixelsNear(frame, firstCell, theme.foreground, 12) > firstCell.width() * firstCell.height() / 2,
             "inverse cell should paint the default foreground as the background");
    QVERIFY2(countPixelsNear(frame, firstCell, theme.background, 24) > 0,
             "inverse text without an explicit foreground should use the default background color");
}

void TestTerminalWidget::testRendersInlineKittyPngImage() {
    CountingTerminalWidget widget;
    widget.resize(640, 400);
    QVERIFY(widget.initialize());

    static constexpr const char *kOneByOneRedPngBase64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAA"
                                                         "DUlEQVR4nGP4z8DwHwAFAAH/iZk9HQAAAABJRU5ErkJggg==";
    const QByteArray kittyImage =
        QByteArray("\033_Ga=T,f=100,q=2,c=4,r=2;") + kOneByOneRedPngBase64 + QByteArray("\033\\");

    feedTerminalOutput(widget, kittyImage);
    const QImage frame = renderWidgetImage(widget);

    const QFontMetrics fm(widget.terminalFont());
    const QRect imageArea(0, 0, fm.horizontalAdvance('M') * 4, fm.height() * 2);
    QVERIFY2(countRedPixels(frame, imageArea) > imageArea.width() * imageArea.height() / 2,
             "inline Kitty PNG image should render into its placement cells");
}

void TestTerminalWidget::testKittyImageCacheSurvivesUnrelatedOutput() {
    CountingTerminalWidget widget;
    widget.resize(640, 400);
    QVERIFY(widget.initialize());

    static constexpr const char *kOneByOneRedPngBase64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAA"
                                                         "DUlEQVR4nGP4z8DwHwAFAAH/iZk9HQAAAABJRU5ErkJggg==";
    const QByteArray kittyImage =
        QByteArray("\033_Ga=T,f=100,q=2,i=42,c=4,r=2;") + kOneByOneRedPngBase64 + QByteArray("\033\\");

    feedTerminalOutput(widget, kittyImage);
    renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 1);

    feedTerminalOutput(widget, QByteArray("\033[10;1Hunrelated text"));
    renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 1);
}

void TestTerminalWidget::testKittyImageGenerationInvalidatesReplacement() {
    CountingTerminalWidget widget;
    widget.resize(640, 400);
    QVERIFY(widget.initialize());

    const QByteArray redImage("\033[H\033_Ga=T,f=32,q=2,s=1,v=1,i=43,c=4,r=2;/wAA/w==\033\\");
    const QByteArray blueImage("\033[H\033_Ga=T,f=32,q=2,s=1,v=1,i=43,c=4,r=2;AAD//w==\033\\");
    const QFontMetrics fm(widget.terminalFont());
    const QRect imageArea(0, 0, fm.horizontalAdvance('M') * 4, fm.height() * 2);

    feedTerminalOutput(widget, redImage);
    const QImage redFrame = renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 1);
    QVERIFY(countPixelsNear(redFrame, imageArea, QColor(255, 0, 0), 8) > imageArea.width() * imageArea.height() / 2);

    feedTerminalOutput(widget, blueImage);
    const QImage blueFrame = renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 2);
    QVERIFY(countPixelsNear(blueFrame, imageArea, QColor(0, 0, 255), 8) > imageArea.width() * imageArea.height() / 2);
}

// Captured from Ghostty's c-vt-kitty-graphics placeholder and animation examples.
static const QByteArray kKittyVirtualGreen("\033[H\033_Ga=T,U=1,f=32,i=3,p=1,s=1,v=1,c=2,r=1,q=2;AP8A/w==\033\\"
                                           "\033[38;5;3m\xf4\x8e\xbb\xae\xcc\x85\xcc\x85"
                                           "\xf4\x8e\xbb\xae\xcc\x85\xcc\x8d\033[39m");
static const QByteArray kKittyAnimation("\033[H\033_Ga=T,f=32,i=2,s=1,v=1,c=4,r=2,q=2;/wAA/w==\033\\"
                                        "\033_Ga=f,f=32,i=2,s=1,v=1,z=40,q=2;AAD//w==\033\\"
                                        "\033_Ga=a,i=2,r=1,z=30,q=2\033\\"
                                        "\033_Ga=a,i=2,s=3,q=2\033\\");

void TestTerminalWidget::testKittyVirtualAndRelativePlacements() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    feedTerminalOutput(widget,
                       kKittyVirtualGreen + "\033_Ga=T,f=32,i=4,s=1,v=1,c=1,r=1,P=3,Q=1,H=2,V=1,q=2;/wAA/w==\033\\");
    const QFontMetrics fm(widget.terminalFont());
    const int cw = fm.horizontalAdvance('M');
    const int ch = fm.height();
    const QImage frame = renderWidgetImage(widget);
    const QRect parent(0, 0, 2 * cw, ch);
    const QRect child(2 * cw, ch, cw, ch);
    QVERIFY2(countPixelsNear(frame, parent, Qt::green, 8) > parent.width() * parent.height() / 2,
             "U=1 placeholder cells must show the backing image");
    QVERIFY2(countPixelsNear(frame, child, Qt::red, 8) > child.width() * child.height() / 2,
             "a child of a virtual placement must follow its resolved origin");

    feedTerminalOutput(widget, QByteArray("\033[H\033[2K"));
    const QImage erased = renderWidgetImage(widget);
    QCOMPARE(countPixelsNear(erased, parent.united(child), Qt::green, 8), 0);
    QCOMPARE(countPixelsNear(erased, parent.united(child), Qt::red, 8), 0);
}

void TestTerminalWidget::testKittyPlaceholderPreservesBackgroundAndDecorations() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    feedTerminalOutput(widget, QByteArray("\033[H\033[48;2;0;0;255m\033[58;2;255;0;0m\033[4m")
                                   + QByteArray("\xf4\x8e\xbb\xae\xcc\x85\xcc\x85") + "\033[0m\033[?25l");
    const QFontMetrics fm(widget.terminalFont());
    const QRect cell(0, 0, fm.horizontalAdvance('M'), fm.height());
    const QImage frame = renderWidgetImage(widget);
    QVERIFY(countPixelsNear(frame, cell, Qt::blue, 0) > cell.width() * cell.height() * 3 / 4);
    QVERIFY(countPixelsNear(frame, cell, Qt::red, 8) >= cell.width());
    QCOMPARE(countPixelsNear(frame, cell, widget.debugAppliedForeground(), 8), 0);
}

void TestTerminalWidget::testKittyPlacementCropLayersAndClipping() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    // Crop the blue half of a red/blue source, then overlap it with a lower-z red image.
    feedTerminalOutput(widget, QByteArray("\033[H\033_Ga=T,f=32,i=8,s=2,v=1,c=4,r=2,x=1,w=1,z=2,q=2;/wAA/wAA//8=\033\\"
                                          "\033[H\033_Ga=T,f=32,i=9,s=1,v=1,c=4,r=2,z=1,q=2;/wAA/w==\033\\"
                                          "\033[?25l"));
    const QFontMetrics fm(widget.terminalFont());
    const QRect area(0, 0, 4 * fm.horizontalAdvance('M'), 2 * fm.height());
    const QImage frame = renderWidgetImage(widget);
    QVERIFY(countPixelsNear(frame, area, Qt::blue, 8) > area.width() * area.height() * 3 / 4);
    // Scrolling one row leaves the second half of the placement at a negative origin.
    feedTerminalOutput(widget, QByteArray("\033[1S"));
    const QImage scrolled = renderWidgetImage(widget);
    const QRect remaining(0, 0, area.width(), fm.height());
    QVERIFY(countPixelsNear(scrolled, remaining, Qt::blue, 8) > remaining.width() * remaining.height() * 3 / 4);
    QCOMPARE(countPixelsNear(scrolled, area.translated(0, fm.height()), Qt::blue, 8), 0);
}

void TestTerminalWidget::testKittyImageLayersAndAlpha() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    const QFontMetrics fm(widget.terminalFont());
    const QRect area(0, 0, 4 * fm.horizontalAdvance('M'), 2 * fm.height());
    const QByteArray text("\033[H\033[48;2;0;0;255m\033[38;2;255;255;255mMMMM\033[0m\033[?25l");
    const QByteArray image("\033[H\033_Ga=T,f=32,i=7,s=1,v=1,c=4,r=2,z=");
    for (const int z : {-1073741825, -1, 1}) {
        feedTerminalOutput(widget, QByteArray("\033c") + text + image + QByteArray::number(z) + ",q=2;/wAA/w==\033\\");
        const QImage frame = renderWidgetImage(widget);
        const QRect topRow(area.x(), area.y(), area.width(), fm.height());
        if (z < -1073741824) {
            QVERIFY(countPixelsNear(frame, topRow, Qt::blue, 8) > 0);
            QCOMPARE(countPixelsNear(frame, topRow, Qt::red, 8), 0);
        } else {
            QVERIFY(countPixelsNear(frame, area, Qt::red, 8) > area.width() * area.height() / 2);
        }
        if (z < 0)
            QVERIFY(countPixelsNear(frame, topRow, Qt::white, 32) > 0);
        else
            QCOMPARE(countPixelsNear(frame, topRow, Qt::white, 32), 0);
    }
    // A half-transparent fixed placement is composed exactly once.
    feedTerminalOutput(widget, QByteArray("\033c\033[?25l\033_Ga=T,f=32,i=7,s=1,v=1,c=4,r=2,q=2;/wAAgA==\033\\"));
    const QImage frame = renderWidgetImage(widget);
    const QColor background = widget.debugAppliedBackground();
    const QColor once((255 * 128 + background.red() * 127) / 255, background.green() * 127 / 255,
                      background.blue() * 127 / 255);
    QVERIFY(countPixelsNear(frame, area, once, 2) > area.width() * area.height() * 3 / 4);
}

void TestTerminalWidget::testKittyImageDeletionAndAlternateScreen() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    const QByteArray red("\033[H\033_Ga=T,f=32,i=6,s=1,v=1,c=4,r=2,q=2;/wAA/w==\033\\");
    feedTerminalOutput(widget, red);
    const QFontMetrics fm(widget.terminalFont());
    const QRect area(0, 0, 4 * fm.horizontalAdvance('M'), 2 * fm.height());
    QVERIFY(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8) > area.width() * area.height() / 2);
    feedTerminalOutput(widget, QByteArray("\033[?1049h"));
    QCOMPARE(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8), 0);
    feedTerminalOutput(widget, QByteArray("\033[?1049l"));
    QVERIFY(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8) > area.width() * area.height() / 2);
    feedTerminalOutput(widget, QByteArray("\033_Ga=d,d=I,i=6,q=2\033\\"));
    QCOMPARE(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8), 0);
}

void TestTerminalWidget::testKittyImageCacheSurvivesOtherImageMutation() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    feedTerminalOutput(widget, kKittyVirtualGreen);
    renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 1);
    feedTerminalOutput(widget, QByteArray("\033[4;1H\033_Ga=T,f=32,i=5,s=1,v=1,c=2,r=1,q=2;/wAA/w==\033\\"));
    renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 2);
    feedTerminalOutput(widget, QByteArray("\033_Ga=d,d=I,i=5,q=2\033\\"));
    renderWidgetImage(widget);
    QCOMPARE(widget.debugKittyImageConversionCount(), 2);
}

void TestTerminalWidget::testKittyAnimationScheduling() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    widget.show();
    QTest::qWait(20);
    const QFontMetrics fm(widget.terminalFont());
    const QRect area(0, 0, 4 * fm.horizontalAdvance('M'), 2 * fm.height());
    feedTerminalOutput(widget, kKittyAnimation);
    QVERIFY(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8) > area.width() * area.height() / 2);
    QTRY_VERIFY_WITH_TIMEOUT(
        countPixelsNear(renderWidgetImage(widget), area, Qt::blue, 8) > area.width() * area.height() / 2, 250);
    QTimer *timer = widget.findChild<QTimer *>(QStringLiteral("kittyAnimationTimer"));
    QVERIFY(timer);
    QVERIFY(timer->isSingleShot());
    QVERIFY(timer->isActive());
    widget.hide();
    QVERIFY(!timer->isActive());
    const int conversions = widget.debugKittyImageConversionCount();
    widget.renderSnapshot(widget.size());
    QTest::qWait(100);
    QVERIFY(!timer->isActive());
    QCOMPARE(widget.debugKittyImageConversionCount(), conversions);
    widget.show();
    QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 200);
    widget.showMinimized();
    QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 100);
    widget.showNormal();
    QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 200);
    feedTerminalOutput(widget, QByteArray("\033_Ga=a,i=2,s=1,q=2\033\\"));
    renderWidgetImage(widget);
    QVERIFY(!timer->isActive());
    const QImage stopped = renderWidgetImage(widget);
    QTest::qWait(100);
    QCOMPARE(renderWidgetImage(widget), stopped);
    feedTerminalOutput(widget, QByteArray("\033_Ga=d,d=I,i=2,q=2\033\\"));
    QCOMPARE(countPixelsNear(renderWidgetImage(widget), area, Qt::red, 8), 0);
    QVERIFY(!timer->isActive());
}

void TestTerminalWidget::testKittyAnimationHonorsSynchronizedOutput() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    widget.show();
    QTest::qWait(20);
    feedTerminalOutput(widget, kKittyAnimation + "\033_Ga=a,i=2,s=1,q=2\033\\");
    const QImage before = renderWidgetImage(widget);
    feedTerminalOutput(widget, QByteArray("\033[?2026h\033_Ga=a,i=2,s=3,q=2\033\\"));
    QTest::qWait(120);
    QCOMPARE(renderWidgetImage(widget), before);
    feedTerminalOutput(widget, QByteArray("\033[?2026l"));
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugKittyImageConversionCount() > 1, 250);
}

void TestTerminalWidget::testKittyAnimationFiniteLoopAndLifecycle() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    widget.resize(640, 400);
    QVERIFY(widget.initialize());
    widget.show();
    QTest::qWait(20);
    QTimer *timer = widget.findChild<QTimer *>(QStringLiteral("kittyAnimationTimer"));
    QVERIFY(timer);
    QVERIFY(!timer->isActive());
    feedTerminalOutput(widget, kKittyAnimation + "\033_Ga=a,i=2,v=2,q=2\033\\");
    renderWidgetImage(widget);
    QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 400);
    const int stoppedConversions = widget.debugKittyImageConversionCount();
    QTest::qWait(100);
    QCOMPARE(widget.debugKittyImageConversionCount(), stoppedConversions);
    feedTerminalOutput(widget, QByteArray("\033_Ga=a,i=2,s=3,v=1,q=2\033\\"));
    renderWidgetImage(widget);
    QVERIFY(timer->isActive());
    feedTerminalOutput(widget, QByteArray("\033c"));
    renderWidgetImage(widget);
    QVERIFY(!timer->isActive());
    feedTerminalOutput(widget, kKittyAnimation);
    renderWidgetImage(widget);
    QVERIFY(timer->isActive());
    widget.importVtContent(QByteArray("restored text"));
    renderWidgetImage(widget);
    QVERIFY(!timer->isActive());
    feedTerminalOutput(widget, kKittyAnimation);
    renderWidgetImage(widget);
    QVERIFY(timer->isActive());
    QVERIFY(QMetaObject::invokeMethod(&widget, "onPtySessionClosed", Qt::DirectConnection));
    QVERIFY(!timer->isActive());
    renderWidgetImage(widget);
    QVERIFY(!timer->isActive());
}

void TestTerminalWidget::testRendersTextDecorations() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget plainWidget;
    plainWidget.setStartOptions(options);
    QVERIFY(plainWidget.initialize());
    plainWidget.resize(240, 120);
    plainWidget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plainWidget));

    CountingTerminalWidget decoratedWidget;
    decoratedWidget.setStartOptions(options);
    QVERIFY(decoratedWidget.initialize());
    decoratedWidget.resize(240, 120);
    decoratedWidget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&decoratedWidget));
    QApplication::processEvents();

    feedTerminalOutput(plainWidget, QByteArray("x\n"));
    feedTerminalOutput(decoratedWidget, QByteArray("\x1b[4;9;53mx\x1b[0m\n"));

    const QImage plain = renderWidgetImage(plainWidget);
    const QImage decorated = renderWidgetImage(decoratedWidget);
    const QRect diff = changedBounds(plain, decorated);
    QVERIFY2(diff.isValid(), "SGR underline, strikethrough, and overline should affect rendered text");
}

void TestTerminalWidget::testStyledTextKeepsCharactersOnCellGrid() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QFont proportionalFont(QStringLiteral("DejaVu Sans"), 14);
    proportionalFont.setStyleHint(QFont::SansSerif);
    widget.debugSetRawTerminalFont(proportionalFont);
    QVERIFY(widget.initialize());
    widget.resize(360, 120);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance(QLatin1Char('M'));
    const int cellHeight = fm.height();
    QVERIFY2(fm.horizontalAdvance(QLatin1Char('i')) < cellWidth / 2,
             "test font should simulate a fallback font with non-cell-sized glyph advances");
    const QColor background = widget.debugAppliedBackground();

    feedTerminalOutput(widget, QByteArray("\r\033[2Kiiiiiii"));
    const QImage plainFrame = renderWidgetImage(widget);
    const QRect seventhCell(cellWidth * 6, 0, cellWidth, cellHeight);
    QVERIFY2(firstPaintedColumnInCell(plainFrame, seventhCell, background) >= 0,
             "each character in a render run should be anchored to its logical terminal cell");

    feedTerminalOutput(widget, QByteArray("\r\033[2K\033[1mW\033[0morking"));
    const QImage firstFrame = renderWidgetImage(widget);

    feedTerminalOutput(widget, QByteArray("\r\033[2KWo\033[1mr\033[0mking"));
    const QImage secondFrame = renderWidgetImage(widget);

    const QRect firstKCell(cellWidth * 3, 0, cellWidth, cellHeight);
    const QRect secondKCell(cellWidth * 3, 0, cellWidth, cellHeight);
    const int firstKLeft = firstPaintedColumnInCell(firstFrame, firstKCell, background);
    const int secondKLeft = firstPaintedColumnInCell(secondFrame, secondKCell, background);
    const QRect lineRect(0, 0, cellWidth * 7, cellHeight);
    const int firstRight = lastPaintedColumn(firstFrame, lineRect, background);
    const int secondRight = lastPaintedColumn(secondFrame, lineRect, background);

    QVERIFY2(firstKLeft >= 0, "first styled frame should paint the fourth cell");
    QVERIFY2(secondKLeft >= 0, "second styled frame should paint the fourth cell");
    QCOMPARE(firstKLeft, secondKLeft);
    QCOMPARE(firstRight, secondRight);
}

void TestTerminalWidget::testConcealedTextDoesNotRenderGlyphs() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget emptyWidget;
    emptyWidget.setStartOptions(options);
    QVERIFY(emptyWidget.initialize());
    emptyWidget.resize(240, 120);
    emptyWidget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&emptyWidget));

    CountingTerminalWidget concealedWidget;
    concealedWidget.setStartOptions(options);
    QVERIFY(concealedWidget.initialize());
    concealedWidget.resize(240, 120);
    concealedWidget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&concealedWidget));
    QApplication::processEvents();

    feedTerminalOutput(concealedWidget, QByteArray("\x1b[8mx\x1b[0m\n"));

    const QImage empty = renderWidgetImage(emptyWidget);
    const QImage concealed = renderWidgetImage(concealedWidget);
    const QRect diff = changedBounds(empty, concealed);
    QVERIFY2(!diff.isValid(), "SGR conceal should advance the terminal state without painting the glyph");
}

void TestTerminalWidget::testRendersBoxDrawingCharactersWithoutTextShaping() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(240, 120);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QStringLiteral("┌─┐\n").toUtf8());

    renderWidgetImage(widget);

    QCOMPARE(widget.debugLastFrameTextRunCount(), 0);
    QCOMPARE(widget.debugLastFrameLineDrawCount(), 3);
}

void TestTerminalWidget::testCoalescesPlainTextIntoRenderRuns() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    widget.repaint();
    QApplication::processEvents();

    const int previousFlushCount = widget.debugPtyFlushCount();
    const QByteArray line("abcdefghijklmnopqrstuvwxyz0123456789\n");
    const bool invoked =
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, line));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    renderWidgetImage(widget);

    const int perCellDrawUpperBound = widget.debugLastFrameRenderedRowCount() * widget.terminalColumns();
    QVERIFY2(widget.debugLastFrameTextRunCount() < perCellDrawUpperBound / 4,
             "plain text with one style should be rendered as a small number of text runs, not one draw per cell");
}

void TestTerminalWidget::testCursorOnlyUpdatesUseNarrowRepaint() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    widget.setFocus();
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("abc")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    renderWidgetImage(widget);

    const int previousCursorOnlyRepaintCount = widget.debugCursorOnlyRepaintCount();
    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QByteArray("\r")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);

    QVERIFY2(widget.debugCursorOnlyRepaintCount() > previousCursorOnlyRepaintCount,
             "cursor-only PTY updates should repaint only the old and new cursor rectangles");
}

void TestTerminalWidget::testCoalescesBurstRepaintsWithoutLosingFinalFrame() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    QApplication::processEvents();

    const int initialPaintCount = widget.paintCount();

    QElapsedTimer timer;
    timer.start();

    for (int i = 0; i < 12; ++i) {
        const QByteArray line = QByteArray("line-") + QByteArray::number(i) + "\n";
        const bool invoked =
            QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, line));
        QVERIFY(invoked);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
        if (timer.elapsed() < 8)
            QTest::qWait(1);
    }

    QTRY_VERIFY_WITH_TIMEOUT(widget.paintCount() > initialPaintCount, 200);

    const int paintsForBurst = widget.paintCount() - initialPaintCount;
    QVERIFY2(paintsForBurst < 12, "burst PTY input should be coalesced into fewer paints than data chunks");

    const QString lastLine = QStringLiteral("line-11");
    QTRY_VERIFY_WITH_TIMEOUT(([&widget, &lastLine]() {
                                 widget.performSearch(lastLine);
                                 return widget.hasSearchMatches();
                             })(),
                             50);
}

void TestTerminalWidget::testCoalescesSmallPtyBurstsIntoSingleFlush() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    QApplication::processEvents();

    const int initialFlushCount = widget.debugPtyFlushCount();

    for (int i = 0; i < 4; ++i) {
        const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                       Q_ARG(QByteArray, QByteArray("abc")));
        QVERIFY(invoked);
    }

    QCOMPARE(widget.debugPtyFlushCount(), initialFlushCount);
    QTRY_COMPARE_WITH_TIMEOUT(widget.debugPtyFlushCount(), initialFlushCount + 1, 100);
}

void TestTerminalWidget::testSynchronizedOutputDefersIncompleteFrame() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    QTest::qWait(20);
    widget.repaint();
    QApplication::processEvents();

    const int initialRenderStateUpdateCount = widget.debugRenderStateUpdateCount();
    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("\033[?2026h\033[2Jpartial")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    widget.repaint();
    QApplication::processEvents();

    QCOMPARE(widget.debugRenderStateUpdateCount(), initialRenderStateUpdateCount);

    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QByteArray(" complete\033[?2026l")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    widget.repaint();
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugRenderStateUpdateCount() > initialRenderStateUpdateCount, 100);
}

void TestTerminalWidget::testSynchronizedOutputTimeoutPublishesFrame() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    QTest::qWait(20);
    widget.repaint();
    QApplication::processEvents();

    const int initialRenderStateUpdateCount = widget.debugRenderStateUpdateCount();
    const int previousFlushCount = widget.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QByteArray("\033[?2026hpartial")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    widget.repaint();
    QApplication::processEvents();

    QCOMPARE(widget.debugRenderStateUpdateCount(), initialRenderStateUpdateCount);
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugRenderStateUpdateCount() > initialRenderStateUpdateCount, 1500);
}

void TestTerminalWidget::testIncrementalUpdatesRenderDirtyRowsOnly() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    widget.repaint();
    QApplication::processEvents();

    int previousFlushCount = widget.debugPtyFlushCount();
    bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                             Q_ARG(QByteArray, QByteArray("baseline-line\n")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    widget.repaint();
    QApplication::processEvents();
    const QImage before = renderWidgetImage(widget);

    previousFlushCount = widget.debugPtyFlushCount();
    invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                        Q_ARG(QByteArray, QByteArray("incremental-line\n")));
    QVERIFY(invoked);
    waitForNextPtyFlush(widget, previousFlushCount);
    widget.repaint();
    QApplication::processEvents();
    const QImage after = renderWidgetImage(widget);

    const QRect diff = changedBounds(before, after);
    QVERIFY2(diff.isValid(), "single-line PTY updates should change the rendered output");
    QVERIFY2(diff.height() < widget.height() / 2,
             "single-line PTY updates should affect substantially less than the whole viewport");
}

void TestTerminalWidget::testCoalescesRapidResizeOperations() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int initialApplyCount = widget.debugResizeApplyCount();

    for (int i = 0; i < 6; ++i) {
        widget.resize(960 + (i * 8), 640 + (i * 4));
        QApplication::processEvents();
        QTest::qWait(1);
    }

    QTRY_VERIFY_WITH_TIMEOUT(widget.debugResizeApplyCount() > initialApplyCount, 100);
    QVERIFY2(widget.debugResizeApplyCount() - initialApplyCount < 6,
             "rapid resize events should be coalesced into fewer terminal resizes");
}

void TestTerminalWidget::testMouseTrackingEnabledSendsSGREvents() {
    CountingTerminalWidget widget;
    widget.resize(800, 600);
    QVERIFY(widget.initialize());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    const int flushCountBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("\033[?1000h\033[?1006h")));
    waitForNextPtyFlush(widget, flushCountBefore);
    QApplication::processEvents();
    spy.clear();

    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(0, 0), QPointF(0, 0), Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(&widget, &pressEvent);

    QVERIFY(spy.count() > 0);
    const QByteArray output = collectedPtyOutput(spy);
    QVERIFY2(output.startsWith("\x1b[<"), qPrintable("SGR press: expected ESC[< prefix, got: " + output.toHex()));
    QVERIFY2(output.endsWith('M'), qPrintable("SGR press: expected trailing M, got: " + output.toHex()));
}

void TestTerminalWidget::testMouseTrackingDisabledDoesNotSendEvents() {
    TerminalWidget widget;
    widget.resize(800, 600);
    QVERIFY(widget.initialize());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());
    spy.clear();

    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(0, 0), QPointF(0, 0), Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(&widget, &pressEvent);

    QCOMPARE(spy.count(), 0);
}

void TestTerminalWidget::testMouseTrackingReleaseSendsSGR() {
    CountingTerminalWidget widget;
    widget.resize(800, 600);
    QVERIFY(widget.initialize());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    const int flushCountBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("\033[?1000h\033[?1006h")));
    waitForNextPtyFlush(widget, flushCountBefore);
    QApplication::processEvents();

    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(0, 0), QPointF(0, 0), Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(&widget, &pressEvent);
    spy.clear();

    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, QPointF(0, 0), QPointF(0, 0), Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(&widget, &releaseEvent);

    QVERIFY(spy.count() > 0);
    const QByteArray output = collectedPtyOutput(spy);
    QVERIFY2(output.startsWith("\x1b[<"), qPrintable("SGR release: expected ESC[< prefix, got: " + output.toHex()));
    QVERIFY2(output.endsWith('m'), qPrintable("SGR release: expected trailing m, got: " + output.toHex()));
}

void TestTerminalWidget::testMouseTrackingClickStaysPressThenRelease() {
    CountingTerminalWidget widget;
    widget.resize(800, 600);
    QVERIFY(widget.initialize());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    // Any-event tracking, so a motion report would be sent if one were due.
    const int flushCountBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("\033[?1003h\033[?1006h")));
    waitForNextPtyFlush(widget, flushCountBefore);
    QApplication::processEvents();
    spy.clear();

    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance(QLatin1Char('M'));
    const int cellHeight = fm.height();
    QVERIFY(cellWidth > 8 && cellHeight > 8);
    const QPointF cellCenter(cellWidth * 2 + cellWidth / 2, cellHeight * 3 + cellHeight / 2);
    const QPointF jittered = cellCenter + QPointF(cellWidth / 6, cellHeight / 6);

    // Pointer jitter inside the pressed cell must not put a motion report
    // between the press and the release: programs read a click as a
    // back-to-back press/release pair.
    QMouseEvent pressEvent(QEvent::MouseButtonPress, cellCenter, cellCenter, Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(&widget, &pressEvent);
    QMouseEvent jitterEvent(QEvent::MouseMove, jittered, jittered, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &jitterEvent);
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, jittered, jittered, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(&widget, &releaseEvent);

    const QByteArray click = collectedPtyOutput(spy);
    const QRegularExpression clickPattern("^\\x1b\\[<0;(\\d+);(\\d+)M\\x1b\\[<0;\\1;\\2m$");
    const QRegularExpressionMatch clickMatch = clickPattern.match(click);
    QVERIFY2(clickMatch.hasMatch(),
             qPrintable("SGR click: expected only a press then a release, got: " + click.toHex()));
    spy.clear();

    // Control: motion that reaches the next cell is still reported. The code
    // carries the motion bit (32); the button bits differ between "no button
    // held" (3) and "left held" (0).
    const QPointF nextCell = cellCenter + QPointF(cellWidth, 0);
    QMouseEvent crossCellEvent(QEvent::MouseMove, nextCell, nextCell, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &crossCellEvent);

    const QByteArray motion = collectedPtyOutput(spy);
    const QRegularExpression motionPattern("^\\x1b\\[<(\\d+);(\\d+);(\\d+)M$");
    const QRegularExpressionMatch motionMatch = motionPattern.match(motion);
    QVERIFY2(motionMatch.hasMatch() && (motionMatch.captured(1).toInt() & 32),
             qPrintable("SGR motion: expected one motion report for the next cell, got: " + motion.toHex()));
    QCOMPARE(motionMatch.captured(2).toInt(), clickMatch.captured(1).toInt() + 1);
    QCOMPARE(motionMatch.captured(3).toInt(), clickMatch.captured(2).toInt());
}

void TestTerminalWidget::testMouseTrackingWheelSendsSGR() {
    CountingTerminalWidget widget;
    widget.resize(800, 600);
    QVERIFY(widget.initialize());

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    const int flushCountBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("\033[?1000h\033[?1006h")));
    waitForNextPtyFlush(widget, flushCountBefore);
    QApplication::processEvents();
    spy.clear();

    QWheelEvent wheelEvent(QPointF(10, 10), QPointF(10, 10), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                           Qt::ScrollUpdate, false);
    QApplication::sendEvent(&widget, &wheelEvent);

    QVERIFY(spy.count() > 0);
    const QByteArray output = collectedPtyOutput(spy);
    QVERIFY2(output.startsWith("\x1b[<"), qPrintable("SGR wheel: expected ESC[< prefix, got: " + output.toHex()));
    QVERIFY2(output.endsWith('M'), qPrintable("SGR wheel: expected trailing M, got: " + output.toHex()));
    QVERIFY2(output.contains("64;") || output.contains("65;"),
             qPrintable("SGR wheel: expected button 64 (up) or 65 (down), got: " + output.toHex()));
}

void TestTerminalWidget::testCellInSelectionSameRow() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.debugSetSelection(2, 3, 2, 7, true);

    QVERIFY(!widget.debugCellInSelection(2, 2));
    QVERIFY(widget.debugCellInSelection(2, 3));
    QVERIFY(widget.debugCellInSelection(2, 5));
    QVERIFY(widget.debugCellInSelection(2, 7));
    QVERIFY(!widget.debugCellInSelection(2, 8));
    QVERIFY(!widget.debugCellInSelection(1, 5));
    QVERIFY(!widget.debugCellInSelection(3, 5));
}

void TestTerminalWidget::testCellInSelectionTopLeftToBottomRight() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.debugSetSelection(1, 2, 3, 6, true);

    QVERIFY(widget.debugCellInSelection(1, 2));
    QVERIFY(widget.debugCellInSelection(1, 10));
    QVERIFY(!widget.debugCellInSelection(1, 1));

    QVERIFY(widget.debugCellInSelection(2, 0));
    QVERIFY(widget.debugCellInSelection(2, 10));

    QVERIFY(widget.debugCellInSelection(3, 0));
    QVERIFY(widget.debugCellInSelection(3, 6));
    QVERIFY(!widget.debugCellInSelection(3, 7));

    QVERIFY(!widget.debugCellInSelection(0, 5));
    QVERIFY(!widget.debugCellInSelection(4, 5));
}

void TestTerminalWidget::testCellInSelectionBottomRightToTopLeft() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.debugSetSelection(3, 6, 1, 2, true);

    QVERIFY(widget.debugCellInSelection(1, 2));
    QVERIFY(widget.debugCellInSelection(1, 10));
    QVERIFY(!widget.debugCellInSelection(1, 1));

    QVERIFY(widget.debugCellInSelection(2, 0));
    QVERIFY(widget.debugCellInSelection(2, 10));

    QVERIFY(widget.debugCellInSelection(3, 0));
    QVERIFY(widget.debugCellInSelection(3, 6));
    QVERIFY(!widget.debugCellInSelection(3, 7));

    QVERIFY(!widget.debugCellInSelection(0, 5));
    QVERIFY(!widget.debugCellInSelection(4, 5));
}

void TestTerminalWidget::testCellInSelectionTopRightToBottomLeft() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.debugSetSelection(1, 8, 3, 2, true);

    QVERIFY(widget.debugCellInSelection(1, 8));
    QVERIFY(widget.debugCellInSelection(1, 20));
    QVERIFY(!widget.debugCellInSelection(1, 7));

    QVERIFY(widget.debugCellInSelection(2, 0));
    QVERIFY(widget.debugCellInSelection(2, 20));

    QVERIFY(widget.debugCellInSelection(3, 0));
    QVERIFY(widget.debugCellInSelection(3, 2));
    QVERIFY(!widget.debugCellInSelection(3, 3));
}

void TestTerminalWidget::testCellInSelectionBottomLeftToTopRight() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    widget.debugSetSelection(3, 2, 1, 8, true);

    QVERIFY(widget.debugCellInSelection(1, 8));
    QVERIFY(widget.debugCellInSelection(1, 20));
    QVERIFY(!widget.debugCellInSelection(1, 7));

    QVERIFY(widget.debugCellInSelection(2, 0));
    QVERIFY(widget.debugCellInSelection(2, 20));

    QVERIFY(widget.debugCellInSelection(3, 0));
    QVERIFY(widget.debugCellInSelection(3, 2));
    QVERIFY(!widget.debugCellInSelection(3, 3));
}

void TestTerminalWidget::testSelectedTextTopLeftToBottomRight() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    widget.debugSetSelection(0, 1, 2, 2, true);

    widget.debugSetSelection(2, 2, 0, 1, true);
    const QString reverseText = widget.debugSelectedText();

    widget.debugSetSelection(0, 1, 2, 2, true);
    const QString forwardText = widget.debugSelectedText();

    QCOMPARE(reverseText, forwardText);
}

void TestTerminalWidget::testSelectedTextBottomRightToTopLeft() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("AAAA\nBBBB\nCCCC\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.debugSetSelection(0, 1, 2, 2, true);
    const QString forwardText = widget.debugSelectedText();
    QVERIFY(!forwardText.isEmpty());

    widget.debugSetSelection(2, 2, 0, 1, true);
    const QString reverseText = widget.debugSelectedText();

    QCOMPARE(reverseText, forwardText);
}

void TestTerminalWidget::testApplyThemeSetsColors() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    TerminalTheme theme;
    theme.name = QStringLiteral("test");
    theme.displayName = QStringLiteral("Test");
    theme.isDark = true;
    theme.foreground = QColor(255, 0, 0);
    theme.background = QColor(0, 0, 255);
    theme.cursor = QColor(0, 255, 0);
    for (int i = 0; i < 16; ++i)
        theme.ansi[i] = QColor(i * 15, i * 15, i * 15);

    widget.applyTheme(theme);
    QApplication::processEvents();

    QVERIFY(widget.debugAppliedIsDark());
    QCOMPARE(widget.debugAppliedForeground(), QColor(255, 0, 0));
    QCOMPARE(widget.debugAppliedBackground(), QColor(0, 0, 255));
}

void TestTerminalWidget::testThemeGeneratesHarmoniousExtendedPalette() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    TerminalTheme theme;
    theme.foreground = QColor(20, 30, 40);
    theme.background = QColor(240, 245, 250);
    theme.cursor = theme.foreground;
    theme.isDark = false;
    for (int i = 0; i < 16; ++i)
        theme.ansi[i] = QColor(i, i + 1, i + 2);

    widget.applyTheme(theme);

    QCOMPARE(widget.debugAppliedPaletteColor(0), theme.ansi[0]);
    QCOMPARE(widget.debugAppliedPaletteColor(15), theme.ansi[15]);
    QCOMPARE(widget.debugAppliedPaletteColor(16), theme.background);
    QCOMPARE(widget.debugAppliedPaletteColor(231), theme.foreground);
}

void TestTerminalWidget::testCommandStateRunning() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::commandStateChanged);
    QVERIFY(spy.isValid());

    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\");
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, command));

    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Running));
}

void TestTerminalWidget::testCommandStateSucceeded() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::commandStateChanged);
    QVERIFY(spy.isValid());

    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\");
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, command));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);

    const QByteArray result = "\033]777;ShellCommandResult=0\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, result));

    const QByteArray clear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, clear));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 100);

    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Succeeded));
}

void TestTerminalWidget::testCommandStateFailed() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::commandStateChanged);
    QVERIFY(spy.isValid());

    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\");
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, command));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);

    const QByteArray result = "\033]777;ShellCommandResult=2\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, result));

    const QByteArray clear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, clear));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 100);

    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Failed));
}

void TestTerminalWidget::testCommandStateIdleWhenNoResult() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    const QByteArray clear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, clear));

    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Idle));
}

void TestTerminalWidget::testCommandStateTransitionSequence() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());

    QSignalSpy spy(&widget, &TerminalWidget::commandStateChanged);
    QVERIFY(spy.isValid());

    auto sendOsc = [&widget](const QByteArray &osc) {
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, osc));
    };

    // Command starts -> Running
    sendOsc(QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZQ==") + QByteArray("\033\\"));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 100);
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Running));

    // Result 0 + clear -> Succeeded
    sendOsc("\033]777;ShellCommandResult=0\033\\");
    sendOsc("\033]777;ShellCommand=\033\\");
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 100);
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Succeeded));

    // New command -> Running again
    sendOsc(QByteArray("\033]777;ShellCommand=") + QByteArray("bWFrZSBhbGw=") + QByteArray("\033\\"));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 3, 100);
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Running));

    // Result 1 + clear -> Failed
    sendOsc("\033]777;ShellCommandResult=1\033\\");
    sendOsc("\033]777;ShellCommand=\033\\");
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 4, 100);
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Failed));
}

namespace {

QPoint cellCenterForPos(const TerminalWidget &widget, int col, int row) {
    const QFont font = widget.terminalFont();
    const QFontMetrics fm(font);
    const int cellWidth = fm.horizontalAdvance('M');
    const int cellHeight = fm.height();
    return QPoint(col * cellWidth + cellWidth / 2, row * cellHeight + cellHeight / 2);
}

QMouseEvent mouseMoveEventFor(QWidget &widget, const QPoint &pos, Qt::MouseButtons buttons = Qt::NoButton,
                              Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const QPointF localPos(pos);
    const QPointF globalPos(widget.mapToGlobal(pos));
    return QMouseEvent(QEvent::MouseMove, localPos, localPos, globalPos, Qt::NoButton, buttons, modifiers);
}

QMouseEvent mousePressEventFor(QWidget &widget, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons,
                               Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const QPointF localPos(pos);
    const QPointF globalPos(widget.mapToGlobal(pos));
    return QMouseEvent(QEvent::MouseButtonPress, localPos, localPos, globalPos, button, buttons, modifiers);
}

} // namespace

void TestTerminalWidget::testDoubleClickSelectsWord() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world test\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    // Double-click on "world" (starts at column 6)
    const QPoint pos = cellCenterForPos(widget, 6, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("world"));
}

void TestTerminalWidget::testDoubleClickSelectsWordWithDots() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("linux-image-6.18.19-amd64-desktop-rolling\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 18, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("linux-image-6.18.19-amd64-desktop-rolling"));
}

void TestTerminalWidget::testDoubleClickSelectsWrappedFilename() {
    CountingTerminalWidget widget;
    widget.resize(120, 120);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const QString filename = QStringLiteral("linux-image-6.18.19-amd64-desktop-rolling-wrapped-target-package.deb");
    feedTerminalOutput(widget, filename.toUtf8());
    widget.repaint();
    QApplication::processEvents();

    const int continuationRow = firstScreenRowContaining(widget, QStringLiteral("amd64"));
    QVERIFY2(continuationRow > 0, qPrintable(widget.visibleText()));
    const int continuationCol = widget.debugTextForScreenRow(continuationRow).indexOf(QStringLiteral("amd64"));
    QVERIFY(continuationCol >= 0);

    const QPoint pos = cellCenterForPos(widget, continuationCol, continuationRow);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);
    QMouseEvent release2(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, filename);
}

void TestTerminalWidget::testDoubleClickSelectsWordWithHyphens() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("apt-get install foo-bar-baz\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 3, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("apt-get"));
}

void TestTerminalWidget::testDoubleClickSelectsWordWithUnderscores() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("MY_ENV_VAR=/usr/local/bin\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 3, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("MY_ENV_VAR"));
}

void TestTerminalWidget::testDoubleClickSelectsWordWithMixedPunctuation() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("config.json.backup saved.ok\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 3, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("config.json.backup"));
}

void TestTerminalWidget::testDoubleClickStopsAtParentheses() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("foo(bar)baz\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("foo"));
}

void TestTerminalWidget::testDoubleClickStopsAtColon() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("error: something went wrong\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 2, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("error"));
}

void TestTerminalWidget::testDoubleClickStopsAtFullwidthComma() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    // Full-width comma U+FF0C is a word boundary; the ASCII part before it
    // (including the hyphen) must select as a single word.
    const QByteArray line = QStringLiteral("qdbusxml2cpp-fix，CMake\n").toUtf8();
    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, line));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 3, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);

    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("qdbusxml2cpp-fix"));
}

void TestTerminalWidget::testDoubleClickStopsAtAmpersand() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("cmd1&&cmd2\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("cmd1"));
}

void TestTerminalWidget::testDoubleClickStopsAtPlus() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("foo+bar\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("foo"));
}

void TestTerminalWidget::testDoubleClickStopsAtHash() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("value # comment\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("value"));
}

void TestTerminalWidget::testDoubleClickStopsAtExclamation() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("done!next\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("done"));
}

void TestTerminalWidget::testDoubleClickStopsAtGlob() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("file*.txt\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("file"));
}

void TestTerminalWidget::testDoubleClickSelectsPath() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("cp /usr/local/bin/app /opt/\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 7, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("/usr/local/bin/app"));
}

void TestTerminalWidget::testSingleClickDoesNotSelectCell() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint clickPos = cellCenterForPos(widget, 1, 0);
    QMouseEvent pressEvent = mousePressEventFor(widget, clickPos, Qt::LeftButton, Qt::LeftButton);
    QApplication::sendEvent(&widget, &pressEvent);
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, clickPos, clickPos, Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
    QApplication::sendEvent(&widget, &releaseEvent);
    QApplication::processEvents();

    QVERIFY(!widget.debugCellInSelection(0, 1));
    QVERIFY(widget.debugSelectedText().isEmpty());
}

void TestTerminalWidget::testDoubleClickSetsSelectionClipboard() {
    RecordingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world test\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 6, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);
    QMouseEvent release2(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release2);
    QApplication::processEvents();

    QCOMPARE(widget.capturedSelectionClipboardText(), QStringLiteral("world"));
}

void TestTerminalWidget::testTripleClickSetsSelectionClipboard() {
    RecordingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world test\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    const QPoint pos = cellCenterForPos(widget, 6, 0);
    for (int i = 0; i < 3; ++i) {
        QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &release);
    }
    QApplication::processEvents();

    QVERIFY(!widget.capturedSelectionClipboardText().isEmpty());
    QVERIFY(widget.capturedSelectionClipboardText().startsWith(QStringLiteral("hello")));
}

void TestTerminalWidget::testTripleClickSelectsLine() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world test\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    // Triple-click on the line
    const QPoint pos = cellCenterForPos(widget, 3, 0);
    for (int i = 0; i < 3; ++i) {
        QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &release);
    }

    const QString text = widget.debugSelectedText();
    // Triple-click should select the entire line (all columns)
    QVERIFY(!text.isEmpty());
    QVERIFY(text.startsWith(QStringLiteral("hello")));
}

void TestTerminalWidget::testDoubleClickDragExtendsByWord() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world test\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    // Double-click on "hello"
    const QPoint startPos = cellCenterForPos(widget, 1, 0);
    QMouseEvent press1(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press1);
    QMouseEvent release1(QEvent::MouseButtonRelease, startPos, startPos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release1);
    QMouseEvent press2(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press2);

    // Drag to "test"
    const QPoint endPos = cellCenterForPos(widget, 12, 0);
    QMouseEvent moveEvent(QEvent::MouseMove, endPos, endPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &moveEvent);

    const QString text = widget.debugSelectedText();
    QCOMPARE(text, QStringLiteral("hello world test"));
}

void TestTerminalWidget::testTripleClickDragExtendsByLine() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("line one\nline two\nline three\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    // Triple-click on "line one"
    const QPoint startPos = cellCenterForPos(widget, 2, 0);
    for (int i = 0; i < 3; ++i) {
        QMouseEvent press(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, startPos, startPos, Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
        QApplication::sendEvent(&widget, &release);
    }

    // Drag to "line three"
    const QPoint endPos = cellCenterForPos(widget, 2, 2);
    QMouseEvent moveEvent(QEvent::MouseMove, endPos, endPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &moveEvent);

    const QString text = widget.debugSelectedText();
    QVERIFY(!text.isEmpty());
    QVERIFY(text.contains(QStringLiteral("line one")));
    QVERIFY(text.contains(QStringLiteral("line three")));
}

void TestTerminalWidget::testSelectionDragAboveViewportAutoScrollsUp() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QByteArray lines;
    for (int i = 0; i < 30; ++i)
        lines += QByteArray("line ") + QByteArray::number(i) + '\n';
    feedTerminalOutput(widget, lines);

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.offset > 0);

    const QPoint startPos = cellCenterForPos(widget, 2, 1);
    QMouseEvent press(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press);

    const QPoint outsideTop(widget.width() / 2, -20);
    QMouseEvent move(QEvent::MouseMove, outsideTop, outsideTop, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &move);

    QTRY_VERIFY_WITH_TIMEOUT(widget.viewportScrollState().offset < bottomState.offset, 500);

    QMouseEvent release(QEvent::MouseButtonRelease, outsideTop, outsideTop, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(&widget, &release);
}

void TestTerminalWidget::testSelectionDragBelowViewportAutoScrollsDown() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QByteArray lines;
    for (int i = 0; i < 30; ++i)
        lines += QByteArray("line ") + QByteArray::number(i) + '\n';
    feedTerminalOutput(widget, lines);
    widget.scrollViewportToOffset(0);
    QCOMPARE(widget.viewportScrollState().offset, 0);

    const QPoint startPos = cellCenterForPos(widget, 2, widget.terminalRows() - 2);
    QMouseEvent press(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press);

    const QPoint outsideBottom(widget.width() / 2, widget.height() + 20);
    QMouseEvent move(QEvent::MouseMove, outsideBottom, outsideBottom, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &move);

    QTRY_VERIFY_WITH_TIMEOUT(widget.viewportScrollState().offset > 0, 500);

    QMouseEvent release(QEvent::MouseButtonRelease, outsideBottom, outsideBottom, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(&widget, &release);
}

void TestTerminalWidget::testZoomInIncreasesFontSize() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    const int before = widget.terminalFont().pointSize();
    widget.zoomIn();
    QCOMPARE(widget.terminalFont().pointSize(), before + 1);
}

void TestTerminalWidget::testZoomOutDecreasesFontSize() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    const int before = widget.terminalFont().pointSize();
    widget.zoomOut();
    QCOMPARE(widget.terminalFont().pointSize(), before - 1);
}

void TestTerminalWidget::testZoomInClampsAtMaximum() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    QFont maxFont = widget.terminalFont();
    maxFont.setPointSize(72);
    widget.setTerminalFont(maxFont);
    QCOMPARE(widget.terminalFont().pointSize(), 72);
    widget.zoomIn();
    QCOMPARE(widget.terminalFont().pointSize(), 72);
}

void TestTerminalWidget::testZoomOutClampsAtMinimum() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    QFont minFont = widget.terminalFont();
    minFont.setPointSize(5);
    widget.setTerminalFont(minFont);
    QCOMPARE(widget.terminalFont().pointSize(), 5);
    widget.zoomOut();
    QCOMPARE(widget.terminalFont().pointSize(), 5);
}

void TestTerminalWidget::testSetScrollbackLines() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.setScrollbackLines(5000);
    QVERIFY(true);
}

void TestTerminalWidget::testScrollbackLineCountMapsToByteBudget() {
    TerminalWidget widget;

    QCOMPARE(widget.debugScrollbackLines(), 5000);
    QCOMPARE(widget.debugScrollbackByteBudget(), size_t(100 * 1000 * 1000));

    widget.setScrollbackLines(20000);
    QCOMPARE(widget.debugScrollbackLines(), 20000);
    QCOMPARE(widget.debugScrollbackByteBudget(), size_t(400 * 1000 * 1000));
}

void TestTerminalWidget::testLiveScrollbackLimitsReachGhostty() {
    TerminalWidget widget;
    widget.setScrollbackLines(20000);
    QVERIFY(widget.initialize());
    QCOMPARE(widget.debugConfiguredScrollbackMaxLines(), size_t(20000));
    QCOMPARE(widget.debugConfiguredScrollbackMaxBytes(), size_t(400 * 1000 * 1000));

    widget.setScrollbackLines(6000);
    QCOMPARE(widget.debugConfiguredScrollbackMaxLines(), size_t(6000));
    QCOMPARE(widget.debugConfiguredScrollbackMaxBytes(), size_t(120 * 1000 * 1000));
}

void TestTerminalWidget::testScrollbackCompressionWaitsForIdle() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    QByteArray history;
    for (int i = 0; i < 6000; ++i)
        history.append("compressible terminal history line\r\n");
    feedTerminalOutput(widget, history);

    QVERIFY(widget.debugScrollbackCompressionTimerActive());
    QCOMPARE(widget.debugScrollbackCompressionStepCount(), 0);
    QTest::qWait(100);
    QCOMPARE(widget.debugScrollbackCompressionStepCount(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugScrollbackCompressionStepCount() > 0, 1000);
}

void TestTerminalWidget::testScrollbackCompressionRestartsIdleDelay() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    QByteArray firstHistory;
    QByteArray secondHistory;
    for (int i = 0; i < 200; ++i) {
        firstHistory.append("first compression activity\r\n");
        secondHistory.append("second compression activity\r\n");
    }
    feedTerminalOutput(widget, firstHistory);
    QTest::qWait(100);
    const int remainingBeforeActivity = widget.debugScrollbackCompressionRemainingTime();
    QVERIFY(remainingBeforeActivity > 0);

    feedTerminalOutput(widget, secondHistory);
    const int remainingAfterActivity = widget.debugScrollbackCompressionRemainingTime();
    QVERIFY(remainingAfterActivity > remainingBeforeActivity);
    QCOMPARE(widget.debugScrollbackCompressionStepCount(), 0);

    QTest::qWait(100);
    QCOMPARE(widget.debugScrollbackCompressionStepCount(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(widget.debugScrollbackCompressionStepCount() > 0, 1000);
}

void TestTerminalWidget::testScrollbackCompressionPreservesContent() {
    CountingTerminalWidget widget;
    widget.setScrollbackLines(50000);
    QVERIFY(widget.initialize());

    QByteArray history;
    for (int i = 0; i < 30000; ++i) {
        history.append(QByteArray::number(i))
            .append(": preserved repetitive scrollback content that should compress efficiently\r\n");
    }
    feedTerminalOutput(widget, history);

    const QByteArray before = widget.exportVtContent();
    QVERIFY(!before.isEmpty());
    const qint64 residentBefore = residentSetBytes();
    const int compressionSteps = widget.debugRunScrollbackCompressionToCompletion();
    const qint64 residentAfter = residentSetBytes();
    QVERIFY(compressionSteps > 0);
    QVERIFY(residentBefore > 0);
    QVERIFY(residentAfter > 0);
    QVERIFY2(residentAfter < residentBefore, "compression should reclaim resident scrollback pages");
    qInfo() << "scrollback compression RSS bytes:" << residentBefore << "->" << residentAfter << "in"
            << compressionSteps << "steps";
    QCOMPARE(widget.exportVtContent(), before);
}

void TestTerminalWidget::testViewportScrollStateAndAbsoluteScroll() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("one\ntwo\nthree\nfour\nfive\nsix\n"));

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    QSignalSpy spy(&widget, &TerminalWidget::viewportScrollStateChanged);
    QVERIFY(spy.isValid());

    widget.scrollViewportToOffset(0);
    QTRY_VERIFY(spy.count() > 0);
    QCOMPARE(widget.viewportScrollState().offset, 0);

    const int middleOffset = bottomState.maximumOffset() / 2;
    QVERIFY(middleOffset > 0);
    widget.scrollViewportToOffset(middleOffset);
    QTRY_COMPARE(widget.viewportScrollState().offset, middleOffset);
    QCOMPARE(widget.debugLastScrollViewportTag(), GHOSTTY_TERMINAL_SCROLL_VIEWPORT_ROW);

    widget.scrollViewportToOffset(widget.viewportScrollState().maximumOffset());
    QTRY_COMPARE(widget.viewportScrollState().offset, bottomState.maximumOffset());
}

void TestTerminalWidget::testOutputDoesNotFollowBottomWhenViewportScrolledBack() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("one\ntwo\nthree\nfour\nfive\nsix\n"));

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    widget.scrollViewportToOffset(0);
    QCOMPARE(widget.viewportScrollState().offset, 0);

    feedTerminalOutput(widget, QByteArray("seven\n"));

    const auto afterOutput = widget.viewportScrollState();
    QCOMPARE(afterOutput.offset, 0);
    QVERIFY(afterOutput.maximumOffset() > bottomState.maximumOffset());
}

void TestTerminalWidget::testOutputDoesNotRepaintScrolledBackViewportContent() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QByteArray lines;
    for (int i = 0; i < 40; ++i)
        lines += QByteArray("line ") + QByteArray::number(i) + '\n';
    feedTerminalOutput(widget, lines);

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    const int scrolledOffset = qMax(0, bottomState.maximumOffset() - 3);
    QVERIFY(scrolledOffset < bottomState.maximumOffset());
    widget.scrollViewportToOffset(scrolledOffset);
    QCOMPARE(widget.viewportScrollState().offset, scrolledOffset);
    QApplication::processEvents();

    const QImage before = renderWidgetImage(widget);
    feedTerminalOutput(widget, QByteArray("tail\n"));
    const QImage after = renderWidgetImage(widget);

    QCOMPARE(widget.viewportScrollState().offset, scrolledOffset);
    QCOMPARE(changedBounds(before, after), QRect());
}

void TestTerminalWidget::testContinuousOutputDoesNotMoveScrolledBackViewportContent() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QByteArray lines;
    for (int i = 0; i < 120; ++i)
        lines += QByteArray("line ") + QByteArray::number(i) + '\n';
    feedTerminalOutput(widget, lines);

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);

    const int scrolledOffset = qMax(0, bottomState.maximumOffset() - 3);
    QVERIFY(scrolledOffset < bottomState.maximumOffset());
    widget.scrollViewportToOffset(scrolledOffset);
    QCOMPARE(widget.viewportScrollState().offset, scrolledOffset);
    QApplication::processEvents();

    const QImage before = renderWidgetImage(widget);
    for (int i = 0; i < 30; ++i)
        feedTerminalOutput(widget, QByteArray("tail ") + QByteArray::number(i) + '\n');
    const QImage after = renderWidgetImage(widget);

    QCOMPARE(widget.viewportScrollState().offset, scrolledOffset);
    QCOMPARE(changedBounds(before, after), QRect());
}

void TestTerminalWidget::testContinuousOutputDoesNotFollowBottomWhenScrollbackPrunes() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    QByteArray lines;
    const QByteArray payload(512, 'x');
    for (int i = 0; i < 22000; ++i)
        lines += QByteArray("line ") + QByteArray::number(i) + ' ' + payload + '\n';
    feedTerminalOutput(widget, lines);

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);

    const int scrolledOffset = qMax(0, bottomState.maximumOffset() - 3);
    QVERIFY(scrolledOffset < bottomState.maximumOffset());
    widget.scrollViewportToOffset(scrolledOffset);
    QCOMPARE(widget.viewportScrollState().offset, scrolledOffset);
    QApplication::processEvents();

    for (int i = 0; i < 200; ++i)
        feedTerminalOutput(widget, QByteArray("tail ") + QByteArray::number(i) + ' ' + payload + '\n');

    const auto afterOutput = widget.viewportScrollState();
    QVERIFY(afterOutput.offset < afterOutput.maximumOffset());
}

void TestTerminalWidget::testOutputDoesNotFollowBottomAfterMouseWheelScrollback() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("one\ntwo\nthree\nfour\nfive\nsix\n"));

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    QWheelEvent wheelEvent(QPointF(10, 10), QPointF(10, 10), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                           Qt::ScrollUpdate, false);
    QApplication::sendEvent(&widget, &wheelEvent);
    const auto scrolledState = widget.viewportScrollState();
    QVERIFY(scrolledState.offset < bottomState.offset);

    feedTerminalOutput(widget, QByteArray("seven\n"));

    const auto afterOutput = widget.viewportScrollState();
    QCOMPARE(afterOutput.offset, scrolledState.offset);
    QVERIFY(afterOutput.offset < afterOutput.maximumOffset());
}

void TestTerminalWidget::testPendingOutputDoesNotFollowBottomAfterMouseWheelScrollback() {
    CountingTerminalWidget widget;
    widget.resize(240, 80);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    feedTerminalOutput(widget, QByteArray("one\ntwo\nthree\nfour\nfive\nsix\n"));

    const auto bottomState = widget.viewportScrollState();
    QVERIFY(bottomState.totalRows > bottomState.visibleRows);
    QCOMPARE(bottomState.offset, bottomState.maximumOffset());

    const int flushBefore = widget.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QByteArray("seven\n")));
    QVERIFY(invoked);
    QCOMPARE(widget.debugPtyFlushCount(), flushBefore);

    QWheelEvent wheelEvent(QPointF(10, 10), QPointF(10, 10), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                           Qt::ScrollUpdate, false);
    QApplication::sendEvent(&widget, &wheelEvent);
    const auto scrolledState = widget.viewportScrollState();
    QVERIFY(scrolledState.offset < bottomState.offset);

    waitForNextPtyFlush(widget, flushBefore);

    const auto afterOutput = widget.viewportScrollState();
    QCOMPARE(afterOutput.offset, scrolledState.offset);
    QVERIFY(afterOutput.offset < afterOutput.maximumOffset());
}

void TestTerminalWidget::testKeyInputFollowsBottomWhenViewportScrolledBack() {
    CountingTerminalWidget widget;
    populateAndScrollBack(widget);

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    QTest::keyClick(&widget, Qt::Key_A);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 500);
    const auto afterInput = widget.viewportScrollState();
    QCOMPARE(afterInput.offset, afterInput.maximumOffset());
}

void TestTerminalWidget::testInputMethodCommitFollowsBottomWhenViewportScrolledBack() {
    CountingTerminalWidget widget;
    populateAndScrollBack(widget);

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    QInputMethodEvent imeEvent;
    imeEvent.setCommitString(QStringLiteral("中文"));
    QApplication::sendEvent(&widget, &imeEvent);

    QTRY_VERIFY_WITH_TIMEOUT(collectedPtyOutput(spy).contains(QStringLiteral("中文").toUtf8()), 500);
    const auto afterInput = widget.viewportScrollState();
    QCOMPARE(afterInput.offset, afterInput.maximumOffset());
}

void TestTerminalWidget::testPasteFollowsBottomWhenViewportScrolledBack() {
    CountingTerminalWidget widget;
    populateAndScrollBack(widget);

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    QGuiApplication::clipboard()->setText(QStringLiteral("pasted text"));
    QTest::qWait(50);
    widget.pasteFromClipboard();

    QTRY_VERIFY_WITH_TIMEOUT(collectedPtyOutput(spy).contains("pasted text"), 500);
    const auto afterInput = widget.viewportScrollState();
    QCOMPARE(afterInput.offset, afterInput.maximumOffset());
}

void TestTerminalWidget::testSetOpacity() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.setOpacity(0.5);
    QCOMPARE(widget.opacity(), qreal(0.5));
}

void TestTerminalWidget::testSetOpacityRepaintsCachedBackground() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.resize(640, 400);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setCursorBlinkEnabled(false);
    QApplication::processEvents();

    const QImage opaqueFrame = renderWidgetImage(widget);
    const QColor opaquePixel = QColor::fromRgba(opaqueFrame.pixel(opaqueFrame.width() / 2, opaqueFrame.height() / 2));
    QVERIFY(opaquePixel.alpha() > 240);

    widget.setOpacity(0.5);
    const QImage translucentFrame = renderWidgetImage(widget);
    const QColor translucentPixel =
        QColor::fromRgba(translucentFrame.pixel(translucentFrame.width() / 2, translucentFrame.height() / 2));

    QVERIFY2(translucentPixel.alpha() < opaquePixel.alpha(),
             "opacity changes should repaint the cached terminal background with the new alpha");
}

void TestTerminalWidget::testSetOpacityFullDisablesTranslucentBackground() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.setOpacity(0.5);
    QVERIFY(widget.testAttribute(Qt::WA_TranslucentBackground));
    widget.setOpacity(1.0);
    QVERIFY(!widget.testAttribute(Qt::WA_TranslucentBackground));
}

void TestTerminalWidget::testSetOpacityPartialEnablesTranslucentBackground() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    QVERIFY(!widget.testAttribute(Qt::WA_TranslucentBackground));
    widget.setOpacity(0.8);
    QVERIFY(widget.testAttribute(Qt::WA_TranslucentBackground));
}

void TestTerminalWidget::testHasRunningProcessReturnsFalseForShell() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataReceived);
    QVERIFY(spy.isValid());
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
    // The shell briefly runs foreground helpers while starting; wait for it to
    // settle at its prompt before asserting the idle state.
    QTRY_VERIFY_WITH_TIMEOUT(!widget.hasRunningProcess(), 10000);
}

void TestTerminalWidget::testHasRunningProcessIgnoresForgedShellCommandClear() {
    // A program running inside the terminal can emit its own OSC 777 sequences.
    // A forged "command clear" must not make hasRunningProcess report idle while
    // a real process still owns the foreground group: the process-group check is
    // the ground truth and is never overridden by shell-integration state.
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QTRY_VERIFY_WITH_TIMEOUT(!widget.hasRunningProcess(), 10000);

    session->write("sleep 60\n");
    QTRY_VERIFY_WITH_TIMEOUT(widget.hasRunningProcess(), 10000);

    // Forge the shell-integration "command finished" sequence exactly as a
    // hostile foreground program could.
    const QByteArray forgedClear = "\033]777;ShellCommand=\033\\";
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, forgedClear));
    QCOMPARE(widget.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Idle));

    // The real foreground process is still detected via the process-group check
    // regardless of the forged Idle state.
    QVERIFY(widget.hasRunningProcess());

    session->write("\x03"); // Ctrl-C ends sleep so the shell exits promptly.
}

void TestTerminalWidget::testSelectAllCreatesSelection() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello terminal\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.selectAll();
    const QString text = widget.debugSelectedText();
    QVERIFY(!text.isEmpty());
}

void TestTerminalWidget::testSelectAllThenCopyToClipboard() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("copy test content\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    QGuiApplication::clipboard()->clear();
    widget.selectAll();
    widget.copyToClipboard();
    const QString clipboardText = QGuiApplication::clipboard()->text();
    QVERIFY(!clipboardText.isEmpty());
}

void TestTerminalWidget::testPasteFromClipboardSendsToPty() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    widget.setFocus();

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);

    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    QGuiApplication::clipboard()->setText(QStringLiteral("pasted text"));
    QTest::qWait(50);

    spy.clear();
    widget.pasteFromClipboard();

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 500);
    const QByteArray written = collectedPtyOutput(spy);
    QVERIFY(written.contains("pasted text"));
}

void TestTerminalWidget::testUnsafePasteWritesNothing_data() {
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("bracketed");
    QTest::newRow("lf") << QStringLiteral("echo first\necho second") << false;
    QTest::newRow("cr") << QStringLiteral("echo first\recho second") << false;
    QTest::newRow("crlf") << QStringLiteral("echo first\r\necho second") << false;
    QTest::newRow("terminator") << QStringLiteral("first\033[201~echo second\n") << true;
}

void TestTerminalWidget::testUnsafePasteWritesNothing() {
    QFETCH(QString, text);
    QFETCH(bool, bracketed);
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    if (bracketed) {
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                  Q_ARG(QByteArray, QByteArray("\033[?2004h")));
        QTRY_COMPARE(widget.debugPendingPtyDataSize(), 0);
    }
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(text);
    widget.pasteFromClipboard();
    QCOMPARE(collectedPtyOutput(written), QByteArray());
    QCOMPARE(confirmation.count(), 1);
    QCOMPARE(confirmation.first().at(1).toString(), text);
    widget.confirmPaste(confirmation.first().at(0).toULongLong(), true);
    QByteArray expected = text.toUtf8();
    expected.replace('\033', ' ');
    if (bracketed)
        expected = "\033[200~" + expected + "\033[201~";
    else
        expected.replace('\n', '\r');
    QCOMPARE(collectedPtyOutput(written), expected);
}

void TestTerminalWidget::testPasteConfirmationSnapshotAndStaleIds() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("original\n"));
    widget.pasteFromClipboard();
    QCOMPARE(confirmation.count(), 1);
    const quint64 original = confirmation.last().at(0).toULongLong();
    QGuiApplication::clipboard()->setText(QStringLiteral("changed clipboard\n"));
    widget.confirmPaste(original, true);
    QCOMPARE(collectedPtyOutput(written), QByteArray("original\r"));
    written.clear();
    widget.confirmPaste(original, true);
    QCOMPARE(written.count(), 0);

    widget.pasteFromClipboard();
    const quint64 cancelled = confirmation.last().at(0).toULongLong();
    QVERIFY(cancelled > original);
    widget.confirmPaste(cancelled, false);
    widget.confirmPaste(cancelled, true);
    QCOMPARE(written.count(), 0);
    widget.pasteFromClipboard();
    const quint64 replaced = confirmation.last().at(0).toULongLong();
    QGuiApplication::clipboard()->setText(QStringLiteral("replacement\n"));
    widget.pasteFromClipboard();
    const quint64 current = confirmation.last().at(0).toULongLong();
    QVERIFY(current > replaced);
    widget.confirmPaste(replaced, true);
    QCOMPARE(written.count(), 0);
    widget.confirmPaste(current, true);
    QCOMPARE(collectedPtyOutput(written), QByteArray("replacement\r"));
    written.clear();
    widget.pasteFromClipboard();
    const quint64 supersededBySafePaste = confirmation.last().at(0).toULongLong();
    QGuiApplication::clipboard()->setText(QStringLiteral("safe"));
    widget.pasteFromClipboard();
    widget.confirmPaste(supersededBySafePaste, true);
    QCOMPARE(collectedPtyOutput(written), QByteArray("safe"));
}

void TestTerminalWidget::testSafeBracketedMultilinePaste() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("\033[?2004h")));
    QTRY_COMPARE(widget.debugPendingPtyDataSize(), 0);
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("first\nsecond\r\nthird"));
    widget.pasteFromClipboard();
    QCOMPARE(confirmation.count(), 0);
    QCOMPARE(collectedPtyOutput(written), QByteArray("\033[200~first\nsecond\r\nthird\033[201~"));
}

void TestTerminalWidget::testPasteAuthorizationCleared_data() {
    QTest::addColumn<bool>("restore");
    QTest::newRow("restore") << true;
    QTest::newRow("session-end") << false;
}

void TestTerminalWidget::testPasteAuthorizationCleared() {
    QFETCH(bool, restore);
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("unsafe\n"));
    widget.pasteFromClipboard();
    QCOMPARE(confirmation.count(), 1);
    if (restore)
        widget.importVtContent(QByteArray("restored"));
    else
        QVERIFY(QMetaObject::invokeMethod(&widget, "onPtySessionClosed", Qt::DirectConnection));
    written.clear();
    widget.confirmPaste(confirmation.last().at(0).toULongLong(), true);
    QCOMPARE(written.count(), 0);
}

void TestTerminalWidget::testUnsafeFileDropRequiresConfirmation_data() {
    QTest::addColumn<QString>("separator");
    QTest::newRow("lf") << QStringLiteral("\n");
    QTest::newRow("cr") << QStringLiteral("\r");
    QTest::newRow("crlf") << QStringLiteral("\r\n");
}

void TestTerminalWidget::testUnsafeFileDropRequiresConfirmation() {
    QFETCH(QString, separator);
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    TerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    widget.show();
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/first") + separator + QStringLiteral("second's file"))});
    QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &drop);
    QVERIFY(drop.isAccepted());
    QCOMPARE(written.count(), 0);
    QCOMPARE(confirmation.count(), 1);
    QCOMPARE(confirmation.last().at(1).toString(),
             QStringLiteral("'/tmp/first") + separator + QStringLiteral("second'\\''s file'"));
    widget.confirmPaste(confirmation.last().at(0).toULongLong(), true);
    QByteArray expected = confirmation.last().at(1).toString().toUtf8();
    expected.replace('\n', '\r');
    QCOMPARE(collectedPtyOutput(written), expected);
}

void TestTerminalWidget::testMiddleClickPasteRequiresConfirmation() {
    class PrimaryTerminalWidget : public TerminalWidget {
        QString selectionClipboardText() const override { return QStringLiteral("primary\nselection"); }
    };
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    PrimaryTerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    widget.show();
    QSignalSpy confirmation(&widget, &TerminalWidget::pasteConfirmationRequested);
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QTest::mouseClick(&widget, Qt::MiddleButton);
    QCOMPARE(written.count(), 0);
    QCOMPARE(confirmation.count(), 1);
    widget.confirmPaste(confirmation.last().at(0).toULongLong(), true);
    QCOMPARE(collectedPtyOutput(written), QByteArray("primary\rselection"));
}

void TestTerminalWidget::testDropLocalFileWritesEscapedPathToPty() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.resize(960, 640);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto *session = widget.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    auto *mimeData = new QMimeData;
    mimeData->setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/drop test/it's here.txt"))});

    QDragEnterEvent dragEnter(QPoint(10, 10), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &dragEnter);
    QVERIFY(dragEnter.isAccepted());

    QDropEvent drop(QPointF(10, 10), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &drop);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 500);
    const QByteArray written = collectedPtyOutput(spy);
    QVERIFY(written.contains("'/tmp/drop test/it'\\''s here.txt'"));
}

void TestTerminalWidget::testRichClipboardWriteAck() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    feedClipboardOutput(widget, QByteArray("\033]5522;type=write:id=c1\033\\")
                                    + "\033]5522;type=wdata:mime=dGV4dC9wbGFpbg==;R2hvc3R0eQ==\033\\"
                                    + "\033]5522;type=wdata\033\\");
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Ghostty"));
    QVERIFY(collectedPtyOutput(spy).contains("status=DONE"));
}

void TestTerminalWidget::testClipboardCallbackReentryWindows() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    feedClipboardOutput(widget, "visible content");
    struct ReentrantMime : QMimeData {
        std::function<void()> retrieve;
        mutable bool active = false;
        QVariant retrieveData(const QString &format, QMetaType type) const override {
            if (!active && retrieve) {
                active = true;
                retrieve();
                active = false;
            }
            return QMimeData::retrieveData(format, type);
        }
    };
    auto *mime = new ReentrantMime;
    mime->setText(QStringLiteral("secret"));
    bool retrieved = false;
    bool retrievalGuarded = true;
    mime->retrieve = [&] {
        retrieved = true;
        retrievalGuarded = retrievalGuarded && widget.isTerminalBusy() && widget.exportVtContent().isEmpty();
        QCoreApplication::processEvents();
    };
    QGuiApplication::clipboard()->setMimeData(mime);
    widget.setClipboardPermissionProvider([](auto) {
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Allow, false};
    });
    bool replyObserved = false;
    bool replyGuarded = true;
    auto *session = widget.findChild<PtySession *>();
    const auto connection = connect(session, &PtySession::dataWritten, &widget, [&](const QByteArray &data) {
        if (!data.contains("]52;"))
            return;
        replyObserved = true;
        replyGuarded = replyGuarded && widget.exportVtContent().isEmpty();
        QCoreApplication::processEvents();
    });
    feedClipboardOutput(widget, "\033]52;c;?\a");
    disconnect(connection);
    QVERIFY(retrieved);
    QVERIFY2(retrievalGuarded, "QMimeData retrieval entered the active engine");
    QVERIFY(replyObserved);
    QVERIFY2(replyGuarded, "Reply observer entered the active engine");
    bool changeObserved = false;
    bool changeGuarded = true;
    const auto changed = connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, &widget, [&] {
        changeObserved = true;
        changeGuarded = changeGuarded && widget.isTerminalBusy() && widget.exportVtContent().isEmpty();
        QCoreApplication::processEvents();
    });
    feedClipboardOutput(widget, "\033]52;c;d3JpdGU=\a");
    disconnect(changed);
    QVERIFY(changeObserved);
    QVERIFY2(changeGuarded, "Clipboard change observer entered the active engine");
}

void TestTerminalWidget::testOuterEngineSignalReentry() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    bool observed = false;
    bool guarded = true;
    connect(&widget, &TerminalWidget::terminalTitleChanged, &widget, [&] {
        observed = true;
        guarded = guarded && widget.isTerminalBusy() && widget.exportVtContent().isEmpty();
        widget.selectAll();
        guarded = guarded && !widget.hasSelection();
        widget.resize(730, 470);
        QCoreApplication::processEvents();
    });
    feedClipboardOutput(widget, "before\033]2;reentrant title\aafter");
    QVERIFY(observed);
    QVERIFY2(guarded, "A synchronous non-clipboard effect entered the active engine");
    QTRY_VERIFY(widget.visibleText().contains(QStringLiteral("beforeafter")));
}

void TestTerminalWidget::testPendingResizeObserverSeesBusy() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    feedClipboardOutput(widget, "before resize");
    widget.resize(300, 100);
    widget.show();
    bool observed = false;
    bool guarded = true;
    connect(&widget, &TerminalWidget::viewportScrollStateChanged, &widget, [&] {
        observed = true;
        guarded = guarded && widget.isTerminalBusy() && widget.exportVtContent().isEmpty();
    });
    const QByteArray data(32 * 1024, ' ');
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, data));
    QVERIFY(observed);
    QVERIFY2(guarded, "Preparse resize observer entered the active outer operation");
}

void TestTerminalWidget::testCopyDuringEngineSignalUsesNoSelectionData() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    feedClipboardOutput(widget, "selected secret");
    widget.selectAll();
    QVERIFY(widget.hasSelection());
    QGuiApplication::clipboard()->setText(QStringLiteral("unchanged"));
    connect(&widget, &TerminalWidget::terminalTitleChanged, &widget, [&] { widget.copyToClipboard(); });
    feedClipboardOutput(widget, "\033]2;copy during effect\a");
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("unchanged"));
}

void TestTerminalWidget::testClipboardConsentDefersSessionClose() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    QSignalSpy closed(&widget, &TerminalWidget::sessionClosed);
    bool deferred = false;
    widget.setClipboardPermissionProvider([&](auto) {
        QMetaObject::invokeMethod(&widget, "onPtySessionClosed", Qt::DirectConnection);
        QMetaObject::invokeMethod(&widget, "onRenderTimerTimeout", Qt::DirectConnection);
        QCoreApplication::processEvents();
        deferred = closed.isEmpty() && widget.isTerminalBusy();
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Deny, false};
    });
    feedClipboardOutput(widget, "\033]52;c;?\a");
    QVERIFY(deferred);
    QTRY_COMPARE(closed.count(), 1);
}

void TestTerminalWidget::testPasteReplyObserverSeesBusy() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("paste"));
    bool observed = false;
    bool guarded = true;
    connect(widget.findChild<PtySession *>(), &PtySession::dataWritten, &widget, [&](const QByteArray &) {
        observed = true;
        guarded = guarded && widget.isTerminalBusy() && widget.exportVtContent().isEmpty();
        QCoreApplication::processEvents();
    });
    widget.pasteFromClipboard();
    QVERIFY(observed);
    QVERIFY2(guarded, "Paste enqueue observer entered an active paste operation");
}

void TestTerminalWidget::testClipboardConsentDefersChildExit() {
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 0.1");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    QSignalSpy exited(&widget, &TerminalWidget::sessionExited);
    bool deferred = false;
    widget.setClipboardPermissionProvider([&](auto) {
        QTest::qWait(250);
        deferred = exited.isEmpty() && widget.isTerminalBusy();
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Deny, false};
    });
    feedClipboardOutput(widget, "\033]52;c;?\a");
    QVERIFY(deferred);
    QTRY_COMPARE(exited.count(), 1);
}

void effectClipboardWrite(GhosttyTerminal, void *, const GhosttyClipboardWrite *);
void effectClipboardRead(GhosttyTerminal, void *, const GhosttyClipboardRead *);

void TestTerminalWidget::testClipboardWritePreservesMimeAndEmptyData() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    const QByteArray mimeNames[] = {"text/html", "image/png", "application/octet-stream"};
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QImage image(2, 2, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(&buffer, "PNG"));
    const QByteArray bytes[] = {"<b>literal</b>", png, QByteArray::fromHex("00ff8001")};
    GhosttyClipboardContent contents[3];
    for (int i = 0; i < 3; ++i) {
        contents[i] = {{reinterpret_cast<const uint8_t *>(mimeNames[i].constData()), size_t(mimeNames[i].size())},
                       {reinterpret_cast<const uint8_t *>(bytes[i].constData()), size_t(bytes[i].size())}};
    }
    GhosttyClipboardWrite request{};
    request.contents = contents;
    request.contents_len = 3;
    int replies = 0;
    request.ctx = &replies;
    request.reply = [](const GhosttyClipboardWrite *request, const GhosttyClipboardWriteReply *reply) {
        if (reply->result == GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS)
            ++*static_cast<int *>(const_cast<void *>(request->ctx));
    };
    effectClipboardWrite(nullptr, &widget, &request);
    QCOMPARE(replies, 1);
    for (int i = 0; i < 3; ++i)
        QCOMPARE(QGuiApplication::clipboard()->mimeData()->data(QString::fromLatin1(mimeNames[i])), bytes[i]);
    contents[0].data = {nullptr, 0};
    request.contents_len = 1;
    effectClipboardWrite(nullptr, &widget, &request);
    QCOMPARE(replies, 2);
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasFormat(QStringLiteral("text/html")));
    QVERIFY(QGuiApplication::clipboard()->mimeData()->data(QStringLiteral("text/html")).isEmpty());
    request.contents_len = 0;
    effectClipboardWrite(nullptr, &widget, &request);
    QCOMPARE(replies, 3);
    QVERIFY(!QGuiApplication::clipboard()->mimeData() || QGuiApplication::clipboard()->mimeData()->formats().isEmpty());
}

void TestTerminalWidget::testClipboardGrantsAreDirectional() {
    GhosttyTerminal terminal = nullptr;
    QCOMPARE(ghostty_terminal_new(nullptr, &terminal, 80, 24), GHOSTTY_SUCCESS);
    auto cleanup = qScopeGuard([&] { ghostty_terminal_free(terminal); });
    struct Observations {
        QList<bool> reads;
        QList<bool> writes;
    } observations;
    QCOMPARE(ghostty_terminal_set(terminal, GHOSTTY_TERMINAL_OPT_USERDATA, &observations), GHOSTTY_SUCCESS);
    const GhosttyTerminalClipboardReadFn read = [](GhosttyTerminal, void *userdata,
                                                   const GhosttyClipboardRead *request) {
        static_cast<Observations *>(userdata)->reads.append(request->granted);
        GhosttyClipboardReadReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardReadReply);
        reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_SUCCESS;
        reply.remember = true;
        request->reply(request, &reply);
    };
    const GhosttyTerminalClipboardWriteFn write = [](GhosttyTerminal, void *userdata,
                                                     const GhosttyClipboardWrite *request) {
        static_cast<Observations *>(userdata)->writes.append(request->granted);
        GhosttyClipboardWriteReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardWriteReply);
        reply.result = GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS;
        reply.remember = true;
        request->reply(request, &reply);
    };
    QCOMPARE(ghostty_terminal_set(terminal, GHOSTTY_TERMINAL_OPT_CLIPBOARD_READ, reinterpret_cast<const void *>(read)),
             GHOSTTY_SUCCESS);
    QCOMPARE(
        ghostty_terminal_set(terminal, GHOSTTY_TERMINAL_OPT_CLIPBOARD_WRITE, reinterpret_cast<const void *>(write)),
        GHOSTTY_SUCCESS);
    const QByteArray readRequest("\033]5522;type=read:pw=c2Vzc2lvbg==:name=VGVzdA==;dGV4dC9wbGFpbg==\033\\");
    const QByteArray writeRequest(
        "\033]5522;type=write:pw=c2Vzc2lvbg==:name=VGVzdA==\033\\\033]5522;type=wdata:mime=dGV4dC9wbGFpbg=="
        ";eA==\033\\\033]5522;type=wdata\033\\");
    const auto feed = [&](const QByteArray &bytes) {
        ghostty_terminal_vt_write(terminal, reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size()));
    };
    feed(readRequest);
    feed(readRequest);
    feed(writeRequest);
    feed(writeRequest);
    QCOMPARE(observations.reads, QList<bool>({false, true}));
    QCOMPARE(observations.writes, QList<bool>({false, true}));
}

void TestTerminalWidget::testClipboardOwnerReplacement_data() {
    QTest::addColumn<int>("phase");
    QTest::newRow("formats") << 0;
    QTest::newRow("hasFormat") << 1;
    QTest::newRow("retrieveData") << 2;
}

void TestTerminalWidget::testClipboardOwnerReplacement() {
    QFETCH(int, phase);
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    bool replaced = false;
    bool destroyed = false;
    struct ReplacingMime : QMimeData {
        int phase;
        bool *replaced;
        bool *destroyed;
        ~ReplacingMime() override { *destroyed = true; }
        void replace(int currentPhase) const {
            if (phase != currentPhase || *replaced)
                return;
            *replaced = true;
            QGuiApplication::clipboard()->setText(QStringLiteral("replacement"));
        }
        QStringList formats() const override {
            replace(0);
            return {QStringLiteral("text/plain"), QStringLiteral("text/html")};
        }
        bool hasFormat(const QString &) const override {
            replace(1);
            return true;
        }
        QVariant retrieveData(const QString &, QMetaType) const override {
            replace(2);
            return QByteArray("original");
        }
    };
    auto *mime = new ReplacingMime;
    mime->phase = phase;
    mime->replaced = &replaced;
    mime->destroyed = &destroyed;
    QGuiApplication::clipboard()->setMimeData(mime);
    bool prompted = false;
    widget.setClipboardPermissionProvider([&](auto) {
        prompted = true;
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Allow, false};
    });
    const QByteArray plain("text/plain"), html("text/html");
    const GhosttyString names[] = {{reinterpret_cast<const uint8_t *>(plain.constData()), size_t(plain.size())},
                                   {reinterpret_cast<const uint8_t *>(html.constData()), size_t(html.size())}};
    GhosttyClipboardRead request{};
    request.mimes = names;
    request.mimes_len = 2;
    struct Answer {
        int replies = 0;
        GhosttyClipboardReadResult result;
        size_t contents = 0;
    } answer;
    request.ctx = &answer;
    request.reply = [](const GhosttyClipboardRead *request, const GhosttyClipboardReadReply *reply) {
        auto *answer = static_cast<Answer *>(const_cast<void *>(request->ctx));
        ++answer->replies;
        answer->result = reply->result;
        answer->contents = reply->contents_len;
    };
    effectClipboardRead(nullptr, &widget, &request);
    QVERIFY(replaced);
    QVERIFY(destroyed);
    QVERIFY(!prompted);
    QCOMPARE(answer.replies, 1);
    QCOMPARE(answer.result, GHOSTTY_CLIPBOARD_READ_RESULT_BUSY);
    QCOMPARE(answer.contents, size_t(0));
}

void TestTerminalWidget::testClipboardProviderReplacementKeepsInvocationAlive() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    auto lifetime = std::make_shared<int>(42);
    std::weak_ptr<int> observer = lifetime;
    bool aliveDuringInvocation = false;
    widget.setClipboardPermissionProvider([&, lifetime](auto) {
        widget.setClipboardPermissionProvider({});
        aliveDuringInvocation = !observer.expired();
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Deny, false};
    });
    lifetime.reset();
    feedClipboardOutput(widget, "\033]52;c;?\a");
    QVERIFY(aliveDuringInvocation);
    QVERIFY(observer.expired());
}

void TestTerminalWidget::testClipboardReadBounds_data() {
    QTest::addColumn<int>("fault");
    QTest::newRow("unavailable text MIME prefix") << 0;
    QTest::newRow("null MIME pointer") << 1;
    QTest::newRow("too many MIME requests") << 2;
    QTest::newRow("oversized MIME name") << 3;
    QTest::newRow("invalid MIME name") << 4;
}

void TestTerminalWidget::testClipboardReadBounds() {
    QFETCH(int, fault);
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("do not fabricate representations"));
    QByteArray name = fault == 0 ? QByteArray("text/plain-evil") : QByteArray("text/plain");
    if (fault == 4)
        name = "text/plain\n";
    GhosttyString wanted{reinterpret_cast<const uint8_t *>(name.constData()), size_t(name.size())};
    if (fault == 3)
        wanted.len = 257;
    GhosttyClipboardRead request{};
    request.mimes = fault == 1 ? nullptr : &wanted;
    request.mimes_len = fault == 2 ? 129 : 1;
    request.granted = true;
    struct Answer {
        int replies = 0;
        GhosttyClipboardReadResult result;
        qsizetype contents = 0;
    } answer;
    request.ctx = &answer;
    request.reply = [](const GhosttyClipboardRead *request, const GhosttyClipboardReadReply *reply) {
        auto *answer = static_cast<Answer *>(const_cast<void *>(request->ctx));
        ++answer->replies;
        answer->result = reply->result;
        answer->contents = qsizetype(reply->contents_len);
    };
    effectClipboardRead(nullptr, &widget, &request);
    QCOMPARE(answer.replies, 1);
    QCOMPARE(answer.contents, 0);
    QCOMPARE(answer.result, fault == 0 ? GHOSTTY_CLIPBOARD_READ_RESULT_SUCCESS : GHOSTTY_CLIPBOARD_READ_RESULT_DENIED);
}

void TestTerminalWidget::testClipboardWriteBounds_data() {
    QTest::addColumn<int>("fault");
    QTest::newRow("invalid MIME") << 0;
    QTest::newRow("null data") << 1;
    QTest::newRow("size overflow") << 2;
    QTest::newRow("too many formats") << 3;
}

void TestTerminalWidget::testClipboardWriteBounds() {
    QFETCH(int, fault);
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("unchanged"));
    const QByteArray mime = fault == 0 ? QByteArray("text/plain\n") : QByteArray("text/plain");
    GhosttyClipboardContent content{{reinterpret_cast<const uint8_t *>(mime.data()), size_t(mime.size())},
                                    {reinterpret_cast<const uint8_t *>("x"), 1}};
    if (fault == 1)
        content.data.ptr = nullptr;
    if (fault == 2)
        content.data.len = 64 * 1024 * 1024 + 1;
    GhosttyClipboardWrite request{};
    request.contents = &content;
    request.contents_len = fault == 3 ? 129 : 1;
    GhosttyClipboardWriteResult result = GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS;
    request.ctx = &result;
    request.reply = [](const GhosttyClipboardWrite *request, const GhosttyClipboardWriteReply *reply) {
        *static_cast<GhosttyClipboardWriteResult *>(const_cast<void *>(request->ctx)) = reply->result;
    };
    effectClipboardWrite(nullptr, &widget, &request);
    QCOMPARE(result, GHOSTTY_CLIPBOARD_WRITE_RESULT_INVALID_DATA);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("unchanged"));
}

void TestTerminalWidget::testImageOnlyPaste() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QGuiApplication::clipboard()->setImage(image);
    QVERIFY(!widget.canPasteClipboard());
    feedClipboardOutput(widget, "\033[?5522h");
    QVERIFY(widget.canPasteClipboard());
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    widget.pasteFromClipboard();
    const QByteArray event = collectedPtyOutput(spy);
    QByteArray listing;
    for (const auto &packet : event.split('\033')) {
        if (!packet.contains("status=DATA:mime=Lg=="))
            continue;
        const auto start = packet.indexOf(';', packet.indexOf("status=DATA"));
        listing += QByteArray::fromBase64(packet.mid(start + 1, packet.size() - start - 2));
    }
    QVERIFY2(listing.contains("image/png"), event.constData());
    QVERIFY(!listing.contains("text/plain"));
}

void TestTerminalWidget::testImageOnlyPrimaryPasteUsesSelectionFormats() {
    class PrimaryTerminalWidget : public TerminalWidget {
        QString selectionClipboardText() const override { return {}; }
        QStringList selectionClipboardFormats() const override { return {QStringLiteral("image/png")}; }
    };
    PrimaryTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    const QByteArray mode("\033[?5522h");
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, mode));
    QTest::qWait(20);
    QGuiApplication::clipboard()->clear();
    QSignalSpy written(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QTest::mouseClick(&widget, Qt::MiddleButton);
    const QByteArray event = collectedPtyOutput(written);
    QVERIFY(event.contains("status=OK:loc=primary"));
    QVERIFY(event.contains("aW1hZ2UvcG5nCg=="));
}

void TestTerminalWidget::testRichClipboardList() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    feedClipboardOutput(widget, "\033]5522;type=read;Lg==\033\\");
    QVERIFY(collectedPtyOutput(spy).contains("status=DONE"));
    QVERIFY(collectedPtyOutput(spy).contains("dGV4dC9wbGFpbg"));
    QVERIFY(!collectedPtyOutput(spy).contains("c2VjcmV0"));
}

void TestTerminalWidget::testRichClipboardBinaryRead_data() {
    QTest::addColumn<int>("size");
    QTest::newRow("binary") << 32;
    QTest::newRow("multi-megabyte") << 2 * 1024 * 1024;
    QTest::newRow("over-budget") << 17 * 1024 * 1024;
}

void TestTerminalWidget::testRichClipboardBinaryRead() {
    QFETCH(int, size);
    CountingTerminalWidget widget;
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 30");
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());
    QByteArray bytes(size, '\0');
    for (int i = 0; i < size; ++i)
        bytes[i] = char(i % 256);
    auto *mime = new QMimeData;
    mime->setData(QStringLiteral("application/octet-stream"), bytes);
    mime->setText(QStringLiteral("DO NOT DISCLOSE"));
    QGuiApplication::clipboard()->setMimeData(mime);
    widget.setClipboardPermissionProvider([](auto) {
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Allow, false};
    });
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    feedClipboardOutput(widget, "\033]5522;type=read;YXBwbGljYXRpb24vb2N0ZXQtc3RyZWFt\033\\");
    const QByteArray response = collectedPtyOutput(spy);
    if (size > 16 * 1024 * 1024) {
        QVERIFY(response.contains("status=EBUSY"));
        QVERIFY(!response.contains("status=DATA"));
        return;
    }
    QVERIFY(response.endsWith("\033]5522;type=read:status=DONE\033\\"));
    QVERIFY(!response.contains(QByteArray("DO NOT DISCLOSE").toBase64()));
    QByteArray decoded;
    for (const auto &packet : response.split('\033')) {
        if (!packet.contains("status=DATA"))
            continue;
        const auto start = packet.indexOf(';', packet.indexOf("status=DATA"));
        decoded += QByteArray::fromBase64(packet.mid(start + 1, packet.size() - start - 2));
    }
    QCOMPARE(decoded, bytes);
}

void TestTerminalWidget::testRichClipboardRememberIsolation() {
    CountingTerminalWidget first;
    CountingTerminalWidget second;
    QVERIFY(initializeIdleTerminal(first));
    QVERIFY(initializeIdleTerminal(second));
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    int prompts = 0;
    first.setClipboardPermissionProvider([&](auto request) {
        ++prompts;
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Allow,
                                                           request.canRemember};
    });
    const QByteArray request("\033]5522;type=read:pw=c2Vzc2lvbg==:name=VGVzdA==;dGV4dC9wbGFpbg==\033\\");
    feedClipboardOutput(first, request);
    feedClipboardOutput(first, request);
    QCOMPARE(prompts, 1);
    feedClipboardOutput(first, "\033]5522;type=read:pw=b3RoZXI=:name=VGVzdA==;dGV4dC9wbGFpbg==\033\\");
    QCOMPARE(prompts, 2);
    QSignalSpy spy(second.findChild<PtySession *>(), &PtySession::dataWritten);
    feedClipboardOutput(second, request);
    QVERIFY(collectedPtyOutput(spy).contains("status=EPERM"));
}

void TestTerminalWidget::testRichClipboardPrimaryUnsupported() {
    if (QGuiApplication::clipboard()->supportsSelection())
        QSKIP("Selection supported by platform");
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("standard secret"));
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    feedClipboardOutput(widget, "\033]5522;type=read:loc=primary;dGV4dC9wbGFpbg==\033\\");
    QVERIFY(collectedPtyOutput(spy).contains("status=ENOSYS"));
    QVERIFY(!collectedPtyOutput(spy).contains("status=DATA"));
}

void TestTerminalWidget::testRichClipboardConsentSnapshot() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QGuiApplication::clipboard()->setText(QStringLiteral("original"));
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    bool called = false;
    bool busy = false;
    widget.setClipboardPermissionProvider([&](TerminalWidget::ClipboardPermissionRequest request) {
        called = true;
        busy = widget.isTerminalBusy();
        if (request.contents.value(QStringLiteral("text/plain")) != QByteArray("original"))
            called = false;
        QGuiApplication::clipboard()->setText(QStringLiteral("changed"));
        QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                                  Q_ARG(QByteArray, QByteArray("AFTER")));
        widget.resize(700, 500);
        QCoreApplication::processEvents();
        return TerminalWidget::ClipboardPermissionResponse{TerminalWidget::ClipboardDecision::Allow, false};
    });
    const QByteArray batch("BEFORE\033]52;c;?\aOUTER");
    QVERIFY(QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, batch)));
    QTRY_VERIFY(called);
    QVERIFY(called);
    QVERIFY(busy);
    QVERIFY(collectedPtyOutput(spy).contains("b3JpZ2luYWw="));
    QVERIFY(!collectedPtyOutput(spy).contains("Y2hhbmdlZA=="));
    QTRY_VERIFY(widget.visibleText().contains(QStringLiteral("OUTERAFTER")));
    QVERIFY(widget.visibleText().contains(QStringLiteral("BEFOREOUTERAFTER")));
}

void TestTerminalWidget::testRichClipboardPasteEvent() {
    CountingTerminalWidget widget;
    QVERIFY(initializeIdleTerminal(widget));
    QSignalSpy spy(widget.findChild<PtySession *>(), &PtySession::dataWritten);
    QGuiApplication::clipboard()->setText(QStringLiteral("secret"));
    feedClipboardOutput(widget, "\033[?5522h");
    widget.pasteFromClipboard();
    const QByteArray event = collectedPtyOutput(spy);
    QVERIFY(event.contains("type=read:status=OK:pw="));
    QVERIFY(!event.contains("secret"));
    const QByteArray prefix("type=read:status=OK:pw=");
    const auto start = event.indexOf(prefix) + prefix.size();
    const QByteArray pw = event.mid(start, event.indexOf("\033\\", start) - start);
    spy.clear();
    feedClipboardOutput(widget, QByteArray("\033]5522;type=read:pw=") + pw + ":name=UGFzdGUgZXZlbnQ=;Lg==\033\\");
    QVERIFY(collectedPtyOutput(spy).contains("status=DONE"));
    spy.clear();
    const QByteArray request =
        QByteArray("\033]5522;type=read:pw=") + pw + ":name=UGFzdGUgZXZlbnQ=;dGV4dC9wbGFpbg==\033\\";
    feedClipboardOutput(widget, request);
    QVERIFY(collectedPtyOutput(spy).contains("c2VjcmV0"));
    spy.clear();
    feedClipboardOutput(widget, request);
    QVERIFY(collectedPtyOutput(spy).contains("status=EPERM"));
}

void TestTerminalWidget::testOsc52WritesClipboard() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    QGuiApplication::clipboard()->clear();
    const QByteArray encoded = QByteArray("copied from osc52").toBase64();
    const QByteArray sequence = QByteArray("\033]52;c;") + encoded + QByteArray("\a");

    feedTerminalOutput(widget, sequence);

    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("copied from osc52"));
}

void TestTerminalWidget::testOsc52WritesClipboardAcrossChunks() {
    PtySession::StartOptions options;
    options.command = QStringLiteral("sleep 5");

    CountingTerminalWidget widget;
    widget.setStartOptions(options);
    QVERIFY(widget.initialize());

    QGuiApplication::clipboard()->clear();
    const QByteArray encoded = QByteArray("chunked osc52").toBase64();
    const QByteArray firstChunk = QByteArray("\033]52;c;") + encoded.left(encoded.size() / 2);
    const QByteArray secondChunk = encoded.mid(encoded.size() / 2) + QByteArray("\033\\");

    feedTerminalOutput(widget, firstChunk);
    QCOMPARE(QGuiApplication::clipboard()->text(), QString());

    feedTerminalOutput(widget, secondChunk);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("chunked osc52"));
}

void TestTerminalWidget::testOsc52ReadRequestDoesNotChangeClipboard() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    QGuiApplication::clipboard()->setText(QStringLiteral("existing"));
    const QByteArray sequence = QByteArray("\033]52;c;?\a");

    feedTerminalOutput(widget, sequence);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("existing"));
}

void TestTerminalWidget::testIterm2CopyWritesClipboard() {
    CountingTerminalWidget widget;
    QVERIFY(widget.initialize());

    QGuiApplication::clipboard()->clear();
    const QByteArray encoded = QByteArray("copied from iterm2").toBase64();
    feedTerminalOutput(widget, QByteArray("\033]1337;Copy=:") + encoded + QByteArray("\a"));

    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("copied from iterm2"));
}

void TestTerminalWidget::testSearchFindsMatchInTerminalContent() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.performSearch(QStringLiteral("hello"));
    QVERIFY(widget.hasSearchMatches());
}

void TestTerminalWidget::testSearchNoMatch() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.performSearch(QStringLiteral("zzznotfound"));
    QVERIFY(!widget.hasSearchMatches());
}

void TestTerminalWidget::testSearchEmptyQueryClears() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.performSearch(QStringLiteral("hello"));
    QVERIFY(widget.hasSearchMatches());
    widget.performSearch(QString());
    QVERIFY(!widget.hasSearchMatches());
}

void TestTerminalWidget::testClearSearch() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("hello world\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.performSearch(QStringLiteral("hello"));
    QVERIFY(widget.hasSearchMatches());
    widget.clearSearch();
    QVERIFY(!widget.hasSearchMatches());
}

void TestTerminalWidget::testFindNextCycles() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("abc hello def hello ghi\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.performSearch(QStringLiteral("hello"));
    QVERIFY(widget.hasSearchMatches());
    widget.findNext();
    QVERIFY(widget.hasSearchMatches());
    widget.findNext();
    QVERIFY(widget.hasSearchMatches());
}

void TestTerminalWidget::testFindPreviousCycles() {
    CountingTerminalWidget widget;
    widget.resize(960, 640);
    QVERIFY(widget.initialize());
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    const int flushBefore = widget.debugPtyFlushCount();
    QMetaObject::invokeMethod(&widget, "onPtyDataReceived", Qt::DirectConnection,
                              Q_ARG(QByteArray, QByteArray("abc hello def hello ghi\n")));
    waitForNextPtyFlush(widget, flushBefore);
    widget.repaint();
    QApplication::processEvents();

    widget.performSearch(QStringLiteral("hello"));
    QVERIFY(widget.hasSearchMatches());
    widget.findPrevious();
    QVERIFY(widget.hasSearchMatches());
    widget.findPrevious();
    QVERIFY(widget.hasSearchMatches());
}

void TestTerminalWidget::testFindNextOnEmptyMatchesIsNoop() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.findNext();
    QVERIFY(!widget.hasSearchMatches());
}

void TestTerminalWidget::testFindPreviousOnEmptyMatchesIsNoop() {
    TerminalWidget widget;
    QVERIFY(widget.initialize());
    widget.findPrevious();
    QVERIFY(!widget.hasSearchMatches());
}

void TestTerminalWidget::testImportVtContentDropsPendingPtyOutput() {
    CountingTerminalWidget saved;
    saved.resize(960, 640);
    QVERIFY(saved.initialize());
    saved.show();
    QVERIFY(QTest::qWaitForWindowExposed(&saved));

    feedTerminalOutput(saved, QByteArray("RESTORED_CONTENT\n"));
    const QByteArray vtData = saved.exportVtContent();
    QVERIFY(!vtData.isEmpty());

    CountingTerminalWidget restored;
    restored.resize(960, 640);
    QVERIFY(restored.initialize());
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));

    const int flushBefore = restored.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&restored, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QByteArray("STALE_PROMPT_MARKER\n")));
    QVERIFY(invoked);
    QCOMPARE(restored.debugPtyFlushCount(), flushBefore);
    QVERIFY(restored.debugPendingPtyDataSize() >= QByteArray("STALE_PROMPT_MARKER\n").size());

    restored.importVtContent(vtData);

    QCOMPARE(restored.debugPendingPtyDataSize(), 0);
    restored.performSearch(QStringLiteral("RESTORED_CONTENT"));
    QVERIFY(restored.hasSearchMatches());
    restored.performSearch(QStringLiteral("STALE_PROMPT_MARKER"));
    QVERIFY(!restored.hasSearchMatches());
}

void TestTerminalWidget::testImportVtContentClearsStaleShellIntegrationState() {
    CountingTerminalWidget saved;
    saved.resize(960, 640);
    QVERIFY(saved.initialize());
    saved.show();
    QVERIFY(QTest::qWaitForWindowExposed(&saved));

    feedTerminalOutput(saved, QByteArray("RESTORED_CONTENT\n"));
    const QByteArray vtData = saved.exportVtContent();
    QVERIFY(!vtData.isEmpty());

    CountingTerminalWidget restored;
    restored.resize(960, 640);
    QVERIFY(restored.initialize());
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));

    const QByteArray command = QByteArray("\033]777;ShellCommand=") + QByteArray("enNo") + QByteArray("\033\\");
    const bool invoked =
        QMetaObject::invokeMethod(&restored, "onPtyDataReceived", Qt::DirectConnection, Q_ARG(QByteArray, command));
    QVERIFY(invoked);
    QCOMPARE(restored.property("shellCommand").toString(), QStringLiteral("zsh"));
    QCOMPARE(restored.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Running));

    restored.importVtContent(vtData);

    QCOMPARE(restored.property("shellCommand").toString(), QString());
    QCOMPARE(restored.property("commandState").toInt(), static_cast<int>(TerminalWidget::CommandState::Idle));
}

void TestTerminalWidget::testImportVtContentKeepsFuturePtyOutputAfterRestoredScreen() {
    CountingTerminalWidget restored;
    restored.resize(960, 640);
    QVERIFY(restored.initialize());
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));

    restored.importVtContent(QByteArray("RESTORED_LINE\033[1;1H"));
    const int restoredRow = firstScreenRowContaining(restored, QStringLiteral("RESTORED_LINE"));
    QVERIFY(restoredRow >= 0);

    const int flushBefore = restored.debugPtyFlushCount();
    const bool invoked = QMetaObject::invokeMethod(&restored, "onPtyDataReceived", Qt::DirectConnection,
                                                   Q_ARG(QByteArray, QByteArray("LIVE_PROMPT")));
    QVERIFY(invoked);
    QTRY_VERIFY_WITH_TIMEOUT(restored.debugPtyFlushCount() > flushBefore, 100);
    QApplication::processEvents();

    const QString restoredLine = restored.debugTextForScreenRow(restoredRow);
    QVERIFY(restoredLine.contains(QStringLiteral("RESTORED_LINE")));
    QVERIFY(!restoredLine.contains(QStringLiteral("LIVE_PROMPT")));
}

void TestTerminalWidget::testImportVtContentClearsStaleMouseTracking() {
    CountingTerminalWidget saved;
    saved.resize(800, 600);
    QVERIFY(saved.initialize());
    feedTerminalOutput(saved, QByteArray("RESTORED_CONTENT\n\033[?1000h\033[?1006h"));
    const QByteArray vtData = saved.exportVtContent();
    QVERIFY(!vtData.isEmpty());

    TerminalWidget restored;
    restored.resize(800, 600);
    QVERIFY(restored.initialize());

    auto *session = restored.findChild<PtySession *>();
    QVERIFY(session);
    QSignalSpy spy(session, &PtySession::dataWritten);
    QVERIFY(spy.isValid());

    restored.importVtContent(vtData);
    spy.clear();

    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10), Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
    QApplication::sendEvent(&restored, &pressEvent);

    QCOMPARE(spy.count(), 0);
}

void TestTerminalWidget::testBareLinkUriAtPositionDetectsHttp() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("Visit https://example.com/path\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const QPoint linkPos = cellCenterForPos(widget, 8, 0);
    QCOMPARE(widget.linkUriAtPosition(linkPos), QStringLiteral("https://example.com/path"));
}

void TestTerminalWidget::testHyperlinkUriAtPositionIgnoresBareLink() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("Visit https://example.com/path\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const QPoint linkPos = cellCenterForPos(widget, 8, 0);
    QCOMPARE(widget.hyperlinkUriAtPosition(linkPos), QString());
}

void TestTerminalWidget::testBareLinkCtrlClickActivatesLink() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    widget.importVtContent(QByteArray("Visit https://example.com/path\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QSignalSpy activateSpy(&widget, &TerminalWidget::linkActivated);
    QVERIFY(activateSpy.isValid());

    const QPoint clickPos = cellCenterForPos(widget, 8, 0);
    QMouseEvent pressEvent = mousePressEventFor(widget, clickPos, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
    QApplication::sendEvent(&widget, &pressEvent);
    QApplication::processEvents();

    QCOMPARE(activateSpy.count(), 1);
    QCOMPARE(activateSpy.first().first().toString(), QStringLiteral("https://example.com/path"));
}

void TestTerminalWidget::testBareLinkUriAtPositionDetectsSupportedSchemes_data() {
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<int>("col");
    QTest::addColumn<QString>("expected");

    QTest::newRow("http") << QByteArray("x http://example.com\n") << 3 << QStringLiteral("http://example.com");
    QTest::newRow("https") << QByteArray("x https://example.com\n") << 3 << QStringLiteral("https://example.com");
    QTest::newRow("ssh") << QByteArray("x ssh://git@example.com/repo\n") << 3
                         << QStringLiteral("ssh://git@example.com/repo");
    QTest::newRow("mailto") << QByteArray("x mailto:user@example.com\n") << 3
                            << QStringLiteral("mailto:user@example.com");
    QTest::newRow("file") << QByteArray("x file:///tmp/example.txt\n") << 3
                          << QStringLiteral("file:///tmp/example.txt");
}

void TestTerminalWidget::testBareLinkUriAtPositionDetectsSupportedSchemes() {
    QFETCH(QByteArray, content);
    QFETCH(int, col);
    QFETCH(QString, expected);

    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(content);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, col, 0)), expected);
}

void TestTerminalWidget::testBareLinkTrimsTrailingPunctuationAndKeepsBalancedParentheses() {
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("x `https://example.com/a(b)`).\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 5, 0)), QStringLiteral("https://example.com/a(b)"));
}

void TestTerminalWidget::testBareLinkScanCacheReusesRowsAndPaintDoesNotScan() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("x https://example.com\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const int scansBeforePaint = widget.debugBareLinkScanCount();
    renderWidgetImage(widget);
    QCOMPARE(widget.debugBareLinkScanCount(), scansBeforePaint);

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 3, 0)), QStringLiteral("https://example.com"));
    const int scansAfterFirstQuery = widget.debugBareLinkScanCount();
    QCOMPARE(scansAfterFirstQuery, scansBeforePaint + 1);

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 4, 0)), QStringLiteral("https://example.com"));
    QCOMPARE(widget.debugBareLinkScanCount(), scansAfterFirstQuery);
}

void TestTerminalWidget::testBareLinkHoverWorksWithoutMouseButton() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.show();
    QApplication::processEvents();
    widget.importVtContent(QByteArray("x https://example.com\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QSignalSpy hoverSpy(&widget, &TerminalWidget::linkHovered);
    QVERIFY(hoverSpy.isValid());

    QMouseEvent moveEvent = mouseMoveEventFor(widget, cellCenterForPos(widget, 3, 0));
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QStringLiteral("https://example.com"));
}

void TestTerminalWidget::testBareLinkCachedRowDoesNotRefetchText() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("x https://example.com\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 3, 0)), QStringLiteral("https://example.com"));
    const int textFetchesAfterFirstQuery = widget.debugTextForScreenRowCount();

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 4, 0)), QStringLiteral("https://example.com"));
    QCOMPARE(widget.debugTextForScreenRowCount(), textFetchesAfterFirstQuery);
}

void TestTerminalWidget::testBareLinkHoverClearsOnScroll() {
    TerminalWidget widget;
    widget.resize(400, 60);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    widget.importVtContent(QByteArray("https://example.com\nline2\nline3\nline4\nline5\nline6\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();
    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 3, 0)), QStringLiteral("https://example.com"));

    QSignalSpy hoverSpy(&widget, &TerminalWidget::linkHovered);
    QVERIFY(hoverSpy.isValid());

    QMouseEvent moveEvent = mouseMoveEventFor(widget, cellCenterForPos(widget, 3, 0));
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();
    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QStringLiteral("https://example.com"));

    widget.scrollViewportBy(1);
    QApplication::processEvents();
    QTRY_VERIFY(hoverSpy.count() > 1);
    QCOMPARE(hoverSpy.last().first().toString(), QString());
}

void TestTerminalWidget::testBareLinkUnderlineAlignsWithLinkAfterWideCharacters() {
    // Each CJK glyph occupies two terminal cells, so a bare link that follows
    // such glyphs starts at a cell column greater than its string index. The
    // hovered link range must be reported in cell columns, otherwise the
    // rendered underline shifts left under the preceding wide glyphs.
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    // "中文" = two wide glyphs -> cells 0..3, space at cell 4, URL at cells 5..
    widget.importVtContent(QStringLiteral("中文 https://example.com\n").toUtf8());
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QSignalSpy hoverSpy(&widget, &TerminalWidget::linkHovered);
    QVERIFY(hoverSpy.isValid());

    QMouseEvent moveEvent = mouseMoveEventFor(widget, cellCenterForPos(widget, 10, 0));
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();
    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QStringLiteral("https://example.com"));

    QCOMPARE(widget.debugHoverLinkStartCol(), 5);
    QCOMPARE(widget.debugHoverLinkEndCol(), 24);
}

void TestTerminalWidget::testBareLinkUnderlinePixelsFollowLinkAfterWideCharacters() {
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QApplication::processEvents();

    widget.importVtContent(QStringLiteral("中文 https://example.com\n").toUtf8());
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const QImage before = renderWidgetImage(widget);

    QMouseEvent moveEvent = mouseMoveEventFor(widget, cellCenterForPos(widget, 10, 0));
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    const QImage after = renderWidgetImage(widget);
    const QRect diff = changedBounds(before, after);
    QVERIFY2(diff.isValid(), "hovering a bare link should draw an underline");

    const QFontMetrics fm(widget.terminalFont());
    const int cellWidth = fm.horizontalAdvance('M');
    const int urlStartX = 5 * cellWidth;
    const int urlEndX = 24 * cellWidth;
    QVERIFY2(diff.left() >= urlStartX - 1, "underline must start under the URL, not under the preceding wide glyphs");
    QVERIFY2(diff.right() <= urlEndX, "underline must not extend past the URL");
}

void TestTerminalWidget::testSelectionDragAcrossBareLinkSelectsText() {
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.show();
    QApplication::processEvents();
    widget.importVtContent(QByteArray("x https://example.com\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const QPoint startPos = cellCenterForPos(widget, 0, 0);
    QMouseEvent press(QEvent::MouseButtonPress, startPos, startPos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &press);

    const QPoint endPos = cellCenterForPos(widget, 21, 0);
    QMouseEvent move = mouseMoveEventFor(widget, endPos, Qt::LeftButton);
    QApplication::sendEvent(&widget, &move);

    QMouseEvent release(QEvent::MouseButtonRelease, endPos, endPos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &release);
    QApplication::processEvents();

    QVERIFY(widget.debugSelectedText().contains(QStringLiteral("https://example.com")));
}

void TestTerminalWidget::testBareLinkDetectsIpAddresses_data() {
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<int>("col");
    QTest::addColumn<QString>("expected");

    QTest::newRow("ipv4") << QByteArray("x 192.168.1.1\n") << 7 << QStringLiteral("192.168.1.1");
    QTest::newRow("ipv4-edge-octets") << QByteArray("x 10.0.0.255\n") << 5 << QStringLiteral("10.0.0.255");
    QTest::newRow("ipv4-at-line-start") << QByteArray("192.168.1.1 up\n") << 5 << QStringLiteral("192.168.1.1");
    QTest::newRow("ipv4-host-port") << QByteArray("x 192.168.1.1:8080\n") << 7 << QStringLiteral("192.168.1.1");
    QTest::newRow("ipv6-loopback") << QByteArray("x ::1\n") << 3 << QStringLiteral("::1");
    QTest::newRow("ipv6-link-local") << QByteArray("x fe80::1\n") << 5 << QStringLiteral("fe80::1");
    QTest::newRow("ipv6-full-compressed") << QByteArray("x 2001:db8::1\n") << 6 << QStringLiteral("2001:db8::1");
    QTest::newRow("ipv6-embedded-v4") << QByteArray("x ::ffff:192.168.1.1\n") << 10
                                      << QStringLiteral("::ffff:192.168.1.1");
    QTest::newRow("ipv4-trailing-dot") << QByteArray("x 192.168.1.1.\n") << 7 << QStringLiteral("192.168.1.1");
    QTest::newRow("ipv6-trailing-colon") << QByteArray("x ::1:\n") << 3 << QStringLiteral("::1");
    QTest::newRow("ipv6-trailing-dot") << QByteArray("x ::ffff:1.2.3.4.\n") << 8 << QStringLiteral("::ffff:1.2.3.4");
}

void TestTerminalWidget::testBareLinkDetectsIpAddresses() {
    QFETCH(QByteArray, content);
    QFETCH(int, col);
    QFETCH(QString, expected);

    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(content);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, col, 0)), expected);
}

void TestTerminalWidget::testBareLinkDoesNotDetectNumbersOrVersionsAsIp() {
    struct Case {
        QByteArray content;
        int col;
    };
    const Case cases[] = {
        {QByteArray("x 1.2.3\n"), 4},     // too few octets
        {QByteArray("x 256.1.1.1\n"), 4}, // octet out of range
        {QByteArray("x 8080\n"), 3},      // bare number
        {QByteArray("v1.2.3.4\n"), 4},    // preceded by a letter
        {QByteArray("x 12:34:56\n"), 4},  // looks like time, not IPv6
        {QByteArray("x 1.2.3.4.5\n"), 4}, // too many octets
    };

    for (const Case &c : cases) {
        TerminalWidget widget;
        widget.resize(640, 300);
        QVERIFY(widget.initialize());
        widget.importVtContent(c.content);
        QApplication::processEvents();
        widget.scrollViewportToOffset(0);
        QApplication::processEvents();

        QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, c.col, 0)), QString());
    }
}

void TestTerminalWidget::testBareLinkIpInsideSchemeUrlIsNotSplit() {
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("x http://192.168.1.1/\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Clicking on the IPv4 octets must return the full scheme URL, not a
    // standalone IP range carved out of the URL.
    QCOMPARE(widget.linkUriAtPosition(cellCenterForPos(widget, 10, 0)), QStringLiteral("http://192.168.1.1/"));
}

void TestTerminalWidget::testLinkUriAtPositionPrefersOsc8OverBareText() {
    TerminalWidget widget;
    widget.resize(640, 300);
    QVERIFY(widget.initialize());
    widget.importVtContent(QByteArray("\033]8;;https://osc.example\ahttps://bare.example\033]8;;\a\n"));
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    const QPoint linkPos = cellCenterForPos(widget, 8, 0);
    QCOMPARE(widget.hyperlinkUriAtPosition(linkPos), QStringLiteral("https://osc.example"));
    QCOMPARE(widget.linkUriAtPosition(linkPos), QStringLiteral("https://osc.example"));
}

void TestTerminalWidget::testHyperlinkHoverDetection() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();
    widget.setFocus();
    QApplication::processEvents();

    QSignalSpy hoverSpy(&widget, &TerminalWidget::hyperlinkHovered);

    // Write OSC 8 hyperlink sequence
    QByteArray osc8("\033]8;;https://example.com\aLink\033]8;;\a\n");
    widget.importVtContent(osc8);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Move mouse over hyperlink
    QPoint hoverPos(5, 5);
    QMouseEvent moveEvent = mouseMoveEventFor(widget, hoverPos);
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QString("https://example.com"));
}

void TestTerminalWidget::testHyperlinkCtrlClick() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    // Write OSC 8 hyperlink sequence
    QByteArray osc8("\033]8;;https://example.com\aLink\033]8;;\a\n");
    widget.importVtContent(osc8);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    QSignalSpy activateSpy(&widget, &TerminalWidget::hyperlinkActivated);

    // Simulate Ctrl+LeftButton click over hyperlink
    QPoint clickPos(5, 5);
    QMouseEvent pressEvent = mousePressEventFor(widget, clickPos, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
    QApplication::sendEvent(&widget, &pressEvent);
    QApplication::processEvents();

    QCOMPARE(activateSpy.count(), 1);
    QCOMPARE(activateSpy.first().first().toString(), QString("https://example.com"));
}

void TestTerminalWidget::testHyperlinkCursorChange() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    // Write OSC 8 hyperlink sequence
    QByteArray osc8("\033]8;;https://example.com\aLink\033]8;;\a\n");
    widget.importVtContent(osc8);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Move mouse over hyperlink
    QPoint hoverPos(5, 5);
    QMouseEvent moveEvent = mouseMoveEventFor(widget, hoverPos);
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    QCOMPARE(widget.cursor().shape(), Qt::PointingHandCursor);

    // Send leave event to reset cursor
    QEvent leaveEvent(QEvent::Leave);
    QApplication::sendEvent(&widget, &leaveEvent);
    QApplication::processEvents();

    QCOMPARE(widget.cursor().shape(), Qt::ArrowCursor);
}

void TestTerminalWidget::testHyperlinkLeaveEvent() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    QSignalSpy hoverSpy(&widget, &TerminalWidget::hyperlinkHovered);

    // Write OSC 8 hyperlink sequence
    QByteArray osc8("\033]8;;https://example.com\aLink\033]8;;\a\n");
    widget.importVtContent(osc8);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Move mouse over hyperlink
    QPoint hoverPos(5, 5);
    QMouseEvent moveEvent = mouseMoveEventFor(widget, hoverPos);
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    QVERIFY(hoverSpy.count() > 0);

    // Send leave event directly
    QEvent leaveEvent(QEvent::Leave);
    QApplication::sendEvent(&widget, &leaveEvent);
    QApplication::processEvents();

    QCOMPARE(hoverSpy.last().first().toString(), QString());
}

void TestTerminalWidget::testHyperlinkUnderlinePixels() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    // Write OSC 8 hyperlink sequence
    QByteArray osc8("\033]8;;https://example.com\aLink\033]8;;\a\n");
    QSignalSpy hoverSpy(&widget, &TerminalWidget::hyperlinkHovered);

    widget.importVtContent(osc8);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Render before hover
    QImage before = renderWidgetImage(widget);

    // Move mouse over hyperlink
    QPoint hoverPos(5, 5);
    QMouseEvent moveEvent = mouseMoveEventFor(widget, hoverPos);
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    // Verify hover signal was emitted
    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QString("https://example.com"));

    // Render after hover
    QImage after = renderWidgetImage(widget);

    // There should be pixel differences (underline drawn)
    QVERIFY(changedBounds(before, after).isValid());

    // Move mouse out
    QEvent leaveEvent(QEvent::Leave);
    QApplication::sendEvent(&widget, &leaveEvent);
    QApplication::processEvents();

    // Render after leave
    QImage afterLeave = renderWidgetImage(widget);

    // Should return to original state (no underline)
    QVERIFY(changedBounds(after, afterLeave).isValid());
}

void TestTerminalWidget::testHyperlinkHoverWithMouseTracking() {
    TerminalWidget widget;
    widget.resize(400, 300);
    QVERIFY(widget.initialize());
    widget.setMouseTracking(true);
    widget.show();
    QApplication::processEvents();

    QSignalSpy hoverSpy(&widget, &TerminalWidget::hyperlinkHovered);

    // Combine mouse tracking enable + hyperlink into one import
    // (importVtContent resets the terminal, so both must be in one call)
    QByteArray content("\033[?1002h\033]8;;https://example.com\aLink\033]8;;\a\n");
    widget.importVtContent(content);
    QApplication::processEvents();
    widget.scrollViewportToOffset(0);
    QApplication::processEvents();

    // Move mouse over hyperlink — should still trigger hover signal
    // even though mouse tracking is enabled
    QPoint hoverPos(5, 5);
    QMouseEvent moveEvent = mouseMoveEventFor(widget, hoverPos);
    QApplication::sendEvent(&widget, &moveEvent);
    QApplication::processEvents();

    QTRY_VERIFY(hoverSpy.count() > 0);
    QCOMPARE(hoverSpy.last().first().toString(), QString("https://example.com"));
}

// We need QApplication for QWidget tests
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    TestTerminalWidget tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "test_terminal_widget.moc"
