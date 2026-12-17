#include "TerminalWidget.h"

#include "PtySession.h"
#include "TerminalTrace.h"
#include "logging/Logging.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QInputMethod>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScopeGuard>
#include <QSet>
#include <QSysInfo>
#include <QUrl>
#include <QWheelEvent>

#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include <hb-ft.h>
#include <hb.h>

#include <utility>
#include FT_FREETYPE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <vector>

namespace {

constexpr int kInitialPtyCoalesceIntervalMs = 1;
constexpr int kBurstRenderIntervalMs = 8;
constexpr int kResizeCoalesceIntervalMs = 8;
constexpr int kSynchronizedOutputTimeoutMs = 1000;
constexpr int kImmediatePtyFlushBytes = 32 * 1024;
constexpr int kMaxOscScanBufferBytes = 16 * 1024;
constexpr uint32_t kMaxCellGraphemeCodepoints = 4096;
constexpr uint64_t kKittyImageStorageLimitBytes = 64 * 1024 * 1024;
constexpr size_t kKittyApcMaxBytes = 80 * 1024 * 1024;
constexpr size_t kBytesPerScrollbackLine = 20 * 1000;
constexpr size_t kMinimumScrollbackBytes = 100 * 1000 * 1000;
constexpr int kSelectionAutoScrollIntervalMs = 50;
constexpr int kScrollbackCompressionIdleMs = 250;
constexpr int kScrollbackCompressionContinuationMs = 1;
constexpr char kEmojiFontFamily[] = "Noto Color Emoji";

GhosttyResult terminalModeGet(GhosttyTerminal terminal, GhosttyMode mode, bool *value) {
    if (!value)
        return GHOSTTY_INVALID_VALUE;

    GhosttyTerminalModeConfig config = {
        .mode = mode,
        .value = false,
    };
    const GhosttyResult result = ghostty_terminal_get(terminal, GHOSTTY_TERMINAL_DATA_MODE, &config);
    if (result == GHOSTTY_SUCCESS)
        *value = config.value;
    return result;
}

GhosttyResult terminalModeSet(GhosttyTerminal terminal, GhosttyMode mode, bool value) {
    GhosttyTerminalModeConfig config = {
        .mode = mode,
        .value = value,
    };
    return ghostty_terminal_set(terminal, GHOSTTY_TERMINAL_OPT_MODE, &config);
}

QColor faintForeground(const QColor &foreground, const QColor &background) {
    return QColor((foreground.red() + background.red()) / 2, (foreground.green() + background.green()) / 2,
                  (foreground.blue() + background.blue()) / 2);
}

enum BoxDrawingEdge {
    BoxDrawNone = 0,
    BoxDrawUp = 1 << 0,
    BoxDrawRight = 1 << 1,
    BoxDrawDown = 1 << 2,
    BoxDrawLeft = 1 << 3,
};

int boxDrawingEdges(uint32_t codepoint) {
    switch (codepoint) {
        case 0x2500: // BOX DRAWINGS LIGHT HORIZONTAL
        case 0x2501: // BOX DRAWINGS HEAVY HORIZONTAL
            return BoxDrawLeft | BoxDrawRight;
        case 0x2502: // BOX DRAWINGS LIGHT VERTICAL
        case 0x2503: // BOX DRAWINGS HEAVY VERTICAL
            return BoxDrawUp | BoxDrawDown;
        case 0x250C: // BOX DRAWINGS LIGHT DOWN AND RIGHT
        case 0x250F: // BOX DRAWINGS HEAVY DOWN AND RIGHT
        case 0x256D: // BOX DRAWINGS LIGHT ARC DOWN AND RIGHT
            return BoxDrawRight | BoxDrawDown;
        case 0x2510: // BOX DRAWINGS LIGHT DOWN AND LEFT
        case 0x2513: // BOX DRAWINGS HEAVY DOWN AND LEFT
        case 0x256E: // BOX DRAWINGS LIGHT ARC DOWN AND LEFT
            return BoxDrawDown | BoxDrawLeft;
        case 0x2514: // BOX DRAWINGS LIGHT UP AND RIGHT
        case 0x2517: // BOX DRAWINGS HEAVY UP AND RIGHT
        case 0x2570: // BOX DRAWINGS LIGHT ARC UP AND RIGHT
            return BoxDrawUp | BoxDrawRight;
        case 0x2518: // BOX DRAWINGS LIGHT UP AND LEFT
        case 0x251B: // BOX DRAWINGS HEAVY UP AND LEFT
        case 0x256F: // BOX DRAWINGS LIGHT ARC UP AND LEFT
            return BoxDrawUp | BoxDrawLeft;
        case 0x251C: // BOX DRAWINGS LIGHT VERTICAL AND RIGHT
        case 0x2523: // BOX DRAWINGS HEAVY VERTICAL AND RIGHT
            return BoxDrawUp | BoxDrawRight | BoxDrawDown;
        case 0x2524: // BOX DRAWINGS LIGHT VERTICAL AND LEFT
        case 0x252B: // BOX DRAWINGS HEAVY VERTICAL AND LEFT
            return BoxDrawUp | BoxDrawDown | BoxDrawLeft;
        case 0x252C: // BOX DRAWINGS LIGHT DOWN AND HORIZONTAL
        case 0x2533: // BOX DRAWINGS HEAVY DOWN AND HORIZONTAL
            return BoxDrawRight | BoxDrawDown | BoxDrawLeft;
        case 0x2534: // BOX DRAWINGS LIGHT UP AND HORIZONTAL
        case 0x253B: // BOX DRAWINGS HEAVY UP AND HORIZONTAL
            return BoxDrawUp | BoxDrawRight | BoxDrawLeft;
        case 0x253C: // BOX DRAWINGS LIGHT VERTICAL AND HORIZONTAL
        case 0x254B: // BOX DRAWINGS HEAVY VERTICAL AND HORIZONTAL
            return BoxDrawUp | BoxDrawRight | BoxDrawDown | BoxDrawLeft;
        default:
            return BoxDrawNone;
    }
}

bool renderBoxDrawingCodepoint(QPainter &painter, const QRect &cellRect, uint32_t codepoint, const QColor &color,
                               bool bold) {
    const int edges = boxDrawingEdges(codepoint);
    if (edges == BoxDrawNone)
        return false;

    const QPen previousPen = painter.pen();
    QPen pen(color);
    pen.setWidth(bold || codepoint == 0x2501 || codepoint == 0x2503 || codepoint == 0x250F || codepoint == 0x2513
                         || codepoint == 0x2517 || codepoint == 0x251B || codepoint == 0x2523 || codepoint == 0x252B
                         || codepoint == 0x2533 || codepoint == 0x253B || codepoint == 0x254B
                     ? 2
                     : 1);
    pen.setCapStyle(Qt::SquareCap);
    painter.setPen(pen);

    const int cx = cellRect.left() + cellRect.width() / 2;
    const int cy = cellRect.top() + cellRect.height() / 2;
    if (edges & BoxDrawUp)
        painter.drawLine(cx, cellRect.top(), cx, cy);
    if (edges & BoxDrawRight)
        painter.drawLine(cx, cy, cellRect.right(), cy);
    if (edges & BoxDrawDown)
        painter.drawLine(cx, cy, cx, cellRect.bottom());
    if (edges & BoxDrawLeft)
        painter.drawLine(cellRect.left(), cy, cx, cy);

    painter.setPen(previousPen);
    return true;
}

bool decodeKittyPng(void *userdata, const GhosttyAllocator *allocator, const uint8_t *data, size_t data_len,
                    GhosttySysImage *out) {
    (void)userdata;
    if (!data || data_len == 0 || !out)
        return false;

    QImage decoded = QImage::fromData(data, static_cast<int>(data_len), "PNG");
    if (decoded.isNull())
        return false;

    QImage rgba = decoded.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull() || rgba.width() <= 0 || rgba.height() <= 0)
        return false;

    const size_t rowBytes = static_cast<size_t>(rgba.width()) * 4;
    const size_t dataLen = rowBytes * static_cast<size_t>(rgba.height());
    uint8_t *pixels = ghostty_alloc(allocator, dataLen);
    if (!pixels)
        return false;

    for (int y = 0; y < rgba.height(); ++y)
        std::memcpy(pixels + rowBytes * static_cast<size_t>(y), rgba.constScanLine(y), rowBytes);

    out->width = static_cast<uint32_t>(rgba.width());
    out->height = static_cast<uint32_t>(rgba.height());
    out->data = pixels;
    out->data_len = dataLen;
    return true;
}

void ensureGhosttySysCallbacks() {
    static std::once_flag once;
    std::call_once(once, []() {
        const GhosttyResult result =
            ghostty_sys_set(GHOSTTY_SYS_OPT_DECODE_PNG, reinterpret_cast<const void *>(decodeKittyPng));
        if (result != GHOSTTY_SUCCESS)
            qCWarning(terminalLog) << "Failed to install Ghostty PNG decoder callback" << result;
    });
}

void appendCodepoint(QString &text, uint32_t codepoint) {
    if (codepoint <= 0xFFFF) {
        // Surrogate range (0xD800-0xDFFF) is not a valid Unicode scalar value.
        if (codepoint >= 0xD800 && codepoint <= 0xDFFF) {
            text.append(QChar::ReplacementCharacter);
            return;
        }
        text.append(QChar(static_cast<ushort>(codepoint)));
        return;
    }

    if (codepoint <= 0x10FFFF) {
        text.append(QChar::fromUcs4(codepoint));
        return;
    }

    text.append(QChar::ReplacementCharacter);
}

bool isSingleNonAsciiCodepoint(QStringView text) {
    if (text.size() == 1)
        return !text.front().isSurrogate() && text.front().unicode() > 0x7F;

    return text.size() == 2 && text.at(0).isHighSurrogate() && text.at(1).isLowSurrogate();
}

bool isBlockElementCodepoint(QStringView text) {
    if (text.size() != 1)
        return false;

    const ushort codepoint = text.front().unicode();
    return codepoint >= 0x2580 && codepoint <= 0x259F;
}

bool isBraillePatternCodepoint(QStringView text) {
    if (text.size() != 1)
        return false;

    const ushort codepoint = text.front().unicode();
    return codepoint >= 0x2800 && codepoint <= 0x28FF;
}

// Mirrors Ghostty's renderer notion of "symbol-like" codepoints: private use
// areas plus a few symbol blocks whose glyphs fallback fonts often draw wider
// than one cell even though they occupy a single terminal column.
bool isSymbolCodepoint(uint32_t codepoint) {
    return (codepoint >= 0xE000 && codepoint <= 0xF8FF) || (codepoint >= 0xF0000 && codepoint <= 0xFFFFD)
           || (codepoint >= 0x100000 && codepoint <= 0x10FFFD) || (codepoint >= 0x2190 && codepoint <= 0x21FF)
           || (codepoint >= 0x2460 && codepoint <= 0x24FF) || (codepoint >= 0x2600 && codepoint <= 0x27BF)
           || (codepoint >= 0x1F100 && codepoint <= 0x1F1FF) || (codepoint >= 0x1F300 && codepoint <= 0x1F64F)
           || (codepoint >= 0x1F680 && codepoint <= 0x1F6FF);
}

bool isGraphicsElementCodepoint(uint32_t codepoint) {
    return (codepoint >= 0x2500 && codepoint <= 0x259F) || (codepoint >= 0x1FB00 && codepoint <= 0x1FBFF)
           || (codepoint >= 0x1CC00 && codepoint <= 0x1CEBF) || (codepoint >= 0xE0B0 && codepoint <= 0xE0D7);
}

// Ghostty's constraintWidth(): a narrow symbol may use two cells when the
// following cell is blank and the previous cell is not another symbol, so that
// glyphs such as U+2460 keep a legible size instead of being squeezed into one
// cell.
int symbolGlyphCellSpan(const QVector<uint32_t> &rowCodepoints, int col) {
    if (col < 0 || col >= rowCodepoints.size() || !isSymbolCodepoint(rowCodepoints.at(col)))
        return 0;
    if (col + 1 >= rowCodepoints.size())
        return 1;
    if (col > 0) {
        const uint32_t previous = rowCodepoints.at(col - 1);
        if (isSymbolCodepoint(previous) && !isGraphicsElementCodepoint(previous))
            return 1;
    }
    const uint32_t next = rowCodepoints.at(col + 1);
    return next == 0 || next == 0x20 || next == 0x2002 ? 2 : 1;
}

bool isEmojiCodepoint(uint32_t codepoint) {
    return (codepoint >= 0x1F000 && codepoint <= 0x1FAFF) || (codepoint >= 0x2600 && codepoint <= 0x27BF);
}

bool isEmojiPresentationBaseCodepoint(uint32_t codepoint) {
    return isEmojiCodepoint(codepoint) || codepoint == 0x00A9 || codepoint == 0x00AE || codepoint == 0x203C
           || codepoint == 0x2049 || codepoint == 0x2122 || codepoint == 0x2139
           || (codepoint >= 0x2194 && codepoint <= 0x21AA) || (codepoint >= 0x231A && codepoint <= 0x23FF)
           || codepoint == 0x24C2 || (codepoint >= 0x25AA && codepoint <= 0x25AB) || codepoint == 0x25B6
           || codepoint == 0x25C0 || (codepoint >= 0x25FB && codepoint <= 0x25FE)
           || (codepoint >= 0x2934 && codepoint <= 0x2935) || codepoint == 0x3030 || codepoint == 0x303D
           || codepoint == 0x3297 || codepoint == 0x3299;
}

bool isEmojiKeycapBaseCodepoint(uint32_t codepoint) {
    return codepoint == 0x23 || codepoint == 0x2A || (codepoint >= 0x30 && codepoint <= 0x39);
}

bool isEmojiVariationSelector(uint32_t codepoint) {
    return codepoint == 0xFE0E || codepoint == 0xFE0F;
}

bool isEmojiSequenceCodepoint(uint32_t codepoint) {
    return isEmojiPresentationBaseCodepoint(codepoint) || isEmojiKeycapBaseCodepoint(codepoint) || codepoint == 0x200D
           || codepoint == 0x20E3 || isEmojiVariationSelector(codepoint)
           || (codepoint >= 0x1F3FB && codepoint <= 0x1F3FF);
}

bool isRegionalIndicatorCodepoint(uint32_t codepoint) {
    return codepoint >= 0x1F1E6 && codepoint <= 0x1F1FF;
}

std::optional<QVector<uint>> emojiCodepoints(QStringView text) {
    QVector<uint> codepoints = text.toString().toUcs4();
    bool hasEmoji = false;
    bool hasKeycapBase = false;
    bool hasKeycapCombiningMark = false;
    for (uint codepoint : codepoints) {
        if (!isEmojiSequenceCodepoint(codepoint))
            return std::nullopt;
        if (isEmojiPresentationBaseCodepoint(codepoint))
            hasEmoji = true;
        if (isEmojiKeycapBaseCodepoint(codepoint))
            hasKeycapBase = true;
        if (codepoint == 0x20E3)
            hasKeycapCombiningMark = true;
    }
    if (hasKeycapBase && hasKeycapCombiningMark)
        hasEmoji = true;
    if (!hasEmoji)
        return std::nullopt;
    return codepoints;
}

std::optional<uint32_t> firstEmojiCodepoint(QStringView text) {
    const std::optional<QVector<uint>> codepoints = emojiCodepoints(text);
    if (!codepoints)
        return std::nullopt;

    for (uint codepoint : *codepoints) {
        if (isEmojiVariationSelector(codepoint))
            continue;
        if (!isEmojiPresentationBaseCodepoint(codepoint) && !isEmojiKeycapBaseCodepoint(codepoint))
            continue;
        return codepoint;
    }
    return std::nullopt;
}

std::optional<uint32_t> singleEmojiCodepoint(QStringView text) {
    const std::optional<QVector<uint>> codepoints = emojiCodepoints(text);
    if (!codepoints)
        return std::nullopt;

    std::optional<uint32_t> emoji;
    for (uint codepoint : *codepoints) {
        if (isEmojiVariationSelector(codepoint))
            continue;
        if (!isEmojiPresentationBaseCodepoint(codepoint) && !isEmojiKeycapBaseCodepoint(codepoint))
            return std::nullopt;
        if (emoji)
            return std::nullopt;
        emoji = codepoint;
    }
    return emoji;
}

bool isRegionalIndicatorText(QStringView text) {
    const QVector<uint> codepoints = text.toString().toUcs4();
    return codepoints.size() == 1 && isRegionalIndicatorCodepoint(codepoints.first());
}

bool isEmojiClusterCodepoint(uint32_t codepoint) {
    return isEmojiSequenceCodepoint(codepoint) || isRegionalIndicatorCodepoint(codepoint);
}

QVector<uint> codepointsForText(QStringView text) {
    return text.toString().toUcs4();
}

std::optional<uint> emojiVariationSelectorPlaceholderCodepoint(QStringView text) {
    const QVector<uint> codepoints = codepointsForText(text);
    if (codepoints.size() == 1 && isEmojiVariationSelector(codepoints.first()))
        return codepoints.first();

    // Ghostty may expose an otherwise invisible variation selector as this
    // diagnostic placeholder. Treat it as part of the emoji cluster so the
    // fallback overlay consumes it instead of painting the literal marker.
    const QString lower = text.toString().toLower();
    if (lower == QStringLiteral("<fe0e>"))
        return 0xFE0E;
    if (lower == QStringLiteral("<fe0f>"))
        return 0xFE0F;
    return std::nullopt;
}

QVector<uint> emojiOverlayCodepoints(QStringView text) {
    if (const std::optional<uint> variationSelector = emojiVariationSelectorPlaceholderCodepoint(text))
        return {*variationSelector};
    return codepointsForText(text);
}

QString emojiOverlayText(QStringView text) {
    if (const std::optional<uint> variationSelector = emojiVariationSelectorPlaceholderCodepoint(text)) {
        QString result;
        appendCodepoint(result, *variationSelector);
        return result;
    }
    return text.toString();
}

bool allEmojiClusterCodepoints(const QVector<uint> &codepoints) {
    if (codepoints.isEmpty())
        return false;
    return std::all_of(codepoints.cbegin(), codepoints.cend(), isEmojiClusterCodepoint);
}

bool hasEmojiBaseCodepoint(const QVector<uint> &codepoints) {
    return std::any_of(codepoints.cbegin(), codepoints.cend(), [](uint codepoint) {
        return isEmojiPresentationBaseCodepoint(codepoint) || isEmojiKeycapBaseCodepoint(codepoint)
               || isRegionalIndicatorCodepoint(codepoint);
    });
}

bool hasEmojiJoinerCodepoint(const QVector<uint> &codepoints) {
    return std::any_of(codepoints.cbegin(), codepoints.cend(), [](uint codepoint) {
        return codepoint == 0x200D || codepoint == 0x20E3 || isEmojiVariationSelector(codepoint)
               || (codepoint >= 0x1F3FB && codepoint <= 0x1F3FF);
    });
}

bool endsWithZwJ(const QVector<uint> &codepoints) {
    return !codepoints.isEmpty() && codepoints.last() == 0x200D;
}

bool startsWithEmojiJoiner(const QVector<uint> &codepoints) {
    if (codepoints.isEmpty())
        return false;
    const uint codepoint = codepoints.first();
    return codepoint == 0x200D || codepoint == 0x20E3 || isEmojiVariationSelector(codepoint)
           || (codepoint >= 0x1F3FB && codepoint <= 0x1F3FF);
}

int fallbackEmojiCellSpan(bool isWideHead) {
    return isWideHead ? 2 : 1;
}

bool isWarningSignEmoji(const QVector<uint> &codepoints) {
    return std::find(codepoints.cbegin(), codepoints.cend(), 0x26A0) != codepoints.cend();
}

QByteArray emojiFontPath() {
    static const QByteArray path = []() {
        if (!FcInit())
            return QByteArray();

        const QList<QByteArray> families = {QByteArray(kEmojiFontFamily), QByteArrayLiteral("Twemoji"),
                                            QByteArrayLiteral("EmojiOne Color"), QByteArrayLiteral("Noto Emoji"),
                                            QByteArrayLiteral("emoji")};
        for (const QByteArray &family : families) {
            FcPattern *pattern = FcNameParse(reinterpret_cast<const FcChar8 *>(family.constData()));
            if (!pattern)
                continue;

            FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
            FcDefaultSubstitute(pattern);

            FcResult result = FcResultNoMatch;
            FcPattern *match = FcFontMatch(nullptr, pattern, &result);
            FcPatternDestroy(pattern);
            if (!match)
                continue;

            FcChar8 *file = nullptr;
            QByteArray fontPath;
            if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file)
                fontPath = QByteArray(reinterpret_cast<const char *>(file));
            FcPatternDestroy(match);
            if (!fontPath.isEmpty())
                return fontPath;
        }
        return QByteArray();
    }();
    return path;
}

bool imageHasColorPixels(const QImage &image);

class EmojiFreeTypeRenderer {
public:
    static EmojiFreeTypeRenderer &instance() {
        static EmojiFreeTypeRenderer renderer;
        return renderer;
    }

    QImage render(const QVector<uint> &codepoints, int targetHeight) {
        if (!m_face || targetHeight <= 0)
            return {};

        if (!selectSize(targetHeight))
            return {};

        hb_font_t *font = hb_ft_font_create_referenced(m_face);
        hb_buffer_t *buffer = hb_buffer_create();
        hb_buffer_add_utf32(buffer, codepoints.constData(), codepoints.size(), 0, codepoints.size());
        hb_buffer_guess_segment_properties(buffer);
        hb_shape(font, buffer, nullptr, 0);

        unsigned glyphCount = 0;
        hb_glyph_info_t *glyphInfo = hb_buffer_get_glyph_infos(buffer, &glyphCount);
        if (glyphCount == 0 || !glyphInfo) {
            hb_buffer_destroy(buffer);
            hb_font_destroy(font);
            return {};
        }

        QVector<QImage> glyphImages;
        glyphImages.reserve(static_cast<qsizetype>(glyphCount));
        bool missingGlyph = false;
        for (unsigned i = 0; i < glyphCount; ++i) {
            QImage glyphImage = renderGlyph(glyphInfo[i].codepoint);
            if (glyphImage.isNull()) {
                missingGlyph = true;
                break;
            }
            glyphImages.append(glyphImage);
        }

        hb_buffer_destroy(buffer);
        hb_font_destroy(font);

        if (missingGlyph || glyphImages.isEmpty()) {
            const QImage componentImage = renderComponentEmoji(codepoints);
            if (!componentImage.isNull())
                return componentImage;
            return {};
        }
        QImage image = composeGlyphImages(glyphImages);
        if (!imageHasColorPixels(image) && codepoints.size() > 1) {
            const QImage componentImage = renderComponentEmoji(codepoints);
            if (!componentImage.isNull())
                image = componentImage;
        }
        return image;
    }

private:
    static QImage composeGlyphImages(const QVector<QImage> &glyphImages) {
        if (glyphImages.isEmpty())
            return {};
        if (glyphImages.size() == 1)
            return glyphImages.first();

        int width = 0;
        int height = 0;
        for (const QImage &glyphImage : glyphImages) {
            width += glyphImage.width();
            height = qMax(height, glyphImage.height());
        }

        QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        int x = 0;
        for (const QImage &glyphImage : glyphImages) {
            painter.drawImage(x, (height - glyphImage.height()) / 2, glyphImage);
            x += glyphImage.width();
        }
        painter.end();
        return image;
    }

    QImage renderComponentEmoji(const QVector<uint> &codepoints) {
        QVector<QImage> glyphImages;
        for (uint codepoint : codepoints) {
            if (!isEmojiPresentationBaseCodepoint(codepoint) && !isEmojiKeycapBaseCodepoint(codepoint)
                && !isRegionalIndicatorCodepoint(codepoint)) {
                continue;
            }

            const QImage glyphImage = renderGlyph(FT_Get_Char_Index(m_face, codepoint));
            if (!glyphImage.isNull() && imageHasColorPixels(glyphImage))
                glyphImages.append(glyphImage);
        }
        return composeGlyphImages(glyphImages);
    }

    QImage renderGlyph(FT_UInt glyphIndex) {
        if (glyphIndex == 0 || FT_Load_Glyph(m_face, glyphIndex, FT_LOAD_COLOR | FT_LOAD_RENDER) != 0)
            return {};
        const FT_Bitmap &bitmap = m_face->glyph->bitmap;
        if (bitmap.width == 0 || bitmap.rows == 0 || !bitmap.buffer)
            return {};

        QImage image(static_cast<int>(bitmap.width), static_cast<int>(bitmap.rows), QImage::Format_ARGB32);
        image.fill(Qt::transparent);

        if (bitmap.pixel_mode == FT_PIXEL_MODE_BGRA) {
            for (uint y = 0; y < bitmap.rows; ++y) {
                const uchar *src = bitmap.buffer + y * bitmap.pitch;
                std::memcpy(image.scanLine(static_cast<int>(y)), src, static_cast<size_t>(bitmap.width) * 4);
            }
            return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }

        if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
            for (uint y = 0; y < bitmap.rows; ++y) {
                const uchar *src = bitmap.buffer + y * bitmap.pitch;
                auto *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
                for (uint x = 0; x < bitmap.width; ++x)
                    dst[x] = qRgba(255, 255, 255, src[x]);
            }
            return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }

        return {};
    }

    EmojiFreeTypeRenderer() {
        if (FT_Init_FreeType(&m_library) != 0)
            return;

        const QByteArray path = emojiFontPath();
        if (path.isEmpty() || FT_New_Face(m_library, path.constData(), 0, &m_face) != 0)
            m_face = nullptr;
    }

    ~EmojiFreeTypeRenderer() {
        if (m_face)
            FT_Done_Face(m_face);
        if (m_library)
            FT_Done_FreeType(m_library);
    }

    bool selectSize(int targetHeight) {
        if (!m_face)
            return false;

        if (m_face->num_fixed_sizes > 0) {
            int bestIndex = 0;
            int bestDistance = std::numeric_limits<int>::max();
            for (int i = 0; i < m_face->num_fixed_sizes; ++i) {
                const int distance = std::abs((m_face->available_sizes[i].y_ppem / 64) - targetHeight);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestIndex = i;
                }
            }
            return FT_Select_Size(m_face, bestIndex) == 0;
        }

        return FT_Set_Pixel_Sizes(m_face, 0, static_cast<FT_UInt>(targetHeight)) == 0;
    }

    FT_Library m_library = nullptr;
    FT_Face m_face = nullptr;
};

bool imageHasColorPixels(const QImage &image) {
    const QImage argbImage =
        image.format() == QImage::Format_ARGB32 ? image : image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < argbImage.height(); ++y) {
        const auto *scanLine = reinterpret_cast<const QRgb *>(argbImage.constScanLine(y));
        for (int x = 0; x < argbImage.width(); ++x) {
            const QRgb pixel = scanLine[x];
            const int red = qRed(pixel);
            const int green = qGreen(pixel);
            const int blue = qBlue(pixel);
            const int maxChannel = std::max(red, std::max(green, blue));
            const int minChannel = std::min(red, std::min(green, blue));
            if (qAlpha(pixel) > 20 && maxChannel - minChannel > 20) {
                return true;
            }
        }
    }
    return false;
}

