#pragma once

#include "appearanceconfig.h"

#include <KDecoration3/DecorationShadow>
#include <QCache>
#include <QHash>
#include <QImage>
#include <scene/item.h>
#include <array>
#include <memory>

namespace KWin { class ImageItem; }

namespace KOS::WindowAppearance
{

// One small atlas, independent of window width/height. Its corners are kept
// at their original size; only the straight strips stretch. No screen readback.
// 一个与窗口宽高无关的小型图集。角块保持原始尺寸，仅拉伸直边条带，无需回读屏幕。
struct ShadowAtlas
{
    QImage image;
    QRect innerRect;
    qreal scale = 1.0;
    qreal padding = 0.0;
    std::array<QImage, 8> tiles;
    std::shared_ptr<KDecoration3::DecorationShadow> decorationShadow;
};

class ShadowAtlasCache
{
public:
    std::shared_ptr<const ShadowAtlas> get(const CornerRadii &radii,
        qreal frameWidth, qreal scale, const ShadowSettings &settings,
        bool active, bool forDecoration);
    void clear() { m_cache.clear(); m_live.clear(); }
private:
    // Costs in KiB, including the fallback tiles. Active scene nodes retain
    // their own shared references when an unused cache entry is evicted.
    // 开销以 KiB 计，包含回退图块。未使用的缓存项被逐出时，活跃场景节点仍持有自己的共享引用。
    QCache<QString, std::shared_ptr<const ShadowAtlas>> m_cache{32 * 1024};
    // Non-owning lookup for atlases still held by windows after LRU eviction.
    // Expired entries are pruned on allocation; this is not a second cache
    // retaining all historical geometry variants.
    // 查找在 LRU 逐出后仍由窗口持有的图集，查找表不持有所有权。分配时清理过期项，不另行缓存所有历史几何变体。
    QHash<QString, std::weak_ptr<const ShadowAtlas>> m_live;
};

// CSD fallback uses native scene ImageItems, so KWin owns occlusion, damage,
// output transforms and texture lifetime. SSD uses DecorationShadow instead.
// CSD 回退使用原生场景 ImageItem，由 KWin 负责遮挡、损伤、输出变换和纹理生命周期。SSD 使用 DecorationShadow。
class SceneShadowItem : public KWin::Item
{
public:
    explicit SceneShadowItem(KWin::Item *parent);
    void setAtlas(const std::shared_ptr<const ShadowAtlas> &atlas);
    void setWindowSize(const QSizeF &size);
private:
    void layout();
    std::array<KWin::ImageItem *, 8> m_tiles;
    std::shared_ptr<const ShadowAtlas> m_atlas;
    QSizeF m_windowSize;
};

} // namespace KOS::WindowAppearance
