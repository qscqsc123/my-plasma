#pragma once

#include <QColor>
#include <QRect>
#include <algorithm>
#include <array>
#include <chrono>

namespace KOS
{

// Fixed storage: a read no longer allocates/copies/sorts one object per pixel.
// 使用固定大小的存储，读取时无需为每个像素分配、复制或排序对象。
class TintHistogram
{
public:
    static constexpr int MinSamples = 64;
    // WeChat and other CSD clients can lose one alpha level during rendering.
    // Accept only that near-opaque case, never actual premultiplied fade frames.
    // 微信和其他 CSD 客户端渲染时可能损失一级 alpha。只接受这种近乎不透明的情况，排除真正的预乘渐隐帧。
    static constexpr int MinOpaqueAlpha = 254;
    void add(const uchar *rgba);
    bool tint(bool *dark, QColor *color, quint64 minimumSamples = MinSamples) const;

private:
    struct Bin {
        quint64 count = 0, red = 0, green = 0, blue = 0;
    };
    std::array<Bin, 256> m_bins{};
    quint64 m_count = 0;
};

// Device-pixel bounds, independent of the output/window width and scale.
// The preferred strip stays within 32px of the cover seam, avoiding neighboring
// filled toolbar widgets. A narrow upper gutter avoids central icons. The 160px fallback is at the opposite end, outside
// the caption's middle third. Neither includes the panel itself.
// 边界以设备像素计，与输出或窗口宽度及缩放比例无关。首选条带距遮罩接缝不超过 32 px，
// 避开相邻的实心工具栏控件。顶部窄采样带避开中间的图标。160 px 宽的回退带在另一端，
// 位于标题栏中央三分之一的标题区之外。两条带均不包含面板本身。
QRect tintSampleRect(const QRect &band, const QRect &panel, bool fallback = false);

inline constexpr int TintProbeWidth = 160;
inline constexpr int TintProbeHeight = 192;

// Find a coherent step relative to local row noise, including low contrast.
// Returns height when the strip contains no unambiguous boundary.
// 相对局部行噪声寻找一致的阶跃，低对比度阶跃也可检出。条带中没有明确边界时返回其高度。
int tintBackgroundBottom(const uchar *rgba, int width, int height,
                         const QColor &background, int startRow, int minimumRun);

struct TitlebarTintState {
    using Clock = std::chrono::steady_clock;
    static constexpr auto ConfirmTime = std::chrono::milliseconds(32);
    static constexpr auto WarmupInterval = std::chrono::milliseconds(32);
    static constexpr auto RecheckInterval = std::chrono::milliseconds(125);
    static constexpr auto IdleInterval = std::chrono::milliseconds(1000);
    static constexpr auto StartupDuration = std::chrono::seconds(5);
    static constexpr int StableReads = 8;
    static constexpr int WarmupReads = 4;

    bool known = false;
    bool dark = true;
    QColor color;
    bool pending = false;
    bool pendingDark = false;
    QColor pendingColor;
    Clock::time_point pendingSince{};
    Clock::time_point firstRead{};
    Clock::time_point lastRead{};
    int warmupReads = 0;
    int stableReads = 0;
    bool refreshRequested = true;
    quint64 contentRevision = 0, sampleRevision = 0;

    std::chrono::milliseconds interval() const;
    void requestRefresh();
    bool startingUp(Clock::time_point now) const {
        return firstRead != Clock::time_point{} && now >= firstRead
            && now - firstRead < StartupDuration;
    }
    void contentChanged(Clock::time_point now = Clock::now()) {
        ++contentRevision;
        refreshRequested = true;
        // Cold starts can confirm a placeholder before drawing the titlebar.
        // Track subsequent client frames promptly even with a known tint, but
        // never extend the startup deadline on damage, focus or resize.
        // 冷启动时，可能在标题栏画出前就确认了占位颜色。即使已有颜色，也要及时跟踪客户端后续帧，
        // 但不能因重绘、焦点变化或调整尺寸延长启动阶段的截止时间。
        if (!known || startingUp(now)) { warmupReads = 0; stableReads = 0; }
    }
    std::chrono::milliseconds readbackPollInterval(Clock::time_point now) const {
        // Only startup/confirmation needs a sub-frame poll. A slow transfer
        // returns to the regular cadence after the first warm-up interval.
        // 只有启动和确认阶段需要以短于一帧的间隔轮询。传输较慢时，首个预热间隔过后恢复常规频率。
        return (!known || pending || startingUp(now)) && now - lastRead < WarmupInterval
            ? std::chrono::milliseconds(4) : std::chrono::milliseconds(16);
    }
    void rejectSample() {
        pending = false;
        stableReads = std::min(stableReads + 1, StableReads);
        refreshRequested = warmupReads < WarmupReads || sampleRevision != contentRevision;
    }
    bool needsFollowup() const { return pending || refreshRequested || warmupReads < WarmupReads; }
    void attempted(Clock::time_point now);
    // sampledAt is the capture time, not the asynchronous completion time.
    // Returns true only when the displayed color actually changes. Near-equal
    // samples must not drift the cached RGB and create more texture variants.
    // sampledAt 是捕获时间，不是异步回读的完成时间。仅在显示颜色实际变化时返回 true，
    // 避免近似样本逐渐改变已缓存的 RGB、产生更多纹理变体。
    bool accept(bool sampledDark, const QColor &sampledColor, Clock::time_point sampledAt);
};

} // namespace KOS
