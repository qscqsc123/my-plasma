#pragma once

#include <KDecoration3/DecorationShadow>
#include <QMetaType>
#include <memory>

Q_DECLARE_METATYPE(std::shared_ptr<KDecoration3::DecorationShadow>)

namespace KOS::WindowAppearance
{
// Resolved logical radii, in KWin order (TL, TR, BR, BL). The bridge owns
// policy; the decoration consumes the result without loading another config.
// 解析后的逻辑圆角半径，采用 KWin 的左上、右上、右下、左下顺序。由 Bridge 决定策略，装饰直接使用结果，无需另行加载配置。
inline constexpr char DecorationControlsProperty[] = "_kos_native_decoration_controls";
inline constexpr char DecorationRadiiProperty[] = "_kos_window_appearance_radii";
inline constexpr char DecorationShadowProperty[] = "_kos_window_appearance_shadow";
inline constexpr char DecorationAppearanceSupportedProperty[] = "_kos_window_appearance_supported";
}
