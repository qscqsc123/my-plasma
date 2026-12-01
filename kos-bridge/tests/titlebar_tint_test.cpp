#include "windowbuttons/titlebartint.h"
#include "windowbuttons/painttransform.h"

#include <QElapsedTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace KOS;
using namespace std::chrono_literals;
namespace
{
int checks = 0, failures = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); } } while (false)

void histogramTests()
{
    TintHistogram empty;
    bool dark = false;
    QColor color;
    CHECK(!empty.tint(&dark, &color));
    const uchar transparent[] = {0, 0, 0, 0};
    const uchar background[] = {32, 33, 36, 255};
    const uchar glyph[] = {255, 255, 255, 255};
    for (int i = 0; i < 1000; ++i) empty.add(transparent);
    for (int i = 0; i < 63; ++i) empty.add(background);
    CHECK(!empty.tint(&dark, &color));
    empty.add(background);
    for (int i = 0; i < 20; ++i) empty.add(glyph);
    CHECK(empty.tint(&dark, &color));
    CHECK(dark);
    CHECK(color == QColor(32, 33, 36));
    // A valid pixel minimum alone would accept the sparse glyphs of a mostly
    // transparent/undrawn strip. Sampling requires representative coverage.
    // 只设有效像素数量下限，会让几乎透明或尚未绘制的区域中零星的字形也通过。
    // 采样需要有代表性的像素覆盖率。
    CHECK(!empty.tint(&dark, &color, 128));

    // WeChat's titlebar is RGBA(223,223,223,254), not fully opaque. Allow
    // that one-level alpha loss, but normalize premultiplied RGB before luma.
    // 微信标题栏是 RGBA(223,223,223,254)，并非完全不透明。允许 Alpha 低一级，
    // 但计算亮度之前要还原预乘 RGB。
    for (const auto &rgba : {std::array<uchar, 4>{223, 223, 223, 254},
                            std::array<uchar, 4>{127, 0, 254, 254},
                            std::array<uchar, 4>{0, 0, 0, 254}}) {
        TintHistogram nearOpaque;
        for (int i = 0; i < 96; ++i) nearOpaque.add(rgba.data());
        CHECK(nearOpaque.tint(&dark, &color));
        const QColor expected = rgba[0] == 223 ? QColor(224, 224, 224)
            : rgba[0] == 127 ? QColor(128, 0, 255) : QColor(0, 0, 0);
        CHECK(color == expected);
    }
    TintHistogram mixed;
    const uchar wechat[] = {223, 223, 223, 254};
    const uchar opaqueEquivalent[] = {224, 224, 224, 255};
    for (int i = 0; i < 64; ++i) { mixed.add(wechat); mixed.add(opaqueEquivalent); }
    CHECK(mixed.tint(&dark, &color) && !dark && color == QColor(224, 224, 224));
    CHECK(!mixed.tint(&dark, &color, 129));

    // Equivalence to a sort+median+cluster reference, including alpha rejection
    // and RGB normalization, the upper median, and clamped +/-3 bins.
    // 与排序、取中位数、聚类的参考实现对照，包括 Alpha 筛除、RGB 归一化、
    // 取较高的中位数以及将分箱范围限制在 ±3。
    std::mt19937 random(42);
    for (int trial = 0; trial < 300; ++trial) {
        TintHistogram histogram;
        struct Pixel { int r, g, b, luma; };
        std::vector<Pixel> reference;
        for (int i = 0; i < 500; ++i) {
            const bool extreme = trial < 2;
            const uchar value = trial == 0 ? 0 : 255;
            const std::array<uchar, 4> p{extreme ? value : uchar(random() % 256),
                extreme ? value : uchar(random() % 256), extreme ? value : uchar(random() % 256),
                uchar(i % 2 ? 255 : random() % 255)};
            histogram.add(p.data());
            if (p[3] >= 254) {
                const auto straight = [&](int c) {
                    return std::min(255, int(std::round(p[c] * 255.0 / p[3])));
                };
                const int r = straight(0), g = straight(1), b = straight(2);
                reference.push_back({r, g, b, (54*r+183*g+19*b) >> 8});
            }
        }
        std::sort(reference.begin(), reference.end(), [](auto a, auto b) { return a.luma < b.luma; });
        const int median = reference[reference.size()/2].luma;
        int r = 0, g = 0, b = 0, count = 0;
        for (auto p : reference) if (std::abs(p.luma - median) <= 3) {
            r += p.r; g += p.g; b += p.b; ++count;
        }
        CHECK(histogram.tint(&dark, &color));
        CHECK(dark == (median < 128));
        CHECK(color == QColor(r/count, g/count, b/count));
    }
}

