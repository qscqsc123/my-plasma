#pragma once

#include <QJsonObject>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

#include "panelgeometry.h"

namespace KOS
{

// What a rule is matched against: the four things a window says about itself
// that are stable enough to key a saved adjustment on.
//
// `type` is the number of the KWin window type rather than the enum, so that
// this unit -- which the unit test links without a compositor -- needs no KWin
// headers. The names are mapped in windowrules.cpp.
// 窗口提供的四个匹配字段足够稳定，可用于标识已保存的调整。`type` 保存 KWin 窗口类型的数值，
// 这样单元测试无需合成器即可链接此模块，也无需引入 KWin 头文件。名称映射见 windowrules.cpp。
struct WindowQuery {
    QString windowClass;
    QString caption;
    // Empty on Wayland, where KWin has no window role to report: the matcher is
    // kept for X11 and for the shape of the schema, and a rule that sets one
    // simply never matches here.
    // Wayland 下 KWin 无法报告窗口角色，因此此字段为空。保留此匹配条件是为支持 X11 并维持配置结构，
    // 在 Wayland 下指定角色的规则不会匹配。
    QString role;
    int type = 0;
};

// One rule's matchers. An unset field constrains nothing.
// 一条规则的匹配条件，未设置的字段不限制匹配。
struct WindowMatcher {
    // Matches the whole window class, or any whitespace-separated token of it
    // (WM_CLASS arrives as "instance class", and a key of "code" has always
    // matched "code code").
    // 匹配整个窗口类，或匹配其中由空白分隔的任一项。WM_CLASS 以 "instance class" 的形式传入，
    // 因而键 "code" 一直能匹配 "code code"。
    QString className;
    QString title;
    QString titleRegex;
    QString role;
    bool hasType = false;
    int type = 0;
    // Rules are matched during painting. Keep the compiled expression across
    // frames; pattern comparison also handles matchers built by callers that
    // assign titleRegex directly.
    // 绘制时会匹配规则，编译后的表达式跨帧保留。通过比较模式，也支持调用方直接设置 titleRegex 的情况。
    mutable QRegularExpression compiledTitleRegex;