bool qtCanRenderColorEmoji(const QFont &terminalFont) {
    QImage image(QSize(64, 64), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    QFont font(terminalFont);
    font.setPixelSize(48);
    painter.setFont(font);
    painter.drawText(image.rect(), Qt::AlignCenter, QStringLiteral("🙂🇨🇳1️⃣"));
    painter.end();

    return imageHasColorPixels(image);
}

QString textFromRenderCellGraphemes(GhosttyRenderStateRowCells cells, uint32_t graphemeLen) {
    if (graphemeLen == 0)
        return {};

    if (graphemeLen > kMaxCellGraphemeCodepoints)
        return QString(QChar::ReplacementCharacter);

    std::array<uint32_t, 8> stackCodepoints = {};
    std::vector<uint32_t> heapCodepoints;
    uint32_t *codepoints = stackCodepoints.data();
    if (graphemeLen > stackCodepoints.size()) {
        heapCodepoints.resize(graphemeLen);
        codepoints = heapCodepoints.data();
    }

    GhosttyCodepointBuffer buffer = {codepoints, static_cast<size_t>(graphemeLen), 0};
    if (ghostty_render_state_row_cells_get(cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_BUF, &buffer)
        != GHOSTTY_SUCCESS) {
        return {};
    }

    QString text;
    text.reserve(static_cast<int>(buffer.len));
    for (size_t i = 0; i < buffer.len && i < static_cast<size_t>(graphemeLen); ++i)
        appendCodepoint(text, codepoints[i]);
    return text;
}

void logGhosttyFailure(const char *operation, GhosttyResult result) {
    if (result != GHOSTTY_SUCCESS)
        qCWarning(terminalLog) << operation << "failed with Ghostty result" << result;
}

QString decodeVscodeOsc633Value(const QByteArray &encoded) {
    QString decoded;
    decoded.reserve(encoded.size());

    for (int i = 0; i < encoded.size(); ++i) {
        const char ch = encoded.at(i);
        if (ch != '\\') {
            decoded.append(QChar::fromLatin1(ch));
            continue;
        }

        if (i + 1 >= encoded.size()) {
            decoded.append(QChar::fromLatin1(ch));
            continue;
        }

        const char next = encoded.at(i + 1);
        if (next == '\\') {
            decoded.append(QChar::fromLatin1('\\'));
            ++i;
            continue;
        }

        if (next == 'x' && i + 3 < encoded.size()) {
            bool ok = false;
            const int code = encoded.mid(i + 2, 2).toInt(&ok, 16);
            if (ok) {
                decoded.append(QChar(static_cast<ushort>(code)));
                i += 3;
                continue;
            }
        }

        decoded.append(QChar::fromLatin1(ch));
    }

    return decoded;
}

QString commandFromVscodeOsc633(const QByteArray &payload) {
    static constexpr QByteArrayView kPrefix("633;E;");
    if (!payload.startsWith(kPrefix))
        return {};

    const QByteArray parameters = payload.mid(kPrefix.size());
    const int nonceSeparator = parameters.indexOf(';');
    const QByteArray encodedCommand = nonceSeparator < 0 ? parameters : parameters.left(nonceSeparator);
    return decodeVscodeOsc633Value(encodedCommand).trimmed();
}

QString commandFromWezTermUserVar(const QByteArray &payload) {
    static constexpr QByteArrayView kPrefix("1337;SetUserVar=WEZTERM_PROG=");
    if (!payload.startsWith(kPrefix))
        return {};

    return QString::fromUtf8(QByteArray::fromBase64(payload.mid(kPrefix.size()))).trimmed();
}

QString commandFromFinalTermOsc133(const QByteArray &payload) {
    if (!payload.startsWith("133;"))
        return {};

    const QList<QByteArray> parameters = payload.split(';');
    for (const QByteArray &parameter : parameters) {
        static constexpr QByteArrayView kPrefix("cmdline_url=");
        if (!parameter.startsWith(kPrefix))
            continue;

        const QByteArray encodedCommand = parameter.mid(kPrefix.size());
        const QUrl url(QString::fromUtf8(encodedCommand));
        if (url.isValid() && !url.scheme().isEmpty()) {
            const QString decodedUrl = url.toString(QUrl::FullyDecoded);
            return decodedUrl.isEmpty() ? QUrl::fromPercentEncoding(encodedCommand).trimmed() : decodedUrl.trimmed();
        }

        return QUrl::fromPercentEncoding(encodedCommand).trimmed();
    }

    return {};
}

std::optional<QString> commandFromQtGhosttyShellCommand(const QByteArray &payload) {
    static constexpr QByteArrayView kPrefix("777;ShellCommand=");
    if (!payload.startsWith(kPrefix))
        return std::nullopt;

    return QString::fromUtf8(QByteArray::fromBase64(payload.mid(kPrefix.size()))).trimmed();
}

bool isQtGhosttyPromptBoundary(const QByteArray &payload) {
    // The shell integration clears the command right before each prompt.
    return payload == QByteArrayView("777;ShellCommand=");
}

// Program status text is untrusted. Drop invisible formatting characters,
// such as bidi overrides, so it cannot disguise itself outside the terminal.
QString programStatusText(const GhosttyString &text) {
    if (!text.ptr || text.len == 0 || text.len > static_cast<size_t>(std::numeric_limits<int>::max()))
        return {};

    QString result = QString::fromUtf8(reinterpret_cast<const char *>(text.ptr), static_cast<int>(text.len));
    result.removeIf([](QChar ch) { return ch.category() == QChar::Other_Format; });
    return result;
}

std::optional<int> commandResultFromQtGhosttyShellCommandResult(const QByteArray &payload) {
    static constexpr QByteArrayView kPrefix("777;ShellCommandResult=");
    if (!payload.startsWith(kPrefix))
        return std::nullopt;

    const QByteArray value = payload.mid(kPrefix.size());
    bool ok = false;
    const int exitCode = value.toInt(&ok);
    if (!ok)
        return std::nullopt;
    return exitCode;
}

bool containsLocalFileUrl(const QMimeData *mimeData) {
    if (!mimeData || !mimeData->hasUrls())
        return false;

    const QList<QUrl> urls = mimeData->urls();
    return std::any_of(urls.cbegin(), urls.cend(), [](const QUrl &url) { return url.isLocalFile(); });
}

QString shellQuotePath(const QString &path) {
    QString quoted = path;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

QStringList localFilePathsForDrop(const QMimeData *mimeData) {
    QStringList paths;
    if (!mimeData || !mimeData->hasUrls())
        return paths;

    const QList<QUrl> urls = mimeData->urls();
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths.append(shellQuotePath(url.toLocalFile()));
    }
    return paths;
}

bool isAcceptedBareLinkScheme(QStringView scheme) {
    return scheme == QStringLiteral("http") || scheme == QStringLiteral("https") || scheme == QStringLiteral("ssh")
           || scheme == QStringLiteral("mailto") || scheme == QStringLiteral("file");
}

bool isSchemeChar(QChar ch) {
    return ch.isLetter();
}

bool isBareLinkTerminator(QChar ch) {
    return ch.isSpace() || ch == QChar::ReplacementCharacter || ch.isNull();
}

bool hasBalancedClosingDelimiter(QStringView text, QChar open, QChar close) {
    int depth = 0;
    for (QChar ch : text) {
        if (ch == open)
            ++depth;
        else if (ch == close)
            --depth;
    }
    return depth >= 0;
}

int trimmedBareLinkEnd(QStringView text, int start, int end) {
    while (end > start) {
        const QChar ch = text.at(end - 1);
        if (ch == QLatin1Char(')')) {
            if (hasBalancedClosingDelimiter(text.mid(start, end - start), QLatin1Char('('), QLatin1Char(')')))
                break;
        } else if (ch == QLatin1Char(']')) {
            if (hasBalancedClosingDelimiter(text.mid(start, end - start), QLatin1Char('['), QLatin1Char(']')))
                break;
        } else if (ch == QLatin1Char('}')) {
            if (hasBalancedClosingDelimiter(text.mid(start, end - start), QLatin1Char('{'), QLatin1Char('}')))
                break;
        } else if (ch != QLatin1Char('.') && ch != QLatin1Char(',') && ch != QLatin1Char(';') && ch != QLatin1Char(':')
                   && ch != QLatin1Char('!') && ch != QLatin1Char('?') && ch != QLatin1Char('>')
                   && ch != QLatin1Char('"') && ch != QLatin1Char('\'') && ch != QLatin1Char('`')) {
            break;
        }
        --end;
    }
    return end;
}

bool bareLinkHasRequiredPayload(QStringView uri, QStringView scheme) {
    if (scheme == QStringLiteral("mailto")) {
        const int at = uri.indexOf(QLatin1Char('@'));
        return at > QStringLiteral("mailto:").size() && at < uri.size() - 1;
    }

    const QStringView payload = uri.mid(scheme.size() + 3);
    if (payload.isEmpty())
        return false;

    if (scheme == QStringLiteral("file")) {
        if (uri.startsWith(QStringLiteral("file:///")))
            return uri.size() > QStringLiteral("file:///").size();
        return !payload.startsWith(QLatin1Char('/'));
    }

    const int hostEndSlash = payload.indexOf(QLatin1Char('/'));
    const int hostEndQuestion = payload.indexOf(QLatin1Char('?'));
    const int hostEndHash = payload.indexOf(QLatin1Char('#'));
    int hostEnd = payload.size();
    for (int candidate : {hostEndSlash, hostEndQuestion, hostEndHash}) {
        if (candidate >= 0)
            hostEnd = qMin(hostEnd, candidate);
    }
    return hostEnd > 0;
}

bool isIPv4Octet(QStringView octet) {
    if (octet.isEmpty() || octet.size() > 3)
        return false;
    if (octet.size() > 1 && octet.at(0).toLatin1() == '0')
        return false;
    int val = 0;
    for (QChar c : octet) {
        const auto ch = c.toLatin1();
        if (ch < '0' || ch > '9')
            return false;
        val = val * 10 + (ch - '0');
    }
    return val <= 255;
}

bool isValidIPv4(QStringView s) {
    int octets = 0;
    int segStart = 0;
    for (int i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s.at(i) == QLatin1Char('.')) {
            if (!isIPv4Octet(s.mid(segStart, i - segStart)))
                return false;
            ++octets;
            segStart = i + 1;
        }
    }
    return octets == 4;
}

bool isIPv6HexGroup(QStringView g) {
    if (g.isEmpty() || g.size() > 4)
        return false;
    for (QChar c : g) {
        const auto ch = c.toLatin1();
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
            return false;
    }
    return true;
}

bool isValidIPv6(QStringView s) {
    if (s.isEmpty())
        return false;

    bool hasColon = false;
    for (QChar c : s) {
        if (c == QLatin1Char(':')) {
            hasColon = true;
            break;
        }
    }
    if (!hasColon)
        return false;

    // "::" may appear at most once; "::::" / ":::" are rejected below.
    int doubleColon = -1;
    for (int i = 0; i + 1 < s.size(); ++i) {
        if (s.at(i) == QLatin1Char(':') && s.at(i + 1) == QLatin1Char(':')) {
            if (doubleColon != -1)
                return false;
            doubleColon = i;
        }
    }

    QVector<QStringView> groups;
    int segStart = 0;
    for (int i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s.at(i) == QLatin1Char(':')) {
            groups.append(s.mid(segStart, i - segStart));
            segStart = i + 1;
        }
    }

    int groupCount = 0;
    bool sawEmpty = false;
    for (int i = 0; i < groups.size(); ++i) {
        const QStringView g = groups[i];
        if (g.isEmpty()) {
            sawEmpty = true;
            continue;
        }
        // A dotted-quad suffix is allowed only as the final group and counts
        // as two groups (an embedded IPv4 address).
        if (g.contains(QLatin1Char('.'))) {
            if (i != groups.size() - 1)
                return false;
            if (!isValidIPv4(g))
                return false;
            groupCount += 2;
        } else {
            if (!isIPv6HexGroup(g))
                return false;
            ++groupCount;
        }
    }

    if (doubleColon != -1) {
        // Empty groups must form one contiguous run (the '::' elision). A
        // stray single colon at an edge (e.g. "::1:") produces a second,
        // disjoint empty group and is not a valid address.
        int firstEmpty = -1;
        int lastEmpty = -1;
        int emptyCount = 0;
        for (int i = 0; i < groups.size(); ++i) {
            if (groups[i].isEmpty()) {
                if (firstEmpty == -1)
                    firstEmpty = i;
                lastEmpty = i;
                ++emptyCount;
            }
        }
        if (emptyCount > 0 && (lastEmpty - firstEmpty + 1) != emptyCount)
            return false;
        return groupCount <= 7;
    }
    if (sawEmpty)
        return false;
    return groupCount == 8;
}

std::optional<QString> shellCommandFromOscPayload(const QByteArray &payload) {
    const std::optional<QString> qtGhosttyCommand = commandFromQtGhosttyShellCommand(payload);
    if (qtGhosttyCommand.has_value())
        return qtGhosttyCommand;

    const QString vscodeCommand = commandFromVscodeOsc633(payload);
    if (!vscodeCommand.isEmpty())
        return vscodeCommand;

    const QString wezTermCommand = commandFromWezTermUserVar(payload);
    if (!wezTermCommand.isEmpty())
        return wezTermCommand;

    const QString finalTermCommand = commandFromFinalTermOsc133(payload);
    if (!finalTermCommand.isEmpty())
        return finalTermCommand;

    return std::nullopt;
}

bool isCursorOnlyPtyData(const QByteArray &data) {
    for (int i = 0; i < data.size();) {
        const unsigned char ch = static_cast<unsigned char>(data.at(i));
        if (ch == '\r' || ch == '\b') {
            ++i;
            continue;
        }

        if (ch != 0x1B || i + 1 >= data.size() || data.at(i + 1) != '[')
            return false;

        i += 2;
        while (i < data.size()) {
            const unsigned char param = static_cast<unsigned char>(data.at(i));
            if ((param >= '0' && param <= '9') || param == ';' || param == '?' || param == ' ') {
                ++i;
                continue;
            }
            break;
        }

        if (i >= data.size())
            return false;

        const char final = data.at(i++);
        switch (final) {
            case 'A':
            case 'B':
            case 'C':
            case 'D':
            case 'G':
            case 'H':
            case 'f':
                break;
            default:
                return false;
        }
    }

    return !data.isEmpty();
}

} // namespace

// ---------------------------------------------------------------------------
// Effect callbacks (C-linkage friends of TerminalWidget)
// ---------------------------------------------------------------------------

void effectWritePty(GhosttyTerminal terminal, void *userdata, const uint8_t *data, size_t len) {
    (void)terminal;
    auto *widget = static_cast<TerminalWidget *>(userdata);
    if (widget->m_ptySession && len > 0) {
        if (!data || len > 24 * 1024 * 1024)
            return;
        const QByteArray bytes(reinterpret_cast<const char *>(data), static_cast<qsizetype>(len));
        if (widget->m_capturedPtyOutput) {
            if (widget->m_capturedPtyOutput->size() + bytes.size() <= 24 * 1024 * 1024)
                widget->m_capturedPtyOutput->append(bytes);
        } else {
            widget->m_ptySession->enqueueWriteAll(bytes);
        }
    }
}

namespace {
bool validMime(const QByteArray &mime);
}

static GhosttyClipboardWriteResult clipboardWriteResult(GhosttyTerminal terminal, void *userdata,
                                                        const GhosttyClipboardWrite *write) {
    (void)terminal;
    if (!userdata || !write)
        return GHOSTTY_CLIPBOARD_WRITE_RESULT_INVALID_DATA;

    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return GHOSTTY_CLIPBOARD_WRITE_RESULT_IO_ERROR;

    QClipboard::Mode mode = QClipboard::Clipboard;
    switch (write->location) {
        case GHOSTTY_CLIPBOARD_LOCATION_STANDARD:
            break;
        case GHOSTTY_CLIPBOARD_LOCATION_SELECTION:
        case GHOSTTY_CLIPBOARD_LOCATION_PRIMARY:
            if (!clipboard->supportsSelection())
                return GHOSTTY_CLIPBOARD_WRITE_RESULT_UNSUPPORTED;
            mode = QClipboard::Selection;
            break;
        default:
            return GHOSTTY_CLIPBOARD_WRITE_RESULT_UNSUPPORTED;
    }

    if (write->contents_len == 0) {
        clipboard->clear(mode);
        return GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS;
    }
    if (!write->contents || write->contents_len > 128)
        return GHOSTTY_CLIPBOARD_WRITE_RESULT_INVALID_DATA;

    size_t total = 0;
    auto *mimeData = new QMimeData;
    for (size_t i = 0; i < write->contents_len; ++i) {
        const GhosttyClipboardContent &content = write->contents[i];
        if (content.data.len > 64 * 1024 * 1024 - total || content.mime.len > 256 || !content.mime.ptr
            || content.mime.len == 0 || content.mime.len > static_cast<size_t>(std::numeric_limits<qsizetype>::max())
            || (!content.data.ptr && content.data.len > 0)
            || content.data.len > static_cast<size_t>(std::numeric_limits<qsizetype>::max())) {
            delete mimeData;
            return GHOSTTY_CLIPBOARD_WRITE_RESULT_INVALID_DATA;
        }

        total += content.data.len;
        const QByteArray mimeBytes(reinterpret_cast<const char *>(content.mime.ptr),
                                   static_cast<qsizetype>(content.mime.len));
        if (!validMime(mimeBytes)) {
            delete mimeData;
            return GHOSTTY_CLIPBOARD_WRITE_RESULT_INVALID_DATA;
        }

        const QByteArray data(reinterpret_cast<const char *>(content.data.ptr),
                              static_cast<qsizetype>(content.data.len));
        mimeData->setData(QString::fromLatin1(mimeBytes), data);
    }

    clipboard->setMimeData(mimeData, mode);
    return GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS;
}

void effectClipboardWrite(GhosttyTerminal terminal, void *userdata, const GhosttyClipboardWrite *write) {
    if (!write || !write->reply)
        return;
    auto *widget = static_cast<TerminalWidget *>(userdata);
    const bool previousConsent = widget && widget->m_clipboardConsent;
    if (widget)
        widget->m_clipboardConsent = true;
    auto callbackGate = qScopeGuard([&] {
        if (widget)
            widget->m_clipboardConsent = previousConsent;
    });
    GhosttyClipboardWriteReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardWriteReply);
    reply.result = clipboardWriteResult(terminal, userdata, write);
    write->reply(write, &reply);
}

namespace {
constexpr qsizetype kClipboardReadBudget = 16 * 1024 * 1024;
GhosttyString borrowedString(const QByteArray &bytes) {
    return {reinterpret_cast<const uint8_t *>(bytes.constData()), static_cast<size_t>(bytes.size())};
}
bool validMime(const QByteArray &mime) {
    if (mime.isEmpty() || mime.size() > 256 || !mime.contains('/'))
        return false;
    for (unsigned char c : mime)
        if (c < 0x21 || c > 0x7e)
            return false;
    return true;
}
bool clipboardSourceAlive(const QPointer<const QMimeData> &source, bool *valid) {
    if (source)
        return true;
    if (valid)
        *valid = false;
    return false;
}
QStringList clipboardFormats(const QMimeData *mime, bool *valid = nullptr) {
    if (valid)
        *valid = true;
    if (!mime)
        return {};
    const QPointer<const QMimeData> source(mime);
    QStringList formats = mime->formats();
    if (!clipboardSourceAlive(source, valid))
        return {};
    const bool hasText = mime->hasText();
    if (!clipboardSourceAlive(source, valid))
        return {};
    if (hasText && !formats.contains(QStringLiteral("text/plain")))
        formats.prepend(QStringLiteral("text/plain"));
    const bool hasImage = mime->hasImage();
    if (!clipboardSourceAlive(source, valid))
        return {};
    if (hasImage && !formats.contains(QStringLiteral("image/png")))
        formats.append(QStringLiteral("image/png"));
    formats.removeDuplicates();
    return formats;
}
QByteArray clipboardBytes(const QMimeData *mime, const QString &format, bool *valid = nullptr) {
    if (valid)
        *valid = true;
    if (!mime)
        return {};
    const QPointer<const QMimeData> source(mime);
    const bool hasFormat = mime->hasFormat(format);
    if (!clipboardSourceAlive(source, valid))
        return {};
    if (hasFormat) {
        const QByteArray bytes = mime->data(format);
        return clipboardSourceAlive(source, valid) ? bytes : QByteArray();
    }
    if (format == QStringLiteral("text/plain")) {
        const bool hasText = mime->hasText();
        if (!clipboardSourceAlive(source, valid))
            return {};
        if (hasText) {
            const QString text = mime->text();
            return clipboardSourceAlive(source, valid) ? text.toUtf8() : QByteArray();
        }
    }
    if (format == QStringLiteral("image/png")) {
        const bool hasImage = mime->hasImage();
        if (!clipboardSourceAlive(source, valid))
            return {};
        if (!hasImage)
            return {};
        const QVariant imageData = mime->imageData();
        if (!clipboardSourceAlive(source, valid))
            return {};
        const QImage image = qvariant_cast<QImage>(imageData);
        if (image.width() > 8192 || image.height() > 8192 || qint64(image.width()) * image.height() > 16 * 1024 * 1024)
            return {};
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        return bytes;
    }
    return {};
}
} // namespace

void effectClipboardRead(GhosttyTerminal, void *userdata, const GhosttyClipboardRead *read) {
    if (!read || !read->reply)
        return;
    auto *widget = static_cast<TerminalWidget *>(userdata);
    const bool previousConsent = widget && widget->m_clipboardConsent;
    if (widget)
        widget->m_clipboardConsent = true;
    // Clipboard retrieval and synchronous reply observers may also dispatch events.
    auto callbackGate = qScopeGuard([&] {
        if (widget)
            widget->m_clipboardConsent = previousConsent;
    });
    GhosttyClipboardReadReply reply = GHOSTTY_INIT_SIZED(GhosttyClipboardReadReply);
    reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_DENIED;
    auto finish = qScopeGuard([&] { read->reply(read, &reply); });
    auto *clipboard = QGuiApplication::clipboard();
    if (!widget || !clipboard || read->mimes_len > 128 || (read->mimes_len && !read->mimes))
        return;
    QClipboard::Mode mode = QClipboard::Clipboard;
    if (read->location != GHOSTTY_CLIPBOARD_LOCATION_STANDARD) {
        if ((read->location != GHOSTTY_CLIPBOARD_LOCATION_PRIMARY
             && read->location != GHOSTTY_CLIPBOARD_LOCATION_SELECTION)
            || !clipboard->supportsSelection()) {
            reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_UNSUPPORTED;
            return;
        }
        mode = QClipboard::Selection;
    }
    const QPointer<const QMimeData> mime = clipboard->mimeData(mode);
    bool sourceValid = true;
    const QStringList formats = clipboardFormats(mime.data(), &sourceValid);
    if (!sourceValid) {
        reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
        return;
    }
    if (formats.size() > 128) {
        reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
        return;
    }
    // Storage precedes the reply scope so all borrowed views survive reply().
    QMap<QString, QByteArray> snapshot;
    std::vector<QByteArray> names;
    std::vector<GhosttyString> available;
    std::vector<GhosttyClipboardContent> contents;
    finish.dismiss();
    auto answer = qScopeGuard([&] { read->reply(read, &reply); });
    qsizetype total = 0;
    for (size_t i = 0; i < read->mimes_len; ++i) {
        const auto &wanted = read->mimes[i];
        if (!wanted.ptr || wanted.len > 256)
            return;
        const QByteArray name(reinterpret_cast<const char *>(wanted.ptr), qsizetype(wanted.len));
        if (!validMime(name))
            return;
        const QString format = QString::fromLatin1(name);
        if (!mime || !formats.contains(format))
            continue;
        if (snapshot.contains(format))
            continue;
        QByteArray bytes = clipboardBytes(mime.data(), format, &sourceValid);
        if (!sourceValid) {
            reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
            return;
        }
        if (bytes.size() > kClipboardReadBudget - total) {
            reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
            return;
        }
        total += bytes.size();
        snapshot.insert(format, std::move(bytes));
    }
    // Include encoding overhead and all protocol packets before granting access.
    if (!widget->m_ptySession || !widget->m_ptySession->canEnqueueWrite(total * 2 + 256 * 1024)) {
        reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
        return;
    }
    if (read->mimes_len && !read->granted) {
        const auto provider = widget->m_clipboardProvider;
        if (!provider)
            return;
        TerminalWidget::ClipboardPermissionRequest request;
        request.location = read->location;
        request.contents = snapshot;
        request.canRemember = read->can_remember;
        if (read->name.ptr && read->name.len <= 256)
            request.programName =
                QString::fromUtf8(reinterpret_cast<const char *>(read->name.ptr), qsizetype(read->name.len));
        const auto response = provider(std::move(request));
        if (response.decision != TerminalWidget::ClipboardDecision::Allow) {
            if (response.decision == TerminalWidget::ClipboardDecision::Busy)
                reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
            return;
        }
        reply.remember = response.remember && read->can_remember;
        if (!widget->m_ptySession->canEnqueueWrite(total * 2 + 256 * 1024)) {
            reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_BUSY;
            return;
        }
    }
    names.reserve(snapshot.size() + formats.size());
    for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it)
        names.push_back(it.key().toLatin1());
    for (const auto &format : formats)
        if (validMime(format.toLatin1()))
            names.push_back(format.toLatin1());
    size_t i = 0;
    for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it, ++i)
        contents.push_back({borrowedString(names[i]), borrowedString(it.value())});
    if (read->list)
        for (size_t n = snapshot.size(); n < names.size(); ++n)
            available.push_back(borrowedString(names[n]));
    reply.contents = contents.data();
    reply.contents_len = contents.size();
    reply.available = available.data();
    reply.available_len = available.size();
    reply.result = GHOSTTY_CLIPBOARD_READ_RESULT_SUCCESS;
}

void effectDesktopNotification(GhosttyTerminal terminal, void *userdata,
                               const GhosttyTerminalDesktopNotification *notification) {
    (void)terminal;
    if (!userdata || !notification)
        return;
    if ((!notification->title.ptr && notification->title.len > 0)
        || (!notification->body.ptr && notification->body.len > 0)
        || notification->title.len > static_cast<size_t>(std::numeric_limits<int>::max())
        || notification->body.len > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return;
    }

    auto *widget = static_cast<TerminalWidget *>(userdata);
    const QString title = QString::fromUtf8(reinterpret_cast<const char *>(notification->title.ptr),
                                            static_cast<int>(notification->title.len));
    const QString body = QString::fromUtf8(reinterpret_cast<const char *>(notification->body.ptr),
                                           static_cast<int>(notification->body.len));
    Q_EMIT widget->desktopNotificationRequested(title, body);
}

void effectProgressReport(GhosttyTerminal terminal, void *userdata, const GhosttyTerminalProgressReport *report) {
    (void)terminal;
    if (!userdata || !report)
        return;

    TerminalWidget::ProgressState state;
    switch (report->state) {
        case GHOSTTY_TERMINAL_PROGRESS_STATE_REMOVE:
            state = TerminalWidget::ProgressState::Remove;
            break;
        case GHOSTTY_TERMINAL_PROGRESS_STATE_SET:
            state = TerminalWidget::ProgressState::Set;
            break;
        case GHOSTTY_TERMINAL_PROGRESS_STATE_ERROR:
            state = TerminalWidget::ProgressState::Error;
            break;
        case GHOSTTY_TERMINAL_PROGRESS_STATE_INDETERMINATE:
            state = TerminalWidget::ProgressState::Indeterminate;
            break;
        case GHOSTTY_TERMINAL_PROGRESS_STATE_PAUSE:
            state = TerminalWidget::ProgressState::Pause;
            break;
        default:
            return;
    }

    auto *widget = static_cast<TerminalWidget *>(userdata);
    Q_EMIT widget->progressChanged(state, report->progress);
}

void effectProgramStatus(GhosttyTerminal terminal, void *userdata, const GhosttyTerminalProgramStatus *report) {
    (void)terminal;
    if (!userdata || !report)
        return;

    auto *widget = static_cast<TerminalWidget *>(userdata);
    const QString id = programStatusText(report->id);

    ProgramStatus status;
    switch (report->state) {
        case GHOSTTY_PROGRAM_STATUS_STATE_CLEAR:
            widget->clearProgramStatus(id);
            return;
        case GHOSTTY_PROGRAM_STATUS_STATE_IDLE:
            status.state = ProgramStatus::State::Idle;
            break;
        case GHOSTTY_PROGRAM_STATUS_STATE_WORKING:
            status.state = ProgramStatus::State::Working;
            break;
        case GHOSTTY_PROGRAM_STATUS_STATE_DONE:
            status.state = ProgramStatus::State::Done;
            break;
        case GHOSTTY_PROGRAM_STATUS_STATE_BLOCKED:
            status.state = ProgramStatus::State::Blocked;
            break;
        case GHOSTTY_PROGRAM_STATUS_STATE_ERROR:
            status.state = ProgramStatus::State::Error;
            break;
        default:
            return;
    }

    switch (report->kind) {
        case GHOSTTY_PROGRAM_STATUS_KIND_PERMISSION:
            status.kind = ProgramStatus::Kind::Permission;
            break;
        case GHOSTTY_PROGRAM_STATUS_KIND_QUESTION:
            status.kind = ProgramStatus::Kind::Question;
            break;
        case GHOSTTY_PROGRAM_STATUS_KIND_AUTH:
            status.kind = ProgramStatus::Kind::Auth;
            break;
        default:
            status.kind = ProgramStatus::Kind::None;
            break;
    }

    status.id = id;
    status.progress = report->progress >= 0 && report->progress <= 100 ? report->progress : -1;
    status.app = programStatusText(report->app);
    status.title = programStatusText(report->title);
    status.message = programStatusText(report->message);
    widget->applyProgramStatusReport(status);
}

void effectSemanticPrompt(GhosttyTerminal terminal, void *userdata, const GhosttyTerminalSemanticPrompt *event) {
    (void)terminal;
    if (!userdata || !event)
        return;

    // Shells without our integration (fish, remote hosts) may still mark
    // prompts with OSC 133.
    if (event->kind == GHOSTTY_SEMANTIC_PROMPT_PROMPT_START
        && event->prompt_kind == GHOSTTY_SEMANTIC_PROMPT_PROMPT_PRIMARY) {
        static_cast<TerminalWidget *>(userdata)->clearActiveProgramStatuses();
    }
}

bool effectSize(GhosttyTerminal terminal, void *userdata, GhosttySizeReportSize *out_size) {
    (void)terminal;
    auto *widget = static_cast<TerminalWidget *>(userdata);
    out_size->rows = widget->m_rows;
    out_size->columns = widget->m_cols;
    out_size->cell_width = static_cast<uint32_t>(widget->m_cellWidth);
    out_size->cell_height = static_cast<uint32_t>(widget->m_cellHeight);
    return true;
}

bool effectDeviceAttributes(GhosttyTerminal terminal, void *userdata, GhosttyDeviceAttributes *out_attrs) {
    (void)terminal;
    (void)userdata;
    out_attrs->primary.conformance_level = GHOSTTY_DA_CONFORMANCE_VT220;
    out_attrs->primary.features[0] = GHOSTTY_DA_FEATURE_COLUMNS_132;
    out_attrs->primary.features[1] = GHOSTTY_DA_FEATURE_SELECTIVE_ERASE;
    out_attrs->primary.features[2] = GHOSTTY_DA_FEATURE_ANSI_COLOR;
    out_attrs->primary.num_features = 3;
    out_attrs->secondary.device_type = GHOSTTY_DA_DEVICE_TYPE_VT220;
    out_attrs->secondary.firmware_version = 1;
    out_attrs->secondary.rom_cartridge = 0;
    out_attrs->tertiary.unit_id = 0;
    return true;
}

GhosttyString effectXtversion(GhosttyTerminal terminal, void *userdata) {
    (void)terminal;
    (void)userdata;
    static const char name[] = "deepin-terminal-ghostty";
    return GhosttyString{
        .ptr = reinterpret_cast<const uint8_t *>(name),
        .len = sizeof(name) - 1,
    };
}

void effectTitleChanged(GhosttyTerminal terminal, void *userdata) {
    auto *widget = static_cast<TerminalWidget *>(userdata);
    GhosttyString title = {};
    if (ghostty_terminal_get(terminal, GHOSTTY_TERMINAL_DATA_TITLE, &title) == GHOSTTY_SUCCESS) {
        QString qTitle = QString::fromUtf8(reinterpret_cast<const char *>(title.ptr), static_cast<int>(title.len));
        widget->terminalTitleChanged(qTitle);
    }
}