void startupPixelsTests()
{
    bool dark = false;
    QColor color;
    for (int alpha : {0, 64, 127, 128, 200, 253}) {
        TintHistogram histogram;
        const uchar faded[] = {uchar(alpha / 2), uchar(alpha / 2), uchar(alpha / 2), uchar(alpha)};
        for (int i = 0; i < 96; ++i) histogram.add(faded);
        CHECK(!histogram.tint(&dark, &color));
    }
    TintHistogram opaque;
    const uchar black[] = {0, 0, 0, 255};
    for (int i = 0; i < 96; ++i) opaque.add(black);
    CHECK(opaque.tint(&dark, &color));
    CHECK(dark && color == QColor(0, 0, 0));
}

void paintTransformTests()
{
    CHECK(PaintTransform{}.canSampleTitlebar()); // Neutral offscreen source. / 无变换的离屏源。
    CHECK(PaintTransform{}.isNeutral());
    CHECK(PaintTransform{}.canPaintOverlay());
    for (auto member : {&PaintTransform::xScale, &PaintTransform::yScale,
                        &PaintTransform::opacity, &PaintTransform::brightness,
                        &PaintTransform::saturation}) {
        PaintTransform transform;
        transform.*member = 0.5;
        CHECK(!transform.canSampleTitlebar());
        CHECK(!transform.isNeutral());
        CHECK(transform.canPaintOverlay()); // Reuse confirmed tint during 2D fades/scales. / 二维淡变或缩放时复用已确认的颜色。
    }
    for (auto member : {&PaintTransform::xTranslate, &PaintTransform::yTranslate}) {
        PaintTransform transform;
        transform.*member = 8;
        CHECK(!transform.canSampleTitlebar());
        CHECK(!transform.isIdentityGeometry());
        CHECK(transform.canPaintOverlay());
    }
    for (auto member : {&PaintTransform::zScale, &PaintTransform::zTranslate,
                        &PaintTransform::rotationAngle}) {
        PaintTransform transform;
        transform.*member = 2.0;
        CHECK(!transform.canSampleTitlebar());
        CHECK(!transform.canPaintOverlay());
    }
    PaintTransform hidden;
    hidden.opacity = 0.0;
    CHECK(!hidden.canPaintOverlay());
    PaintTransform rotated;
    rotated.transformed = true;
    CHECK(!rotated.canSampleTitlebar());
    CHECK(rotated.isNeutral());
    CHECK(rotated.canPaintOverlay());
}

void geometryTests()
{
    for (int width : {200, 1920, 3840, 7680}) {
        for (int height : {24, 48, 96, 192}) {
            for (int origin : {-1920, 0, 3840}) {
                const QRect band(origin, 150, width, height);
                for (bool right : {false, true}) {
                    const QRect panel(right ? band.right() - 109 : origin, 150, 110, height);
                    for (bool fallback : {false, true}) {
                        const QRect rect = tintSampleRect(band, panel, fallback);
                        CHECK(rect.width() <= (fallback ? 160 : 32) && rect.height() <= 64);
                        CHECK(rect.isEmpty() || band.contains(rect));
                        CHECK(!rect.intersects(panel));
                        if (fallback) {
                            const QRect caption(origin + width/3, 150, width/3, height);
                            CHECK(!rect.intersects(caption));
                        }
                    }
                }
            }
        }
    }
    // Independent cover expands left while sampling rows remain on the buttons.
    // 覆盖层独立向左扩展，采样行仍位于按钮处。
    const QRect band(0, 6, 1920, 23);
    const QRect controls(1830, 6, 80, 23), cover(1730, 0, 190, 60);
    CHECK(tintSampleRect(band, controls).intersects(cover)); // Former wrong exclusion. / 此处以前被错误排除。
    CHECK(!tintSampleRect(band, cover).intersects(cover));
    CHECK(!tintSampleRect(band, cover, true).intersects(cover));
    CHECK(tintSampleRect({}, {}).isEmpty());
    CHECK(tintSampleRect(QRect(0, 0, 100, 30), QRect(0, 0, 100, 30)).isEmpty());
}

