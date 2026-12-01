#pragma once

#include <QRect>

namespace KOS
{

// A block of composited pixels, RGBA8, tightly packed or strided.
//
// This is deliberately a plain view over memory: the scan below is pure
// geometry, with no KWin or GL dependency, so it can be exercised
// against captured screenshots outside the compositor.
// 一块 RGBA8 合成像素，可紧密排列，也可按指定步幅排列。这里只提供简单的内存视图，
// 下方扫描只做几何分析，无需 KWin 或 GL，可在合成器之外用截图验证。
struct PixelBlock {
    const uchar *data = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0; // bytes per row | 每行字节数

    bool isValid() const
    {
        return data && width > 0 && height > 0 && stride >= width * 4;
    }

    const uchar *row(int y) const { return data + size_t(y) * size_t(stride); }

    int luma(int x, int y) const
    {
        const uchar *p = row(y) + x * 4;
        return (54 * p[0] + 183 * p[1] + 19 * p[2]) >> 8;
    }

    int rgbDistance(int x0, int y0, int x1, int y1) const
    {
        const uchar *a = row(y0) + x0 * 4;
        const uchar *b = row(y1) + x1 * 4;
        return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]);
    }
};

enum class ScanSide { Auto = -1, Left = 0, Right = 1 };

// Tallest title bar the scan looks for, in logical pixels. Callers should hand
// it a strip at least this tall, so the edge is never cut off.
// 扫描可检测的标题栏最大高度，单位为逻辑像素。调用方提供的像素条带应至少这么高，以免截掉边缘。
inline constexpr double TitlebarProbeHeight = 80.0;

struct ScanResult {
    // False when the heuristics did not agree, or no controls were found.
    // 启发式方法未达成一致或找不到控件时为 false。
    bool valid = false;

    // Bottom edge of the title bar, in block-local pixels.
    // 标题栏下沿，以像素块内的局部像素计。
    int headerbarBottom = 0;

    // The window's own controls, in block-local pixels.
    // 窗口自带控件的包围框，以像素块内的局部像素计。
    QRect buttonBox;

    // Median luma of the bar outside the controls and the caption.
    // 根据排除控件和标题文字后的栏内亮度中位数判断深浅。
    bool dark = true;

    // Share of the independent heuristics that agreed, 0..1.
    // 达成一致的独立启发式方法所占比例，范围为 0 到 1。
    double confidence = 0.0;

    bool buttonsOnRight = true;
};

// Locate the title bar's bottom edge and the window's own controls in a strip
// of composited pixels taken from the top of a window.
//
// `scale` converts the logical-pixel thresholds to the block's device pixels.
// 在从窗口顶部取出的合成像素带中定位标题栏下沿及窗口自带控件。
// `scale` 将以逻辑像素计的阈值换算为像素块中的设备像素。
ScanResult scanTitlebar(const PixelBlock &block, ScanSide side, double scale);

} // namespace KOS