void effectPwdChanged(GhosttyTerminal terminal, void *userdata) {
    auto *widget = static_cast<TerminalWidget *>(userdata);
    if (!widget)
        return;

    GhosttyString reported = {};
    if (ghostty_terminal_get(terminal, GHOSTTY_TERMINAL_DATA_PWD, &reported) != GHOSTTY_SUCCESS
        || (!reported.ptr && reported.len > 0) || reported.len > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return;
    }

    const QString raw = QString::fromUtf8(reinterpret_cast<const char *>(reported.ptr), static_cast<int>(reported.len));
    QString workingDirectory;
    const QUrl url(raw, QUrl::StrictMode);
    if (url.scheme().compare(QStringLiteral("file"), Qt::CaseInsensitive) == 0) {
        const QString host = url.host();
        const bool localHost = host.isEmpty() || host.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0
                               || host.compare(QSysInfo::machineHostName(), Qt::CaseInsensitive) == 0;
        if (url.isValid() && localHost)
            workingDirectory = url.path(QUrl::FullyDecoded);
    } else if (url.scheme().isEmpty() && QDir::isAbsolutePath(raw)) {
        workingDirectory = raw;
    }

    if (!workingDirectory.isEmpty())
        workingDirectory = QDir::cleanPath(workingDirectory);
    if (widget->m_terminalWorkingDirectory == workingDirectory)
        return;

    widget->m_terminalWorkingDirectory = workingDirectory;
    Q_EMIT widget->workingDirectoryChanged(widget->workingDirectory());
}

bool effectColorScheme(GhosttyTerminal terminal, void *userdata, GhosttyColorScheme *out_scheme) {
    (void)terminal;
    auto *widget = static_cast<TerminalWidget *>(userdata);
    *out_scheme = widget->m_isDark ? GHOSTTY_COLOR_SCHEME_DARK : GHOSTTY_COLOR_SCHEME_LIGHT;
    return true;
}

// ---------------------------------------------------------------------------
// TerminalWidget
// ---------------------------------------------------------------------------

TerminalWidget::TerminalWidget(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("terminalWidget"));
    setAccessibleName(tr("Terminal pane"));
    setAccessibleDescription(tr("Interactive terminal input and output area."));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setAttribute(Qt::WA_InputMethodEnabled, true);

    m_lastMousePos = QPoint(-1, -1);

    m_font = QFont("Monospace", 11);
    m_font.setStyleHint(QFont::Monospace);
    m_font.setFixedPitch(true);

    QFontMetrics fm(m_font);
    m_cellWidth = fm.horizontalAdvance('M');
    m_cellHeight = fm.height();
    m_fontAscent = fm.ascent();
    updateCachedFonts();

    m_blinkTimer = new QTimer(this);
    m_blinkTimer->setInterval(500);
    connect(m_blinkTimer, &QTimer::timeout, this, [this]() {
        if (isTerminalBusy())
            return;
        const QRect previousCursorRect = cursorPaintRect();
        m_cursorBlinkVisible = !m_cursorBlinkVisible;
        const QRect currentCursorRect = cursorPaintRect();
        update(previousCursorRect.united(currentCursorRect).adjusted(-1, -1, 1, 1));
    });

    m_renderTimer = new QTimer(this);
    m_renderTimer->setSingleShot(true);
    connect(m_renderTimer, &QTimer::timeout, this, &TerminalWidget::onRenderTimerTimeout);

    m_kittyAnimationTimer = new QTimer(this);
    m_kittyAnimationTimer->setObjectName(QStringLiteral("kittyAnimationTimer"));
    m_kittyAnimationTimer->setSingleShot(true);
    connect(m_kittyAnimationTimer, &QTimer::timeout, this, [this]() {
        if (canAnimateKittyImages())
            update();
    });

    m_synchronizedOutputTimeoutTimer = new QTimer(this);
    m_synchronizedOutputTimeoutTimer->setSingleShot(true);
    m_synchronizedOutputTimeoutTimer->setInterval(kSynchronizedOutputTimeoutMs);
    connect(m_synchronizedOutputTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (isTerminalBusy()) {
            m_synchronizedOutputTimeoutTimer->start();
            return;
        }
        bool synchronizedOutput = false;
        if (!m_terminal
            || terminalModeGet(m_terminal, GHOSTTY_MODE_SYNCHRONIZED_OUTPUT, &synchronizedOutput) != GHOSTTY_SUCCESS
            || !synchronizedOutput) {
            return;
        }

        if (terminalModeSet(m_terminal, GHOSTTY_MODE_SYNCHRONIZED_OUTPUT, false) != GHOSTTY_SUCCESS) {
            qCWarning(terminalLog) << "Failed to clear synchronized output after timeout";
            return;
        }

        qCWarning(terminalLog) << "Synchronized output timed out; publishing the pending frame";
        m_renderStateDirty = true;
        update();
    });

    m_resizeTimer = new QTimer(this);
    m_resizeTimer->setSingleShot(true);
    connect(m_resizeTimer, &QTimer::timeout, this, [this]() { applyPendingResize(); });

    m_selectionAutoScrollTimer = new QTimer(this);
    m_selectionAutoScrollTimer->setInterval(kSelectionAutoScrollIntervalMs);
    connect(m_selectionAutoScrollTimer, &QTimer::timeout, this, [this]() { handleSelectionAutoScroll(); });

    m_scrollbackCompressionTimer = new QTimer(this);
    m_scrollbackCompressionTimer->setSingleShot(true);
    connect(m_scrollbackCompressionTimer, &QTimer::timeout, this, [this]() { runScrollbackCompressionStep(); });
}

TerminalWidget::~TerminalWidget() {
    if (m_mouseEvent)
        ghostty_mouse_event_free(m_mouseEvent);
    if (m_mouseEncoder)
        ghostty_mouse_encoder_free(m_mouseEncoder);
    if (m_keyEvent)
        ghostty_key_event_free(m_keyEvent);
    if (m_keyEncoder)
        ghostty_key_encoder_free(m_keyEncoder);
    if (m_imageIter)
        ghostty_render_state_image_iterator_free(m_imageIter);
    if (m_rowCells)
        ghostty_render_state_row_cells_free(m_rowCells);
    if (m_rowIter)
        ghostty_render_state_row_iterator_free(m_rowIter);
    if (m_renderState)
        ghostty_render_state_free(m_renderState);
    if (m_terminal)
        ghostty_terminal_free(m_terminal);
}

bool TerminalWidget::initialize() {
    updateGridSize();

    if (!setupTerminal()) {
        qCCritical(terminalLog) << "Failed to initialize Ghostty terminal";
        return false;
    }
    if (!setupRenderState()) {
        qCCritical(terminalLog) << "Failed to initialize Ghostty render state";
        return false;
    }
    if (!setupEncoders()) {
        qCCritical(terminalLog) << "Failed to initialize Ghostty encoder state";
        return false;
    }

    m_ptySession = new PtySession(this);
    connect(m_ptySession, &PtySession::dataReceived, this, &TerminalWidget::onPtyDataReceived);
    connect(m_ptySession, &PtySession::childExited, this, [this](int code) {
        if (m_engineBusy)
            m_exitPending = code;
        else
            Q_EMIT sessionExited(code);
    });
    connect(m_ptySession, &PtySession::sessionClosed, this, &TerminalWidget::onPtySessionClosed);

    const PtySession::StartOptions options = m_hasStartOptions ? m_startOptions : PtySession::StartOptions{};
    if (!m_ptySession->start(m_cols, m_rows, options)) {
        qCCritical(terminalLog) << "Failed to start PTY session for terminal widget";
        return false;
    }

    updateViewportScrollState();
    qCInfo(terminalLog) << "Terminal widget initialized with size" << m_cols << "x" << m_rows;
    return true;
}

int TerminalWidget::terminalColumns() const {
    return m_cols;
}

int TerminalWidget::terminalRows() const {
    return m_rows;
}

bool TerminalWidget::hasRunningProcess() const {
    return m_ptySession && m_ptySession->hasRunningProcess();
}

TerminalWidget::ViewportScrollState TerminalWidget::viewportScrollState() const {
    return isTerminalBusy() ? m_viewportScrollState : queryViewportScrollState();
}

void TerminalWidget::scrollViewportBy(int deltaRows) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || deltaRows == 0)
        return;

    GhosttyTerminalScrollViewport sv = {
        .tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_DELTA,
        .value = {.delta = static_cast<intptr_t>(deltaRows)},
    };
#ifdef QTGHOSTTY_TESTING
    m_debugLastScrollViewportTag = sv.tag;
#endif
    logGhosttyFailure("scroll Ghostty viewport by rows", ghostty_terminal_scroll_viewport(m_terminal, sv));
    scheduleScrollbackCompression();
    m_renderStateDirty = true;
    updateViewportScrollState();
    update();
}

void TerminalWidget::scrollViewportToOffset(int offset) {
    if (isTerminalBusy())
        return;
    scrollViewportToOffsetImpl(offset);
}

void TerminalWidget::scrollViewportToOffsetImpl(int offset) {
    const ViewportScrollState state = queryViewportScrollState();
    const int targetOffset = qBound(0, offset, state.maximumOffset());
    if (!m_terminal || targetOffset == state.offset)
        return;

    GhosttyTerminalScrollViewport sv = {
        .tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_ROW,
        .value = {.row = static_cast<size_t>(targetOffset)},
    };
#ifdef QTGHOSTTY_TESTING
    m_debugLastScrollViewportTag = sv.tag;
#endif
    logGhosttyFailure("scroll Ghostty viewport to row", ghostty_terminal_scroll_viewport(m_terminal, sv));
    scheduleScrollbackCompression();
    m_renderStateDirty = true;
    updateViewportScrollState();
    update();
}

QByteArray TerminalWidget::exportVtContent() const {
    if (isTerminalBusy())
        return {};
    if (!m_terminal)
        return {};

    GhosttyFormatter formatter = nullptr;
    GhosttyResult err = ghostty_formatter_terminal_new(nullptr, &formatter, m_terminal);
    if (err != GHOSTTY_SUCCESS || !formatter)
        return {};
    auto formatterGuard = qScopeGuard([formatter] { ghostty_formatter_free(formatter); });

    const GhosttyFormatterFormat emit = GHOSTTY_FORMATTER_FORMAT_VT;
    const bool unwrap = false;
    const bool trim = false;
    const GhosttyFormatterExtras extras = GHOSTTY_FORMATTER_EXTRAS_ALL;
    if (ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_EMIT, &emit) != GHOSTTY_SUCCESS
        || ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_UNWRAP, &unwrap) != GHOSTTY_SUCCESS
        || ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_TRIM, &trim) != GHOSTTY_SUCCESS
        || ghostty_formatter_set(formatter, GHOSTTY_FORMATTER_OPT_EXTRAS, &extras) != GHOSTTY_SUCCESS) {
        return {};
    }

    uint8_t *outPtr = nullptr;
    size_t outLen = 0;
    err = ghostty_formatter_format_alloc(formatter, nullptr, &outPtr, &outLen);

    if (err != GHOSTTY_SUCCESS || !outPtr || outLen == 0)
        return {};

    QByteArray result(reinterpret_cast<const char *>(outPtr), static_cast<int>(outLen));
    ghostty_free(nullptr, outPtr, outLen);
    return result;
}

void TerminalWidget::importVtContent(const QByteArray &data) {
    if (isTerminalBusy()) {
        connect(
            this, &TerminalWidget::terminalIdle, this, [this, data] { importVtContent(data); },
            Qt::SingleShotConnection);
        return;
    }
    clearPendingPaste();
    if (!m_terminal || data.isEmpty())
        return;

    // Reset the terminal before importing so the restored VT state is written
    // onto a clean slate.  Without this the shell that was started during
    // initialize() will have already emitted its prompt and PROMPT_SP markers
    // (the "%" characters visible in zsh), which then interleave with the
    // restored content and produce garbled output.
    m_pendingPtyData.clear();
    m_oscScanBuffer.clear();
    m_pendingExitCode = -1;
    setProperty("shellCommand", QString());
    updateCommandState(CommandState::Idle);
    if (!m_terminalWorkingDirectory.isEmpty()) {
        m_terminalWorkingDirectory.clear();
        Q_EMIT workingDirectoryChanged(workingDirectory());
    }
    Q_EMIT progressChanged(ProgressState::Remove, -1);
    clearProgramStatus(QString());
    clearKittyImages();
    invalidateLinkScanCache();
    clearHoverLink();
    ghostty_terminal_reset(m_terminal);
    m_engineBusy = true;
    if (m_ptySession)
        m_ptySession->setProcessingPaused(true);
    auto processing = qScopeGuard([this] { finishEngineOperation(); });
    ghostty_terminal_vt_write(m_terminal, reinterpret_cast<const uint8_t *>(data.constData()),
                              static_cast<size_t>(data.size()));
    // The snapshot belongs to the old foreground process, while the restored
    // widget owns a fresh shell. Do not let stale mouse modes forward clicks to
    // a process that never enabled them.
    const QByteArray mouseModeReset(
        "\033[?9l\033[?1000l\033[?1002l\033[?1003l\033[?1005l\033[?1006l\033[?1015l\033[?1016l");
    ghostty_terminal_vt_write(m_terminal, reinterpret_cast<const uint8_t *>(mouseModeReset.constData()),
                              static_cast<size_t>(mouseModeReset.size()));
    if (m_mouseEncoder)
        logGhosttyFailure("reset Ghostty mouse encoder", ghostty_mouse_encoder_reset(m_mouseEncoder));
    // A restored snapshot also restores the old cursor position. Move the live
    // shell to a fresh line after the snapshot so its prompt cannot overwrite it.
    const QByteArray promptBoundary("\033[999;1H\r\n");
    ghostty_terminal_vt_write(m_terminal, reinterpret_cast<const uint8_t *>(promptBoundary.constData()),
                              static_cast<size_t>(promptBoundary.size()));
    checkVtProcessingError();
    scheduleScrollbackCompression();
    m_renderStateDirty = true;
    update();
}

QString TerminalWidget::workingDirectory() const {
    if (!m_terminalWorkingDirectory.isEmpty())
        return m_terminalWorkingDirectory;
    if (!m_ptySession)
        return {};
    return m_ptySession->workingDirectory();
}

QString TerminalWidget::foregroundProcessName() const {
    return m_ptySession ? m_ptySession->foregroundProcessName() : QString();
}

QStringList TerminalWidget::foregroundProcessArguments() const {
    return m_ptySession ? m_ptySession->foregroundProcessArguments() : QStringList();
}

bool TerminalWidget::hasVtProcessingError() const {
    if (isTerminalBusy())
        return false;
    bool processingError = false;
    return m_terminal
           && ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_VT_PROCESSING_ERROR, &processingError)
                  == GHOSTTY_SUCCESS
           && processingError;
}

QString TerminalWidget::visibleText() const {
    if (isTerminalBusy())
        return {};
    QStringList lines;
    lines.reserve(m_rows);

    for (int row = 0; row < m_rows; ++row) {
        QString line = textForScreenRow(row);
        while (line.endsWith(QLatin1Char(' ')))
            line.chop(1);
        lines.append(line);
    }

    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();

    return lines.join(QLatin1Char('\n'));
}

void TerminalWidget::updateCachedFonts() {
    m_fontBold = m_font;
    m_fontBold.setBold(true);

    m_fontItalic = m_font;
    m_fontItalic.setItalic(true);

    m_fontBoldItalic = m_font;
    m_fontBoldItalic.setBold(true);
    m_fontBoldItalic.setItalic(true);
}

#ifdef QTGHOSTTY_TESTING
int TerminalWidget::debugLastFrameRenderedRowCount() const {
    return m_debugLastFrameRenderedRowCount;
}

int TerminalWidget::debugLastFrameDirtyRowCount() const {
    return m_debugLastFrameDirtyRowCount;
}

bool TerminalWidget::debugLastFrameWasFullRedraw() const {
    return m_debugLastFrameWasFullRedraw;
}

int TerminalWidget::debugLastFrameTextRunCount() const {
    return m_debugLastFrameTextRunCount;
}

int TerminalWidget::debugLastFrameLineDrawCount() const {
    return m_debugLastFrameLineDrawCount;
}

int TerminalWidget::debugLastFrameEmojiFallbackDrawCount() const {
    return m_debugLastFrameEmojiFallbackDrawCount;
}

int TerminalWidget::debugResizeApplyCount() const {
    return m_debugResizeApplyCount;
}

int TerminalWidget::debugPtyFlushCount() const {
    return m_debugPtyFlushCount;
}

int TerminalWidget::debugRenderStateUpdateCount() const {
    return m_debugRenderStateUpdateCount;
}

int TerminalWidget::debugPendingPtyDataSize() const {
    return m_pendingPtyData.size();
}

int TerminalWidget::debugBareLinkScanCount() const {
    return m_debugBareLinkScanCount;
}

int TerminalWidget::debugTextForScreenRowCount() const {
    return m_debugTextForScreenRowCount;
}

int TerminalWidget::debugHoverLinkStartCol() const {
    return m_hoverLink.startCol;
}

int TerminalWidget::debugHoverLinkEndCol() const {
    return m_hoverLink.endCol;
}

TerminalWidget::EmojiRenderMode TerminalWidget::debugEmojiRenderMode() const {
    return emojiRenderMode();
}

bool TerminalWidget::debugHasDetectedEmojiRenderMode() const {
    return m_detectedEmojiRenderMode.has_value();
}

QString TerminalWidget::debugTextForScreenRow(int row) const {
    return textForScreenRow(row);
}

int TerminalWidget::debugCursorOnlyRepaintCount() const {
    return m_debugCursorOnlyRepaintCount;
}

int TerminalWidget::debugScrollbackLines() const {
    return m_scrollbackLines;
}

size_t TerminalWidget::debugScrollbackByteBudget() const {
    return scrollbackByteBudget();
}

size_t TerminalWidget::debugConfiguredScrollbackMaxLines() const {
    size_t value = std::numeric_limits<size_t>::max();
    if (!m_terminal
        || ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_SCROLLBACK_MAX_LINES, &value) != GHOSTTY_SUCCESS) {
        return std::numeric_limits<size_t>::max();
    }
    return value;
}

size_t TerminalWidget::debugConfiguredScrollbackMaxBytes() const {
    size_t value = std::numeric_limits<size_t>::max();
    if (!m_terminal
        || ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_SCROLLBACK_MAX_BYTES, &value) != GHOSTTY_SUCCESS) {
        return std::numeric_limits<size_t>::max();
    }
    return value;
}

GhosttyTerminalScrollViewportTag TerminalWidget::debugLastScrollViewportTag() const {
    return m_debugLastScrollViewportTag;
}

bool TerminalWidget::debugScrollbackCompressionTimerActive() const {
    return m_scrollbackCompressionTimer && m_scrollbackCompressionTimer->isActive();
}

int TerminalWidget::debugScrollbackCompressionStepCount() const {
    return m_debugScrollbackCompressionStepCount;
}

int TerminalWidget::debugScrollbackCompressionRemainingTime() const {
    return m_scrollbackCompressionTimer ? m_scrollbackCompressionTimer->remainingTime() : -1;
}

int TerminalWidget::debugRunScrollbackCompressionToCompletion() {
    if (!m_terminal)
        return -1;

    if (m_scrollbackCompressionTimer)
        m_scrollbackCompressionTimer->stop();

    constexpr int kMaximumCompressionSteps = 100000;
    for (int step = 1; step <= kMaximumCompressionSteps; ++step) {
        GhosttyTerminalCompressionResult result = GHOSTTY_TERMINAL_COMPRESSION_RESULT_COMPLETE;
        const GhosttyResult err =
            ghostty_terminal_compress(m_terminal, GHOSTTY_TERMINAL_COMPRESSION_MODE_INCREMENTAL, &result);
        if (err != GHOSTTY_SUCCESS || result == GHOSTTY_TERMINAL_COMPRESSION_RESULT_UNSUPPORTED)
            return -1;
        if (result == GHOSTTY_TERMINAL_COMPRESSION_RESULT_COMPLETE)
            return step;
    }

    return -1;
}

int TerminalWidget::debugKittyImageConversionCount() const {
    return m_debugKittyImageConversionCount;
}

void TerminalWidget::debugSetSelection(int startRow, int startCol, int endRow, int endCol, bool active) {
    m_selection.startRow = startRow;
    m_selection.startCol = startCol;
    m_selection.endRow = endRow;
    m_selection.endCol = endCol;
    m_selection.active = active;
}

bool TerminalWidget::debugCellInSelection(int screenRow, int col) const {
    return cellInSelection(screenRow, col);
}

QString TerminalWidget::debugSelectedText() const {
    return selectedText();
}
#endif

bool TerminalWidget::setupTerminal() {
    ensureGhosttySysCallbacks();

    TerminalTrace::logResize("ghostty.new", m_cols, m_rows, m_cellWidth, m_cellHeight, terminalContentRect());

    GhosttyResult err = ghostty_terminal_new(nullptr, &m_terminal, m_cols, m_rows);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_terminal_new failed (%d)\n", err);
        return false;
    }

    m_kittyAnimationClock.start();

    if (!applyScrollbackLimits()) {
        ghostty_terminal_free(m_terminal);
        m_terminal = nullptr;
        return false;
    }

    ghostty_terminal_resize(m_terminal, m_cols, m_rows, static_cast<uint32_t>(m_cellWidth),
                            static_cast<uint32_t>(m_cellHeight));
    TerminalTrace::logResize("ghostty.resize.initial", m_cols, m_rows, m_cellWidth, m_cellHeight,
                             terminalContentRect());

    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_USERDATA, this);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_WRITE_PTY, reinterpret_cast<const void *>(effectWritePty));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_CLIPBOARD_WRITE,
                         reinterpret_cast<const void *>(effectClipboardWrite));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_CLIPBOARD_READ,
                         reinterpret_cast<const void *>(effectClipboardRead));
    const size_t clipboardLimit = 64 * 1024 * 1024;
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_CLIPBOARD_WRITE_MAX_BYTES, &clipboardLimit);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_DESKTOP_NOTIFICATION,
                         reinterpret_cast<const void *>(effectDesktopNotification));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_PROGRESS_REPORT,
                         reinterpret_cast<const void *>(effectProgressReport));
    // Also makes the terminal answer the OSC 7501 support query.
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_PROGRAM_STATUS,
                         reinterpret_cast<const void *>(effectProgramStatus));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_SEMANTIC_PROMPT,
                         reinterpret_cast<const void *>(effectSemanticPrompt));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_SIZE, reinterpret_cast<const void *>(effectSize));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_DEVICE_ATTRIBUTES,
                         reinterpret_cast<const void *>(effectDeviceAttributes));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_XTVERSION, reinterpret_cast<const void *>(effectXtversion));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_TITLE_CHANGED,
                         reinterpret_cast<const void *>(effectTitleChanged));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_PWD_CHANGED,
                         reinterpret_cast<const void *>(effectPwdChanged));
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_COLOR_SCHEME,
                         reinterpret_cast<const void *>(effectColorScheme));

    uint64_t kittyLimit = kKittyImageStorageLimitBytes;
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_KITTY_IMAGE_STORAGE_LIMIT, &kittyLimit);

    size_t kittyApcMaxBytes = kKittyApcMaxBytes;
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_APC_MAX_BYTES_KITTY, &kittyApcMaxBytes);

    bool fileMedium = false;
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_KITTY_IMAGE_MEDIUM_FILE, &fileMedium);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_KITTY_IMAGE_MEDIUM_TEMP_FILE, nullptr);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_KITTY_IMAGE_MEDIUM_SHARED_MEM, &fileMedium);

    return true;
}

bool TerminalWidget::setupRenderState() {
    GhosttyResult err = ghostty_render_state_new(nullptr, &m_renderState);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_render_state_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_render_state_row_iterator_new(nullptr, &m_rowIter);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_render_state_row_iterator_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_render_state_row_cells_new(nullptr, &m_rowCells);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_render_state_row_cells_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_render_state_image_iterator_new(nullptr, &m_imageIter);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to create Ghostty render-state image iterator" << err;
        return false;
    }

    return true;
}

bool TerminalWidget::setupEncoders() {
    GhosttyResult err = ghostty_key_encoder_new(nullptr, &m_keyEncoder);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_key_encoder_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_key_event_new(nullptr, &m_keyEvent);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_key_event_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_mouse_encoder_new(nullptr, &m_mouseEncoder);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_mouse_encoder_new failed (%d)\n", err);
        return false;
    }

    err = ghostty_mouse_event_new(nullptr, &m_mouseEvent);
    if (err != GHOSTTY_SUCCESS) {
        std::fprintf(stderr, "ghostty_mouse_event_new failed (%d)\n", err);
        return false;
    }

    // The encoder rejects a zero cell size, and the cell size is not known
    // until the first font-based resize, so only seed the geometry here when
    // it is already valid. The resize path sets it again.
    if (m_cellWidth > 0 && m_cellHeight > 0) {
        GhosttyMouseEncoderSize encoderSize = GHOSTTY_INIT_SIZED(GhosttyMouseEncoderSize);
        encoderSize.cell_width = static_cast<uint32_t>(m_cellWidth);
        encoderSize.cell_height = static_cast<uint32_t>(m_cellHeight);
        encoderSize.screen_width = static_cast<uint32_t>(m_cellWidth) * m_cols;
        encoderSize.screen_height = static_cast<uint32_t>(m_cellHeight) * m_rows;
        logGhosttyFailure("set Ghostty mouse encoder size",
                          ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_SIZE, &encoderSize));
    }

    bool trackLastCell = true;
    logGhosttyFailure(
        "enable Ghostty mouse motion deduplication",
        ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_TRACK_LAST_CELL, &trackLastCell));

    return true;
}

void TerminalWidget::updateGridSize() {
    const QRect contentRect = terminalContentRect();
    int w = contentRect.width();
    int h = contentRect.height();
    if (m_cellWidth <= 0 || m_cellHeight <= 0)
        return;

    // Layout reparenting can transiently resize the terminal to 0x0 or 1x1.
    // Treat those geometries as unstable and keep the previous grid size so we
    // do not send a destructive PTY resize during layout switches.
    if (w < m_cellWidth || h < m_cellHeight)
        return;

    uint16_t cols = static_cast<uint16_t>(w / m_cellWidth);
    uint16_t rows = static_cast<uint16_t>(h / m_cellHeight);
    if (cols < 1)
        cols = 1;
    if (rows < 1)
        rows = 1;

    if (cols != m_cols || rows != m_rows) {
        m_pendingResizeCols = cols;
        m_pendingResizeRows = rows;
        TerminalTrace::logResize("terminal.grid.pending", cols, rows, m_cellWidth, m_cellHeight, contentRect);
        if (!m_terminal && !m_ptySession) {
            m_cols = cols;
            m_rows = rows;
        } else if (m_resizeTimer) {
            m_resizeTimer->start(kResizeCoalesceIntervalMs);
        }
    }
}

QString TerminalWidget::hyperlinkUriAtViewportCell(int viewportRow, int col) const {
    GhosttyPoint point = {
        .tag = GHOSTTY_POINT_TAG_VIEWPORT,
        .value = {.coordinate = {.x = static_cast<uint16_t>(col), .y = static_cast<uint32_t>(viewportRow)}}};
    return hyperlinkUriForPoint(point);
}

QString TerminalWidget::hyperlinkUriForPoint(GhosttyPoint point) const {
    if (m_clipboardConsent)
        return {};
    if (!m_terminal)
        return QString();

    GhosttyGridRef ref{};
    if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
        return QString();

    size_t requiredLen = 0;
    if (ghostty_grid_ref_hyperlink_uri(&ref, nullptr, 0, &requiredLen) != GHOSTTY_OUT_OF_SPACE || requiredLen == 0)
        return QString();

    QByteArray buffer(static_cast<int>(requiredLen), '\0');
    size_t written = 0;
    if (ghostty_grid_ref_hyperlink_uri(&ref, reinterpret_cast<uint8_t *>(buffer.data()), buffer.size(), &written)
        != GHOSTTY_SUCCESS) {
        return QString();
    }

    return QString::fromUtf8(buffer.constData(), static_cast<int>(written));
}

QString TerminalWidget::hyperlinkUriAtPosition(const QPoint &pos) const {
    if (isTerminalBusy())
        return {};
    const int col = viewportColumnForPosition(pos);
    const int viewportRow = viewportRowForPosition(pos);
    return hyperlinkUriAtViewportCell(viewportRow, col);
}

QString TerminalWidget::linkUriAtPosition(const QPoint &pos) const {
    if (isTerminalBusy())
        return {};
    return linkRangeAtPosition(pos).uri;
}

TerminalWidget::LinkRange TerminalWidget::hyperlinkRangeAtPosition(const QPoint &pos) const {
    const int col = viewportColumnForPosition(pos);
    const int viewportRow = viewportRowForPosition(pos);
    const QString uri = hyperlinkUriAtViewportCell(viewportRow, col);
    if (uri.isEmpty())
        return {};

    int startCol = col;
    while (startCol > 0 && hyperlinkUriAtViewportCell(viewportRow, startCol - 1) == uri)
        --startCol;

    int endCol = col + 1;
    while (endCol < static_cast<int>(m_cols) && hyperlinkUriAtViewportCell(viewportRow, endCol) == uri)
        ++endCol;

    return LinkRange{uri, screenRowForViewportRow(viewportRow), startCol, endCol, true};
}

TerminalWidget::LinkRange TerminalWidget::linkRangeAtPosition(const QPoint &pos) const {
    LinkRange range = hyperlinkRangeAtPosition(pos);
    if (range.isValid())
        return range;

    const int col = viewportColumnForPosition(pos);
    const int viewportRow = viewportRowForPosition(pos);
    return bareLinkRangeAtCell(screenRowForViewportRow(viewportRow), col);
}