void neighboringWidgetTests()
{
    const QColor background(23, 29, 37), widget(39, 45, 55);
    const QColor oppositeEnd(60, 65, 70), icon(103, 112, 123);
    for (int scale : {1, 2, 3}) {
        const QRect band(-300, 150, 700 * scale, 23 * scale);
        for (bool right : {false, true}) {
            const QRect cover(right ? band.x() + band.width() - 110 * scale : band.x(),
                              band.y() - 5 * scale, 110 * scale, 33 * scale);
            const QRect sample = tintSampleRect(band, cover);
            TintHistogram histogram;
            // Steam-like layout: a filled account/balance widget occupies most
            // of the old 160px strip. A small monitor glyph sits in the gap
            // beside the cover. The far end has a different background, so
            // switching to the fallback unconditionally is also incorrect.
            // 类似 Steam 的布局：带填充背景的账户或余额组件占据旧版 160 px 条带的大部分，
            // 覆盖层旁的空隙里有个小显示器图标。另一端的背景不同，因此无条件使用备用区域也不正确。
            for (int y = sample.top(); y <= sample.bottom(); ++y) {
                for (int x = sample.left(); x <= sample.right(); ++x) {
                    const int distance = right ? cover.left() - 1 - x : x - cover.right() - 1;
                    QColor pixel = distance >= 48 * scale ? widget : background;
                    if (distance >= 8 * scale && distance < 28 * scale
                        && y >= band.y() + 7 * scale && y < band.y() + 10 * scale) {
                        pixel = icon;
                    }
                    if (right ? x < band.x() + 160 : x >= band.x() + band.width() - 160) {
                        pixel = oppositeEnd;
                    }
                    const uchar rgba[] = {uchar(pixel.red()), uchar(pixel.green()),
                                          uchar(pixel.blue()), 255};
                    histogram.add(rgba);
                }
            }
            bool dark = false;
            QColor color;
            CHECK(histogram.tint(&dark, &color));
            CHECK(dark);
            CHECK(color == background);
        }
    }
}

void toolbarGutterTests()
{
    for (int scale : {1, 2, 3}) {
        const QRect band(0, 0, 700 * scale, 24 * scale);
        const QRect cover(590 * scale, 0, 110 * scale, 40 * scale);
        const QRect sample = tintSampleRect(band, cover);
        TintHistogram histogram;
        for (int y = sample.top(); y <= sample.bottom(); ++y) {
            for (int x = sample.left(); x <= sample.right(); ++x) {
                // Avatar / toolbar occupies the middle and lower rows.
                // 头像或工具栏占据中部和下部的像素行。
                const uchar v = y >= 7 * scale ? 80 : 240;
                const uchar rgba[] = {v, v, v, 255};
                histogram.add(rgba);
            }
        }
        bool dark = true;
        QColor color;
        CHECK(histogram.tint(&dark, &color));
        CHECK(!dark && color == QColor(240, 240, 240));
    }
}

