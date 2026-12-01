#include "titlebarscan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <vector>

namespace KOS
{
namespace
{

// Shortest believable title bar, in logical pixels.
// 可视为标题栏的最小高度，单位为逻辑像素。
constexpr double MinTitlebarHeight = 16.0;
// Two heuristics agree when their answers are within this many device pixels.
// 两种启发式方法的结果在此设备像素距离内时，视为一致。
constexpr int AgreementPx = 2;
// Narrowest believable control cluster, in logical pixels.
// 可视为控件组的最小宽度，单位为逻辑像素。
constexpr double MinClusterWidth = 24.0;
// How far a gap between two controls may be bridged, in logical pixels.
// Self-drawn title bars space their controls much further apart than toolkit
// ones: three round GTK buttons sit 6px apart, while DingTalk's own controls
// are 24px apart.
// 两个控件间仍可视为相连的最大间距，单位为逻辑像素。
// 自绘标题栏的控件间距远大于工具包提供的标题栏，例如三个 GTK 圆按钮间隔 6 px，钉钉自绘控件间隔 24 px。
constexpr int ClusterGapPx = 26;
// Widest believable control cluster, as a share of the window's width. A
// window's controls occupy a corner; anything spanning more of the bar than
// this is a toolbar, an illustration or a half-painted frame, and drawing a
// panel over it is how a small panel turns into one the width of the window.
// 控件组最大可信宽度占窗口宽度的比例。窗口控件位于角落，超过此比例的通常是工具栏、插图或绘制到一半的帧。
// 在这些结构上覆盖面板会把小面板拉宽到整个窗口。
constexpr double MaxClusterFraction = 0.35;
// A column counts as changing across a row boundary when it differs by at
// least this much. Used by the edge profiles, which count columns.
// 跨过两行边界时，差值至少达到此阈值的列才算发生变化。边缘曲线据此统计变化的列数。
constexpr int LineLumaTolerance = 6;
constexpr int LineRgbTolerance = 12;
// Rows either side of y that the edge profiles compare. A soft edge -- an
// antialiased separator, or a theme that fades the bar into the content --
// spreads over several rows, and no single adjacent-row step clears the
// tolerance. Comparing across a band sees the whole transition at once.
// 边缘曲线在 y 两侧比较的行数。抗锯齿分隔线或标题栏渐变融入内容的主题会让边缘分散在多行，
// 任意一对相邻行的差异都可能达不到阈值。跨一个行带比较可一次看到完整过渡。
constexpr int BandRadius = 2;
// How far a pixel must differ from the title bar's own colour to count as part
// of a control, in luma.
// 像素与标题栏背景的亮度差达到此值时，才可视为控件的一部分。
constexpr int ControlLumaTolerance = 24;
// Share of the window's width a row must differ over to be a separator line
// rather than part of a control. A line spans the window; a control does not.
// 一行中有差异的部分占窗口宽度达到此比例时，视为分隔线。分隔线横跨窗口，控件只占局部。
constexpr double FullWidthLineFraction = 0.9;
// Controls sit near an edge of the title bar. A cluster further in than this
// share of the window's width is the caption, not controls.
// 控件紧靠标题栏边缘。若一组像素离边缘的距离超过窗口宽度的这个比例，则视为标题文字。
constexpr double MaxEdgeInsetFraction = 0.25;

double median(std::vector<int> values)
{
    if (values.empty()) {
        return 0.0;
    }
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
}

// Candidate rows for the title bar's bottom edge, each from a formulation that
// fails differently from the others. The caller takes the consensus rather
// than trusting any single one.
//
// Columns in [skipFrom, skipTo) are ignored. That range holds the caption,
// whose glyphs are far higher contrast than the bar's own bottom edge and
// would otherwise win every one of these profiles.
// 用各有不同失效情形的方法为标题栏下沿选出候选行，调用方采用共识结果。
// 忽略 [skipFrom, skipTo) 中的列。这里是标题文字，其对比度远高于标题栏下沿，不排除就会干扰所有曲线。
std::vector<int> bottomEdgeCandidates(const PixelBlock &block, int firstRow,
                                      int lastRow, int skipFrom, int skipTo)
{
    const int w = block.width;
    const int h = block.height;
    if (h < 3) {
        return {};
    }

    std::vector<double> lineLuma(h, 0.0);
    std::vector<double> lineRgb(h, 0.0);
    std::vector<double> rowMean(h, 0.0);
    std::vector<double> rowVar(h, 0.0);

    int counted = 0;
    for (int x = 0; x < w; ++x) {
        if (x >= skipFrom && x < skipTo) {
            continue;
        }
        ++counted;
    }
    if (counted < 8) {
        counted = w;
        skipFrom = 0;
        skipTo = 0;
    }

    for (int y = 0; y < h; ++y) {
        double sum = 0.0;
        for (int x = 0; x < w; ++x) {
            if (x >= skipFrom && x < skipTo) {
                continue;
            }
            sum += block.luma(x, y);
        }
        rowMean[y] = sum / counted;

        double var = 0.0;
        for (int x = 0; x < w; ++x) {
            if (x >= skipFrom && x < skipTo) {
                continue;
            }
            const double d = block.luma(x, y) - rowMean[y];
            var += d * d;
        }
        rowVar[y] = var / counted;
    }

    // Counting the columns that change, rather than summing how much they
    // change, is what separates the title bar's own bottom edge from the
    // controls inside it: the edge spans the whole window, a control spans a
    // few percent of it. Summing lets one high-contrast control outvote the
    // edge that actually delimits the bar. Comparing across a band rather than
    // between adjacent rows keeps a soft edge visible.
    // 统计变化的列数可以区分标题栏下沿与栏内控件。下沿横跨整个窗口，控件只占百分之几。
    // 若累加差值，单个高对比度控件就可能盖过真正界定标题栏的边缘。跨行带比较也能检出柔和边缘。
    std::vector<double> meanJump(h, 0.0);
    std::vector<double> varJump(h, 0.0);
    for (int y = BandRadius; y + BandRadius < h; ++y) {
        int lumaChanged = 0;
        int rgbChanged = 0;
        for (int x = 0; x < w; ++x) {
            if (x >= skipFrom && x < skipTo) {
                continue;
            }
            if (std::abs(block.luma(x, y + BandRadius)
                         - block.luma(x, y - BandRadius)) > LineLumaTolerance) {
                ++lumaChanged;
            }
            if (block.rgbDistance(x, y - BandRadius, x, y + BandRadius)
                > LineRgbTolerance) {
                ++rgbChanged;
            }
        }
        lineLuma[y] = lumaChanged;
        lineRgb[y] = rgbChanged;
        meanJump[y] = std::abs(rowMean[y + BandRadius] - rowMean[y - BandRadius]);
        varJump[y] = std::abs(rowVar[y + BandRadius] - rowVar[y - BandRadius]);
    }

    // A profile of all zeros yields no candidate, which is what we want: an
    // unusable signal should abstain rather than vote for row 0.
    // 全零曲线不产生候选行。不可用的信号应弃权，避免误投给第 0 行。
    const auto argMaxInRange = [&](const std::vector<double> &profile) {
        int best = -1;
        double bestValue = 0.0;
        for (int y = std::max(firstRow, BandRadius);
             y <= lastRow && y + BandRadius < h; ++y) {
            if (profile[y] > bestValue) {
                bestValue = profile[y];
                best = y;
            }
        }
        if (best < 0) {
            return best;
        }
        // A soft edge scores equally across the rows it spans. The bar's edge
        // is the bottom of that plateau, not its top: reporting the top would
        // place the bar's end above where the content actually begins.
        // 柔和边缘跨越的各行得分相同。标题栏下沿取该平台的底部，取顶部会把下沿放在内容实际起点上方。
        const double epsilon = std::max(1e-9, bestValue * 1e-6);
        for (int y = best + 1; y <= lastRow && y + BandRadius < h; ++y) {
            if (profile[y] < bestValue - epsilon) {
                break;
            }
            best = y;
        }
        return best;
    };

    std::vector<int> candidates;
    for (const std::vector<double> *profile :
         {&lineLuma, &lineRgb, &meanJump, &varJump}) {
        const int y = argMaxInRange(*profile);
        if (y >= 0) {
            candidates.push_back(y);
        }
    }
    if (getenv("KOS_SCAN_DEBUG")) {
        std::fprintf(stderr, "  candidates: lineLuma=%d lineRgb=%d meanJump=%d varJump=%d (skip %d..%d)\n",
                     argMaxInRange(lineLuma), argMaxInRange(lineRgb),
                     argMaxInRange(meanJump), argMaxInRange(varJump),
                     skipFrom, skipTo);
    }
    return candidates;
}

struct Consensus {
    bool ok = false;
    int row = 0;
    double agreement = 0.0;
};

// The largest group of candidates that landed within AgreementPx of each
// other. Two agreeing signals out of four is enough to be worth looking at,
// but the ratio is reported so callers can see how weak the agreement is.
// 取彼此相差不超过 AgreementPx 的最大候选组。四个信号中有两个一致就值得考虑，
// 同时返回一致比例，供调用方判断共识有多弱。
Consensus consensusOf(std::vector<int> candidates, int total)
{
    Consensus result;
    if (candidates.size() < 2) {
        return result;
    }
    std::sort(candidates.begin(), candidates.end());

    size_t bestStart = 0;
    size_t bestCount = 0;
    for (size_t i = 0; i < candidates.size();) {
        size_t j = i;
        while (j + 1 < candidates.size()
               && candidates[j + 1] - candidates[i] <= AgreementPx) {
            ++j;
        }
        const size_t count = j - i + 1;
        if (count > bestCount) {
            bestCount = count;
            bestStart = i;
        }
        i = j + 1;
    }

    if (bestCount < 2) {
        return result;
    }
    result.ok = true;
    result.row = candidates[bestStart + bestCount / 2];
    result.agreement = double(bestCount) / double(total);
    return result;
}

struct Cluster {
    bool found = false;
    int x0 = 0;
    int x1 = 0;
    int y0 = 0;
    int y1 = 0;
};

// Walk inwards from one edge of the title bar looking for the window's own
// controls.
//
// The profile is "how much of this column differs from the bar's own colour",
// not an edge gradient. A filled circular control has almost no vertical
// gradient -- its boundary is horizontal at the top and bottom -- so an
// edge-based profile misses it entirely and finds the caption instead.
// 从标题栏一侧向内寻找窗口自带的控件。曲线表示一列像素偏离标题栏背景色的程度。
// 实心圆形控件几乎没有纵向梯度，其边界在顶部和底部近于水平，因此基于边缘的曲线会漏掉它，反而找到标题文字。
Cluster findClusterFromSide(const PixelBlock &block, int headerbarBottom,
                            bool fromRight, double scale, int barLuma)
{
    Cluster result;
    const int w = block.width;
    if (w < 4 || headerbarBottom < 1) {
        return result;
    }

    // The bar's own bottom edge, and the separator under it, span the window:
    // counting them would make every column look like it carries a control.
    // The detected edge sits BandRadius rows below the last row of the bar
    // (the profiles compare across a band), so the exclusion has to cover that
    // plus the edge and the separator themselves.
    // 标题栏下沿和下方分隔线横跨窗口，把它们计入会让每列都像有控件。
    // 曲线跨行带比较，检测到的边缘比标题栏最后一行低 BandRadius 行，因此排除范围须涵盖这段距离、边缘和分隔线本身。
    const int inkRows = std::max(1, headerbarBottom - (BandRadius + 2));

    // How far a column's pixels stray from the bar's own colour.
    //
    // Taking the largest deviation rather than counting differing rows is what
    // makes thin glyphs visible: a close button drawn as an X crosses any
    // given column in two or three rows, so a count of differing rows stays
    // near zero and finds nothing, while the deviation is as large as the
    // stroke is dark. A column through the bar alone deviates by the bar's own
    // gradient, which is far smaller; a gradient centred on the bar's median
    // deviates in both directions and so never clears the tolerance at all.
    // 衡量一列像素偏离标题栏背景色的程度。取最大偏差可以检出细符号。
    // X 形关闭按钮在任一列可能仅占两三行，统计差异行数会接近零，最大偏差则能反映笔画有多深。
    // 只穿过栏背景的列只有背景渐变带来的较小偏差。渐变若以标题栏中位数为中心，会向两侧偏移，均达不到阈值。
    std::vector<int> ink(w, 0);
    for (int x = 0; x < w; ++x) {
        int worst = 0;
        for (int y = 0; y < inkRows; ++y) {
            worst = std::max(worst, std::abs(block.luma(x, y) - barLuma));
        }
        ink[x] = worst;
    }

    const auto dbg = [&](const char *why, int outerX, int x0v, int x1v, int topv,
                         int botv) {
        if (!getenv("KOS_SCAN_DEBUG")) {
            return;
        }
        std::fprintf(stderr,
                     "  cluster[%s] barLuma=%d tol=%d bottom=%d outer=%d x=[%d,%d) "
                     "w=%d top=%d bot=%d -> %s\n",
                     fromRight ? "R" : "L", barLuma, ControlLumaTolerance,
                     headerbarBottom, outerX, x0v, x1v, x1v - x0v, topv, botv, why);
    };

    int outer = -1;
    if (fromRight) {
        for (int x = w - 1; x >= 0; --x) {
            if (ink[x] > ControlLumaTolerance) {
                outer = x;
                break;
            }
        }
    } else {
        for (int x = 0; x < w; ++x) {
            if (ink[x] > ControlLumaTolerance) {
                outer = x;
                break;
            }
        }
    }
    if (outer < 0) {
        dbg("no column reaches minInk", outer, 0, 0, -1, -1);
        return result;
    }

    // Controls hug an edge. Anything this far in is the caption, which is not
    // something to cover.
    // 控件紧靠边缘。深入到此距离的是标题文字，不应覆盖。
    const double inset = fromRight ? double(w - 1 - outer) : double(outer);
    if (inset > w * MaxEdgeInsetFraction) {
        dbg("cluster starts too far from the edge", outer, 0, 0, -1, -1);
        return result;
    }

    // Extend inwards while the structure continues, bridging the gaps between
    // individual controls.
    // 只要结构还连续就向内延伸，跨过各个控件间的空隙。
    int inner = outer;
    int gap = 0;
    if (fromRight) {
        for (int x = outer; x >= 0; --x) {
            if (ink[x] > ControlLumaTolerance) {
                inner = x;
                gap = 0;
            } else if (++gap > int(ClusterGapPx * scale)) {
                break;
            }
        }
    } else {
        for (int x = outer; x < w; ++x) {
            if (ink[x] > ControlLumaTolerance) {
                inner = x;
                gap = 0;
            } else if (++gap > int(ClusterGapPx * scale)) {
                break;
            }
        }
    }

    const int x0 = std::min(outer, inner);
    const int x1 = std::max(outer, inner) + 1;
    if (x1 - x0 < MinClusterWidth * scale) {
        dbg("cluster narrower than MinClusterWidth", outer, x0, x1, -1, -1);
        return result;
    }
    if (x1 - x0 > w * MaxClusterFraction) {
        dbg("cluster spans too much of the window", outer, x0, x1, -1, -1);
        return result;
    }

    // Vertical extent: a row belongs to the controls when it carries any part
    // of one. Asking for a share of the cluster's columns instead would miss
    // controls drawn as outlines, whose strokes are only a few pixels wide
    // however wide the cluster around them is.
    // 确定纵向范围时，只要某行含有任意控件像素就纳入。要求占控件组一定列比例会漏掉轮廓式控件，
    // 因为无论组有多宽，这类控件的笔画都只有几个像素宽。
    int top = -1;
    int bottom = -1;
    const int minColumns = std::max(2, int(2 * scale));
    const int fullWidth = int(w * FullWidthLineFraction);
    for (int y = 0; y < headerbarBottom; ++y) {
        // A separator line spans the window; controls do not. Without this the
        // 1px line under the bar reads as a row of controls and drags the
        // vertical extent down to the bottom of the bar.
        // 分隔线横跨窗口，控件只占局部。缺少此判断会把栏下方的 1 px 线当作控件行，
        // 把控件的纵向范围拉到标题栏底部。
        int acrossWindow = 0;
        for (int x = 0; x < w; ++x) {
            if (std::abs(block.luma(x, y) - barLuma) > ControlLumaTolerance) {
                ++acrossWindow;
            }
        }
        if (acrossWindow >= fullWidth) {
            continue;
        }

        int differing = 0;
        for (int x = x0; x < x1; ++x) {
            if (std::abs(block.luma(x, y) - barLuma) > ControlLumaTolerance) {
                ++differing;
            }
        }
        if (differing >= minColumns) {
            if (top < 0) {
                top = y;
            }
            bottom = y;
        }
    }
    if (top < 0 || bottom <= top) {
        dbg("no row carries enough of the cluster", outer, x0, x1, top, bottom);
        return result;
    }

    result.found = true;
    result.x0 = x0;
    result.x1 = x1;
    result.y0 = top;
    result.y1 = bottom + 1;
    dbg("accepted", outer, x0, x1, top, bottom);
    return result;
}

} // namespace

ScanResult scanTitlebar(const PixelBlock &block, ScanSide side, double scale)
{
    ScanResult result;
    if (!block.isValid()) {
        return result;
    }

    const int firstRow = std::max(1, int(MinTitlebarHeight * scale));
    const int lastRow = block.height - 2;
    if (lastRow <= firstRow) {
        return result;
    }

    // The caption sits in the middle of the bar and is far higher contrast
    // than the bar's own bottom edge, so it is excluded from the edge
    // profiles. Both the controls and the caption live away from there.
    // 标题文字位于栏中间，对比度远高于标题栏下沿，因此边缘曲线排除标题文字所在列。
    // 控件和标题文字都避开参与边缘分析的区域。
    const int third = block.width / 3;
    const int skipFrom = third > 8 ? third : 0;
    const int skipTo = third > 8 ? 2 * third : 0;

    const Consensus consensus = consensusOf(
        bottomEdgeCandidates(block, firstRow, lastRow, skipFrom, skipTo), 4);
    if (!consensus.ok) {
        return result;
    }

    // The title bar's own colour: the median luma of the strip above the edge
    // is dominated by the background, because the controls and the caption
    // occupy a minority of it.
    // 用边缘上方条带的亮度中位数代表标题栏自身颜色。控件和标题文字只占少数，背景像素主导结果。
    std::vector<int> barLumaSamples;
    barLumaSamples.reserve(size_t(block.width) * size_t(consensus.row + 1));
    for (int y = 0; y <= consensus.row; ++y) {
        for (int x = 0; x < block.width; ++x) {
            barLumaSamples.push_back(block.luma(x, y));
        }
    }
    const int barLuma = int(median(barLumaSamples));

    // Prefer the side the caller asks for. Under Auto the right edge wins
    // whenever it yields a cluster at all, and the left is consulted only when
    // it does not: window controls sit on the right in every layout these
    // applications follow, while the left end of a self-drawn bar is far more
    // often the application's own logo or avatar -- and a logo is a *stronger*
    // cluster than the controls are, so a contest of strength picks the wrong
    // side.
    // 优先使用调用方要求的一侧。Auto 模式下，只要右侧找到控件组就选右侧，找不到才检查左侧。
    // 这些应用遵循的布局都将窗口控件放在右侧，自绘栏的左端更常放应用徽标或头像。
    // 徽标形成的信号往往强于控件组，若比较强度，反而会选错侧。
    Cluster best;
    bool buttonsOnRight = true;
    if (side != ScanSide::Left) {
        best = findClusterFromSide(block, consensus.row + 1, true, scale, barLuma);
    }
    if (side != ScanSide::Right && !best.found) {
        const Cluster left =
            findClusterFromSide(block, consensus.row + 1, false, scale, barLuma);
        if (left.found) {
            best = left;
            buttonsOnRight = false;
        }
    }
    if (!best.found) {
        return result;
    }

    result.valid = true;
    result.buttonsOnRight = buttonsOnRight;
    result.confidence = consensus.agreement;
    result.headerbarBottom = consensus.row + 1;
    result.buttonBox = QRect(best.x0, best.y0, best.x1 - best.x0,
                             best.y1 - best.y0);

    // Tint from the title bar's own pixels, sampled away from both the controls
    // and the caption. This is the only colour source that reflects what the
    // application actually drew: KWin's window palette follows kdeglobals,
    // which a GTK or self-drawn title bar has nothing to do with.
    // 在远离控件和标题文字的位置采样，从标题栏自身像素取色。只有这种颜色反映应用实际绘制的内容。
    // KWin 的窗口调色板随 kdeglobals 设置，GTK 或自绘标题栏的配色与之无关。
    std::vector<int> background;
    const int textLeft = block.width / 3;
    const int textRight = 2 * block.width / 3;
    for (int y = 0; y <= consensus.row; ++y) {
        for (int x = 0; x < block.width; ++x) {
            if (x >= best.x0 && x < best.x1) {
                continue;
            }
            if (x >= textLeft && x < textRight) {
                continue;
            }
            background.push_back(block.luma(x, y));
        }
    }
    if (background.size() < 16) {
        background = barLumaSamples;
    }
    result.dark = median(background) < 128.0;

    return result;
}

} // namespace KOS