TerminalWidget::LinkRange TerminalWidget::bareLinkRangeAtCell(int screenRow, int col) const {
    auto cached = m_linkScanCache.constFind(screenRow);
    if (cached == m_linkScanCache.constEnd() || cached.value().generation != m_linkScanGeneration) {
        QVector<int> cellOfChar;
        const QString text = textForScreenRowWithCellMap(screenRow, cellOfChar);
#ifdef QTGHOSTTY_TESTING
        ++m_debugBareLinkScanCount;
#endif
        LinkScanCacheEntry entry;
        entry.text = text;
        entry.cellOfChar = cellOfChar;
        entry.ranges = scanBareLinksInRow(screenRow, text, cellOfChar);
        entry.generation = m_linkScanGeneration;
        m_linkScanCache.insert(screenRow, entry);
    }
    touchLinkScanCacheRow(screenRow);

    const auto entry = m_linkScanCache.constFind(screenRow);
    if (entry == m_linkScanCache.constEnd())
        return {};

    for (const LinkRange &range : entry.value().ranges) {
        if (col >= range.startCol && col < range.endCol)
            return range;
    }
    return {};
}

QVector<TerminalWidget::LinkRange> TerminalWidget::scanBareLinksInRow(int screenRow, const QString &text,
                                                                      const QVector<int> &cellOfChar) const {
    QVector<LinkRange> ranges;

    // Map a string index to its terminal cell column. Bare-link detection
    // works on the concatenated row text, where wide characters (CJK, emoji)
    // and supplementary-plane codepoints make the string index diverge from
    // the cell column. Render and hit-test code treat LinkRange columns as
    // cell columns, so translate here. Fall back to the identity mapping when
    // no cell information is available to preserve prior behavior.
    const auto cellOf = [&cellOfChar](int idx) -> int {
        return (idx >= 0 && idx < cellOfChar.size()) ? cellOfChar.at(idx) : idx;
    };

    for (int colon = text.indexOf(QLatin1Char(':')); colon >= 0; colon = text.indexOf(QLatin1Char(':'), colon + 1)) {
        int schemeStart = colon - 1;
        while (schemeStart >= 0 && isSchemeChar(text.at(schemeStart)))
            --schemeStart;
        ++schemeStart;

        if (schemeStart == colon)
            continue;

        const QString scheme = text.mid(schemeStart, colon - schemeStart).toLower();
        if (!isAcceptedBareLinkScheme(scheme))
            continue;

        int payloadStart = colon + 1;
        if (scheme != QStringLiteral("mailto")) {
            if (colon + 2 >= text.size() || text.at(colon + 1) != QLatin1Char('/')
                || text.at(colon + 2) != QLatin1Char('/')) {
                continue;
            }
            payloadStart = colon + 3;
        }

        int end = payloadStart;
        while (end < text.size() && !isBareLinkTerminator(text.at(end)))
            ++end;
        end = trimmedBareLinkEnd(QStringView(text), schemeStart, end);
        if (end <= payloadStart)
            continue;

        const QString uri = text.mid(schemeStart, end - schemeStart);
        if (!bareLinkHasRequiredPayload(QStringView(uri), QStringView(scheme)))
            continue;

        const int startCell = cellOf(schemeStart);
        // Bare-link payloads are ASCII (one cell per character), so the cell
        // span equals the character span anchored at the first cell. Use the
        // cell of the character following the link when available to stay
        // correct for any non-ASCII tail.
        const int endCell = (end < cellOfChar.size()) ? cellOfChar.at(end) : startCell + (end - schemeStart);

        ranges.push_back(LinkRange{uri, screenRow, startCell, endCell, false});
    }

    // Detect bare IPv4 / IPv6 addresses that are not already part of a
    // scheme-based URL above (e.g. 192.168.1.1, ::1, fe80::1, ::ffff:1.2.3.4).
    const QStringView textView(text);
    const auto overlapsExisting = [&ranges](int startCell, int endCell) {
        for (const LinkRange &r : ranges) {
            if (startCell < r.endCol && endCell > r.startCol)
                return true;
        }
        return false;
    };
    const auto addIpRange = [&](int start, int end) {
        if (end - start < 3)
            return;
        if (start > 0 && text.at(start - 1).isLetterOrNumber())
            return;
        if (end < text.size() && text.at(end).isLetterOrNumber())
            return;

        // Trim terminal punctuation absorbed by the scanner. A trailing '.' is
        // never part of a valid IPv4/IPv6 address, and a single trailing ':'
        // (not a '::' compression) is IPv6 punctuation, e.g. "192.168.1.1." or
        // "::1:" in prose. Valid addresses never end with these.
        while (end > start && text.at(end - 1) == QLatin1Char('.'))
            --end;
        while (end - start > 2 && text.at(end - 1) == QLatin1Char(':')
               && (end - 2 < start || text.at(end - 2) != QLatin1Char(':')))
            --end;

        if (end - start < 3)
            return;
        const QStringView candidate = textView.mid(start, end - start);
        const bool valid = candidate.contains(QLatin1Char(':')) ? isValidIPv6(candidate) : isValidIPv4(candidate);
        if (!valid)
            return;
        const int startCell = cellOf(start);
        const int endCell = (end < cellOfChar.size()) ? cellOfChar.at(end) : startCell + (end - start);
        if (overlapsExisting(startCell, endCell))
            return;
        ranges.push_back(LinkRange{text.mid(start, end - start), screenRow, startCell, endCell, false});
    };

    // Broad pass: hex digits, colons and dots (dots allow an embedded IPv4
    // suffix in addresses such as ::ffff:192.168.1.1).
    const auto isIPv6Char = [](QChar c) {
        const auto ch = c.toLatin1();
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F') || ch == ':'
               || ch == '.';
    };
    for (int i = 0; i < text.size();) {
        if (!isIPv6Char(text.at(i))) {
            ++i;
            continue;
        }
        const int start = i;
        while (i < text.size() && isIPv6Char(text.at(i)))
            ++i;
        addIpRange(start, i);
    }

    // Narrow pass: digits and dots only. This picks up the host of a
    // "host:port" run (e.g. 192.168.1.1:8080) that the broad pass rejected as
    // an invalid IPv6 address.
    for (int i = 0; i < text.size();) {
        const QChar c = text.at(i);
        const auto ch = c.toLatin1();
        if (!((ch >= '0' && ch <= '9') || ch == '.')) {
            ++i;
            continue;
        }
        const int start = i;
        while (i < text.size()) {
            const auto d = text.at(i).toLatin1();
            if (!((d >= '0' && d <= '9') || d == '.'))
                break;
            ++i;
        }
        addIpRange(start, i);
    }

    return ranges;
}

void TerminalWidget::touchLinkScanCacheRow(int screenRow) const {
    m_linkScanLru.removeAll(screenRow);
    m_linkScanLru.push_back(screenRow);
    constexpr int kMaxCachedLinkRows = 256;
    while (m_linkScanLru.size() > kMaxCachedLinkRows) {
        const int evicted = m_linkScanLru.takeFirst();
        m_linkScanCache.remove(evicted);
    }
}

void TerminalWidget::clearLinkScanCache() {
    m_linkScanCache.clear();
    m_linkScanLru.clear();
}

void TerminalWidget::invalidateLinkScanCache() {
    clearLinkScanCache();
    ++m_linkScanGeneration;
}

void TerminalWidget::clearHoverLink() {
    if (!m_hoverLinkActive && m_hoverHyperlinkUri.isEmpty())
        return;

    const bool wasOsc8 = m_hoverLinkActive && m_hoverLink.osc8;
    m_hoverLink = {};
    m_hoverLinkActive = false;
    m_hoverHyperlinkUri.clear();
    unsetCursor();
    Q_EMIT linkHovered(QString());
    if (wasOsc8)
        Q_EMIT hyperlinkHovered(QString());
    update();
}

void TerminalWidget::updateHyperlinkHoverState(const QPoint &pos, bool changeCursor) {
    const LinkRange range = linkRangeAtPosition(pos);
    const QString uri = range.uri;
    if (uri != m_hoverLink.uri || range.startCol != m_hoverLink.startCol || range.endCol != m_hoverLink.endCol
        || range.screenRow != m_hoverLink.screenRow || range.osc8 != m_hoverLink.osc8) {
        const bool previousOsc8 = m_hoverLinkActive && m_hoverLink.osc8;
        m_hoverLink = range;
        m_hoverLinkActive = range.isValid();
        m_hoverHyperlinkUri = range.osc8 ? uri : QString();
        if (changeCursor) {
            if (uri.isEmpty()) {
                unsetCursor();
            } else {
                setCursor(Qt::PointingHandCursor);
            }
        }
        Q_EMIT linkHovered(uri);
        if (range.osc8 || previousOsc8)
            Q_EMIT hyperlinkHovered(range.osc8 ? uri : QString());
        update();
    }
}

QImage TerminalWidget::renderSnapshot(const QSize &maximumSize) {
    if (isTerminalBusy())
        return m_backBuffer.scaled(maximumSize, Qt::KeepAspectRatio);
    if (!m_terminal || !m_renderState || size().isEmpty() || maximumSize.isEmpty())
        return {};
    const QSize imageSize = size().scaled(maximumSize, Qt::KeepAspectRatio);
    if (imageSize.isEmpty())
        return {};
    QImage image(imageSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.scale(qreal(imageSize.width()) / width(), qreal(imageSize.height()) / height());
    painter.setFont(m_font);
    renderTerminal(painter);
    renderOverlays(painter);
    return image;
}

void TerminalWidget::paintEvent(QPaintEvent *event) {
    if (m_engineBusy) {
        QPainter painter(this);
        painter.drawImage(QPoint(0, 0), m_backBuffer);
        return;
    }
    (void)event;
    if (!m_terminal || !m_renderState)
        return;

    QPainter painter(this);
    painter.setFont(m_font);

    renderTerminal(painter);
    renderOverlays(painter);
    renderPreeditText(painter);
}

void TerminalWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (window() != this)
        window()->installEventFilter(this);
    update();
}

void TerminalWidget::hideEvent(QHideEvent *event) {
    m_kittyAnimationTimer->stop();
    QWidget::hideEvent(event);
}

void TerminalWidget::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        if (!canAnimateKittyImages())
            m_kittyAnimationTimer->stop();
        else
            update();
    }
}

bool TerminalWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == window() && event->type() == QEvent::WindowStateChange) {
        if (!canAnimateKittyImages())
            m_kittyAnimationTimer->stop();
        else
            update();
    }
    return QWidget::eventFilter(watched, event);
}

bool TerminalWidget::canAnimateKittyImages() const {
    return m_terminal && !m_kittyAnimationsStopped && isVisible() && !window()->isMinimized();
}

void TerminalWidget::clearKittyImages() {
    m_kittyAnimationTimer->stop();
    m_kittyAnimationDeadline.reset();
    m_kittyImages.clear();
    m_kittyImageCache.clear();
    m_kittyPlacementsGeneration.reset();
}

void TerminalWidget::tickKittyAnimations() {
    if (m_clipboardConsent)
        return;
    m_kittyAnimationDeadline.reset();
    m_kittyAnimationTimer->stop();
    if (!canAnimateKittyImages())
        return;

    GhosttyKittyGraphics graphics = nullptr;
    if (ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_KITTY_GRAPHICS, &graphics) != GHOSTTY_SUCCESS
        || !graphics)
        return;
    uint64_t before = 0;
    if (ghostty_kitty_graphics_get(graphics, GHOSTTY_KITTY_GRAPHICS_DATA_GENERATION, &before) != GHOSTTY_SUCCESS)
        return;
    uint64_t next = 0;
    const GhosttyResult result =
        ghostty_kitty_graphics_animation_tick(graphics, static_cast<uint64_t>(m_kittyAnimationClock.elapsed()), &next);
    if (result == GHOSTTY_SUCCESS)
        m_kittyAnimationDeadline = next;
    else if (result != GHOSTTY_NO_VALUE)
        qCWarning(terminalLog) << "Failed to advance Kitty image animation" << result;
    uint64_t after = 0;
    if (ghostty_kitty_graphics_get(graphics, GHOSTTY_KITTY_GRAPHICS_DATA_GENERATION, &after) == GHOSTTY_SUCCESS
        && before != after)
        m_renderStateDirty = true;
}

void TerminalWidget::scheduleKittyAnimation() {
    if (!canAnimateKittyImages() || m_kittyImages.isEmpty() || !m_kittyAnimationDeadline)
        return;
    const uint64_t now = static_cast<uint64_t>(m_kittyAnimationClock.elapsed());
    const uint64_t delay = *m_kittyAnimationDeadline > now ? *m_kittyAnimationDeadline - now : 0;
    m_kittyAnimationTimer->start(static_cast<int>(qBound<uint64_t>(8, delay, std::numeric_limits<int>::max())));
}

bool TerminalWidget::syncRenderState() const {
    if (m_clipboardConsent)
        return false;
    if (!m_renderStateDirty) {
        return true;
    }

    bool synchronizedOutput = false;
    if (terminalModeGet(m_terminal, GHOSTTY_MODE_SYNCHRONIZED_OUTPUT, &synchronizedOutput) == GHOSTTY_SUCCESS
        && synchronizedOutput) {
        if (!m_synchronizedOutputTimeoutTimer->isActive())
            m_synchronizedOutputTimeoutTimer->start();
        return true;
    }

    m_synchronizedOutputTimeoutTimer->stop();
    GhosttyResult err = ghostty_render_state_update(m_renderState, m_terminal);
    if (err != GHOSTTY_SUCCESS) {
        return false;
    }

#ifdef QTGHOSTTY_TESTING
    ++m_debugRenderStateUpdateCount;
#endif
    m_renderStateDirty = false;
    return true;
}

bool TerminalWidget::ensureBackBuffer() {
    const qreal devicePixelRatio = devicePixelRatioF();
    const QRect contentRect = terminalContentRect();
    const QSize pixelSize(qMax(1, qRound(contentRect.width() * devicePixelRatio)),
                          qMax(1, qRound(contentRect.height() * devicePixelRatio)));
    if (pixelSize.isEmpty()) {
        m_backBuffer = QImage();
        return false;
    }

    if (m_backBuffer.size() == pixelSize && qFuzzyCompare(m_backBuffer.devicePixelRatio(), devicePixelRatio)) {
        return false;
    }

    m_backBuffer = QImage(pixelSize, QImage::Format_ARGB32_Premultiplied);
    m_backBuffer.setDevicePixelRatio(devicePixelRatio);
    m_backBuffer.fill(Qt::transparent);
    return true;
}

void TerminalWidget::renderTerminal(QPainter &painter) {
    bool synchronizedOutput = false;
    const bool holdingFrame =
        terminalModeGet(m_terminal, GHOSTTY_MODE_SYNCHRONIZED_OUTPUT, &synchronizedOutput) == GHOSTTY_SUCCESS
        && synchronizedOutput;
    if (holdingFrame)
        m_kittyAnimationTimer->stop();
    else
        tickKittyAnimations();
    if (!syncRenderState())
        return;

    GhosttyResult err = GHOSTTY_SUCCESS;
    GhosttyRenderStateColors colors = GHOSTTY_INIT_SIZED(GhosttyRenderStateColors);
    err = ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_COLORS, &colors);
    if (err != GHOSTTY_SUCCESS)
        return;

    const QColor bgWithAlpha(colors.background.r, colors.background.g, colors.background.b, qRound(m_opacity * 255));

    const QRect contentRect = terminalContentRect();
    const QPoint contentOrigin = contentRect.topLeft();
    const QRect widgetRect = rect();
    if (contentRect != widgetRect) {
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (contentRect.top() > widgetRect.top())
            painter.fillRect(
                QRect(widgetRect.left(), widgetRect.top(), widgetRect.width(), contentRect.top() - widgetRect.top()),
                bgWithAlpha);
        if (contentRect.bottom() < widgetRect.bottom())
            painter.fillRect(QRect(widgetRect.left(), contentRect.bottom() + 1, widgetRect.width(),
                                   widgetRect.bottom() - contentRect.bottom()),
                             bgWithAlpha);
        if (contentRect.left() > widgetRect.left())
            painter.fillRect(QRect(widgetRect.left(), contentRect.top(), contentRect.left() - widgetRect.left(),
                                   contentRect.height()),
                             bgWithAlpha);
        if (contentRect.right() < widgetRect.right())
            painter.fillRect(QRect(contentRect.right() + 1, contentRect.top(), widgetRect.right() - contentRect.right(),
                                   contentRect.height()),
                             bgWithAlpha);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    err = ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR, &m_rowIter);
    if (err != GHOSTTY_SUCCESS)
        return;

    const bool imagesChanged = !holdingFrame && prepareKittyImages();
    if (!holdingFrame)
        scheduleKittyAnimation();
    const bool bufferRecreated = ensureBackBuffer();
    if (m_backBuffer.isNull())
        return;

    GhosttyRenderStateDirty dirtyState = GHOSTTY_RENDER_STATE_DIRTY_FULL;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_DIRTY, &dirtyState);

    const int currentViewportOffset = viewportScrollState().offset;
    const bool viewportChanged = currentViewportOffset != m_backBufferViewportOffset;
    const bool fullRedraw = bufferRecreated || viewportChanged || imagesChanged || !m_kittyImages.isEmpty()
                            || (dirtyState == GHOSTTY_RENDER_STATE_DIRTY_FULL);
    if (!fullRedraw && dirtyState == GHOSTTY_RENDER_STATE_DIRTY_FALSE) {
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(contentOrigin, m_backBuffer);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        return;
    }

    QPainter backPainter(&m_backBuffer);
    backPainter.setFont(m_font);
    if (fullRedraw) {
        backPainter.setCompositionMode(QPainter::CompositionMode_Source);
        backPainter.fillRect(QRect(QPoint(0, 0), contentRect.size()), bgWithAlpha);
        backPainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

#ifdef QTGHOSTTY_TESTING
    m_debugLastFrameRenderedRowCount = 0;
    m_debugLastFrameDirtyRowCount = 0;
    m_debugLastFrameWasFullRedraw = fullRedraw;
    m_debugLastFrameTextRunCount = 0;
    m_debugLastFrameLineDrawCount = 0;
    m_debugLastFrameEmojiFallbackDrawCount = 0;
#endif

    renderKittyGraphicsLayer(backPainter, GHOSTTY_IMAGE_LAYER_BELOW_BACKGROUND);

    int y = 0;
    while (ghostty_render_state_row_iterator_next(m_rowIter)) {
        bool rowDirty = true;
        ghostty_render_state_row_get(m_rowIter, GHOSTTY_RENDER_STATE_ROW_DATA_DIRTY, &rowDirty);
        if (!fullRedraw && !rowDirty) {
            y += m_cellHeight;
            continue;
        }
#ifdef QTGHOSTTY_TESTING
        if (rowDirty)
            ++m_debugLastFrameDirtyRowCount;
        ++m_debugLastFrameRenderedRowCount;
#endif

        renderRow(backPainter, y, colors, RowRenderPass::Background);

        y += m_cellHeight;
    }

    renderKittyGraphicsLayer(backPainter, GHOSTTY_IMAGE_LAYER_BELOW_TEXT);

    err = ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR, &m_rowIter);
    if (err != GHOSTTY_SUCCESS)
        return;

    y = 0;
    while (ghostty_render_state_row_iterator_next(m_rowIter)) {
        bool rowDirty = true;
        ghostty_render_state_row_get(m_rowIter, GHOSTTY_RENDER_STATE_ROW_DATA_DIRTY, &rowDirty);
        if (!fullRedraw && !rowDirty) {
            y += m_cellHeight;
            continue;
        }

        renderRow(backPainter, y, colors, RowRenderPass::Text);

        bool clean = false;
        ghostty_render_state_row_set(m_rowIter, GHOSTTY_RENDER_STATE_ROW_OPT_DIRTY, &clean);

        y += m_cellHeight;
    }
    renderKittyGraphicsLayer(backPainter, GHOSTTY_IMAGE_LAYER_ABOVE_TEXT);
    GhosttyRenderStateDirty cleanState = GHOSTTY_RENDER_STATE_DIRTY_FALSE;
    ghostty_render_state_set(m_renderState, GHOSTTY_RENDER_STATE_OPT_DIRTY, &cleanState);
    m_backBufferViewportOffset = currentViewportOffset;
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(contentOrigin, m_backBuffer);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

bool TerminalWidget::prepareKittyImages() {
    uint64_t placementGeneration = 0;
    GhosttyResult result = ghostty_render_state_get(
        m_renderState, GHOSTTY_RENDER_STATE_DATA_IMAGE_PLACEMENTS_GENERATION, &placementGeneration);
    if (result != GHOSTTY_SUCCESS)
        return false;
    result = ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_IMAGE_ITERATOR, &m_imageIter);
    if (result != GHOSTTY_SUCCESS)
        return false;

    GhosttyKittyGraphics graphics = nullptr;
    result = ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_KITTY_GRAPHICS, &graphics);
    if (result != GHOSTTY_SUCCESS || !graphics)
        return false;

    QVector<KittyImagePlacement> placements;
    QSet<quint64> needed;
    while (ghostty_render_state_image_iterator_next(m_imageIter)) {
        GhosttyImageProtocol protocol = GHOSTTY_IMAGE_PROTOCOL_KITTY;
        uint32_t imageId = 0;
        uint64_t generation = 0;
        GhosttyImageLayer layer = GHOSTTY_IMAGE_LAYER_ABOVE_TEXT;
        int32_t z = 0, col = 0, row = 0;
        uint32_t offsetX = 0, offsetY = 0, width = 0, height = 0;
        uint32_t sourceX = 0, sourceY = 0, sourceWidth = 0, sourceHeight = 0;
        constexpr GhosttyRenderStateImageData keys[] = {
            GHOSTTY_RENDER_STATE_IMAGE_DATA_PROTOCOL,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_IMAGE_ID,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_IMAGE_GENERATION,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_LAYER,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_Z,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_VIEWPORT_COL,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_VIEWPORT_ROW,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_CELL_OFFSET_X,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_CELL_OFFSET_Y,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_PIXEL_WIDTH,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_PIXEL_HEIGHT,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_SOURCE_X,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_SOURCE_Y,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_SOURCE_WIDTH,
            GHOSTTY_RENDER_STATE_IMAGE_DATA_SOURCE_HEIGHT,
        };
        void *values[] = {&protocol, &imageId, &generation, &layer,   &z,       &col,         &row,         &offsetX,
                          &offsetY,  &width,   &height,     &sourceX, &sourceY, &sourceWidth, &sourceHeight};
        size_t written = 0;
        result = ghostty_render_state_image_get_multi(m_imageIter, std::size(keys), keys, values, &written);
        if (result != GHOSTTY_SUCCESS || written != std::size(keys)) {
            qCWarning(terminalLog) << "Failed to read render-state image placement" << result << written;
            continue;
        }
        if (protocol != GHOSTTY_IMAGE_PROTOCOL_KITTY || !width || !height || !sourceWidth || !sourceHeight)
            continue;
        const quint64 key = (quint64(protocol) << 32) | imageId;
        const GhosttyKittyGraphicsImage image = ghostty_kitty_graphics_image(graphics, imageId);
        if (!image || imageForKittyImage(image, key, generation).isNull())
            continue;
        needed.insert(key);
        placements.append(
            {key, generation, layer, z, QRectF(sourceX, sourceY, sourceWidth, sourceHeight),
             QRectF(qreal(col) * m_cellWidth + offsetX, qreal(row) * m_cellHeight + offsetY, width, height)});
    }
    std::stable_sort(placements.begin(), placements.end(),
                     [](const auto &a, const auto &b) { return a.layer != b.layer ? a.layer < b.layer : a.z < b.z; });
    const bool changed = !m_kittyPlacementsGeneration || *m_kittyPlacementsGeneration != placementGeneration
                         || placements != m_kittyImages;
    m_kittyPlacementsGeneration = placementGeneration;
    m_kittyImages = std::move(placements);
    for (auto it = m_kittyImageCache.begin(); it != m_kittyImageCache.end();) {
        if (!needed.contains(it.key()))
            it = m_kittyImageCache.erase(it);
        else
            ++it;
    }
    return changed;
}

void TerminalWidget::renderKittyGraphicsLayer(QPainter &painter, GhosttyImageLayer layer) {
    painter.save();
    painter.setClipRect(QRect(QPoint(0, 0), terminalContentRect().size()), Qt::IntersectClip);
    for (const auto &placement : m_kittyImages) {
        if (placement.layer == layer) {
            const auto image = m_kittyImageCache.constFind(placement.key);
            if (image != m_kittyImageCache.constEnd())
                painter.drawImage(placement.target, image->pixels, placement.source);
        }
    }
    painter.restore();
}

QImage TerminalWidget::imageForKittyImage(GhosttyKittyGraphicsImage image, quint64 key, uint64_t generation) {
    const auto cached = m_kittyImageCache.constFind(key);
    if (cached != m_kittyImageCache.constEnd() && cached->generation == generation)
        return cached->pixels;

    uint32_t width = 0;
    uint32_t height = 0;
    GhosttyKittyImageFormat format = GHOSTTY_KITTY_IMAGE_FORMAT_RGBA;
    GhosttyKittyImageCompression compression = GHOSTTY_KITTY_IMAGE_COMPRESSION_NONE;
    // PIXELS fails with GHOSTTY_NO_VALUE until the pixels arrive, so a
    // placement of a partially transmitted image is skipped.
    GhosttyString pixels{};
    constexpr GhosttyKittyGraphicsImageData kImageDataKeys[] = {
        GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_WIDTH,  GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_HEIGHT,
        GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_FORMAT, GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_COMPRESSION,
        GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_PIXELS,
    };
    void *imageDataValues[] = {&width, &height, &format, &compression, &pixels};
    size_t written = 0;
    if (ghostty_kitty_graphics_image_get_multi(image, std::size(kImageDataKeys), kImageDataKeys, imageDataValues,
                                               &written)
            != GHOSTTY_SUCCESS
        || written != std::size(kImageDataKeys) || width == 0 || height == 0 || !pixels.ptr
        || compression != GHOSTTY_KITTY_IMAGE_COMPRESSION_NONE) {
        return {};
    }

    const uint8_t *const data = pixels.ptr;
    const size_t dataLen = pixels.len;

    QImage qtImage;
    const qsizetype w = static_cast<qsizetype>(width);
    const qsizetype h = static_cast<qsizetype>(height);
    switch (format) {
        case GHOSTTY_KITTY_IMAGE_FORMAT_RGB: {
            const qsizetype stride = w * 3;
            if (dataLen < static_cast<size_t>(stride * h))
                return {};
            qtImage = QImage(data, static_cast<int>(width), static_cast<int>(height), static_cast<int>(stride),
                             QImage::Format_RGB888)
                          .copy();
            break;
        }
        case GHOSTTY_KITTY_IMAGE_FORMAT_RGBA: {
            const qsizetype stride = w * 4;
            if (dataLen < static_cast<size_t>(stride * h))
                return {};
            qtImage = QImage(data, static_cast<int>(width), static_cast<int>(height), static_cast<int>(stride),
                             QImage::Format_RGBA8888)
                          .copy();
            break;
        }
        case GHOSTTY_KITTY_IMAGE_FORMAT_GRAY: {
            const qsizetype stride = w;
            if (dataLen < static_cast<size_t>(stride * h))
                return {};
            qtImage = QImage(data, static_cast<int>(width), static_cast<int>(height), static_cast<int>(stride),
                             QImage::Format_Grayscale8)
                          .convertToFormat(QImage::Format_RGBA8888);
            break;
        }
        case GHOSTTY_KITTY_IMAGE_FORMAT_GRAY_ALPHA: {
            const qsizetype stride = w * 2;
            if (dataLen < static_cast<size_t>(stride * h))
                return {};
            qtImage = QImage(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGBA8888);
            for (uint32_t y = 0; y < height; ++y) {
                auto *dst = qtImage.scanLine(static_cast<int>(y));
                const uint8_t *src = data + static_cast<size_t>(y) * static_cast<size_t>(stride);
                for (uint32_t x = 0; x < width; ++x) {
                    dst[x * 4 + 0] = src[x * 2 + 0];
                    dst[x * 4 + 1] = src[x * 2 + 0];
                    dst[x * 4 + 2] = src[x * 2 + 0];
                    dst[x * 4 + 3] = src[x * 2 + 1];
                }
            }
            break;
        }
        default:
            return {};
    }

    if (!qtImage.isNull()) {
#ifdef QTGHOSTTY_TESTING
        ++m_debugKittyImageConversionCount;
#endif
        m_kittyImageCache.insert(key, {generation, qtImage});
    }
    return qtImage;
}

TerminalWidget::EmojiRenderMode TerminalWidget::emojiRenderMode() const {
#ifdef QTGHOSTTY_TESTING
    if (m_forcedEmojiRenderMode)
        return *m_forcedEmojiRenderMode;
#endif

    if (!m_detectedEmojiRenderMode) {
        m_detectedEmojiRenderMode =
            qtCanRenderColorEmoji(m_font) ? EmojiRenderMode::QtNative : EmojiRenderMode::CustomFallback;
    }
    return *m_detectedEmojiRenderMode;
}