void backgroundBoundaryTests()
{
    for (int scale : {1, 2, 3}) {
        const int width = 160, height = 45 * scale, boundary = 30 * scale;
        std::vector<uchar> pixels(width * height * 4, 255);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                auto *p = pixels.data() + (y * width + x) * 4;
                // QQ's short black bar, then image content. A small toolbar
                // icon must not be mistaken for the full-width boundary.
                // QQ 的短黑色标题栏下方是图像内容。小工具栏图标不能被误判为横跨全宽的边界。
                const uchar value = y >= boundary ? 75 : (x < 20 && y > 8 * scale ? 220 : 17);
                p[0] = p[1] = p[2] = value;
            }
        }
        CHECK(tintBackgroundBottom(pixels.data(), width, height, QColor(17, 17, 17),
                                   5 * scale, 3 * scale) == boundary);
        CHECK(tintBackgroundBottom(pixels.data(), width, boundary, QColor(17, 17, 17),
                                   5 * scale, 3 * scale) == boundary);
        // One horizontal line is insufficient evidence to trim a cover.
        // 单独一条水平线不足以判定应裁剪覆盖层。
        for (int x = 0; x < width; ++x) {
            auto *p = pixels.data() + (6 * scale * width + x) * 4;
            p[0] = p[1] = p[2] = 255;
        }
        CHECK(tintBackgroundBottom(pixels.data(), width, height, QColor(17, 17, 17),
                                   5 * scale, 3 * scale) == boundary);
        // Scanning from the bottom of the core button row (29 logical px)
        // still catches a 30 px titlebar while ignoring widgets inside it.
        // 从按钮核心行底部（29 逻辑像素）开始扫描，仍能找到 30 px 高的标题栏，
        // 同时忽略标题栏内部的组件。
        CHECK(tintBackgroundBottom(pixels.data(), width, height, QColor(17, 17, 17),
                                   29 * scale, 3 * scale) == boundary);

        // An active browser tab or titlebar search box starting at y = 7 px
        // and spanning the button band must not slice off the button cover.
        // 从 y = 7 px 开始并跨过按钮带的活动浏览器标签页或标题栏搜索框，不能截断按钮覆盖层。
        std::vector<uchar> tabbed(width * height * 4, 255);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                auto *p = tabbed.data() + (y * width + x) * 4;
                const uchar c = y < 7 * scale ? 32 : (y < 41 * scale ? 53 : 32);
                p[0] = p[1] = p[2] = c;
            }
        }
        CHECK(tintBackgroundBottom(tabbed.data(), width, height, QColor(32, 32, 32),
                                   29 * scale, 3 * scale) == height);
    }
    std::vector<uchar> gradient(160 * 60 * 4, 255);
    for (int y = 0; y < 60; ++y) for (int x = 0; x < 160; ++x) {
        auto *p = gradient.data() + (y * 160 + x) * 4;
        p[0] = p[1] = p[2] = 20 + y;
    }
    CHECK(tintBackgroundBottom(gradient.data(), 160, 60, QColor(20,20,20), 5, 3) == 60);

}

void subtleBoundaryTests()
{
    for (int scale : {1, 2, 3}) {
        for (int delta : {2, 3, 5, 8, 12}) {
            const int width = 160, height = 60 * scale, boundary = 35 * scale;
            std::vector<uchar> pixels(width * height * 4, 255);
            for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                auto *p = pixels.data() + (y * width + x) * 4;
                p[0] = p[1] = p[2] = y < boundary ? 19 : 19 + delta;
                // A small glyph should not defeat the low-contrast boundary.
                // 小字形不应干扰低对比度边界的识别。
                if (x < 16 && y >= 10 * scale && y < 20 * scale)
                    p[0] = p[1] = p[2] = 200;
            }
            CHECK(tintBackgroundBottom(pixels.data(), width, height, QColor(19,19,19),
                                       5 * scale, 3 * scale) == boundary);
            // An isolated low-contrast separator must not be mistaken for a
            // new persistent surface.
            // 孤立的低对比分隔线不能被误判为新的持续背景。
            for (int y = boundary + 1; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    auto *p = pixels.data() + (y * width + x) * 4;
                    p[0] = p[1] = p[2] = 19;
                }
            CHECK(tintBackgroundBottom(pixels.data(), width, height, QColor(19,19,19),
                                       5 * scale, 3 * scale) == height);
        }
    }
    // Transparent rows cannot supply evidence of a new background.
    // 透明像素行不能作为新背景的判定依据。
    std::vector<uchar> empty(160 * 60 * 4, 0);
    CHECK(tintBackgroundBottom(empty.data(), 160, 60, QColor(19,19,19), 5, 3) == 60);
}


