// XUI — Xinux 界面与控件 API（C++20，用户态）
//
// 视觉基线：仿 iOS Liquid Glass（见 spec/13-G12-图形与桌面-LiquidGlass.md）。
// 本头文件是**契约**，三种实现共用：
//   * XGS 原生实现（XCompositor + XGFX）
//   * 软渲染实现（XSoftRender，降级路径）
//   * 预览实现（tools/glass-preview.html，用于观感校验）
//
// 约定：不抛异常、不使用 RTTI、不依赖 STL 容器（用户态可用，但此层保持极简）。
#pragma once

#include <cstdint>

namespace xinu {

// ---------------------------------------------------------------------------
// 基础类型
// ---------------------------------------------------------------------------
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i32 = std::int32_t;
using f32 = float;
using f64 = double;

struct Rect {
    f32 x, y, w, h;
    constexpr f32 right() const { return x + w; }
    constexpr f32 bottom() const { return y + h; }
};

struct Rgba {
    f32 r, g, b, a;   // 0..1 线性空间；a=0 完全透明
};

struct Point { f32 x, y; };

// ---------------------------------------------------------------------------
// 设计令牌：数值必须与 spec 表格、预览 HTML 完全一致
// ---------------------------------------------------------------------------
struct GlassTokens {
    // 圆角（px @1080p 基准）
    static constexpr f32 radius_lg = 34.0f;
    static constexpr f32 radius_md = 22.0f;
    static constexpr f32 radius_sm = 14.0f;

    // 模糊
    static constexpr f32 blur_sigma = 24.0f;
    static constexpr f32 blur_sigma_low_power = 12.0f;

    // 着色
    static constexpr Rgba tint_light{1.0f, 1.0f, 1.0f, 0.14f};
    static constexpr Rgba tint_dark{0.078f, 0.078f, 0.086f, 0.42f};
    static constexpr Rgba border{1.0f, 1.0f, 1.0f, 0.28f};
    static constexpr Rgba border_high_contrast{1.0f, 1.0f, 1.0f, 0.50f};

    // 饱和度增益（透过玻璃的颜色被提亮）
    static constexpr f32 saturation_gain = 1.08f;
    static constexpr f32 tint_gain_high_contrast = 0.18f;

    // 边缘折射
    static constexpr f32 refraction_band = 6.0f;   // px
    static constexpr f32 refraction_offset = 2.0f; // px

    // 高光带：从顶部 12% 渐变到 0
    static constexpr f32 specular_top = 0.12f;
    static constexpr f32 specular_height_ratio = 0.32f;  // 占面板高度

    // 阴影
    static constexpr f32 shadow_offset_y = 18.0f;
    static constexpr f32 shadow_blur = 48.0f;
    static constexpr Rgba shadow_color{0.0f, 0.0f, 0.0f, 0.28f};

    // 动效（秒）
    static constexpr f32 dur_tap = 0.18f;
    static constexpr f32 dur_open = 0.34f;
    static constexpr f32 press_scale = 0.965f;
    static constexpr f32 specular_shift = 0.6f;   // 高光随按压位移比例
};

// ---------------------------------------------------------------------------
// 运行档位与无障碍
// ---------------------------------------------------------------------------
enum class GlassQuality : std::uint8_t {
    Full = 0,        // 模糊 + 折射 + 高光
    LowPower = 1,    // 模糊减半，关折射与高光
    Fallback = 2,    // 纯色 + 描边（无模糊，GPU 不可用）
};

struct Accessibility {
    bool reduce_motion = false;      // 关闭按压缩放/高光位移
    bool high_contrast = false;      // tint/border 加强
    f32  text_scale = 1.0f;          // 0.8 .. 2.0
};

// ---------------------------------------------------------------------------
// 玻璃面板：几何与材质求值（纯函数，可单测）
// ---------------------------------------------------------------------------
struct GlassSurface {
    Rect    frame;
    f32     radius = GlassTokens::radius_md;
    bool    dark = false;
    GlassQuality quality = GlassQuality::Full;
};

struct GlassMaterial {
    f32  radius;              // 实际生效圆角（已按最小尺寸收敛）
    f32  blur_sigma;          // 0 表示不模糊
    Rgba tint;
    Rgba border;
    f32  saturation_gain;
    f32  refraction_band;     // 0 表示不折射
    f32  refraction_offset;
    bool draw_specular;
    f32  specular_strength;   // 顶部不透明度
    f32  specular_height;     // px
    bool draw_shadow;
    f32  shadow_offset_y;
    f32  shadow_blur;
    Rgba shadow_color;
};

// 计算面板材质：把令牌、档位、无障碍设置合成到一次绘制所需的全部参数。
// 不变量：
//   * radius 永远 > 0 且 <= min(w,h)/2
//   * Fallback 档 blur_sigma == 0 且 refraction_band == 0 且 !draw_specular
//   * reduce_motion 不影响材质，只影响动画层
GlassMaterial resolve_glass(const GlassSurface& s, const Accessibility& a,
                            f32 dpi_scale = 1.0f);

// 动画曲线：iOS 风格的"流体"缓动 —— 前段加速、后段轻微过冲回稳。
// 返回 [0,1]，t 超出范围时被钳制。
f32 fluid_curve(f32 t);

// 按压反馈：返回面板缩放系数（reduce_motion 时恒为 1.0）
f32 press_scale(bool pressed, const Accessibility& a);

// ---------------------------------------------------------------------------
// 控件契约
// ---------------------------------------------------------------------------
class View {
public:
    virtual ~View() = default;
    virtual void measure(f32 avail_w) = 0;
    virtual void paint(class PaintContext& ctx) = 0;
    virtual bool hit_test(Point p) const = 0;

    Rect bounds{};
    bool visible = true;
    bool interactive = true;
};

class PaintContext {
public:
    virtual ~PaintContext() = default;
    virtual void fill_rounded(Rect r, f32 radius, Rgba color) = 0;
    // 从 source 区域取背景、按 blur_sigma 模糊后绘制到 dst 的圆角区域内
    virtual void blur_backdrop(Rect dst, f32 radius, f32 blur_sigma) = 0;
    virtual void stroke_rounded(Rect r, f32 radius, f32 width, Rgba color) = 0;
    virtual void gradient_linear(Rect r, f32 radius, Rgba top, Rgba bottom) = 0;
};

// 玻璃容器：把 View 子树绘制到一块玻璃上
class GlassPanel final : public View {
public:
    explicit GlassPanel(f32 radius = GlassTokens::radius_md) : radius_(radius) {}
    void measure(f32 avail_w) override;
    void paint(PaintContext& ctx) override;
    bool hit_test(Point p) const override;

    void set_dark(bool d) { dark_ = d; }
    void set_quality(GlassQuality q) { quality_ = q; }
    void set_accessibility(Accessibility a) { a11y_ = a; }
    void add(View* child);

private:
    f32 radius_;
    bool dark_ = false;
    GlassQuality quality_ = GlassQuality::Full;
    Accessibility a11y_{};
    View* children_[16]{};
    u32 child_count_ = 0;
};

}  // namespace xinu