QImage TerminalWidget::emojiFallbackCellImage(QPainter &painter, const QRect &cellRect, const QString &text) {
    const std::optional<QVector<uint>> codepoints = emojiCodepoints(QStringView(text));
    if (!codepoints)
        return {};

    const qreal devicePixelRatio = painter.device()->devicePixelRatioF();
    QStringList cacheCodepoints;
    cacheCodepoints.reserve(codepoints->size());
    for (uint codepoint : *codepoints)
        cacheCodepoints.append(QString::number(codepoint, 16));
    const QString cacheKey = QStringLiteral("%1:%2x%3@%4")
                                 .arg(cacheCodepoints.join(QLatin1Char('-')), QString::number(cellRect.width()),
                                      QString::number(cellRect.height()), QString::number(devicePixelRatio, 'f', 2));

    QImage emojiImage = m_emojiImageCache.value(cacheKey);
    if (!emojiImage.isNull()) {
        m_emojiImageCacheOrder.removeAll(cacheKey);
        m_emojiImageCacheOrder.append(cacheKey);
    }
    if (emojiImage.isNull()) {
        emojiImage =
            EmojiFreeTypeRenderer::instance().render(*codepoints, qRound(cellRect.height() * devicePixelRatio));
        if (emojiImage.isNull())
            return {};

        emojiImage.setDevicePixelRatio(devicePixelRatio);
        const QSizeF logicalSize = emojiImage.size() / devicePixelRatio;
        // The warning sign uses a tighter inset and is allowed to borrow the following
        // blank cell, so it stays close to its natural size. Other emoji are confined to a
        // single narrow cell. A 4px horizontal inset previously shrank those single-cell
        // emoji to a small fraction of the cell width. A 1.5px horizontal inset makes
        // ordinary emoji modestly larger while retaining visible separation from adjacent
        // CJK text and punctuation.
        const bool warningSign = isWarningSignEmoji(*codepoints);
        const qreal kEmojiHorizontalInset = warningSign ? 1.0 : 1.5;
        const qreal kEmojiVerticalInset = warningSign ? 1.0 : 2.0;
        const QSizeF targetSize(qMax<qreal>(1.0, cellRect.width() - kEmojiHorizontalInset * 2.0),
                                qMax<qreal>(1.0, cellRect.height() - kEmojiVerticalInset * 2.0));
        if (logicalSize.width() > targetSize.width() || logicalSize.height() > targetSize.height()) {
            const QSize scaledDeviceSize =
                (logicalSize.scaled(targetSize, Qt::KeepAspectRatio) * devicePixelRatio).toSize();
            emojiImage = emojiImage.scaled(scaledDeviceSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            emojiImage.setDevicePixelRatio(devicePixelRatio);
        }

        m_emojiImageCache.insert(cacheKey, emojiImage);
        m_emojiImageCacheOrder.append(cacheKey);
        constexpr qsizetype kMaxEmojiCacheEntries = 256;
        while (m_emojiImageCacheOrder.size() > kMaxEmojiCacheEntries) {
            const QString oldestKey = m_emojiImageCacheOrder.takeFirst();
            m_emojiImageCache.remove(oldestKey);
        }
    }

    QImage cellImage(QSize(qCeil(cellRect.width() * devicePixelRatio), qCeil(cellRect.height() * devicePixelRatio)),
                     QImage::Format_ARGB32_Premultiplied);
    cellImage.setDevicePixelRatio(devicePixelRatio);
    cellImage.fill(Qt::transparent);

    QPainter cellPainter(&cellImage);
    const QSizeF logicalSize = emojiImage.size() / emojiImage.devicePixelRatio();
    const QPointF topLeft((cellRect.width() - logicalSize.width()) / 2.0,
                          (cellRect.height() - logicalSize.height()) / 2.0);
    cellPainter.drawImage(topLeft, emojiImage);
    cellPainter.end();

    return cellImage;
}

bool TerminalWidget::drawEmojiFallback(QPainter &painter, const QRect &cellRect, const QString &text) {
    const QImage cellImage = emojiFallbackCellImage(painter, cellRect, text);
    if (cellImage.isNull())
        return false;

    painter.drawImage(QRectF(cellRect), cellImage);
#ifdef QTGHOSTTY_TESTING
    ++m_debugLastFrameEmojiFallbackDrawCount;
#endif
    return true;
}

void TerminalWidget::renderRow(QPainter &painter, int y, const GhosttyRenderStateColors &colors, RowRenderPass pass) {
    if (ghostty_render_state_row_get(m_rowIter, GHOSTTY_RENDER_STATE_ROW_DATA_CELLS, &m_rowCells) != GHOSTTY_SUCCESS)
        return;

    const bool drawBackground = pass == RowRenderPass::Background || pass == RowRenderPass::Full;
    const bool drawText = pass == RowRenderPass::Text || pass == RowRenderPass::Full;
    m_rowCodepoints.clear();
    if (drawText) {
        // Symbol glyph sizing looks at neighboring cells, so collect the row's
        // codepoints first. Re-fetching the cells handle rewinds the iterator.
        while (ghostty_render_state_row_cells_next(m_rowCells)) {
            GhosttyCell rawCell = 0;
            uint32_t codepoint = 0;
            if (ghostty_render_state_row_cells_get(m_rowCells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW, &rawCell)
                == GHOSTTY_SUCCESS)
                ghostty_cell_get(rawCell, GHOSTTY_CELL_DATA_CODEPOINT, &codepoint);
            m_rowCodepoints.append(codepoint);
        }
        if (ghostty_render_state_row_get(m_rowIter, GHOSTTY_RENDER_STATE_ROW_DATA_CELLS, &m_rowCells)
            != GHOSTTY_SUCCESS)
            return;
    }
    const QColor defaultBackground(colors.background.r, colors.background.g, colors.background.b,
                                   qRound(m_opacity * 255));
    const QColor defaultForeground(colors.foreground.r, colors.foreground.g, colors.foreground.b);
    if (drawBackground) {
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(0, y, terminalContentRect().width(), m_cellHeight, defaultBackground);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    constexpr GhosttyRenderStateRowCellsData kCellDataKeys[] = {
        GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW,
        GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_STYLE,
        GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_LEN,
    };

    const QFont *activeFont = nullptr;
    QColor activeForeground;
    struct TextRun {
        QString text;
        QVector<QString> cellTexts;
        int x = 0;
        int cells = 0;
        const QFont *font = nullptr;
        QColor foreground;
        QColor decorationColor;
        int underline = GHOSTTY_SGR_UNDERLINE_NONE;
        bool strikethrough = false;
        bool overline = false;
    };
    struct EmojiOverlayCell {
        QString text;
        QColor background;
        QColor decorationColor;
        int underline = GHOSTTY_SGR_UNDERLINE_NONE;
        bool strikethrough = false;
        bool overline = false;
        int x = 0;
        int cells = 1;
    };
    QVector<EmojiOverlayCell> emojiOverlayCells;
    QSet<int> emptyCellXs;
    const auto appendEmojiOverlayCell = [&](const QString &text, int cellX, int cells, const QColor &background,
                                            const QColor &decorationColor, int underline, bool strikethrough,
                                            bool overline) {
        if (emojiRenderMode() != EmojiRenderMode::CustomFallback)
            return;
        const QVector<uint> codepoints = emojiOverlayCodepoints(QStringView(text));
        if (allEmojiClusterCodepoints(codepoints))
            emojiOverlayCells.push_back(
                {text, background, decorationColor, underline, strikethrough, overline, cellX, cells});
    };
    const auto drawTextDecorations = [&](int x, int cells, const QColor &color, int underline, bool strikethrough,
                                         bool overline) {
        if (underline == GHOSTTY_SGR_UNDERLINE_NONE && !strikethrough && !overline)
            return;

        const QPen previousPen = painter.pen();
        QPen pen(color);
        switch (underline) {
            case GHOSTTY_SGR_UNDERLINE_DOTTED:
                pen.setStyle(Qt::DotLine);
                break;
            case GHOSTTY_SGR_UNDERLINE_DASHED:
                pen.setStyle(Qt::DashLine);
                break;
            default:
                pen.setStyle(Qt::SolidLine);
                break;
        }
        painter.setPen(pen);

        const int right = x + cells * m_cellWidth - 1;
        if (overline)
            painter.drawLine(x, y + 1, right, y + 1);
        if (strikethrough)
            painter.drawLine(x, y + m_cellHeight / 2, right, y + m_cellHeight / 2);
        if (underline != GHOSTTY_SGR_UNDERLINE_NONE) {
            const int underlineY = qMin(y + m_cellHeight - 1, y + m_fontAscent + 2);
            painter.drawLine(x, underlineY, right, underlineY);
            if (underline == GHOSTTY_SGR_UNDERLINE_DOUBLE)
                painter.drawLine(x, qMin(y + m_cellHeight - 1, underlineY + 2), right,
                                 qMin(y + m_cellHeight - 1, underlineY + 2));
        }
        painter.setPen(previousPen);
    };
    const auto drawClippedCellText = [&](int textX, int cells, const QString &text) {
        painter.save();
        const std::optional<uint32_t> emojiCodepoint = firstEmojiCodepoint(QStringView(text));
        const int symbolCells = cells == 1 && !emojiCodepoint && isSingleNonAsciiCodepoint(QStringView(text))
                                    ? symbolGlyphCellSpan(m_rowCodepoints, textX / m_cellWidth)
                                    : 0;
        const int visibleCells = emojiRenderMode() == EmojiRenderMode::CustomFallback && emojiCodepoint
                                     ? fallbackEmojiCellSpan(cells > 1)
                                     : qMax(cells, symbolCells);
        const QRect cellRect(textX, y, visibleCells * m_cellWidth, m_cellHeight);
        painter.setClipRect(cellRect, Qt::IntersectClip);
        if (emojiVariationSelectorPlaceholderCodepoint(QStringView(text))) {
            painter.restore();
            return;
        }
        if (emojiRenderMode() == EmojiRenderMode::CustomFallback && emojiCodepoint
            && drawEmojiFallback(painter, cellRect, text)) {
            painter.restore();
            return;
        }

        QFont drawFont = painter.font();
        QFontMetricsF metrics(drawFont);
        const bool isBraillePattern = isBraillePatternCodepoint(QStringView(text));
        const QString fitReference = isBraillePattern ? QString(QChar(0x28FF)) : text;
        QRectF fitInkBounds = metrics.tightBoundingRect(fitReference);
        const bool isEmojiText = singleEmojiCodepoint(QStringView(text)).has_value();
        // Only fit glyphs whose advance or ink genuinely exceeds the cell. The earlier
        // predicate (inkBounds.right() >= m_cellWidth - 1, inkBounds.left() < 0, ...) fired
        // for almost every ASCII glyph once the font was zoomed, because m_cellWidth is a
        // rounded integer while tightBoundingRect() returns subpixel floats. That pulled
        // plain text into the per-character rescale branch below, where each letter was
        // drawn at a different pointSize and a line of text looked distorted. Ordinary
        // ASCII and cell-filling Block Elements keep their native advance. Braille Patterns
        // use the all-dots glyph as one shared fitting reference so animation frames keep a
        // stable point size and baseline. Emoji presentation bases, other overflowing
        // non-ASCII single codepoints, and truly overflowing multi-code-unit graphemes still
        // need fitting; everything else keeps the native advance with the cellRect clip above
        // guarding against overflow into the next cell.
        const int fitWidth = qMax(1, symbolCells) * m_cellWidth;
        const bool overflowsCell =
            metrics.horizontalAdvance(fitReference) > fitWidth || fitInkBounds.width() > fitWidth;
        const bool overflowingSingleCodepoint = isSingleNonAsciiCodepoint(QStringView(text))
                                                && !isBlockElementCodepoint(QStringView(text)) && overflowsCell;
        const bool needsFit = isEmojiText || overflowingSingleCodepoint || (text.size() > 1 && overflowsCell);
        if (cells == 1 && needsFit) {
            // Symbols already lose most of their size to a one-cell fit, so they
            // use the full cell width and are only ever shrunk.
            const qreal horizontalInset = symbolCells > 0 ? 0.0 : 2.0;
            const qreal targetWidth = qMax<qreal>(1.0, cellRect.width() - horizontalInset);
            const qreal targetHeight = qMax<qreal>(1.0, m_cellHeight - 2.0);
            qreal scale = qMin(targetWidth / qMax<qreal>(1.0, fitInkBounds.width()),
                               targetHeight / qMax<qreal>(1.0, fitInkBounds.height()));
            if (symbolCells > 0)
                scale = qMin<qreal>(scale, 1.0);
            if (drawFont.pixelSize() > 0) {
                drawFont.setPixelSize(qMax(1, static_cast<int>(std::floor(drawFont.pixelSize() * scale))));
            } else {
                drawFont.setPointSizeF(qMax<qreal>(1.0, drawFont.pointSizeF() * scale));
            }
            painter.setFont(drawFont);
            metrics = QFontMetricsF(drawFont);
            fitInkBounds = metrics.tightBoundingRect(fitReference);

            const qreal fittedX = cellRect.x() + (cellRect.width() - fitInkBounds.width()) / 2.0 - fitInkBounds.left();
            const qreal fittedBaseline =
                cellRect.y() + (cellRect.height() - fitInkBounds.height()) / 2.0 - fitInkBounds.top();

            const qreal devicePixelRatio = painter.device()->devicePixelRatioF();
            QImage cellImage(
                QSize(qCeil(cellRect.width() * devicePixelRatio), qCeil(cellRect.height() * devicePixelRatio)),
                QImage::Format_ARGB32_Premultiplied);
            cellImage.setDevicePixelRatio(devicePixelRatio);
            cellImage.fill(Qt::transparent);

            QPainter cellPainter(&cellImage);
            cellPainter.setFont(drawFont);
            cellPainter.setPen(painter.pen());
            cellPainter.setRenderHint(QPainter::TextAntialiasing, painter.testRenderHint(QPainter::TextAntialiasing));
            cellPainter.drawText(QPointF(fittedX - cellRect.x(), fittedBaseline - cellRect.y()), text);
            cellPainter.end();

            painter.drawImage(QRectF(cellRect), cellImage);
        } else {
            painter.drawText(textX, y + m_fontAscent, text);
        }
        painter.restore();
    };
    const auto drawClippedCenteredCellText = [&](int textX, int cells, const QString &text) {
        painter.save();
        painter.setClipRect(QRect(textX, y, cells * m_cellWidth, m_cellHeight), Qt::IntersectClip);
        painter.drawText(QRectF(textX, y, cells * m_cellWidth, m_cellHeight), Qt::AlignCenter | Qt::TextSingleLine,
                         text);
        painter.restore();
    };
    TextRun textRun;
    const auto flushTextRun = [&]() {
        if (textRun.text.isEmpty())
            return;

        if (activeFont != textRun.font) {
            painter.setFont(*textRun.font);
            activeFont = textRun.font;
        }
        if (activeForeground != textRun.foreground) {
            painter.setPen(textRun.foreground);
            activeForeground = textRun.foreground;
        }

        painter.setLayoutDirection(Qt::LeftToRight);
        int cellX = textRun.x;
        for (int i = 0; i < textRun.cellTexts.size(); ++i) {
            const QString &cellText = textRun.cellTexts.at(i);
            if (emojiRenderMode() == EmojiRenderMode::CustomFallback && i + 1 < textRun.cellTexts.size()
                && isRegionalIndicatorText(QStringView(cellText))
                && isRegionalIndicatorText(QStringView(textRun.cellTexts.at(i + 1)))) {
                const QString flagText = cellText + textRun.cellTexts.at(i + 1);
                if (drawEmojiFallback(painter, QRect(cellX, y, m_cellWidth * 2, m_cellHeight), flagText)) {
                    cellX += m_cellWidth * 2;
                    ++i;
                    continue;
                }
            }
            drawClippedCellText(cellX, 1, cellText);
            cellX += m_cellWidth;
        }
        drawTextDecorations(textRun.x, textRun.cells, textRun.decorationColor, textRun.underline, textRun.strikethrough,
                            textRun.overline);
#ifdef QTGHOSTTY_TESTING
        ++m_debugLastFrameTextRunCount;
#endif
        textRun = {};
    };
    const auto appendTextRun = [&](int runX, const QFont *font, const QColor &foreground, const QColor &decorationColor,
                                   int underline, bool strikethrough, bool overline, const QString &text) {
        if (textRun.font == font && textRun.foreground == foreground && textRun.decorationColor == decorationColor
            && textRun.underline == underline && textRun.strikethrough == strikethrough && textRun.overline == overline
            && textRun.x + textRun.cells * m_cellWidth == runX) {
            textRun.text.append(text);
            textRun.cellTexts.append(text);
            ++textRun.cells;
            return;
        }

        flushTextRun();
        textRun.x = runX;
        textRun.font = font;
        textRun.foreground = foreground;
        textRun.decorationColor = decorationColor;
        textRun.underline = underline;
        textRun.strikethrough = strikethrough;
        textRun.overline = overline;
        textRun.text = text;
        textRun.cellTexts = {text};
        textRun.cells = 1;
    };
    const auto appendTextRunCodepoint = [&](int runX, const QFont *font, const QColor &foreground,
                                            const QColor &decorationColor, int underline, bool strikethrough,
                                            bool overline, uint32_t codepoint) {
        if (textRun.font != font || textRun.foreground != foreground || textRun.decorationColor != decorationColor
            || textRun.underline != underline || textRun.strikethrough != strikethrough || textRun.overline != overline
            || textRun.x + textRun.cells * m_cellWidth != runX) {
            flushTextRun();
            textRun.x = runX;
            textRun.font = font;
            textRun.foreground = foreground;
            textRun.decorationColor = decorationColor;
            textRun.underline = underline;
            textRun.strikethrough = strikethrough;
            textRun.overline = overline;
        }

        QString cellText;
        appendCodepoint(cellText, codepoint);
        appendEmojiOverlayCell(cellText, runX, 1, defaultBackground, decorationColor, underline, strikethrough,
                               overline);
        if (codepoint == 0x20)
            emptyCellXs.insert(runX);
        if (emojiVariationSelectorPlaceholderCodepoint(QStringView(cellText)))
            return;
        appendCodepoint(textRun.text, codepoint);
        textRun.cellTexts.append(cellText);
        ++textRun.cells;
    };
    struct PendingRegionalIndicator {
        QString text;
        int x = 0;
        QColor decorationColor;
        int underline = GHOSTTY_SGR_UNDERLINE_NONE;
        bool strikethrough = false;
        bool overline = false;
        bool active = false;
    };
    PendingRegionalIndicator pendingRegionalIndicator;
    const auto flushPendingRegionalIndicator = [&]() {
        if (!pendingRegionalIndicator.active)
            return;

        if (drawEmojiFallback(painter, QRect(pendingRegionalIndicator.x, y, m_cellWidth, m_cellHeight),
                              pendingRegionalIndicator.text)) {
            drawTextDecorations(pendingRegionalIndicator.x, 1, pendingRegionalIndicator.decorationColor,
                                pendingRegionalIndicator.underline, pendingRegionalIndicator.strikethrough,
                                pendingRegionalIndicator.overline);
        }
        pendingRegionalIndicator = {};
    };
    const auto drawEmojiClusterOverlays = [&]() {
        for (int i = 0; i < emojiOverlayCells.size(); ++i) {
            const EmojiOverlayCell &startCell = emojiOverlayCells.at(i);
            QVector<uint> clusterCodepoints = emojiOverlayCodepoints(QStringView(startCell.text));
            if (!hasEmojiBaseCodepoint(clusterCodepoints))
                continue;

            QString clusterText = emojiOverlayText(QStringView(startCell.text));
            int clusterRight = startCell.x + startCell.cells * m_cellWidth;
            bool clusterHasJoiner = hasEmojiJoinerCodepoint(clusterCodepoints);
            QVector<uint> previousCodepoints = clusterCodepoints;
            int j = i + 1;
            while (j < emojiOverlayCells.size()) {
                const EmojiOverlayCell &nextCell = emojiOverlayCells.at(j);
                if (nextCell.x != clusterRight)
                    break;

                const QVector<uint> nextCodepoints = emojiOverlayCodepoints(QStringView(nextCell.text));
                if (!allEmojiClusterCodepoints(nextCodepoints))
                    break;

                const bool shouldJoin = endsWithZwJ(previousCodepoints) || startsWithEmojiJoiner(nextCodepoints)
                                        || (clusterHasJoiner && hasEmojiBaseCodepoint(nextCodepoints));
                if (!shouldJoin)
                    break;

                clusterText.append(emojiOverlayText(QStringView(nextCell.text)));
                clusterRight = nextCell.x + nextCell.cells * m_cellWidth;
                clusterHasJoiner = clusterHasJoiner || hasEmojiJoinerCodepoint(nextCodepoints);
                previousCodepoints = nextCodepoints;
                ++j;
            }

            if (!clusterHasJoiner)
                continue;

            const bool useFollowingBlankForWarning =
                j == i + 1 && isWarningSignEmoji(clusterCodepoints) && emptyCellXs.contains(clusterRight);
            if (useFollowingBlankForWarning)
                clusterRight += m_cellWidth;

            const int clusterWidth = qMax(m_cellWidth, clusterRight - startCell.x);
            const QRect clusterRect(startCell.x, y, clusterWidth, m_cellHeight);
            const QImage emojiImage = emojiFallbackCellImage(painter, clusterRect, clusterText);
            if (emojiImage.isNull())
                continue;

            painter.save();
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            for (int cellIndex = i; cellIndex < j; ++cellIndex) {
                const EmojiOverlayCell &cell = emojiOverlayCells.at(cellIndex);
                painter.fillRect(QRect(cell.x, y, cell.cells * m_cellWidth, m_cellHeight), cell.background);
            }
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.drawImage(QRectF(clusterRect), emojiImage);
            for (int cellIndex = i; cellIndex < j; ++cellIndex) {
                const EmojiOverlayCell &cell = emojiOverlayCells.at(cellIndex);
                drawTextDecorations(cell.x, cell.cells, cell.decorationColor, cell.underline, cell.strikethrough,
                                    cell.overline);
            }
            painter.restore();
#ifdef QTGHOSTTY_TESTING
            ++m_debugLastFrameEmojiFallbackDrawCount;
#endif
            i = j - 1;
        }
    };

    int x = 0;
    while (ghostty_render_state_row_cells_next(m_rowCells)) {
        GhosttyCell rawCell = 0;
        GhosttyStyle style{};
        uint32_t graphemeLen = 0;
        void *cellDataValues[] = {&rawCell, &style, &graphemeLen};
        size_t written = 0;
        const GhosttyResult multiResult = ghostty_render_state_row_cells_get_multi(
            m_rowCells, std::size(kCellDataKeys), kCellDataKeys, cellDataValues, &written);
        if (multiResult != GHOSTTY_SUCCESS || written != std::size(kCellDataKeys))
            continue;

        const bool styleInverse = style.flags & GHOSTTY_STYLE_FLAG_INVERSE;
        const bool styleBold = style.flags & GHOSTTY_STYLE_FLAG_BOLD;
        const bool styleItalic = style.flags & GHOSTTY_STYLE_FLAG_ITALIC;
        const bool styleFaint = style.flags & GHOSTTY_STYLE_FLAG_FAINT;
        const bool styleInvisible = style.flags & GHOSTTY_STYLE_FLAG_INVISIBLE;
        const bool styleStrikethrough = style.flags & GHOSTTY_STYLE_FLAG_STRIKETHROUGH;
        const bool styleOverline = style.flags & GHOSTTY_STYLE_FLAG_OVERLINE;
        const int styleUnderline = GHOSTTY_STYLE_UNDERLINE(style);

        GhosttyCellWide cellWide = GHOSTTY_CELL_WIDE_NARROW;
        ghostty_cell_get(rawCell, GHOSTTY_CELL_DATA_WIDE, &cellWide);
        const bool isWideHead = cellWide == GHOSTTY_CELL_WIDE_WIDE;
        const bool isWideTail = cellWide == GHOSTTY_CELL_WIDE_SPACER_TAIL || cellWide == GHOSTTY_CELL_WIDE_SPACER_HEAD;
        const int cellRenderWidth = isWideHead ? m_cellWidth * 2 : m_cellWidth;

        GhosttyColorRgb bgColor = colors.background;
        const bool hasBg =
            ghostty_render_state_row_cells_get(m_rowCells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_BG_COLOR, &bgColor)
            == GHOSTTY_SUCCESS;

        GhosttyColorRgb fgColor = colors.foreground;
        const bool hasFg =
            ghostty_render_state_row_cells_get(m_rowCells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_FG_COLOR, &fgColor)
            == GHOSTTY_SUCCESS;

        if (styleInverse) {
            std::swap(fgColor, bgColor);
            if (drawText)
                flushTextRun();
            if (drawBackground && !isWideTail)
                painter.fillRect(x, y, cellRenderWidth, m_cellHeight, QColor(bgColor.r, bgColor.g, bgColor.b));
        } else if (drawBackground && hasBg && !isWideTail) {
            if (drawText)
                flushTextRun();
            painter.fillRect(x, y, cellRenderWidth, m_cellHeight, QColor(bgColor.r, bgColor.g, bgColor.b));
        }

        if (!drawText) {
            x += m_cellWidth;
            continue;
        }

        const QFont *cachedFont = &m_font;
        if (styleBold && styleItalic)
            cachedFont = &m_fontBoldItalic;
        else if (styleBold)
            cachedFont = &m_fontBold;
        else if (styleItalic)
            cachedFont = &m_fontItalic;
        QColor cellForeground = (styleInverse || hasFg) ? QColor(fgColor.r, fgColor.g, fgColor.b) : defaultForeground;
        if (styleFaint)
            cellForeground = faintForeground(cellForeground, QColor(bgColor.r, bgColor.g, bgColor.b));
        QColor decorationColor = cellForeground;
        if (style.underline_color.tag == GHOSTTY_STYLE_COLOR_RGB) {
            const GhosttyColorRgb color = style.underline_color.value.rgb;
            decorationColor = QColor(color.r, color.g, color.b);
        }
        const QColor cellBackground =
            (styleInverse || hasBg) ? QColor(bgColor.r, bgColor.g, bgColor.b) : defaultBackground;

        uint32_t cellCodepoint = 0;
        if (ghostty_cell_get(rawCell, GHOSTTY_CELL_DATA_CODEPOINT, &cellCodepoint) == GHOSTTY_SUCCESS
            && cellCodepoint == 0x10EEEE) {
            flushTextRun();
            if (!styleInvisible)
                drawTextDecorations(x, isWideHead ? 2 : 1, decorationColor, styleUnderline, styleStrikethrough,
                                    styleOverline);
            x += m_cellWidth;
            continue;
        }

        if (!isWideHead && !isWideTail) {
            if (graphemeLen == 0) {
                emptyCellXs.insert(x);
                x += m_cellWidth;
                continue;
            }

            uint32_t codepoint = 0;
            const bool hasSingleCodepoint =
                graphemeLen == 1
                && ghostty_cell_get(rawCell, GHOSTTY_CELL_DATA_CODEPOINT, &codepoint) == GHOSTTY_SUCCESS
                && codepoint != 0;
            if (hasSingleCodepoint && !styleInvisible && boxDrawingEdges(codepoint) != BoxDrawNone) {
                flushTextRun();
                renderBoxDrawingCodepoint(painter, QRect(x, y, m_cellWidth, m_cellHeight), codepoint, cellForeground,
                                          styleBold);
                drawTextDecorations(x, 1, decorationColor, styleUnderline, styleStrikethrough, styleOverline);
#ifdef QTGHOSTTY_TESTING
                ++m_debugLastFrameLineDrawCount;
#endif
                x += m_cellWidth;
                continue;
            }
            if (!styleInverse && !hasBg && hasSingleCodepoint) {
                if (!styleInvisible)
                    appendTextRunCodepoint(x, cachedFont, cellForeground, decorationColor, styleUnderline,
                                           styleStrikethrough, styleOverline, codepoint);
                x += m_cellWidth;
                continue;
            }

            QString cellText;
            if (graphemeLen == 1) {
                if (hasSingleCodepoint) {
                    appendCodepoint(cellText, codepoint);
                } else {
                    cellText = textFromRenderCellGraphemes(m_rowCells, graphemeLen);
                }
            } else {
                cellText = textFromRenderCellGraphemes(m_rowCells, graphemeLen);
            }
            appendEmojiOverlayCell(cellText, x, 1, cellBackground, decorationColor, styleUnderline, styleStrikethrough,
                                   styleOverline);
            if (emojiVariationSelectorPlaceholderCodepoint(QStringView(cellText))) {
                x += m_cellWidth;
                continue;
            }

            if (styleInverse || hasBg) {
                if (!styleInvisible) {
                    if (activeFont != cachedFont) {
                        painter.setFont(*cachedFont);
                        activeFont = cachedFont;
                    }
                    if (activeForeground != cellForeground) {
                        painter.setPen(cellForeground);
                        activeForeground = cellForeground;
                    }

                    painter.setLayoutDirection(Qt::LeftToRight);
                    drawClippedCellText(x, 1, cellText);
                    drawTextDecorations(x, 1, decorationColor, styleUnderline, styleStrikethrough, styleOverline);
#ifdef QTGHOSTTY_TESTING
                    ++m_debugLastFrameTextRunCount;
#endif
                }
            } else {
                if (!styleInvisible)
                    appendTextRun(x, cachedFont, cellForeground, decorationColor, styleUnderline, styleStrikethrough,
                                  styleOverline, cellText);
            }
            x += m_cellWidth;
            continue;
        }

        flushTextRun();
        if (graphemeLen > 0 && !isWideTail && !styleInvisible) {
            const QString text = textFromRenderCellGraphemes(m_rowCells, graphemeLen);
            appendEmojiOverlayCell(text, x, isWideHead ? 2 : 1, cellBackground, decorationColor, styleUnderline,
                                   styleStrikethrough, styleOverline);
            if (emojiVariationSelectorPlaceholderCodepoint(QStringView(text))) {
                x += m_cellWidth;
                continue;
            }
            if (emojiRenderMode() == EmojiRenderMode::CustomFallback && isRegionalIndicatorText(QStringView(text))) {
                if (pendingRegionalIndicator.active) {
                    const QString flagText = pendingRegionalIndicator.text + text;
                    if (drawEmojiFallback(painter, QRect(pendingRegionalIndicator.x, y, m_cellWidth * 2, m_cellHeight),
                                          flagText)) {
                        drawTextDecorations(pendingRegionalIndicator.x, 2, pendingRegionalIndicator.decorationColor,
                                            pendingRegionalIndicator.underline, pendingRegionalIndicator.strikethrough,
                                            pendingRegionalIndicator.overline);
                        pendingRegionalIndicator = {};
                        x += m_cellWidth;
                        continue;
                    }
                    flushPendingRegionalIndicator();
                }

                pendingRegionalIndicator.text = text;
                pendingRegionalIndicator.x = x;
                pendingRegionalIndicator.decorationColor = decorationColor;
                pendingRegionalIndicator.underline = styleUnderline;
                pendingRegionalIndicator.strikethrough = styleStrikethrough;
                pendingRegionalIndicator.overline = styleOverline;
                pendingRegionalIndicator.active = true;
                x += m_cellWidth;
                continue;
            }
            flushPendingRegionalIndicator();
            const std::optional<uint32_t> emojiCodepoint = firstEmojiCodepoint(QStringView(text));
            const int visibleCells = emojiCodepoint ? fallbackEmojiCellSpan(isWideHead) : (isWideHead ? 2 : 1);
            if (emojiCodepoint && emojiRenderMode() == EmojiRenderMode::CustomFallback) {
                if (drawEmojiFallback(painter, QRect(x, y, visibleCells * m_cellWidth, m_cellHeight), text)) {
                    drawTextDecorations(x, visibleCells, decorationColor, styleUnderline, styleStrikethrough,
                                        styleOverline);
                    activeFont = nullptr;
                    activeForeground = QColor();
                    x += m_cellWidth;
                    continue;
                }
            }

            QFont cellFont = *cachedFont;
            cellFont.setFixedPitch(false);

            painter.setFont(cellFont);
            painter.setPen(cellForeground);
            painter.setLayoutDirection(Qt::LeftToRight);
            drawClippedCenteredCellText(x, visibleCells, text);
            drawTextDecorations(x, visibleCells, decorationColor, styleUnderline, styleStrikethrough, styleOverline);
            activeFont = nullptr;
            activeForeground = QColor();
        }

        x += m_cellWidth;
    }
    flushPendingRegionalIndicator();
    flushTextRun();
    drawEmojiClusterOverlays();
}

void TerminalWidget::renderOverlays(QPainter &painter) const {
    if (!m_terminal || !m_renderState)
        return;

    const QPoint origin = terminalContentOrigin();
    size_t scrollOffset = 0;
    GhosttyTerminalScrollbar scrollbar = {};
    if (ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_SCROLLBAR, &scrollbar) == GHOSTTY_SUCCESS)
        scrollOffset = scrollbar.offset;

    GhosttyColorRgb defaultFg = {};
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_COLOR_FOREGROUND, &defaultFg);
    QColor defaultForeground(defaultFg.r, defaultFg.g, defaultFg.b);

    if (!m_searchMatches.isEmpty() || m_selection.active) {
        for (int viewportRow = 0; viewportRow < static_cast<int>(m_rows); ++viewportRow) {
            const int y = origin.y() + viewportRow * m_cellHeight;
            const int screenRow = static_cast<int>(viewportRow + scrollOffset);
            for (int col = 0; col < static_cast<int>(m_cols); ++col) {
                const int x = origin.x() + col * m_cellWidth;
                if (!m_searchMatches.isEmpty()) {
                    for (int i = 0; i < m_searchMatches.size(); ++i) {
                        const auto &match = m_searchMatches[i];
                        if (match.row == screenRow && col >= match.startCol && col < match.endCol) {
                            const QColor highlight =
                                (i == m_currentSearchIndex) ? QColor(255, 165, 0, 180) : QColor(255, 255, 0, 120);
                            painter.fillRect(x, y, m_cellWidth, m_cellHeight, highlight);
                            break;
                        }
                    }
                }

                if (cellInSelection(screenRow, col)) {
                    QColor selBg = m_selectionBackground.isValid()
                                       ? m_selectionBackground
                                       : QColor(defaultForeground.red(), defaultForeground.green(),
                                                defaultForeground.blue(), m_isDark ? 60 : 50);
                    painter.fillRect(x, y, m_cellWidth, m_cellHeight, selBg);
                }
            }
        }
    }

    GhosttyRenderStateColors colors = GHOSTTY_INIT_SIZED(GhosttyRenderStateColors);
    if (ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_COLORS, &colors) != GHOSTTY_SUCCESS)
        return;

    bool cursorVisible = false;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VISIBLE, &cursorVisible);
    bool cursorInViewport = false;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_HAS_VALUE, &cursorInViewport);

    if (cursorVisible && cursorInViewport && m_hasFocus) {
        uint16_t cx = 0, cy = 0;
        ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_X, &cx);
        ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_Y, &cy);

        GhosttyColorRgb curColor = colors.foreground;
        if (colors.cursor_has_value)
            curColor = colors.cursor;

        int curX = origin.x() + cx * m_cellWidth;
        int curY = origin.y() + cy * m_cellHeight;
        bool cursorBlinking = false;
        ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_BLINKING, &cursorBlinking);

        bool drawCursor = true;
        if (m_cursorBlinkEnabled && cursorBlinking)
            drawCursor = m_cursorBlinkVisible;

        if (drawCursor) {
            QColor cursorColor(curColor.r, curColor.g, curColor.b, 180);
            switch (m_cursorShape) {
                case 1:
                    painter.fillRect(curX, curY, 2, m_cellHeight, cursorColor);
                    break;
                case 2:
                    painter.fillRect(curX, curY + m_cellHeight - 2, m_cellWidth, 2, cursorColor);
                    break;
                default:
                    painter.fillRect(curX, curY, m_cellWidth, m_cellHeight, cursorColor);
                    break;
            }
        }
    }

    // Draw underline for the currently hovered link range.
    if (m_hoverLinkActive && m_hoverLink.isValid()) {
        painter.setPen(defaultForeground);
        const int viewportRow = m_hoverLink.screenRow - static_cast<int>(scrollOffset);
        if (viewportRow >= 0 && viewportRow < static_cast<int>(m_rows)) {
            const int y = origin.y() + viewportRow * m_cellHeight;
            const int x = origin.x() + m_hoverLink.startCol * m_cellWidth;
            const int underlineY = qMin(y + m_cellHeight - 1, y + m_fontAscent + 2);
            painter.drawLine(x, underlineY, origin.x() + m_hoverLink.endCol * m_cellWidth, underlineY);
        }
    }
}

void TerminalWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateGridSize();
    notifyInputMethodCursorChange();
}

GhosttyKey TerminalWidget::mapQtKeyToGhostty(int key) const {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return static_cast<GhosttyKey>(GHOSTTY_KEY_A + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return static_cast<GhosttyKey>(GHOSTTY_KEY_DIGIT_0 + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12) {
        return static_cast<GhosttyKey>(GHOSTTY_KEY_F1 + (key - Qt::Key_F1));
    }

    switch (key) {
        case Qt::Key_Space:
            return GHOSTTY_KEY_SPACE;
        case Qt::Key_Enter:
        case Qt::Key_Return:
            return GHOSTTY_KEY_ENTER;
        case Qt::Key_Tab:
            return GHOSTTY_KEY_TAB;
        case Qt::Key_Backspace:
            return GHOSTTY_KEY_BACKSPACE;
        case Qt::Key_Delete:
            return GHOSTTY_KEY_DELETE;
        case Qt::Key_Escape:
            return GHOSTTY_KEY_ESCAPE;
        case Qt::Key_Up:
            return GHOSTTY_KEY_ARROW_UP;
        case Qt::Key_Down:
            return GHOSTTY_KEY_ARROW_DOWN;
        case Qt::Key_Left:
            return GHOSTTY_KEY_ARROW_LEFT;
        case Qt::Key_Right:
            return GHOSTTY_KEY_ARROW_RIGHT;
        case Qt::Key_Home:
            return GHOSTTY_KEY_HOME;
        case Qt::Key_End:
            return GHOSTTY_KEY_END;
        case Qt::Key_PageUp:
            return GHOSTTY_KEY_PAGE_UP;
        case Qt::Key_PageDown:
            return GHOSTTY_KEY_PAGE_DOWN;
        case Qt::Key_Insert:
            return GHOSTTY_KEY_INSERT;
        case Qt::Key_Minus:
            return GHOSTTY_KEY_MINUS;
        case Qt::Key_Equal:
            return GHOSTTY_KEY_EQUAL;
        case Qt::Key_BracketLeft:
            return GHOSTTY_KEY_BRACKET_LEFT;
        case Qt::Key_BracketRight:
            return GHOSTTY_KEY_BRACKET_RIGHT;
        case Qt::Key_Backslash:
            return GHOSTTY_KEY_BACKSLASH;
        case Qt::Key_Semicolon:
            return GHOSTTY_KEY_SEMICOLON;
        case Qt::Key_Apostrophe:
            return GHOSTTY_KEY_QUOTE;
        case Qt::Key_Comma:
            return GHOSTTY_KEY_COMMA;
        case Qt::Key_Period:
            return GHOSTTY_KEY_PERIOD;
        case Qt::Key_Slash:
            return GHOSTTY_KEY_SLASH;
        case Qt::Key_QuoteLeft:
            return GHOSTTY_KEY_BACKQUOTE;
        default:
            return GHOSTTY_KEY_UNIDENTIFIED;
    }
}

uint32_t TerminalWidget::unshiftedCodepointForKey(int key) const {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return 'a' + static_cast<uint32_t>(key - Qt::Key_A);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return '0' + static_cast<uint32_t>(key - Qt::Key_0);
    }

    switch (key) {
        case Qt::Key_Space:
            return ' ';
        case Qt::Key_Minus:
            return '-';
        case Qt::Key_Equal:
            return '=';
        case Qt::Key_BracketLeft:
            return '[';
        case Qt::Key_BracketRight:
            return ']';
        case Qt::Key_Backslash:
            return '\\';
        case Qt::Key_Semicolon:
            return ';';
        case Qt::Key_Apostrophe:
            return '\'';
        case Qt::Key_Comma:
            return ',';
        case Qt::Key_Period:
            return '.';
        case Qt::Key_Slash:
            return '/';
        case Qt::Key_QuoteLeft:
            return '`';
        default:
            return 0;
    }
}

namespace {

// Standard C0 control character produced by Ctrl + printable key.
// Returns 0 when the combination does not map to a well-known control char.
char ctrlCharForKey(int key, Qt::KeyboardModifiers mods) {
    if (!(mods & Qt::ControlModifier))
        return 0;

    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return static_cast<char>(key - Qt::Key_A + 1); // Ctrl+A = 0x01 … Ctrl+Z = 0x1A

    switch (key) {
        case Qt::Key_2:
        case Qt::Key_At:
            return 0x00; // Ctrl+@ = NUL
        case Qt::Key_3:
        case Qt::Key_BracketLeft:
            return 0x1B; // Ctrl+[ = ESC
        case Qt::Key_4:
        case Qt::Key_Backslash:
            return 0x1C; // Ctrl+\ = FS
        case Qt::Key_5:
        case Qt::Key_BracketRight:
            return 0x1D; // Ctrl+] = GS
        case Qt::Key_6:
            return 0x1E; // Ctrl+^ = RS
        case Qt::Key_7:
        case Qt::Key_Minus:
        case Qt::Key_Underscore:
            return 0x1F; // Ctrl+_ = US
        case Qt::Key_8:
            return 0x7F; // Ctrl+? = DEL
        case Qt::Key_Space:
            return 0x00; // Ctrl+Space = NUL
        default:
            return 0;
    }
}

bool isC0ControlChar(const QByteArray &text) {
    if (text.size() != 1)
        return false;
    unsigned char c = static_cast<unsigned char>(text.at(0));
    return c <= 0x1F || c == 0x7F;
}

GhosttyMods ghosttyMouseMods(Qt::KeyboardModifiers mods) {
    GhosttyMods result = 0;
    if (mods & Qt::ShiftModifier)
        result |= GHOSTTY_MODS_SHIFT;
    if (mods & Qt::ControlModifier)
        result |= GHOSTTY_MODS_CTRL;
    if (mods & Qt::AltModifier)
        result |= GHOSTTY_MODS_ALT;
    if (mods & Qt::MetaModifier)
        result |= GHOSTTY_MODS_SUPER;
    return result;
}

GhosttyMouseButton ghosttyMouseButtonForQt(Qt::MouseButton button) {
    switch (button) {
        case Qt::LeftButton:
            return GHOSTTY_MOUSE_BUTTON_LEFT;
        case Qt::RightButton:
            return GHOSTTY_MOUSE_BUTTON_RIGHT;
        case Qt::MiddleButton:
            return GHOSTTY_MOUSE_BUTTON_MIDDLE;
        default:
            return GHOSTTY_MOUSE_BUTTON_UNKNOWN;
    }
}

GhosttyMouseButton ghosttyMouseButtonForHeld(Qt::MouseButtons buttons) {
    if (buttons & Qt::LeftButton)
        return GHOSTTY_MOUSE_BUTTON_LEFT;
    if (buttons & Qt::MiddleButton)
        return GHOSTTY_MOUSE_BUTTON_MIDDLE;
    if (buttons & Qt::RightButton)
        return GHOSTTY_MOUSE_BUTTON_RIGHT;
    return GHOSTTY_MOUSE_BUTTON_UNKNOWN;
}

bool encodeAndSendMouseEvent(GhosttyMouseEncoder encoder, GhosttyMouseEvent event, PtySession *pty) {
    uint8_t buf[128];
    size_t written = 0;
    GhosttyResult err = ghostty_mouse_encoder_encode(encoder, event, buf, sizeof(buf), &written);
    if (err == GHOSTTY_SUCCESS && written > 0) {
        pty->write(QByteArray(reinterpret_cast<const char *>(buf), static_cast<int>(written)));
        return true;
    }
    return false;
}

} // anonymous namespace

void TerminalWidget::keyPressEvent(QKeyEvent *event) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_keyEncoder || !m_keyEvent || !m_ptySession) {
        QWidget::keyPressEvent(event);
        return;
    }

    // Fast path: if Qt already translated the key into a single C0 control
    // character (common on some platforms for Ctrl+letter), send it directly
    // without going through the encoder. This also handles the case where
    // Qt reports the key as Qt::Key_unknown but the text is a control char.
    QByteArray text = event->text().toUtf8();
    if (text.size() == 1 && !(event->modifiers() & Qt::AltModifier)) {
        unsigned char c = static_cast<unsigned char>(text.at(0));
        if (c <= 0x1F || c == 0x7F) {
            writeUserInput(text);
            return;
        }
    }

    logGhosttyFailure("sync Ghostty key encoder with terminal",
                      ghostty_key_encoder_set_from_terminal(m_keyEncoder, m_terminal));

    GhosttyKey gkey = mapQtKeyToGhostty(event->key());
    if (gkey == GHOSTTY_KEY_UNIDENTIFIED && text.isEmpty()) {
        QWidget::keyPressEvent(event);
        return;
    }

    GhosttyMods mods = 0;
    if (event->modifiers() & Qt::ShiftModifier)
        mods |= GHOSTTY_MODS_SHIFT;
    if (event->modifiers() & Qt::ControlModifier)
        mods |= GHOSTTY_MODS_CTRL;
    if (event->modifiers() & Qt::AltModifier)
        mods |= GHOSTTY_MODS_ALT;
    if (event->modifiers() & Qt::MetaModifier)
        mods |= GHOSTTY_MODS_SUPER;

    logGhosttyFailure("set Ghostty key event key", ghostty_key_event_set_key(m_keyEvent, gkey));
    logGhosttyFailure("set Ghostty key event action",
                      ghostty_key_event_set_action(m_keyEvent, GHOSTTY_KEY_ACTION_PRESS));
    logGhosttyFailure("set Ghostty key event mods", ghostty_key_event_set_mods(m_keyEvent, mods));

    uint32_t ucp = unshiftedCodepointForKey(event->key());
    logGhosttyFailure("set Ghostty key event unshifted codepoint",
                      ghostty_key_event_set_unshifted_codepoint(m_keyEvent, ucp));

    // consumed_mods: modifiers the platform text input already accounted for
    // when producing the UTF-8 text. Only Shift genuinely changes the produced
    // character (a -> A). Ctrl turns keys into C0 bytes, which are stripped
    // from the utf8 field below, so its consumed bit never takes effect. Alt
    // must NOT be reported consumed: on Linux it never alters the text and is
    // a binding-only modifier (the GTK apprt reports GDK's consumed
    // modifiers, where plain letters consume no Alt). Reporting it consumed
    // makes the encoder drop Alt from the effective mods, so Alt+B would emit
    // a bare "b" instead of ESC b and break backward-word in readline shells.
    GhosttyMods consumed = 0;
    if (ucp != 0 && (mods & GHOSTTY_MODS_SHIFT))
        consumed |= GHOSTTY_MODS_SHIFT;
    if (ucp != 0 && (mods & GHOSTTY_MODS_CTRL))
        consumed |= GHOSTTY_MODS_CTRL;
    logGhosttyFailure("set Ghostty key event consumed mods", ghostty_key_event_set_consumed_mods(m_keyEvent, consumed));

    QByteArray textUtf8 = event->text().toUtf8();
    // Do not pass C0 control characters as utf8 text; let the encoder
    // derive them from the logical key + mods (Ghostty docs explicitly
    // warn against passing U+0000–U+001F or U+007F here).
    if (!textUtf8.isEmpty() && !isC0ControlChar(textUtf8)) {
        logGhosttyFailure("set Ghostty key event text",
                          ghostty_key_event_set_utf8(m_keyEvent, borrowedString(textUtf8)));
    } else {
        logGhosttyFailure("clear Ghostty key event text", ghostty_key_event_set_utf8(m_keyEvent, GhosttyString{}));
    }

    uint8_t buf[128];
    size_t written = 0;
    GhosttyResult err = ghostty_key_encoder_encode(m_keyEncoder, m_keyEvent, buf, sizeof(buf), &written);
    if (err == GHOSTTY_SUCCESS && written > 0) {
        writeUserInput(QByteArray(reinterpret_cast<const char *>(buf), static_cast<int>(written)));
    } else if (!textUtf8.isEmpty() && !isC0ControlChar(textUtf8) && (err != GHOSTTY_SUCCESS || written == 0)) {
        writeUserInput(textUtf8);
    } else {
        // Fallback: for standard Ctrl+letter/symbol combos, send the
        // corresponding C0 control character directly when the encoder
        // does not produce output.
        char c0 = ctrlCharForKey(event->key(), event->modifiers());
        if (c0 != 0) {
            writeUserInput(QByteArray(1, c0));
        } else if (gkey == GHOSTTY_KEY_UNIDENTIFIED) {
            QWidget::keyPressEvent(event);
            return;
        }
    }
}

void TerminalWidget::inputMethodEvent(QInputMethodEvent *event) {
    if (isTerminalBusy())
        return;
    if (!event) {
        return;
    }

    if (!m_ptySession) {
        event->ignore();
        return;
    }

    const QString commitString = event->commitString();
    if (!commitString.isEmpty()) {
        writeUserInput(commitString.toUtf8());
        m_preeditText.clear();
    }

    if (commitString.isEmpty() || !event->preeditString().isEmpty()) {
        m_preeditText = event->preeditString();
    }

    event->accept();
    update();
    notifyInputMethodCursorChange();
}

QVariant TerminalWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (isTerminalBusy())
        return {};
    switch (query) {
        case Qt::ImEnabled:
            return true;
        case Qt::ImCursorRectangle:
            return inputMethodCursorRect();
        case Qt::ImFont:
            return m_font;
        case Qt::ImAnchorRectangle:
            return inputMethodCursorRect();
        case Qt::ImInputItemClipRectangle:
            return terminalContentRect();
        case Qt::ImCursorPosition:
        case Qt::ImAnchorPosition:
            return 0;
        case Qt::ImSurroundingText:
        case Qt::ImCurrentSelection:
        case Qt::ImTextBeforeCursor:
        case Qt::ImTextAfterCursor:
            return QString();
        case Qt::ImReadOnly:
            return false;
        case Qt::ImPreferredLanguage:
            return QStringLiteral("en");
        default:
            return QWidget::inputMethodQuery(query);
    }
}

bool TerminalWidget::focusNextPrevChild(bool next) {
    (void)next;
    // Prevent Tab / Shift+Tab from moving focus out of the terminal.
    // The Tab key is sent to the PTY as a normal keypress for shell
    // completion, so we must keep focus here.
    return false;
}

void TerminalWidget::setTerminalFont(const QFont &font) {
    if (isTerminalBusy()) {
        connect(
            this, &TerminalWidget::terminalIdle, this, [this, font] { setTerminalFont(font); },
            Qt::SingleShotConnection);
        return;
    }
    m_font = font;
    m_font.setStyleHint(QFont::Monospace);
    m_font.setFixedPitch(true);

    QFontMetrics fm(m_font);
    m_cellWidth = fm.horizontalAdvance('M');
    m_cellHeight = fm.height();
    m_fontAscent = fm.ascent();
    updateCachedFonts();
    m_detectedEmojiRenderMode.reset();
    m_emojiImageCache.clear();
    m_emojiImageCacheOrder.clear();

    updateGridSize();
    update();
}

QFont TerminalWidget::terminalFont() const {
    return m_font;
}

void TerminalWidget::setCursorShape(int shape) {
    if (isTerminalBusy()) {
        connect(
            this, &TerminalWidget::terminalIdle, this, [this, shape] { setCursorShape(shape); },
            Qt::SingleShotConnection);
        return;
    }
    m_cursorShape = shape;
    update();
}

void TerminalWidget::setCursorBlinkEnabled(bool blink) {
    m_cursorBlinkEnabled = blink;
    if (m_hasFocus) {
        if (blink)
            m_blinkTimer->start();
        else
            m_blinkTimer->stop();
        m_cursorBlinkVisible = true;
        update();
    }
}

void TerminalWidget::setStartOptions(const PtySession::StartOptions &options) {
    m_startOptions = options;
    m_hasStartOptions =
        !options.command.isEmpty() || !options.workingDirectory.isEmpty() || !options.environment.isEmpty();
}

void TerminalWidget::setScrollbackLines(int lines) {
    if (isTerminalBusy()) {
        connect(
            this, &TerminalWidget::terminalIdle, this, [this, lines] { setScrollbackLines(lines); },
            Qt::SingleShotConnection);
        return;
    }
    m_scrollbackLines = std::max(0, lines);
    if (m_terminal && applyScrollbackLimits())
        scheduleScrollbackCompression();
    invalidateLinkScanCache();
    updateViewportScrollState();
}

qreal TerminalWidget::opacity() const {
    return m_opacity;
}

void TerminalWidget::setOpacity(qreal opacity) {
    if (qFuzzyCompare(m_opacity, opacity))
        return;

    m_opacity = opacity;
    setAttribute(Qt::WA_TranslucentBackground, m_opacity < 1.0);
    m_backBuffer = QImage();
    update();
}

void TerminalWidget::applyTheme(const TerminalTheme &theme) {
    if (isTerminalBusy()) {
        connect(
            this, &TerminalWidget::terminalIdle, this, [this, theme] { applyTheme(theme); }, Qt::SingleShotConnection);
        return;
    }
    if (!m_terminal)
        return;

    auto toRgb = [](const QColor &c) -> GhosttyColorRgb {
        return {static_cast<uint8_t>(c.red()), static_cast<uint8_t>(c.green()), static_cast<uint8_t>(c.blue())};
    };

    auto fg = toRgb(theme.foreground);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_COLOR_FOREGROUND, &fg);

    auto bg = toRgb(theme.background);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_COLOR_BACKGROUND, &bg);

    auto cr = toRgb(theme.cursor);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_COLOR_CURSOR, &cr);

    GhosttyColorRgb palette[256] = {};
    ghostty_color_palette_default(palette);
    for (int i = 0; i < 16; ++i)
        palette[i] = toRgb(theme.ansi[i]);
    ghostty_color_palette_generate(palette, nullptr, &bg, &fg, true, palette);
    ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_COLOR_PALETTE, palette);

    m_isDark = theme.isDark;
    m_selectionBackground = theme.selectionBackground;
    m_renderStateDirty = true;
    update();
}

void TerminalWidget::focusInEvent(QFocusEvent *event) {
    QWidget::focusInEvent(event);
    m_hasFocus = true;
    sendFocusEvent(true);
    if (m_cursorBlinkEnabled)
        m_blinkTimer->start();
    update();
    notifyInputMethodCursorChange();
    Q_EMIT focusGained();
}

void TerminalWidget::focusOutEvent(QFocusEvent *event) {
    QWidget::focusOutEvent(event);
    m_hasFocus = false;
    sendFocusEvent(false);
    if (QInputMethod *inputMethod = QGuiApplication::inputMethod())
        inputMethod->reset();
    m_preeditText.clear();
    m_blinkTimer->stop();
    m_cursorBlinkVisible = true;
    update();
}

void TerminalWidget::sendFocusEvent(bool gained) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_ptySession)
        return;

    bool focusMode = false;
    if (terminalModeGet(m_terminal, GHOSTTY_MODE_FOCUS_EVENT, &focusMode) != GHOSTTY_SUCCESS)
        return;
    if (!focusMode)
        return;

    GhosttyFocusEvent event = gained ? GHOSTTY_FOCUS_GAINED : GHOSTTY_FOCUS_LOST;
    uint8_t buf[8];
    size_t written = 0;
    GhosttyResult err = ghostty_focus_encode(event, buf, sizeof(buf), &written);
    if (err == GHOSTTY_SUCCESS && written > 0) {
        m_ptySession->write(QByteArray(reinterpret_cast<const char *>(buf), static_cast<int>(written)));
    }
}

void TerminalWidget::wheelEvent(QWheelEvent *event) {
    if (isTerminalBusy())
        return;
    if (!m_terminal)
        return;

    const int delta = event->angleDelta().y();
    if (delta == 0)
        return;

    bool mouseTracking = false;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &mouseTracking);

    if (mouseTracking && m_mouseEncoder && m_mouseEvent && m_ptySession) {
        logGhosttyFailure("sync Ghostty mouse encoder with terminal",
                          ghostty_mouse_encoder_set_from_terminal(m_mouseEncoder, m_terminal));
        GhosttyMouseButton button = delta > 0 ? GHOSTTY_MOUSE_BUTTON_FOUR : GHOSTTY_MOUSE_BUTTON_FIVE;
        logGhosttyFailure("set Ghostty mouse event action",
                          ghostty_mouse_event_set_action(m_mouseEvent, GHOSTTY_MOUSE_ACTION_PRESS));
        logGhosttyFailure("set Ghostty mouse event button", ghostty_mouse_event_set_button(m_mouseEvent, button));
        logGhosttyFailure("set Ghostty mouse event mods",
                          ghostty_mouse_event_set_mods(m_mouseEvent, ghosttyMouseMods(event->modifiers())));
        GhosttyMousePosition pos = ghosttyMousePositionForEvent(event->position());
        logGhosttyFailure("set Ghostty mouse event position", ghostty_mouse_event_set_position(m_mouseEvent, pos));
        encodeAndSendMouseEvent(m_mouseEncoder, m_mouseEvent, m_ptySession);
        event->accept();
        return;
    }

    if (mouseTracking)
        return;

    int rows = delta > 0 ? -3 : 3;
    GhosttyTerminalScrollViewport sv = {
        .tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_DELTA,
        .value = {.delta = static_cast<intptr_t>(rows)},
    };
    logGhosttyFailure("scroll Ghostty viewport by wheel", ghostty_terminal_scroll_viewport(m_terminal, sv));
    scheduleScrollbackCompression();
    m_renderStateDirty = true;
    updateViewportScrollState();
    update();
}

void TerminalWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (containsLocalFileUrl(event->mimeData()))
        event->acceptProposedAction();
}

void TerminalWidget::dropEvent(QDropEvent *event) {
    const QStringList paths = localFilePathsForDrop(event->mimeData());
    if (paths.isEmpty())
        return;

    requestPaste(paths.join(QLatin1Char(' ')).toUtf8(), GHOSTTY_CLIPBOARD_LOCATION_STANDARD, GHOSTTY_PASTE_SOURCE_TEXT);
    event->acceptProposedAction();
}

void TerminalWidget::onPtyDataReceived(const QByteArray &data) {
    if (m_engineBusy) {
        m_pendingPtyData.append(data);
        return;
    }
    if (!m_terminal || data.isEmpty())
        return;

    const int promptEnd = scanShellIntegrationSequences(data);
    if (promptEnd >= 0) {
        // Feed reports sent before the prompt first, so the prompt clears them
        // instead of them outliving it.
        m_pendingPtyData.append(data.left(promptEnd));
        if (m_pendingPtyData.contains("\033]7501;"))
            flushPendingPtyData();
        clearActiveProgramStatuses();
        m_pendingPtyData.append(data.mid(promptEnd));
    } else {
        m_pendingPtyData.append(data);
    }
    scheduleTerminalRepaint();
}

int TerminalWidget::scanShellIntegrationSequences(const QByteArray &data) {
    // Offset of m_oscScanBuffer's first byte within data; negative while the
    // buffer still starts with bytes carried over from earlier chunks.
    int bufferStartInData = -static_cast<int>(m_oscScanBuffer.size());
    int promptEnd = -1;

    m_oscScanBuffer.append(data);
    if (m_oscScanBuffer.size() > kMaxOscScanBufferBytes) {
        bufferStartInData += m_oscScanBuffer.size() - kMaxOscScanBufferBytes;
        m_oscScanBuffer = m_oscScanBuffer.right(kMaxOscScanBufferBytes);
    }

    while (true) {
        const int oscStart = m_oscScanBuffer.indexOf("\033]");
        if (oscStart < 0) {
            m_oscScanBuffer = m_oscScanBuffer.endsWith('\033') ? QByteArray("\033") : QByteArray();
            return promptEnd;
        }

        if (oscStart > 0) {
            m_oscScanBuffer.remove(0, oscStart);
            bufferStartInData += oscStart;
        }

        const int belEnd = m_oscScanBuffer.indexOf('\a', 2);
        const int stEnd = m_oscScanBuffer.indexOf("\033\\", 2);
        if (belEnd < 0 && stEnd < 0)
            return promptEnd;

        const bool useBel = belEnd >= 0 && (stEnd < 0 || belEnd < stEnd);
        const int payloadEnd = useBel ? belEnd : stEnd;
        const int sequenceEnd = useBel ? belEnd + 1 : stEnd + 2;
        const QByteArray payload = m_oscScanBuffer.mid(2, payloadEnd - 2);

        const std::optional<int> result = commandResultFromQtGhosttyShellCommandResult(payload);
        if (result.has_value()) {
            setShellCommandResult(result.value());
        } else {
            const std::optional<QString> command = shellCommandFromOscPayload(payload);
            if (command.has_value())
                setShellCommand(command.value());
        }

        if (isQtGhosttyPromptBoundary(payload))
            promptEnd = qMax(0, bufferStartInData + sequenceEnd);

        m_oscScanBuffer.remove(0, sequenceEnd);
        bufferStartInData += sequenceEnd;
    }
}