void boundaryBenchmark()
{
    std::vector<uchar> pixels(TintProbeWidth * TintProbeHeight * 4, 255);
    for (int y = 0; y < TintProbeHeight; ++y) for (int x = 0; x < TintProbeWidth; ++x) {
        auto *p = pixels.data() + (y * TintProbeWidth + x) * 4;
        p[0] = p[1] = p[2] = y < 160 ? 19 : 27;
    }
    constexpr int iterations = 5000;
    int checksum = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < iterations; ++i)
        checksum += tintBackgroundBottom(pixels.data(), TintProbeWidth, TintProbeHeight,
                                         QColor(19,19,19), 5, 3);
    std::printf("160x192 boundary CPU: %.2f us/scan (%d scans, checksum %d); excludes GPU/readback/repaint\n",
                timer.nsecsElapsed() / 1000.0 / iterations, iterations, checksum);
}


void startupTimingTests()
{
    using Clock = TitlebarTintState::Clock;
    const auto start = Clock::time_point{} + 1s;
    const QColor color(240, 240, 240);
    TitlebarTintState state;
    state.attempted(start);
    CHECK(state.readbackPollInterval(start) == 4ms);
    CHECK(state.readbackPollInterval(start + 32ms) == 16ms); // Slow GPU backs off. / GPU 较慢时延长轮询间隔。
    // First read completes after 16ms, second after 4ms. Poll-time separation
    // is only 20ms, but the two captured frames are already 32ms apart.
    // 第一次读回耗时 16 ms，第二次耗时 4 ms。轮询时刻仅相隔 20 ms，
    // 但抓取的两帧已经相隔 32 ms。
    CHECK(!state.accept(false, color, state.lastRead));
    state.attempted(start + 32ms);
    CHECK(state.accept(false, color, state.lastRead));
    CHECK(state.known && state.color == color);
    CHECK(state.readbackPollInterval(start + 36ms) == 4ms);
    state.attempted(start + 6s);
    CHECK(state.readbackPollInterval(start + 6s) == 16ms);

    TitlebarTintState late;
    for (int i = 0; i < 12; ++i) {
        late.attempted(start + i * 1s);
        late.rejectSample();
    }
    CHECK(!late.known && late.interval() == 1000ms);
    late.contentChanged(); // The client's real first frame finally arrives. / 客户端实际绘制的第一帧终于到达。
    CHECK(late.interval() == 32ms && late.needsFollowup());
    CHECK(late.lastRead == start + 11s); // Damage cannot bypass the throttle. / 内容更新不能绕过节流。
    late.attempted(start + 12s);
    CHECK(!late.accept(false, color, late.lastRead));
    late.attempted(start + 12s + 32ms);
    CHECK(late.accept(false, color, late.lastRead));
}

