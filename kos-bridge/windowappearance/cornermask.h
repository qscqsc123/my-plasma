#pragma once

#include <QImage>

namespace KOS::WindowAppearance
{

// Everything the continuous contour shader used to evaluate per fragment.
// All lengths are in source-device pixels (logical values multiplied by the
// output scale).
// 保存连续轮廓着色器原先逐片元计算的数据。所有长度均使用源设备像素，即逻辑值乘以输出缩放比例。
struct CornerMaskStyle
{
    qreal radius = 0; // visual radius at the diagonal 对角线上的视觉半径。
    qreal exponent = 2; // superellipse exponent 超椭圆指数。
    qreal stroke = 0;
    qreal frameWidth = 0;
    qreal contactSigma = 0;
    qreal ambientSigma = 0;
    qreal contactOpacity = 0;
    qreal ambientOpacity = 0;
    // Distance from the corner where the straight edge starts, plus the
    // shadow margin outside the frame.
    // 从角点到直边起点的距离，加上边框外的阴影边距。
    qreal extent = 0;
    qreal padding = 0;
    // Downward shadow shift in device pixels. The chrome channels stay
    // centered on the frame; only the shadow coverage is sampled at the
    // shifted contour.
    // 阴影向下偏移的距离，以设备像素计。外饰各通道仍以边框为中心，只有阴影覆盖率按偏移后的轮廓采样。
    qreal offsetY = 0;
};

// A tiny 9-slice atlas: two corner blocks (the shadow shift makes the top and
// bottom corners different), three straight-edge profiles and one interior
// texel. The mask does not depend on the window size, so every window with the
// same style shares it.
// 小型九宫格图集包含两个角块、三个直边剖面和一个内部纹素。阴影偏移使上下角不同。蒙版与窗口尺寸无关，同样式的窗口共享图集。
//
// Channels: R = shape coverage (source factor), G = inner outline coverage,
// B = frame band coverage, A = shadow coverage. Colors and their animated
// opacities stay uniforms. Values match the previous per-fragment math with
// aa = 1 device pixel.
// R 通道为形状覆盖率（源内容系数），G 为内轮廓线覆盖率，B 为边框带覆盖率，A 为阴影覆盖率。颜色和随动画变化的不透明度仍是 uniform。数值与原逐片元计算一致，aa 为一个设备像素。
struct CornerMaskAtlas
{
    QImage image; // RGBA8888_Premultiplied, raw mask values 以此格式存储蒙版原始数值。
    int width = 0;
    int height = 0;
    int cell = 0; // corner block and edge profile length 角块边长和直边剖面长度。
    // Top and bottom corners sample differently shifted shadows; left/right
    // pairs share a block through horizontal mirroring.
    // 上下角采样不同偏移的阴影，每对左右角共用一个块，通过水平镜像取样。
    int topBlockX = 0;
    int topBlockY = 0;
    int bottomBlockX = 0;
    int bottomBlockY = 0;
    // Horizontal edges sample the shifted profiles; vertical edges keep the
    // unshifted one (a vertical shift does not change their distance).
    // 水平边采样带偏移的剖面，垂直边使用无偏移剖面，因为垂直偏移不改变到垂直边的距离。
    int sideProfileX = 0;
    int sideProfileY = 0;
    int topProfileX = 0;
    int topProfileY = 0;
    int bottomProfileX = 0;
    int bottomProfileY = 0;
    int centerX = 0;
    int centerY = 0;
    // ceil(padding) used for the block origin and
    // ceil(max(extent, stroke + frameWidth + 2)) used for the strip length.
    // 块原点使用 ceil(padding)，条带长度使用 ceil(max(extent, stroke + frameWidth + 2))。
    int padding = 0;
    int band = 0;
};

CornerMaskAtlas bakeCornerMask(const CornerMaskStyle &style);

} // namespace KOS::WindowAppearance