void TerminalWidget::setShellCommand(const QString &command) {
    const QString trimmed = command.trimmed();
    if (property("shellCommand").toString() == trimmed)
        return;

    setProperty("shellCommand", trimmed);

    if (!trimmed.isEmpty()) {
        m_pendingExitCode = -1;
        updateCommandState(CommandState::Running);
    } else {
        if (m_pendingExitCode >= 0) {
            updateCommandState(m_pendingExitCode == 0 ? CommandState::Succeeded : CommandState::Failed);
            m_pendingExitCode = -1;
        } else {
            updateCommandState(CommandState::Idle);
        }
    }

    Q_EMIT shellCommandChanged(trimmed);
}

void TerminalWidget::setShellCommandResult(int exitCode) {
    m_pendingExitCode = exitCode;
}

QList<ProgramStatus> TerminalWidget::programStatuses() const {
    return m_programStatus.records();
}

void TerminalWidget::acknowledgeProgramStatuses() {
    if (m_programStatus.clearCompleted())
        Q_EMIT programStatusChanged();
}

void TerminalWidget::applyProgramStatusReport(const ProgramStatus &report) {
    if (m_programStatus.apply(report))
        Q_EMIT programStatusChanged();
}

void TerminalWidget::clearProgramStatus(const QString &id) {
    if (m_programStatus.clear(id))
        Q_EMIT programStatusChanged();
}

void TerminalWidget::clearActiveProgramStatuses() {
    if (m_programStatus.clearActive())
        Q_EMIT programStatusChanged();
}

void TerminalWidget::updateCommandState(CommandState newState) {
    if (m_commandState == newState)
        return;

    m_commandState = newState;
    setProperty("commandState", static_cast<int>(newState));
    Q_EMIT commandStateChanged(newState);
}

void TerminalWidget::onPtySessionClosed() {
    if (m_engineBusy) {
        m_sessionClosePending = true;
        return;
    }
    clearPendingPaste();
    clearKittyImages();
    m_kittyAnimationsStopped = true;
    flushPendingPtyData();
    m_oscScanBuffer.clear();
    clearActiveProgramStatuses();
    if (m_renderTimer)
        m_renderTimer->stop();
    Q_EMIT sessionClosed();
}

QRect TerminalWidget::inputMethodCursorRect() const {
    QRect cursorRect(terminalContentOrigin(), QSize(qMax(m_cellWidth, 1), qMax(m_cellHeight, 1)));
    if (!m_terminal || !m_renderState) {
        return cursorRect;
    }

    if (!syncRenderState()) {
        return cursorRect;
    }

    bool cursorInViewport = false;
    if (ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_HAS_VALUE, &cursorInViewport)
            != GHOSTTY_SUCCESS
        || !cursorInViewport) {
        return cursorRect;
    }

    uint16_t cursorX = 0;
    uint16_t cursorY = 0;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_X, &cursorX);
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_Y, &cursorY);
    cursorRect.moveTo(terminalContentOrigin()
                      + QPoint(static_cast<int>(cursorX) * m_cellWidth, static_cast<int>(cursorY) * m_cellHeight));
    return cursorRect;
}

QRect TerminalWidget::terminalContentRect() const {
    return contentsRect();
}

QPoint TerminalWidget::terminalContentOrigin() const {
    return terminalContentRect().topLeft();
}

QPoint TerminalWidget::terminalContentPosition(const QPoint &position) const {
    const QRect contentRect = terminalContentRect();
    if (contentRect.isEmpty())
        return {};

    const int maxX = qMax(0, contentRect.width() - 1);
    const int maxY = qMax(0, contentRect.height() - 1);
    return QPoint(qBound(0, position.x() - contentRect.x(), maxX), qBound(0, position.y() - contentRect.y(), maxY));
}

int TerminalWidget::viewportColumnForPosition(const QPoint &position) const {
    if (m_cellWidth <= 0 || m_cols == 0)
        return 0;
    return qBound(0, terminalContentPosition(position).x() / m_cellWidth, static_cast<int>(m_cols) - 1);
}

int TerminalWidget::viewportRowForPosition(const QPoint &position) const {
    if (m_cellHeight <= 0 || m_rows == 0)
        return 0;
    return qBound(0, terminalContentPosition(position).y() / m_cellHeight, static_cast<int>(m_rows) - 1);
}

GhosttyMousePosition TerminalWidget::ghosttyMousePositionForEvent(const QPointF &position) const {
    const QPoint localPosition = terminalContentPosition(position.toPoint());
    return {static_cast<float>(localPosition.x()), static_cast<float>(localPosition.y())};
}

QRect TerminalWidget::cursorPaintRect() const {
    if (!m_renderState || m_renderStateDirty || !m_hasFocus)
        return {};

    bool cursorVisible = false;
    if (ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VISIBLE, &cursorVisible)
            != GHOSTTY_SUCCESS
        || !cursorVisible) {
        return {};
    }

    bool cursorInViewport = false;
    if (ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_HAS_VALUE, &cursorInViewport)
            != GHOSTTY_SUCCESS
        || !cursorInViewport) {
        return {};
    }

    bool cursorBlinking = false;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_BLINKING, &cursorBlinking);
    if (m_cursorBlinkEnabled && cursorBlinking && !m_cursorBlinkVisible)
        return {};

    uint16_t cx = 0;
    uint16_t cy = 0;
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_X, &cx);
    ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_CURSOR_VIEWPORT_Y, &cy);

    const QPoint origin = terminalContentOrigin();
    const int x = origin.x() + static_cast<int>(cx) * m_cellWidth;
    const int y = origin.y() + static_cast<int>(cy) * m_cellHeight;

    switch (m_cursorShape) {
        case 1:
            return QRect(x, y, 2, m_cellHeight);
        case 2:
            return QRect(x, y + m_cellHeight - 2, m_cellWidth, 2);
        default:
            return QRect(x, y, m_cellWidth, m_cellHeight);
    }
}

void TerminalWidget::notifyInputMethodCursorChange() {
    if (QInputMethod *inputMethod = QGuiApplication::inputMethod()) {
        inputMethod->update(Qt::ImEnabled | Qt::ImCursorRectangle | Qt::ImAnchorRectangle
                            | Qt::ImInputItemClipRectangle);
    }
}

void TerminalWidget::scheduleTerminalRepaint() {
    if (m_clipboardConsent)
        return;
    if (m_engineBusy || !m_terminal || m_pendingPtyData.isEmpty()) {
        return;
    }

    if (m_pendingPtyData.size() >= kImmediatePtyFlushBytes) {
        QRect repaintRegion;
        flushPendingPtyData(&repaintRegion);
        updateAfterPtyFlush(repaintRegion);
        m_lastRenderTime.restart();
        return;
    }

    if (!m_lastRenderTime.isValid()) {
        if (!m_renderTimer->isActive())
            m_renderTimer->start(kInitialPtyCoalesceIntervalMs);
        return;
    }

    if (m_lastRenderTime.elapsed() >= kBurstRenderIntervalMs) {
        QRect repaintRegion;
        flushPendingPtyData(&repaintRegion);
        updateAfterPtyFlush(repaintRegion);
        m_lastRenderTime.restart();
        return;
    }

    if (!m_renderTimer->isActive()) {
        const int remaining = qMax(0, kBurstRenderIntervalMs - static_cast<int>(m_lastRenderTime.elapsed()));
        m_renderTimer->start(remaining);
    }
}

void TerminalWidget::applyPendingResize() {
    if (isTerminalBusy())
        return;
    applyPendingResizeImpl();
}

void TerminalWidget::applyPendingResizeImpl() {
    if (m_pendingResizeCols == m_cols && m_pendingResizeRows == m_rows)
        return;

    m_cols = m_pendingResizeCols;
    m_rows = m_pendingResizeRows;
    invalidateLinkScanCache();
    clearHoverLink();

    if (m_terminal) {
        ghostty_terminal_resize(m_terminal, m_cols, m_rows, static_cast<uint32_t>(m_cellWidth),
                                static_cast<uint32_t>(m_cellHeight));
        scheduleScrollbackCompression();
        TerminalTrace::logResize("ghostty.resize", m_cols, m_rows, m_cellWidth, m_cellHeight, terminalContentRect());
        m_renderStateDirty = true;
        updateViewportScrollState();
    }

    if (m_ptySession)
        m_ptySession->resize(m_cols, m_rows, m_cellWidth, m_cellHeight);

    if (m_mouseEncoder) {
        GhosttyMouseEncoderSize encoderSize = GHOSTTY_INIT_SIZED(GhosttyMouseEncoderSize);
        encoderSize.cell_width = static_cast<uint32_t>(m_cellWidth);
        encoderSize.cell_height = static_cast<uint32_t>(m_cellHeight);
        encoderSize.screen_width = static_cast<uint32_t>(m_cellWidth) * m_cols;
        encoderSize.screen_height = static_cast<uint32_t>(m_cellHeight) * m_rows;
        logGhosttyFailure("set Ghostty mouse encoder size",
                          ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_SIZE, &encoderSize));
    }

#ifdef QTGHOSTTY_TESTING
    ++m_debugResizeApplyCount;
#endif

    update();
}

void TerminalWidget::updateAfterPtyFlush(const QRect &repaintRegion) {
    if (repaintRegion.isValid()) {
        update(repaintRegion.adjusted(-1, -1, 1, 1));
        return;
    }

    update();
}

void TerminalWidget::clearRenderStateDirtyRows() {
    if (ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR, &m_rowIter) != GHOSTTY_SUCCESS)
        return;

    bool clean = false;
    while (ghostty_render_state_row_iterator_next(m_rowIter))
        ghostty_render_state_row_set(m_rowIter, GHOSTTY_RENDER_STATE_ROW_OPT_DIRTY, &clean);

    GhosttyRenderStateDirty cleanState = GHOSTTY_RENDER_STATE_DIRTY_FALSE;
    ghostty_render_state_set(m_renderState, GHOSTTY_RENDER_STATE_OPT_DIRTY, &cleanState);
}

size_t TerminalWidget::scrollbackByteBudget() const {
    return std::max<size_t>(kMinimumScrollbackBytes, static_cast<size_t>(m_scrollbackLines) * kBytesPerScrollbackLine);
}

bool TerminalWidget::applyScrollbackLimits() {
    if (!m_terminal)
        return false;

    size_t scrollbackMaxLines = static_cast<size_t>(m_scrollbackLines);
    GhosttyResult err =
        ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_SCROLLBACK_MAX_LINES, &scrollbackMaxLines);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to set Ghostty scrollback line limit" << err;
        return false;
    }

    size_t scrollbackMaxBytes = scrollbackByteBudget();
    err = ghostty_terminal_set(m_terminal, GHOSTTY_TERMINAL_OPT_SCROLLBACK_MAX_BYTES, &scrollbackMaxBytes);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to set Ghostty scrollback byte limit" << err;
        return false;
    }

    return true;
}

void TerminalWidget::checkVtProcessingError() {
    bool processingError = false;
    if (m_vtProcessingErrorReported || !m_terminal
        || ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_VT_PROCESSING_ERROR, &processingError)
               != GHOSTTY_SUCCESS
        || !processingError)
        return;

    m_vtProcessingErrorReported = true;
    qCWarning(terminalLog) << "Ghostty reported a terminal-owned VT processing failure";
    Q_EMIT vtProcessingErrorDetected();
}

void TerminalWidget::scheduleScrollbackCompression() {
    if (m_clipboardConsent)
        return;
    if (!m_terminal || !m_scrollbackCompressionTimer || !m_scrollbackCompressionAvailable)
        return;

    uint64_t activity = 0;
    const GhosttyResult err = ghostty_terminal_compression_activity(m_terminal, &activity);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to query Ghostty scrollback compression activity" << err;
        return;
    }

    if (m_scrollbackCompressionActivity && *m_scrollbackCompressionActivity == activity)
        return;

    m_scrollbackCompressionActivity = activity;
    m_scrollbackCompressionTimer->start(kScrollbackCompressionIdleMs);
}

void TerminalWidget::runScrollbackCompressionStep() {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_scrollbackCompressionTimer || !m_scrollbackCompressionAvailable)
        return;

    uint64_t activity = 0;
    GhosttyResult err = ghostty_terminal_compression_activity(m_terminal, &activity);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to query Ghostty scrollback compression activity" << err;
        return;
    }

    if (!m_scrollbackCompressionActivity || *m_scrollbackCompressionActivity != activity) {
        m_scrollbackCompressionActivity = activity;
        m_scrollbackCompressionTimer->start(kScrollbackCompressionIdleMs);
        return;
    }

    GhosttyTerminalCompressionResult result = GHOSTTY_TERMINAL_COMPRESSION_RESULT_COMPLETE;
    err = ghostty_terminal_compress(m_terminal, GHOSTTY_TERMINAL_COMPRESSION_MODE_INCREMENTAL, &result);
    if (err != GHOSTTY_SUCCESS) {
        qCWarning(terminalLog) << "Failed to compress Ghostty scrollback" << err;
        return;
    }

#ifdef QTGHOSTTY_TESTING
    ++m_debugScrollbackCompressionStepCount;
#endif

    switch (result) {
        case GHOSTTY_TERMINAL_COMPRESSION_RESULT_PENDING:
            m_scrollbackCompressionTimer->start(kScrollbackCompressionContinuationMs);
            break;
        case GHOSTTY_TERMINAL_COMPRESSION_RESULT_UNSUPPORTED:
            m_scrollbackCompressionAvailable = false;
            break;
        case GHOSTTY_TERMINAL_COMPRESSION_RESULT_COMPLETE:
            break;
        default:
            qCWarning(terminalLog) << "Ghostty returned an unknown scrollback compression result" << result;
            break;
    }
}

void TerminalWidget::finishEngineOperation() {
    m_engineBusy = false;
    if (m_ptySession)
        m_ptySession->setProcessingPaused(false);
    QMetaObject::invokeMethod(
        this,
        [this] {
            if (m_engineBusy)
                return;
            applyPendingResize();
            if (m_exitPending) {
                const int code = *m_exitPending;
                m_exitPending.reset();
                Q_EMIT sessionExited(code);
            }
            if (m_sessionClosePending) {
                m_sessionClosePending = false;
                onPtySessionClosed();
            }
            if (!m_pendingPtyData.isEmpty())
                scheduleTerminalRepaint();
            Q_EMIT terminalIdle();
            update();
        },
        Qt::QueuedConnection);
}

bool TerminalWidget::flushPendingPtyData(QRect *repaintRegion) {
    if (isTerminalBusy())
        return false;
    if (!m_terminal || m_pendingPtyData.isEmpty()) {
        return false;
    }
    m_engineBusy = true;
    if (m_ptySession)
        m_ptySession->setProcessingPaused(true);
    auto processing = qScopeGuard([this] { finishEngineOperation(); });
    applyPendingResizeImpl();

    const bool canDetectCursorOnly = repaintRegion && m_renderState && !m_renderStateDirty && !m_backBuffer.isNull()
                                     && m_preeditText.isEmpty() && isCursorOnlyPtyData(m_pendingPtyData);
    const QRect previousCursorRect = canDetectCursorOnly ? cursorPaintRect() : QRect();

#ifdef QTGHOSTTY_TESTING
    ++m_debugPtyFlushCount;
#endif
    const QByteArray batch = std::exchange(m_pendingPtyData, {});
    ghostty_terminal_vt_write(m_terminal, reinterpret_cast<const uint8_t *>(batch.constData()),
                              static_cast<size_t>(batch.size()));
    checkVtProcessingError();
    scheduleScrollbackCompression();
    invalidateLinkScanCache();
    clearHoverLink();
    m_renderStateDirty = true;
    updateViewportScrollState();

    if (canDetectCursorOnly && ghostty_render_state_update(m_renderState, m_terminal) == GHOSTTY_SUCCESS) {
        m_renderStateDirty = false;

        GhosttyRenderStateDirty dirtyState = GHOSTTY_RENDER_STATE_DIRTY_FULL;
        ghostty_render_state_get(m_renderState, GHOSTTY_RENDER_STATE_DATA_DIRTY, &dirtyState);
        if (dirtyState == GHOSTTY_RENDER_STATE_DIRTY_FALSE || dirtyState == GHOSTTY_RENDER_STATE_DIRTY_PARTIAL) {
            if (dirtyState == GHOSTTY_RENDER_STATE_DIRTY_PARTIAL)
                clearRenderStateDirtyRows();
            const QRect currentCursorRect = cursorPaintRect();
            *repaintRegion = previousCursorRect.united(currentCursorRect);
#ifdef QTGHOSTTY_TESTING
            ++m_debugCursorOnlyRepaintCount;
#endif
            notifyInputMethodCursorChange();
            return true;
        }
    }

    notifyInputMethodCursorChange();
    return false;
}

TerminalWidget::ViewportScrollState TerminalWidget::queryViewportScrollState() const {
    ViewportScrollState state;
    if (!m_terminal)
        return state;

    GhosttyTerminalScrollbar scrollbar = {};
    if (ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_SCROLLBAR, &scrollbar) != GHOSTTY_SUCCESS)
        return state;

    constexpr uint64_t kMaxInt = static_cast<uint64_t>(std::numeric_limits<int>::max());
    state.offset = static_cast<int>(qMin(scrollbar.offset, kMaxInt));
    state.totalRows = static_cast<int>(qMin(scrollbar.total, kMaxInt));
    state.visibleRows = static_cast<int>(qMin(scrollbar.len, kMaxInt));
    return state;
}

void TerminalWidget::updateViewportScrollState() {
    const ViewportScrollState state = queryViewportScrollState();
    if (state == m_viewportScrollState)
        return;

    m_viewportScrollState = state;
    clearHoverLink();
    Q_EMIT viewportScrollStateChanged();
}

void TerminalWidget::scrollViewportToBottom() {
    const ViewportScrollState state = queryViewportScrollState();
    if (state.offset >= state.maximumOffset())
        return;

    scrollViewportToOffsetImpl(state.maximumOffset());
}

void TerminalWidget::writeUserInput(const QByteArray &data) {
    if (isTerminalBusy())
        return;
    if (!m_ptySession || data.isEmpty())
        return;

    scrollViewportToBottom();
    m_ptySession->write(data);
}

void TerminalWidget::onRenderTimerTimeout() {
    if (isTerminalBusy())
        return;
    if (m_pendingPtyData.isEmpty()) {
        return;
    }

    QRect repaintRegion;
    flushPendingPtyData(&repaintRegion);
    updateAfterPtyFlush(repaintRegion);
    m_lastRenderTime.restart();
}

void TerminalWidget::renderPreeditText(QPainter &painter) {
    if (m_preeditText.isEmpty()) {
        return;
    }

    const QRect cursorRect = inputMethodCursorRect();
    const int baseline = cursorRect.y() + m_fontAscent;
    const int preeditWidth = unicodeTextCellWidth(m_preeditText) * m_cellWidth;
    const QRect backgroundRect(cursorRect.x(), cursorRect.y(), qMax(preeditWidth, cursorRect.width()), m_cellHeight);

    painter.fillRect(backgroundRect, palette().base());
    painter.setPen(palette().text().color());
    painter.setFont(m_font);
    painter.drawText(cursorRect.x(), baseline, m_preeditText);
    painter.drawLine(cursorRect.x(), cursorRect.y() + m_cellHeight - 1, cursorRect.x() + qMax(preeditWidth, 1),
                     cursorRect.y() + m_cellHeight - 1);
}

int TerminalWidget::unicodeTextCellWidth(const QString &text) const {
    const QList<uint> qtCodepoints = text.toUcs4();
    std::vector<uint32_t> codepoints;
    codepoints.reserve(static_cast<size_t>(qtCodepoints.size()));
    for (uint codepoint : qtCodepoints)
        codepoints.push_back(static_cast<uint32_t>(codepoint));

    int totalWidth = 0;
    for (size_t offset = 0; offset < codepoints.size();) {
        uint8_t width = 0;
        const size_t consumed =
            ghostty_unicode_grapheme_width(codepoints.data() + offset, codepoints.size() - offset, &width);
        if (consumed == 0)
            break;
        totalWidth += width;
        offset += consumed;
    }
    return totalWidth;
}

// ---------------------------------------------------------------------------
// Search
// ---------------------------------------------------------------------------

QString TerminalWidget::textForScreenRow(int row) const {
    QVector<int> unused;
    return textForScreenRowWithCellMap(row, unused);
}

QString TerminalWidget::textForScreenRowWithCellMap(int row, QVector<int> &cellOfChar) const {
    cellOfChar.clear();
    if (!m_terminal)
        return QString();

#ifdef QTGHOSTTY_TESTING
    ++m_debugTextForScreenRowCount;
#endif

    QString result;
    for (int col = 0; col < m_cols; ++col) {
        GhosttyPoint point = {
            .tag = GHOSTTY_POINT_TAG_SCREEN,
            .value = {.coordinate = {.x = static_cast<uint16_t>(col), .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef ref{};
        if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
            continue;

        uint32_t graphemes[16];
        size_t len = 0;
        if (ghostty_grid_ref_graphemes(&ref, graphemes, 16, &len) == GHOSTTY_SUCCESS && len > 0) {
            const int before = result.size();
            for (size_t i = 0; i < len; ++i)
                appendCodepoint(result, graphemes[i]);
            for (int j = before; j < result.size(); ++j)
                cellOfChar.append(col);
        }
    }
    return result;
}

void TerminalWidget::performSearch(const QString &query) {
    if (isTerminalBusy())
        return;
    m_searchMatches.clear();
    m_currentSearchIndex = -1;

    if (query.isEmpty() || !m_terminal) {
        update();
        return;
    }

    size_t totalRows = 0;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_TOTAL_ROWS, &totalRows);

    for (size_t row = 0; row < totalRows; ++row) {
        QString line = textForScreenRow(static_cast<int>(row));
        int pos = 0;
        while ((pos = line.indexOf(query, pos, Qt::CaseInsensitive)) != -1) {
            m_searchMatches.append({static_cast<int>(row), pos, static_cast<int>(pos + query.length())});
            pos += query.length();
        }
    }

    if (!m_searchMatches.isEmpty()) {
        m_currentSearchIndex = 0;
        scrollToSearchMatch();
    }

    update();
}

void TerminalWidget::clearSearch() {
    m_searchMatches.clear();
    m_currentSearchIndex = -1;
    update();
}

void TerminalWidget::findNext() {
    if (isTerminalBusy())
        return;
    if (m_searchMatches.isEmpty())
        return;
    m_currentSearchIndex = (m_currentSearchIndex + 1) % m_searchMatches.size();
    scrollToSearchMatch();
    update();
}

void TerminalWidget::findPrevious() {
    if (isTerminalBusy())
        return;
    if (m_searchMatches.isEmpty())
        return;
    m_currentSearchIndex = m_currentSearchIndex - 1;
    if (m_currentSearchIndex < 0)
        m_currentSearchIndex = m_searchMatches.size() - 1;
    scrollToSearchMatch();
    update();
}

bool TerminalWidget::hasSearchMatches() const {
    return !m_searchMatches.isEmpty();
}

void TerminalWidget::scrollToSearchMatch() {
    if (m_currentSearchIndex < 0 || m_currentSearchIndex >= m_searchMatches.size())
        return;

    const int matchRow = m_searchMatches[m_currentSearchIndex].row;
    const ViewportScrollState state = queryViewportScrollState();
    if (matchRow >= state.offset && matchRow < state.offset + state.visibleRows)
        return;

    int targetOffset = matchRow - state.visibleRows / 2;
    targetOffset = qBound(0, targetOffset, state.maximumOffset());
    scrollViewportToOffset(targetOffset);
}

// ---------------------------------------------------------------------------
// Mouse selection
// ---------------------------------------------------------------------------

void TerminalWidget::mousePressEvent(QMouseEvent *event) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_ptySession)
        return;

    // Ctrl+LeftButton: check for hyperlink first, regardless of mouse tracking
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
        const LinkRange range = linkRangeAtPosition(event->pos());
        if (range.isValid()) {
            Q_EMIT linkActivated(range.uri);
            if (range.osc8)
                Q_EMIT hyperlinkActivated(range.uri);
            event->accept();
            return;
        }
    }

    bool mouseTracking = false;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &mouseTracking);

    if (mouseTracking && m_mouseEncoder && m_mouseEvent) {
        stopSelectionAutoScroll();
        logGhosttyFailure("sync Ghostty mouse encoder with terminal",
                          ghostty_mouse_encoder_set_from_terminal(m_mouseEncoder, m_terminal));
        logGhosttyFailure("set Ghostty mouse event action",
                          ghostty_mouse_event_set_action(m_mouseEvent, GHOSTTY_MOUSE_ACTION_PRESS));
        logGhosttyFailure("set Ghostty mouse event button",
                          ghostty_mouse_event_set_button(m_mouseEvent, ghosttyMouseButtonForQt(event->button())));
        logGhosttyFailure("set Ghostty mouse event mods",
                          ghostty_mouse_event_set_mods(m_mouseEvent, ghosttyMouseMods(event->modifiers())));
        GhosttyMousePosition pos = ghosttyMousePositionForEvent(event->position());
        logGhosttyFailure("set Ghostty mouse event position", ghostty_mouse_event_set_position(m_mouseEvent, pos));

        bool anyButton = event->buttons() != Qt::NoButton;
        logGhosttyFailure(
            "sync Ghostty mouse button state",
            ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_ANY_BUTTON_PRESSED, &anyButton));

        encodeAndSendMouseEvent(m_mouseEncoder, m_mouseEvent, m_ptySession);
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        const int col = viewportColumnForPosition(event->pos());
        const int viewportRow = viewportRowForPosition(event->pos());
        const int screenRow = screenRowForViewportRow(viewportRow);

        // Detect multi-click
        constexpr int kMultiClickIntervalMs = 400;
        constexpr int kMultiClickDistancePx = 5;
        if (m_clickTimer.isValid() && m_clickTimer.elapsed() < kMultiClickIntervalMs
            && (event->pos() - m_lastClickPos).manhattanLength() < kMultiClickDistancePx) {
            m_clickCount = qMin(m_clickCount + 1, 3);
        } else {
            m_clickCount = 1;
        }
        m_clickTimer.start();
        m_lastClickPos = event->pos();
        m_selectionDragStartPos = event->pos();
        m_selectionDragActive = false;

        m_clickAnchorRow = screenRow;
        m_clickAnchorCol = col;

        switch (m_clickCount) {
            case 1:
                m_clickMode = ClickMode::Single;
                m_selection.active = false;
                m_selection.startCol = col;
                m_selection.startRow = screenRow;
                m_selection.endCol = col;
                m_selection.endRow = screenRow;
                break;
            case 2:
                m_clickMode = ClickMode::Word;
                selectWordAt(screenRow, col);
                break;
            case 3:
                m_clickMode = ClickMode::Line;
                selectLineAt(screenRow);
                break;
        }
        update();
    }
}

void TerminalWidget::mouseMoveEvent(QMouseEvent *event) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_ptySession)
        return;

    m_lastMousePos = event->pos();

    bool mouseTracking = false;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &mouseTracking);

    if (mouseTracking && m_mouseEncoder && m_mouseEvent) {
        stopSelectionAutoScroll();
        // Update hyperlink hover state without changing cursor (terminal app owns cursor)
        updateHyperlinkHoverState(event->pos(), false);

        logGhosttyFailure("sync Ghostty mouse encoder with terminal",
                          ghostty_mouse_encoder_set_from_terminal(m_mouseEncoder, m_terminal));
        logGhosttyFailure("set Ghostty mouse event action",
                          ghostty_mouse_event_set_action(m_mouseEvent, GHOSTTY_MOUSE_ACTION_MOTION));

        GhosttyMouseButton heldButton = ghosttyMouseButtonForHeld(event->buttons());
        if (heldButton == GHOSTTY_MOUSE_BUTTON_UNKNOWN)
            logGhosttyFailure("clear Ghostty mouse event button", ghostty_mouse_event_clear_button(m_mouseEvent));
        else
            logGhosttyFailure("set Ghostty mouse event button",
                              ghostty_mouse_event_set_button(m_mouseEvent, heldButton));

        logGhosttyFailure("set Ghostty mouse event mods",
                          ghostty_mouse_event_set_mods(m_mouseEvent, ghosttyMouseMods(event->modifiers())));
        GhosttyMousePosition pos = ghosttyMousePositionForEvent(event->position());
        logGhosttyFailure("set Ghostty mouse event position", ghostty_mouse_event_set_position(m_mouseEvent, pos));

        bool anyButton = event->buttons() != Qt::NoButton;
        logGhosttyFailure(
            "sync Ghostty mouse button state",
            ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_ANY_BUTTON_PRESSED, &anyButton));

        encodeAndSendMouseEvent(m_mouseEncoder, m_mouseEvent, m_ptySession);
        event->accept();
        return;
    }

    updateHyperlinkHoverState(event->pos());

    if (event->buttons() & Qt::LeftButton) {
        if (!m_selectionDragActive
            && (event->pos() - m_selectionDragStartPos).manhattanLength() < QApplication::startDragDistance()) {
            return;
        }
        m_selectionDragActive = true;
        extendSelectionToPosition(event->pos());
        updateSelectionAutoScroll(event->pos());
    }
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (isTerminalBusy())
        return;
    if (!m_terminal || !m_ptySession)
        return;

    bool mouseTracking = false;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &mouseTracking);

    if (mouseTracking && m_mouseEncoder && m_mouseEvent) {
        stopSelectionAutoScroll();
        logGhosttyFailure("sync Ghostty mouse encoder with terminal",
                          ghostty_mouse_encoder_set_from_terminal(m_mouseEncoder, m_terminal));
        logGhosttyFailure("set Ghostty mouse event action",
                          ghostty_mouse_event_set_action(m_mouseEvent, GHOSTTY_MOUSE_ACTION_RELEASE));
        logGhosttyFailure("set Ghostty mouse event button",
                          ghostty_mouse_event_set_button(m_mouseEvent, ghosttyMouseButtonForQt(event->button())));
        logGhosttyFailure("set Ghostty mouse event mods",
                          ghostty_mouse_event_set_mods(m_mouseEvent, ghosttyMouseMods(event->modifiers())));
        GhosttyMousePosition pos = ghosttyMousePositionForEvent(event->position());
        logGhosttyFailure("set Ghostty mouse event position", ghostty_mouse_event_set_position(m_mouseEvent, pos));

        bool anyButton = event->buttons() != Qt::NoButton;
        logGhosttyFailure(
            "sync Ghostty mouse button state",
            ghostty_mouse_encoder_set(m_mouseEncoder, GHOSTTY_MOUSE_ENCODER_OPT_ANY_BUTTON_PRESSED, &anyButton));

        encodeAndSendMouseEvent(m_mouseEncoder, m_mouseEvent, m_ptySession);

        if (!anyButton)
            logGhosttyFailure("reset Ghostty mouse encoder", ghostty_mouse_encoder_reset(m_mouseEncoder));

        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        const bool selectionWasDragged = m_selectionDragActive;
        if (selectionWasDragged)
            extendSelectionToPosition(event->pos());

        stopSelectionAutoScroll();

        if (m_selection.active) {
            QString text = selectedText();
            if (!text.isEmpty())
                setSelectionClipboardText(text);
        }
    }

    if (event->button() == Qt::MiddleButton) {
        requestPaste(selectionClipboardText().toUtf8(), GHOSTTY_CLIPBOARD_LOCATION_PRIMARY,
                     GHOSTTY_PASTE_SOURCE_CLIPBOARD);
        event->accept();
    }
}