void coldStartupTests()
{
    using Clock = TitlebarTintState::Clock;
    const auto start = Clock::time_point{} + 1s;
    const QColor placeholder(0, 0, 0), titlebar(240, 240, 240);
    TitlebarTintState state;
    const auto observe = [&](const QColor &color, Clock::time_point at) {
        state.attempted(at);
        return state.accept(color.lightness() < 128, color, at);
    };
    CHECK(!observe(placeholder, start));
    CHECK(observe(placeholder, start + 32ms));
    auto capturedAt = start + 32ms;
    for (int i = 0; i < 8; ++i) {
        capturedAt += state.interval();
        observe(placeholder, capturedAt);
    }
    CHECK(state.known && state.color == placeholder && state.interval() == 1000ms);
    CHECK(state.lastRead < start + 4s && state.lastRead + state.interval() > start + 4s);

    // An Electron-style cold start presents a stable clear color before it
    // creates the titlebar. Having a validated tint does not end startup.
    // 类似 Electron 的冷启动会先显示稳定的清屏色，再创建标题栏。
    // 已有验证过的颜色并不意味着启动阶段结束。
    const auto lastRead = state.lastRead;
    state.contentChanged(start + 4s);
    CHECK(state.color == placeholder); // Keep controls while refreshing. / 刷新期间保留控件。
    CHECK(state.interval() == 32ms);
    CHECK(state.lastRead == lastRead); // Still throttle client damage. / 客户端内容更新仍受节流限制。
    CHECK(state.lastRead + state.interval() <= start + 4s); // Capture is due now. / 此时已到抓取时间。
    CHECK(!observe(titlebar, start + 4s));
    CHECK(observe(titlebar, start + 4s + 32ms));
    CHECK(state.color == titlebar);

    // Damage during a transfer still needs a newer capture, even if the
    // completed read agrees with the displayed color.
    // 即使本次读回结果与显示颜色一致，传输期间的内容更新仍需再次抓取。
    state.attempted(start + 4100ms);
    state.contentChanged(start + 4104ms);
    CHECK(!state.accept(false, titlebar, state.lastRead));
    CHECK(!state.pending && state.needsFollowup());
    CHECK(state.interval() == 32ms && state.color == titlebar);

    // Startup is a fixed budget, not an indefinitely renewed fast poll for
    // video/scrolling. Focus and geometry refreshes cannot restart its clock.
    // 启动阶段有固定时限，视频或滚动不能无限续期快速轮询。焦点和几何刷新也不能重置计时。
    for (int i = 0; i < 12; ++i) observe(titlebar, start + 4200ms + i * 32ms);
    CHECK(state.interval() == 1000ms);
    state.contentChanged(start + TitlebarTintState::StartupDuration);
    CHECK(state.interval() == 1000ms);
    CHECK(!state.startingUp(start + TitlebarTintState::StartupDuration));
    state.requestRefresh();
    CHECK(!state.startingUp(start + TitlebarTintState::StartupDuration));

    // Continuously changing startup content must not starve confirmation:
    // never discard every read merely because another damage event arrived.
    // 持续变化的启动内容也必须能完成颜色确认，不能每次收到新的内容更新事件就丢弃读回结果。
    TitlebarTintState first;
    first.attempted(start);
    first.contentChanged(start + 4ms);
    CHECK(!first.accept(false, titlebar, first.lastRead));
    CHECK(!first.known && first.pending && first.needsFollowup());
    first.attempted(start + 32ms);
    first.contentChanged(start + 36ms);
    CHECK(first.accept(false, titlebar, first.lastRead));
    CHECK(first.known && first.needsFollowup());
    first.attempted(start + 64ms);
    CHECK(!first.accept(false, titlebar, first.lastRead));
    CHECK(!first.refreshRequested);
}

