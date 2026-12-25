// XUI 玻璃材质求值实现（C++20，用户态）
//
// 只做数学与参数合成，不接触 GPU：同样的输入在原生 XGS、软渲染、HTML 预览
// 三处必须得到一致的观感参数。被 tests/user/test_glass.cpp 直接单测。
#include <xui/xui.hpp>

namespace xinu {

namespace {

inline f32 clampf(f32 v, f32 lo, f32 hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    // NaN 安全：比较失败时返回下限
    if (!(v >= lo) && !(v <= hi)) return lo;
    return v;
}

inline Rgba lerp_rgba(const Rgba& a, const Rgba& b, f32 t)
{
    return Rgba{a.r + (b.r - a.r) * t,
                a.g + (b.g - a.g) * t,
                a.b + (b.b - a.b) * t,
                a.a + (b.a - a.a) * t};
}

inline Rgba with_alpha(Rgba c, f32 a) { c.a = a; return c; }

}  // namespace

GlassMaterial resolve_glass(const GlassSurface& s, const Accessibility& a,
                            f32 dpi_scale)
{
    if (!(dpi_scale > 0.0f)) dpi_scale = 1.0f;

    GlassMaterial m{};

    // ---- 圆角：不得大于短边的一半，避免出现自交路径 ----
    f32 half_short = 0.5f * (s.frame.w < s.frame.h ? s.frame.w : s.frame.h);
    if (!(half_short > 0.0f)) half_short = 0.0f;
    f32 r = s.radius * dpi_scale;
    if (r > half_short) r = half_short;
    if (r < 0.0f) r = 0.0f;
    m.radius = r;

    // ---- 着色层 ----
    m.tint = s.dark ? GlassTokens::tint_dark : GlassTokens::tint_light;
    m.border = GlassTokens::border;
    m.saturation_gain = GlassTokens::saturation_gain;

    switch (s.quality) {
    case GlassQuality::Full:
        m.blur_sigma = GlassTokens::blur_sigma * dpi_scale;
        m.refraction_band = GlassTokens::refraction_band * dpi_scale;
        m.refraction_offset = GlassTokens::refraction_offset * dpi_scale;
        m.draw_specular = true;
        m.specular_strength = GlassTokens::specular_top;
        m.specular_height = s.frame.h * GlassTokens::specular_height_ratio;
        break;
    case GlassQuality::LowPower:
        m.blur_sigma = GlassTokens::blur_sigma_low_power * dpi_scale;
        m.refraction_band = 0.0f;
        m.refraction_offset = 0.0f;
        m.draw_specular = false;
        m.specular_strength = 0.0f;
        m.specular_height = 0.0f;
        break;
    case GlassQuality::Fallback:
    default:
        // GPU 不可用：只保留层次感，靠更实的着色与描边维持可读性
        m.blur_sigma = 0.0f;
        m.refraction_band = 0.0f;
        m.refraction_offset = 0.0f;
        m.draw_specular = false;
        m.specular_strength = 0.0f;
        m.specular_height = 0.0f;
        m.tint = s.dark ? Rgba{0.11f, 0.11f, 0.12f, 0.92f}
                        : Rgba{0.96f, 0.97f, 0.99f, 0.88f};
        m.saturation_gain = 1.0f;
        break;
    }

    // ---- 阴影 ----
    m.draw_shadow = true;
    m.shadow_offset_y = GlassTokens::shadow_offset_y * dpi_scale;
    m.shadow_blur = GlassTokens::shadow_blur * dpi_scale;
    m.shadow_color = GlassTokens::shadow_color;

    // ---- 高对比度 ----
    if (a.high_contrast) {
        m.tint = with_alpha(m.tint, clampf(m.tint.a + GlassTokens::tint_gain_high_contrast,
                                           0.0f, 1.0f));
        m.border = GlassTokens::border_high_contrast;
        // 高对比度下阴影减弱，避免边缘糊在深色背景上
        m.shadow_color = with_alpha(m.shadow_color, m.shadow_color.a * 0.6f);
    }

    // ---- 极限尺寸保护：太小的面板不画高光带 ----
    if (m.specular_height > s.frame.h * 0.5f) m.specular_height = s.frame.h * 0.5f;
    if (s.frame.h < 12.0f * dpi_scale) {
        m.draw_specular = false;
        m.specular_strength = 0.0f;
    }

    return m;
}

f32 fluid_curve(f32 t)
{
    // 钳制：调用方可能传入动画外的时间
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;

    // 前段：三次缓入（启动快、中段慢，模仿液体被推动后惯性前进）
    // 后段：轻微过冲后回稳（不超过 1.02，避免视觉跳变）
    constexpr f32 overshoot = 0.02f;
    constexpr f32 c = 1.0f + overshoot;

    // 贝塞尔近似：y = 1 + c*(t-1)^3 + overshoot*(t-1)^2 的一段平滑拼接
    f32 u = t - 1.0f;
    f32 y = 1.0f + c * u * u * u + overshoot * u * u;
    if (y < 0.0f) y = 0.0f;
    if (y > 1.0f) y = 1.0f;
    return y;
}

f32 press_scale(bool pressed, const Accessibility& a)
{
    if (!pressed) return 1.0f;
    if (a.reduce_motion) return 1.0f;
    return GlassTokens::press_scale;
}

}  // namespace xinu