    bool matches(const WindowQuery &) const;
    // A matcher that constrains nothing would match every window, which is never
    // what a rule means. These are dropped at load with a warning.
    // 缺少所有条件的规则会匹配每个窗口，与规则的用途不符。加载时丢弃这类规则并发出警告。
    bool isEmpty() const;
    // How many fields are set. A rule with more of them is a more specific
    // statement about a window, and wins over one with fewer.
    // 统计已设置的字段数，条件更多的规则更具体，优先匹配。
    int specificity() const;
    // The matcher's own identity, for replacing a rule rather than appending a
    // second one for the same window.
    // 匹配条件自身的标识，用于替换已有规则，避免给同一窗口追加第二条规则。
    QString canonicalKey() const;
    QJsonObject toJson() const;
    // `ok` is false when the object names a window type that does not exist. The
    // rule is then dropped whole: ignoring the field would quietly widen the
    // rule to match windows it was never meant for.
    // 对象指定了不存在的窗口类型时，`ok` 为 false，整条规则会被丢弃，
    // 避免忽略此字段后悄悄扩大匹配范围，将本不适用的窗口纳入。
    static WindowMatcher fromJson(const QJsonObject &, bool *ok);
};

// Keep adjustments local to a window kind; titles are the fallback when the
// application exposes no role (notably Wayland).
// 将调整限定在某类窗口。应用未提供角色时（尤其在 Wayland 下），回退到标题匹配。
WindowMatcher adjustmentMatcher(const WindowQuery &query);
// App-wide matcher for windows of the same class and type (survives changing
// document or tab titles).
// 匹配同类同类型窗口的应用级条件，文档或标签页标题变化后仍有效。
WindowMatcher appMatcher(const WindowQuery &query);

enum class MatchScope {
    Window,
    App,
};

struct WindowScopeContext {
    // Distinct managed sibling captions of the same class and type currently open.
    // 当前打开、同类同类型的受管理同类窗口中，与当前窗口不同的标题。
    QStringList siblingCaptions;
    // True when this live window has transitioned between distinct non-placeholder captions.
    // 当前窗口在两个不同的非占位标题之间切换过时为 true。
    bool dynamicCaption = false;
    // True when an earlier-created distinct sibling of the same class and type is open.
    // 存在更早创建且仍打开的另一个同类同类型窗口时为 true。
    bool hasOlderSibling = false;
    // True when any distinct open sibling has a dynamic caption.
    // 仍打开的其他同类窗口中有动态标题时为 true。
    bool hasDynamicSibling = false;
    // True when at least one distinct open sibling does not have its own window-scoped rule.
    // 仍打开的其他同类窗口中，至少一个没有自己的窗口范围规则时为 true。
    bool hasUnscopedSibling = false;
};

enum class CaptionTransition {
    Unchanged,
    StartupPlaceholder,
    SamePrefix,
    SameSuffix,
    Replaced,
};

CaptionTransition classifyCaptionTransition(const QString &windowClass,
                                            const QString &previous,
                                            const QString &current,
                                            QString *commonPrefix = nullptr,
                                            QString *commonDelimiter = nullptr);

WindowMatcher windowScopedMatcher(const WindowQuery &query,
                                  const QStringList &siblingCaptions = {});

MatchScope matcherScope(const WindowMatcher &matcher);
MatchScope initialAdjustScope(const WindowQuery &query,
                              const std::optional<WindowMatcher> &existingMatcher,
                              const WindowScopeContext &context);
WindowMatcher resolvedAdjustMatcher(const WindowQuery &query, MatchScope scope,
                                    const std::optional<WindowMatcher> &existingMatcher,
                                    const QStringList &siblingCaptions = {});

// Per-window presentation override stored alongside geometry.
// 与几何一同保存的逐窗口显示覆盖设置。
enum class OverlayMode {
    Cover,        // Draw opaque cover plate (default) | 绘制不透明遮罩（默认）
    Transparent,  // Draw traffic lights without an opaque cover plate | 绘制信号灯按钮，不加不透明遮罩
    Hidden,       // Disable KOS overlay for this window (keep native controls) | 禁用此窗口的 KOS 叠加层，保留原生控件
};

QString overlayModeToString(OverlayMode);
OverlayMode overlayModeFromString(const QString &);

// More matcher fields first. The sort is stable, so rules with the same number
// of fields keep the order they were written in -- which for the machine-written
// file is newest first.
// 匹配字段更多的规则靠前。稳定排序保留字段数相同的规则的写入顺序，自动生成的文件中最新规则在前。
bool moreSpecific(const WindowMatcher &, const WindowMatcher &);

struct GeometryRule {
    WindowMatcher matcher;
    PanelGeometry geometry;
    OverlayMode overlayMode = OverlayMode::Cover;
};

struct CaptionAdaptation {
    enum class Kind {
        None,
        UpgradeToPrefixRegex,
        PromoteToApp,
        PinInSession,
    };
    Kind kind = Kind::None;
    WindowMatcher targetMatcher;
};

CaptionAdaptation adaptRuleForCaptionChange(
    const WindowQuery &previousQuery,
    const WindowQuery &currentQuery,
    const GeometryRule &previousRule,
    const std::optional<GeometryRule> &currentMatchedRule,
    const WindowScopeContext &context);

// The machine-written rules file.
//
// This is the only thing in the plugin that writes anywhere, and it writes only
// its own file: the user's window-buttons.json is hand-written and is never
// opened for writing.
// 自动生成的规则文件。插件所有写操作都集中在这里，而且只写自己的文件。
// 用户手写的 window-buttons.json 从不以写入方式打开。
class WindowRuleStore
{
public:
    WindowRuleStore();

    void load();
    // First matching rule wins, in the order they were loaded in.
    // 按加载顺序，第一条匹配的规则生效。
    bool found(const WindowQuery &, PanelGeometry *out) const;
    bool foundRule(const WindowQuery &, GeometryRule *out) const;
    // Replaces the rule with the same matcher, or adds it. False when the file
    // could not be written.
    // 替换匹配条件相同的规则，或新增规则。文件无法写入时返回 false。
    bool store(const WindowMatcher &, const PanelGeometry &,
               OverlayMode overlayMode = OverlayMode::Cover);
    bool replace(const WindowMatcher &previous, const WindowMatcher &matcher,
                 const PanelGeometry &, OverlayMode overlayMode = OverlayMode::Cover);
    bool remove(const WindowMatcher &);
    QList<WindowMatcher> hiddenRules() const;
    bool restoreHiddenRule(const WindowMatcher &);

    QString path() const { return m_path; }
    int count() const { return m_rules.size(); }

private:
    bool write();

    QString m_path;
    QVector<GeometryRule> m_rules;
    // What the file last said, so a store that changes nothing -- the same drag
    // saved twice -- does not rewrite it.
    // 记录上次写入的内容，重复保存同一次拖动等没有变化的操作无需重写文件。
    QByteArray m_lastWritten;
};

} // namespace KOS