void timingTests()
{
    TitlebarTintState state;
    const auto start = TitlebarTintState::Clock::time_point{} + 1s;
    const QColor first(30, 30, 30), next(200, 180, 160), black(0, 0, 0);
    CHECK(state.interval() == 32ms);
    // A single startup black frame must never appear as a black cover.
    // 启动时单独一帧黑色不能导致出现黑色覆盖层。
    CHECK(!state.accept(true, black, start));
    CHECK(!state.known);
    CHECK(!state.accept(true, first, start + 32ms));
    CHECK(!state.known);
    CHECK(state.accept(true, first, start + 64ms));
    CHECK(state.known && state.color == first && !state.pending);
    for (int i = 0; i < 8; ++i) state.attempted(start + i * 32ms);
    CHECK(state.warmupReads == 4);
    CHECK(state.interval() == 125ms);
    CHECK(!state.accept(false, next, start + 2s));
    CHECK(state.pending && state.interval() == 32ms);
    CHECK(!state.accept(false, next, start + 2016ms));
    CHECK(state.color == first);
    CHECK(state.accept(false, next, start + 2032ms));
    CHECK(state.color == next && !state.dark && !state.pending);
    CHECK(state.interval() == 125ms);
    CHECK(!state.accept(false, QColor(202, 179, 160), start + 3s));
    CHECK(state.color == next);
    CHECK(!state.accept(true, black, start + 4s));
    CHECK(!state.accept(false, next, start + 4032ms));
    CHECK(!state.pending && state.color == next);
    // Invalid/transparent reads retain validated RGB and break confirmation.
    // 无效或透明的读回结果会保留已验证的 RGB，并中断本轮确认。
    CHECK(!state.accept(true, first, start + 5s));
    CHECK(!state.accept(true, QColor(), start + 5032ms));
    CHECK(!state.pending && state.color == next);
    CHECK(!state.accept(true, first, start + 5064ms));
    CHECK(!state.accept(true, QColor(0, 0, 0, 0), start + 5096ms));
    CHECK(!state.pending && state.color == next);
    // Real opaque black remains supported after two consistent observations.
    // 连续两次观察结果一致时，仍支持真正的不透明黑色。
    CHECK(!state.accept(true, black, start + 6s));
    CHECK(state.accept(true, black, start + 6032ms));
    CHECK(state.color == black);
    // Both gain and loss of focus re-enter a bounded fast phase, preserving
    // the previous color until the new active/inactive titlebar is validated.
    // 获得或失去焦点都会进入有时限的快速阶段，在新的活动或非活动标题栏验证前保留之前的颜色。
    state.requestRefresh();
    CHECK(state.known && state.color == black && !state.pending);
    CHECK(state.lastRead == TitlebarTintState::Clock::time_point{});
    CHECK(state.interval() == 32ms && state.needsFollowup());
    CHECK(!state.accept(false, next, start + 7s));
    CHECK(state.accept(false, next, start + 7032ms));
    CHECK(state.color == next && !state.pending);
    for (int i = 0; i < 4; ++i) state.attempted(start + 7100ms + i * 32ms);
    CHECK(!state.needsFollowup());
    // Damage during an in-flight read cannot be swallowed by its old RGB.
    // 正在读回时发生的内容更新不能被该次读回返回的旧 RGB 掩盖。
    state.contentChanged();
    CHECK(state.needsFollowup());
    state.attempted(start + 7500ms);
    state.contentChanged();
    CHECK(!state.accept(false, next, start + 7516ms));
    CHECK(state.needsFollowup());
    state.attempted(start + 7625ms);
    CHECK(!state.accept(false, next, start + 7641ms));
    CHECK(!state.needsFollowup());
    // Occluded/failed refreshes do not create an unlimited fast retry loop.
    // 被遮挡或失败的刷新不会导致无限快速重试。
    state.requestRefresh();
    for (int i = 0; i < 4; ++i) state.attempted(start + 8s + i * 32ms);
    state.rejectSample();
    CHECK(state.interval() == 125ms && !state.needsFollowup());
    CHECK(state.known && state.color == next);
    state.requestRefresh();
    for (int i = 0; i < 12; ++i) {
        state.attempted(start + 9s + i * 1s);
        state.accept(true, black, start + 9s + i * 1s + 32ms);
    }
    CHECK(state.interval() == 1000ms);
    state.contentChanged();
    CHECK(state.interval() == 1000ms); // Scrolling does not restore 8Hz polling. / 滚动不会恢复 8 Hz 轮询。
    CHECK(!state.accept(false, next, start + 22s));
    CHECK(state.interval() == 32ms); // Observed change confirms promptly. / 观察到变化后及时安排确认。

    state.requestRefresh();
    for (int i = 0; i < 12; ++i) {
        state.attempted(start + 23s + i * 1s);
        state.rejectSample();
    }
    CHECK(state.interval() == 1000ms); // Persistent occlusion also backs off. / 持续遮挡时也延长轮询间隔。
    CHECK(!state.needsFollowup());

}

}

int main(int argc, char **argv)
{
    if (argc > 1 && QString::fromUtf8(argv[1]) == QStringLiteral("--benchmark")) boundaryBenchmark();
    histogramTests();
    startupPixelsTests();
    paintTransformTests();
    startupTimingTests();
    coldStartupTests();
    geometryTests();
    neighboringWidgetTests();
    toolbarGutterTests();
    backgroundBoundaryTests();
    subtleBoundaryTests();
    timingTests();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