void TerminalWidget::extendSelectionToPosition(const QPoint &position) {
    const int col = viewportColumnForPosition(position);
    const int screenRow = screenRowForViewportRow(viewportRowForPosition(position));

    switch (m_clickMode) {
        case ClickMode::Single:
            m_selection.endCol = col;
            m_selection.endRow = screenRow;
            m_selection.active = true;
            break;
        case ClickMode::Word:
            extendWordSelection(screenRow, col);
            break;
        case ClickMode::Line:
            extendLineSelection(screenRow);
            break;
    }
    update();
}

void TerminalWidget::updateSelectionAutoScroll(const QPoint &position) {
    if (!m_selectionDragActive || m_cellHeight <= 0 || !m_selectionAutoScrollTimer)
        return;

    m_lastMousePos = position;
    const QRect contentRect = terminalContentRect();
    if (position.y() < contentRect.top() || position.y() > contentRect.bottom()) {
        if (!m_selectionAutoScrollTimer->isActive())
            m_selectionAutoScrollTimer->start();
        return;
    }

    stopSelectionAutoScroll();
}

void TerminalWidget::stopSelectionAutoScroll() {
    m_selectionDragActive = false;
    if (m_selectionAutoScrollTimer)
        m_selectionAutoScrollTimer->stop();
}

void TerminalWidget::handleSelectionAutoScroll() {
    if (isTerminalBusy())
        return;
    if (!m_selectionDragActive || !m_terminal || !m_selectionAutoScrollTimer) {
        stopSelectionAutoScroll();
        return;
    }

    const QRect contentRect = terminalContentRect();
    int deltaRows = 0;
    if (m_lastMousePos.y() < contentRect.top()) {
        deltaRows = -1;
    } else if (m_lastMousePos.y() > contentRect.bottom()) {
        deltaRows = 1;
    } else {
        stopSelectionAutoScroll();
        return;
    }

    const int previousOffset = queryViewportScrollState().offset;
    scrollViewportBy(deltaRows);
    if (queryViewportScrollState().offset != previousOffset) {
        extendSelectionToPosition(m_lastMousePos);
    } else {
        stopSelectionAutoScroll();
    }
}

void TerminalWidget::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    clearHoverLink();
}

int TerminalWidget::screenRowForViewportRow(int viewportRow) const {
    if (!m_terminal)
        return viewportRow;
    GhosttyTerminalScrollbar scrollbar = {};
    if (ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_SCROLLBAR, &scrollbar) != GHOSTTY_SUCCESS)
        return viewportRow;
    return static_cast<int>(viewportRow + scrollbar.offset);
}

bool TerminalWidget::cellInSelection(int screenRow, int col) const {
    if (!m_selection.active)
        return false;

    int top = qMin(m_selection.startRow, m_selection.endRow);
    int bottom = qMax(m_selection.startRow, m_selection.endRow);
    if (screenRow < top || screenRow > bottom)
        return false;

    int topCol = (m_selection.startRow <= m_selection.endRow) ? m_selection.startCol : m_selection.endCol;
    int bottomCol = (m_selection.startRow <= m_selection.endRow) ? m_selection.endCol : m_selection.startCol;
    int left = qMin(topCol, bottomCol);
    int right = qMax(topCol, bottomCol);

    if (top == bottom) {
        return col >= left && col <= right;
    }

    if (screenRow == top)
        return col >= topCol;
    if (screenRow == bottom)
        return col <= bottomCol;
    return true;
}

QString TerminalWidget::selectedText() const {
    if (isTerminalBusy())
        return {};
    if (!m_selection.active || !m_terminal)
        return QString();

    int top = qMin(m_selection.startRow, m_selection.endRow);
    int bottom = qMax(m_selection.startRow, m_selection.endRow);
    int topCol = (m_selection.startRow <= m_selection.endRow) ? m_selection.startCol : m_selection.endCol;
    int bottomCol = (m_selection.startRow <= m_selection.endRow) ? m_selection.endCol : m_selection.startCol;

    auto isRowWrapped = [&](int row) -> bool {
        GhosttyPoint wp = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                           .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef wref{};
        if (ghostty_terminal_grid_ref(m_terminal, wp, &wref) != GHOSTTY_SUCCESS)
            return false;
        GhosttyRow row_ = 0;
        if (ghostty_grid_ref_row(&wref, &row_) != GHOSTTY_SUCCESS || row_ == 0)
            return false;
        bool wrapped = false;
        ghostty_row_get(row_, GHOSTTY_ROW_DATA_WRAP, &wrapped);
        return wrapped;
    };

    QStringList lines;
    for (int row = top; row <= bottom; ++row) {
        QString line;
        int left = 0;
        int right = m_cols - 1;

        if (row == top && row == bottom) {
            left = qMin(topCol, bottomCol);
            right = qMax(topCol, bottomCol);
        } else if (row == top) {
            left = topCol;
        } else if (row == bottom) {
            right = bottomCol;
        }

        for (int col = left; col <= right; ++col) {
            GhosttyPoint point = {
                .tag = GHOSTTY_POINT_TAG_SCREEN,
                .value = {.coordinate = {.x = static_cast<uint16_t>(col), .y = static_cast<uint32_t>(row)}}};
            GhosttyGridRef ref{};
            if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
                continue;

            uint32_t graphemes[16];
            size_t len = 0;
            if (ghostty_grid_ref_graphemes(&ref, graphemes, 16, &len) == GHOSTTY_SUCCESS && len > 0) {
                for (size_t i = 0; i < len; ++i)
                    appendCodepoint(line, graphemes[i]);
            }
        }
        if (row > top && isRowWrapped(row - 1)) {
            if (!lines.isEmpty())
                lines.last().append(line);
            else
                lines.append(line);
        } else {
            lines.append(line);
        }
    }
    return lines.join("\n");
}

bool TerminalWidget::hasSelection() const {
    return m_selection.active;
}

void TerminalWidget::copyToClipboard() {
    if (isTerminalBusy())
        return;
    QString text = selectedText();
    if (!text.isEmpty())
        QGuiApplication::clipboard()->setText(text);
}

void TerminalWidget::setSelectionClipboardText(const QString &text) {
    QGuiApplication::clipboard()->setText(text, QClipboard::Selection);
}

QString TerminalWidget::selectionClipboardText() const {
    return QString::fromUtf8(
        clipboardBytes(QGuiApplication::clipboard()->mimeData(QClipboard::Selection), QStringLiteral("text/plain")));
}

QStringList TerminalWidget::selectionClipboardFormats() const {
    return clipboardFormats(QGuiApplication::clipboard()->mimeData(QClipboard::Selection));
}

bool TerminalWidget::canPasteClipboard() const {
    if (isTerminalBusy())
        return false;
    bool sourceValid = true;
    const auto formats = clipboardFormats(QGuiApplication::clipboard()->mimeData(), &sourceValid);
    if (!sourceValid)
        return false;
    if (formats.contains(QStringLiteral("text/plain")))
        return true;
    bool events = false;
    return m_terminal && terminalModeGet(m_terminal, GHOSTTY_MODE_KITTY_PASTE_EVENTS, &events) == GHOSTTY_SUCCESS
           && events && !formats.isEmpty();
}

void TerminalWidget::pasteFromClipboard() {
    if (isTerminalBusy())
        return;
    bool sourceValid = true;
    const auto text =
        clipboardBytes(QGuiApplication::clipboard()->mimeData(), QStringLiteral("text/plain"), &sourceValid);
    if (!sourceValid)
        return;
    requestPaste(text, GHOSTTY_CLIPBOARD_LOCATION_STANDARD, GHOSTTY_PASTE_SOURCE_CLIPBOARD);
}

void TerminalWidget::requestPaste(const QByteArray &text, GhosttyClipboardLocation location,
                                  GhosttyPasteSource source) {
    clearPendingPaste();
    if (isTerminalBusy() || !m_ptySession || !m_terminal)
        return;

    PasteSnapshot snapshot{++m_nextPasteId, text, location, source, {}};
    if (!text.isEmpty())
        snapshot.contents.insert(QStringLiteral("text/plain"), text);
    if (source == GHOSTTY_PASTE_SOURCE_CLIPBOARD) {
        const auto *mime = QGuiApplication::clipboard()->mimeData(
            location == GHOSTTY_CLIPBOARD_LOCATION_STANDARD ? QClipboard::Clipboard : QClipboard::Selection);
        // Event advertisement needs names only. The text retry owns the confirmed bytes.
        const auto formats =
            location == GHOSTTY_CLIPBOARD_LOCATION_STANDARD ? clipboardFormats(mime) : selectionClipboardFormats();
        for (const auto &format : formats)
            if (validMime(format.toLatin1()))
                snapshot.contents.insert(format, format == QStringLiteral("text/plain") ? text : QByteArray());
    }
    if (snapshot.contents.isEmpty())
        return;
    const GhosttyResult result = pasteSnapshot(snapshot, false);
    if (result == GHOSTTY_REJECTED) {
        m_pendingPaste = snapshot;
        Q_EMIT pasteConfirmationRequested(snapshot.id, QString::fromUtf8(snapshot.text));
    }
}

GhosttyResult TerminalWidget::pasteSnapshot(const PasteSnapshot &snapshot, bool allowUnsafe) {
    if (m_engineBusy)
        return GHOSTTY_IO_ERROR;
    if (!m_ptySession->canEnqueueWrite(snapshot.text.size() + 256 * 1024))
        return GHOSTTY_IO_ERROR;
    std::vector<QByteArray> names;
    std::vector<GhosttyString> mimes;
    for (auto it = snapshot.contents.cbegin(); it != snapshot.contents.cend(); ++it)
        names.push_back(it.key().toLatin1());
    for (const auto &name : names)
        mimes.push_back(borrowedString(name));
    GhosttyPaste paste = GHOSTTY_INIT_SIZED(GhosttyPaste);
    paste.location = snapshot.location;
    paste.source = snapshot.source;
    paste.mimes = mimes.data();
    paste.mimes_len = mimes.size();
    paste.reader = {[](void *userdata, GhosttyString name, GhosttyWriter writer) {
                        const auto &snapshot = *static_cast<const PasteSnapshot *>(userdata);
                        const auto bytes = snapshot.contents.value(
                            QString::fromLatin1(reinterpret_cast<const char *>(name.ptr), qsizetype(name.len)));
                        return bytes.isEmpty()
                               || writer.write(writer.userdata, reinterpret_cast<const uint8_t *>(bytes.constData()),
                                               size_t(bytes.size()));
                    },
                    const_cast<PasteSnapshot *>(&snapshot)};
    m_engineBusy = true;
    m_ptySession->setProcessingPaused(true);
    auto processing = qScopeGuard([this] { finishEngineOperation(); });
    QByteArray output;
    m_capturedPtyOutput = &output;
    auto capture = qScopeGuard([this] { m_capturedPtyOutput = nullptr; });
    paste.allow_unsafe = allowUnsafe;
    bool written = false;
    const GhosttyResult result = ghostty_terminal_paste(m_terminal, &paste, &written);
    m_capturedPtyOutput = nullptr;
    if (result == GHOSTTY_SUCCESS && written) {
        if (!m_ptySession->enqueueWriteAll(output))
            return GHOSTTY_IO_ERROR;
        scrollViewportToBottom();
    } else if (result != GHOSTTY_SUCCESS && result != GHOSTTY_REJECTED)
        qCWarning(terminalLog) << "Failed to paste terminal text" << result;
    return result;
}

void TerminalWidget::clearPendingPaste() {
    if (!m_pendingPaste)
        return;
    const quint64 requestId = m_pendingPaste->id;
    m_pendingPaste.reset();
    Q_EMIT pasteConfirmationFinished(requestId);
}

void TerminalWidget::confirmPaste(quint64 requestId, bool approved) {
    if (!m_pendingPaste || m_pendingPaste->id != requestId)
        return;
    const PasteSnapshot snapshot = std::move(*m_pendingPaste);
    clearPendingPaste();
    if (approved && m_terminal && m_ptySession)
        pasteSnapshot(snapshot, true);
}

void TerminalWidget::selectAll() {
    if (isTerminalBusy())
        return;
    if (!m_terminal)
        return;
    size_t totalRows = 0;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_TOTAL_ROWS, &totalRows);
    m_selection.active = true;
    m_selection.startRow = 0;
    m_selection.startCol = 0;
    m_selection.endRow = static_cast<int>(totalRows) - 1;
    m_selection.endCol = m_cols - 1;
    update();
}

bool TerminalWidget::isWordBoundary(uint32_t codepoint) const {
    switch (codepoint) {
        case 0:
        case ' ':
        case '\t':
        case '\'':
        case '"':
        case '`':
        case '|':
        case ':':
        case ';':
        case ',':
        case '(':
        case ')':
        case '[':
        case ']':
        case '{':
        case '}':
        case '<':
        case '>':
        case '$':
        case '=':
        case '&':
        case '+':
        case '!':
        case '?':
        case '*':
        case '#':
        case '%':
        case '^':
        case '~':
        case '\\':
        case 0x2502: // box-drawing vertical bar │
            return true;
        default:
            break;
    }

    // ASCII letters, digits and the connector chars '-', '_', '.', '/', '@'
    // stay word characters so identifiers, paths, versions and hyphenated
    // names keep selecting as a single word.
    if (codepoint < 0x80)
        return false;

    // For non-ASCII text classify by Unicode category so CJK and full-width
    // punctuation (，、。：；（）【】《》？！…) and symbols act as word
    // boundaries, mirroring the ASCII set above, while letters, digits and
    // marks remain word characters. Use the uint overloads so supplementary
    // plane codepoints are classified correctly.
    return QChar::isPunct(codepoint) || QChar::isSpace(codepoint) || QChar::isSymbol(codepoint);
}

uint32_t TerminalWidget::codepointAtCell(int screenRow, int col) const {
    if (!m_terminal || col < 0 || col >= static_cast<int>(m_cols))
        return 0;

    GhosttyPoint point = {
        .tag = GHOSTTY_POINT_TAG_SCREEN,
        .value = {.coordinate = {.x = static_cast<uint16_t>(col), .y = static_cast<uint32_t>(screenRow)}}};
    GhosttyGridRef ref{};
    if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
        return 0;
    uint32_t graphemes[16];
    size_t len = 0;
    if (ghostty_grid_ref_graphemes(&ref, graphemes, 16, &len) == GHOSTTY_SUCCESS && len > 0)
        return graphemes[0];
    return 0;
}

GhosttyCellWide TerminalWidget::cellWidthAtCell(int screenRow, int col) const {
    if (!m_terminal || col < 0 || col >= static_cast<int>(m_cols))
        return GHOSTTY_CELL_WIDE_NARROW;

    GhosttyPoint point = {
        .tag = GHOSTTY_POINT_TAG_SCREEN,
        .value = {.coordinate = {.x = static_cast<uint16_t>(col), .y = static_cast<uint32_t>(screenRow)}}};
    GhosttyGridRef ref{};
    if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
        return GHOSTTY_CELL_WIDE_NARROW;
    GhosttyCell cell = 0;
    if (ghostty_grid_ref_cell(&ref, &cell) != GHOSTTY_SUCCESS)
        return GHOSTTY_CELL_WIDE_NARROW;
    GhosttyCellWide wide = GHOSTTY_CELL_WIDE_NARROW;
    ghostty_cell_get(cell, GHOSTTY_CELL_DATA_WIDE, &wide);
    return wide;
}

bool TerminalWidget::rowFlagAt(int screenRow, GhosttyRowData data) const {
    if (!m_terminal || screenRow < 0)
        return false;

    size_t totalRows = 0;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_TOTAL_ROWS, &totalRows);
    if (screenRow >= static_cast<int>(totalRows))
        return false;

    GhosttyPoint point = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                          .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(screenRow)}}};
    GhosttyGridRef ref{};
    if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
        return false;
    GhosttyRow row = 0;
    if (ghostty_grid_ref_row(&ref, &row) != GHOSTTY_SUCCESS || row == 0)
        return false;
    bool flag = false;
    ghostty_row_get(row, data, &flag);
    return flag;
}

bool TerminalWidget::isRowWrapped(int screenRow) const {
    return rowFlagAt(screenRow, GHOSTTY_ROW_DATA_WRAP);
}

bool TerminalWidget::isRowContinuation(int screenRow) const {
    return rowFlagAt(screenRow, GHOSTTY_ROW_DATA_WRAP_CONTINUATION);
}

void TerminalWidget::wordBoundsAt(int screenRow, int col, int *startCol, int *endCol) const {
    *startCol = col;
    *endCol = col;
    if (!m_terminal || col < 0 || col >= static_cast<int>(m_cols))
        return;

    int adjustedCol = col;
    GhosttyCellWide clickedWide = cellWidthAtCell(screenRow, col);
    if (clickedWide == GHOSTTY_CELL_WIDE_SPACER_TAIL || clickedWide == GHOSTTY_CELL_WIDE_SPACER_HEAD) {
        adjustedCol = qMax(0, col - 1);
    }

    uint32_t anchorCp = codepointAtCell(screenRow, adjustedCol);
    const bool anchorIsBoundary = isWordBoundary(anchorCp);

    for (int c = adjustedCol; c >= 0; --c) {
        GhosttyCellWide cw = cellWidthAtCell(screenRow, c);
        if (cw == GHOSTTY_CELL_WIDE_SPACER_TAIL || cw == GHOSTTY_CELL_WIDE_SPACER_HEAD)
            continue;
        uint32_t cp = codepointAtCell(screenRow, c);
        if (isWordBoundary(cp) != anchorIsBoundary) {
            *startCol = c + 1;
            break;
        }
        *startCol = c;
    }

    for (int c = adjustedCol; c < static_cast<int>(m_cols); ++c) {
        GhosttyCellWide cw = cellWidthAtCell(screenRow, c);
        if (cw == GHOSTTY_CELL_WIDE_SPACER_TAIL || cw == GHOSTTY_CELL_WIDE_SPACER_HEAD)
            continue;
        uint32_t cp = codepointAtCell(screenRow, c);
        if (isWordBoundary(cp) != anchorIsBoundary) {
            *endCol = c - 1;
            break;
        }
        int advance = (cw == GHOSTTY_CELL_WIDE_WIDE) ? 2 : 1;
        *endCol = c + advance - 1;
        if (cw == GHOSTTY_CELL_WIDE_WIDE)
            ++c;
    }
}

void TerminalWidget::wordRangeAt(int screenRow, int col, int *startRow, int *startCol, int *endRow, int *endCol) const {
    *startRow = screenRow;
    *endRow = screenRow;
    wordBoundsAt(screenRow, col, startCol, endCol);
    if (!m_terminal)
        return;

    const bool anchorIsBoundary = isWordBoundary(codepointAtCell(screenRow, *startCol));

    while (*startCol == 0 && isRowContinuation(*startRow)) {
        const int previousRow = *startRow - 1;
        if (!isRowWrapped(previousRow))
            break;

        int previousStartCol = 0;
        int previousEndCol = 0;
        wordBoundsAt(previousRow, m_cols - 1, &previousStartCol, &previousEndCol);
        if (previousEndCol < static_cast<int>(m_cols) - 1
            || isWordBoundary(codepointAtCell(previousRow, previousEndCol)) != anchorIsBoundary) {
            break;
        }

        *startRow = previousRow;
        *startCol = previousStartCol;
    }

    while (*endCol >= static_cast<int>(m_cols) - 1 && isRowWrapped(*endRow)) {
        const int nextRow = *endRow + 1;
        if (!isRowContinuation(nextRow))
            break;

        int nextStartCol = 0;
        int nextEndCol = 0;
        wordBoundsAt(nextRow, 0, &nextStartCol, &nextEndCol);
        if (nextStartCol != 0 || isWordBoundary(codepointAtCell(nextRow, nextStartCol)) != anchorIsBoundary)
            break;

        *endRow = nextRow;
        *endCol = nextEndCol;
    }
}

void TerminalWidget::selectWordAt(int screenRow, int col) {
    int startRow = screenRow;
    int startCol = col;
    int endRow = screenRow;
    int endCol = col;
    wordRangeAt(screenRow, col, &startRow, &startCol, &endRow, &endCol);
    m_selection.active = true;
    m_selection.startRow = startRow;
    m_selection.startCol = startCol;
    m_selection.endRow = endRow;
    m_selection.endCol = endCol;
}

void TerminalWidget::selectLineAt(int screenRow) {
    if (!m_terminal) {
        m_selection.active = true;
        m_selection.startRow = screenRow;
        m_selection.startCol = 0;
        m_selection.endRow = screenRow;
        m_selection.endCol = m_cols - 1;
        return;
    }

    size_t totalRows = 0;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_TOTAL_ROWS, &totalRows);

    auto isRowWrapped = [&](int row) -> bool {
        if (row < 0 || row >= static_cast<int>(totalRows))
            return false;
        GhosttyPoint point = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                              .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef ref{};
        if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
            return false;
        GhosttyRow row_ = 0;
        if (ghostty_grid_ref_row(&ref, &row_) != GHOSTTY_SUCCESS || row_ == 0)
            return false;
        bool wrapped = false;
        ghostty_row_get(row_, GHOSTTY_ROW_DATA_WRAP, &wrapped);
        return wrapped;
    };

    auto isRowContinuation = [&](int row) -> bool {
        if (row < 0 || row >= static_cast<int>(totalRows))
            return false;
        GhosttyPoint point = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                              .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef ref{};
        if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
            return false;
        GhosttyRow row_ = 0;
        if (ghostty_grid_ref_row(&ref, &row_) != GHOSTTY_SUCCESS || row_ == 0)
            return false;
        bool cont = false;
        ghostty_row_get(row_, GHOSTTY_ROW_DATA_WRAP_CONTINUATION, &cont);
        return cont;
    };

    int startRow = screenRow;
    while (startRow > 0 && isRowContinuation(startRow))
        --startRow;

    int endRow = screenRow;
    while (isRowWrapped(endRow) && endRow < static_cast<int>(totalRows) - 1)
        ++endRow;

    m_selection.active = true;
    m_selection.startRow = startRow;
    m_selection.startCol = 0;
    m_selection.endRow = endRow;
    m_selection.endCol = m_cols - 1;
}

void TerminalWidget::extendWordSelection(int screenRow, int col) {
    int anchorStartRow = m_clickAnchorRow;
    int anchorWordStart = 0;
    int anchorEndRow = m_clickAnchorRow;
    int anchorWordEnd = 0;
    wordRangeAt(m_clickAnchorRow, m_clickAnchorCol, &anchorStartRow, &anchorWordStart, &anchorEndRow, &anchorWordEnd);

    int currentStartRow = screenRow;
    int currentWordStart = 0;
    int currentEndRow = screenRow;
    int currentWordEnd = 0;
    wordRangeAt(screenRow, col, &currentStartRow, &currentWordStart, &currentEndRow, &currentWordEnd);

    if (screenRow < m_clickAnchorRow || (screenRow == m_clickAnchorRow && col < m_clickAnchorCol)) {
        m_selection.startRow = currentStartRow;
        m_selection.startCol = currentWordStart;
        m_selection.endRow = anchorEndRow;
        m_selection.endCol = anchorWordEnd;
    } else {
        m_selection.startRow = anchorStartRow;
        m_selection.startCol = anchorWordStart;
        m_selection.endRow = currentEndRow;
        m_selection.endCol = currentWordEnd;
    }
    m_selection.active = true;
}

void TerminalWidget::extendLineSelection(int screenRow) {
    if (!m_terminal) {
        if (screenRow < m_clickAnchorRow) {
            m_selection.startRow = screenRow;
            m_selection.startCol = 0;
            m_selection.endRow = m_clickAnchorRow;
            m_selection.endCol = m_cols - 1;
        } else {
            m_selection.startRow = m_clickAnchorRow;
            m_selection.startCol = 0;
            m_selection.endRow = screenRow;
            m_selection.endCol = m_cols - 1;
        }
        m_selection.active = true;
        return;
    }

    size_t totalRows = 0;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_TOTAL_ROWS, &totalRows);

    auto isRowWrapped = [&](int row) -> bool {
        if (row < 0 || row >= static_cast<int>(totalRows))
            return false;
        GhosttyPoint point = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                              .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef ref{};
        if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
            return false;
        GhosttyRow row_ = 0;
        if (ghostty_grid_ref_row(&ref, &row_) != GHOSTTY_SUCCESS || row_ == 0)
            return false;
        bool wrapped = false;
        ghostty_row_get(row_, GHOSTTY_ROW_DATA_WRAP, &wrapped);
        return wrapped;
    };

    auto isRowContinuation = [&](int row) -> bool {
        if (row < 0 || row >= static_cast<int>(totalRows))
            return false;
        GhosttyPoint point = {.tag = GHOSTTY_POINT_TAG_SCREEN,
                              .value = {.coordinate = {.x = 0, .y = static_cast<uint32_t>(row)}}};
        GhosttyGridRef ref{};
        if (ghostty_terminal_grid_ref(m_terminal, point, &ref) != GHOSTTY_SUCCESS)
            return false;
        GhosttyRow row_ = 0;
        if (ghostty_grid_ref_row(&ref, &row_) != GHOSTTY_SUCCESS || row_ == 0)
            return false;
        bool cont = false;
        ghostty_row_get(row_, GHOSTTY_ROW_DATA_WRAP_CONTINUATION, &cont);
        return cont;
    };

    auto logicalLineStart = [&](int row) -> int {
        int r = row;
        while (r > 0 && isRowContinuation(r))
            --r;
        return r;
    };

    auto logicalLineEnd = [&](int row) -> int {
        int r = row;
        while (isRowWrapped(r) && r < static_cast<int>(totalRows) - 1)
            ++r;
        return r;
    };

    int anchorStart = logicalLineStart(m_clickAnchorRow);
    int anchorEnd = logicalLineEnd(m_clickAnchorRow);
    int dragStart = logicalLineStart(screenRow);
    int dragEnd = logicalLineEnd(screenRow);

    if (dragStart < anchorStart) {
        m_selection.startRow = dragStart;
        m_selection.startCol = 0;
        m_selection.endRow = anchorEnd;
        m_selection.endCol = m_cols - 1;
    } else {
        m_selection.startRow = anchorStart;
        m_selection.startCol = 0;
        m_selection.endRow = dragEnd;
        m_selection.endCol = m_cols - 1;
    }
    m_selection.active = true;
}

void TerminalWidget::zoomIn() {
    QFont f = m_font;
    f.setPointSize(qMin(f.pointSize() + 1, 72));
    setTerminalFont(f);
}

void TerminalWidget::zoomOut() {
    QFont f = m_font;
    f.setPointSize(qMax(f.pointSize() - 1, 5));
    setTerminalFont(f);
}

#ifdef QTGHOSTTY_TESTING
bool TerminalWidget::debugAppliedIsDark() const {
    return m_isDark;
}

QColor TerminalWidget::debugAppliedForeground() const {
    if (!m_terminal)
        return QColor();
    GhosttyColorRgb rgb;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_COLOR_FOREGROUND, &rgb);
    return QColor(rgb.r, rgb.g, rgb.b);
}

QColor TerminalWidget::debugAppliedBackground() const {
    if (!m_terminal)
        return QColor();
    GhosttyColorRgb rgb;
    ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_COLOR_BACKGROUND, &rgb);
    return QColor(rgb.r, rgb.g, rgb.b);
}

QColor TerminalWidget::debugAppliedPaletteColor(int index) const {
    if (!m_terminal || index < 0 || index >= 256)
        return QColor();
    GhosttyColorRgb palette[256] = {};
    if (ghostty_terminal_get(m_terminal, GHOSTTY_TERMINAL_DATA_COLOR_PALETTE, palette) != GHOSTTY_SUCCESS)
        return QColor();
    const GhosttyColorRgb rgb = palette[index];
    return QColor(rgb.r, rgb.g, rgb.b);
}

int TerminalWidget::debugUnicodeTextCellWidth(const QString &text) const {
    return unicodeTextCellWidth(text);
}

void TerminalWidget::debugSetRawTerminalFont(const QFont &font) {
    m_font = font;

    QFontMetrics fm(m_font);
    m_cellWidth = fm.horizontalAdvance('M');
    m_cellHeight = fm.height();
    m_fontAscent = fm.ascent();
    updateCachedFonts();
    m_detectedEmojiRenderMode.reset();
    m_emojiImageCache.clear();
    m_emojiImageCacheOrder.clear();

    updateGridSize();
    update();
}

void TerminalWidget::debugSetEmojiRenderModeForTesting(EmojiRenderMode mode) {
    m_forcedEmojiRenderMode = mode;
    m_emojiImageCache.clear();
    m_emojiImageCacheOrder.clear();
    update();
}
#endif
