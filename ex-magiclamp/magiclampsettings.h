// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <KConfigGroup>
#include <algorithm>

namespace MagicLampSettings
{

// 配置界面与特效进程共用时长范围和默认值，单位为毫秒。
inline constexpr int DefaultDuration = 250;
inline constexpr int MinimumDuration = 1;
inline constexpr int MaximumDuration = 5000;
inline constexpr char Group[] = "Effect-ex-magiclamp";
inline constexpr char DurationKey[] = "AnimationDuration";

inline int readDuration(const KConfigGroup &config)
{
    return std::clamp(config.readEntry(DurationKey, DefaultDuration), MinimumDuration, MaximumDuration);
}

} // namespace MagicLampSettings