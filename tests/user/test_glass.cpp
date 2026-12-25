// XUI 玻璃材质单元测试（C++20，主机侧）
// 与 spec/13 的设计令牌、tools/glass-preview.html 的 CSS 变量三方对齐。
#include <xui/xui.hpp>
#include <cstdio>
#include <cmath>

static int g_pass, g_fail;
static const char *g_case = "";

#define CASE(n) do { g_case = n; std::printf("\n-- %s\n", n); } while (0)
#define CHECK(c) do { \
    if (c) { ++g_pass; std::printf("   ok   %s\n", #c); } \
    else { ++g_fail; std::printf("   FAIL %s (%s:%d)\n", #c, __FILE__, __LINE__); } \
} while (0)
#define NEAR(a, b) (std::fabs((a) - (b)) < 1e-4f)

using namespace xinu;

static void test_tokens()
{
    CASE("设计令牌与规范一致");
    CHECK(NEAR(GlassTokens::radius_lg, 34.0f));
    CHECK(NEAR(GlassTokens::radius_md, 22.0f));
    CHECK(NEAR(GlassTokens::radius_sm, 14.0f));
    CHECK(NEAR(GlassTokens::blur_sigma, 24.0f));
    CHECK(NEAR(GlassTokens::blur_sigma_low_power, 12.0f));
    CHECK(NEAR(GlassTokens::saturation_gain, 1.08f));
    CHECK(NEAR(GlassTokens::refraction_offset, 2.0f));
    CHECK(NEAR(GlassTokens::refraction_band, 6.0f));
    CHECK(NEAR(GlassTokens::press_scale, 0.965f));
    CHECK(NEAR(GlassTokens::specular_top, 0.12f));
    CHECK(NEAR(GlassTokens::tint_light.a, 0.14f));
    CHECK(NEAR(GlassTokens::tint_dark.a, 0.42f));
    CHECK(NEAR(GlassTokens::border.a, 0.28f));
}

static void test_radius_clamp()
{
    CASE("圆角收敛：不得大于短边一半");
    Accessibility a{};
    GlassSurface s{Rect{0, 0, 600, 400}, GlassTokens::radius_lg, false, GlassQuality::Full};
    GlassMaterial m = resolve_glass(s, a);
    CHECK(NEAR(m.radius, 34.0f));

    GlassSurface tiny{Rect{0, 0, 20, 12}, GlassTokens::radius_lg, false, GlassQuality::Full};
    GlassMaterial mt = resolve_glass(tiny, a);
    CHECK(NEAR(mt.radius, 6.0f));

    GlassSurface zero{Rect{0, 0, 0, 0}, GlassTokens::radius_lg, false, GlassQuality::Full};
    GlassMaterial mz = resolve_glass(zero, a);
    CHECK(mz.radius >= 0.0f);
    CHECK(!std::isnan(mz.radius));
}

static void test_quality_tiers()
{
    CASE("画质档位：降级路径不得访问模糊/折射");
    Accessibility a{};
    GlassSurface s{Rect{0, 0, 400, 300}, GlassTokens::radius_md, true, GlassQuality::Full};

    GlassMaterial full = resolve_glass(s, a);
    CHECK(NEAR(full.blur_sigma, 24.0f));
    CHECK(NEAR(full.refraction_band, 6.0f));
    CHECK(full.draw_specular);

    s.quality = GlassQuality::LowPower;
    GlassMaterial low = resolve_glass(s, a);
    CHECK(NEAR(low.blur_sigma, 12.0f));
    CHECK(NEAR(low.refraction_band, 0.0f));
    CHECK(!low.draw_specular);

    s.quality = GlassQuality::Fallback;
    GlassMaterial fb = resolve_glass(s, a);
    CHECK(NEAR(fb.blur_sigma, 0.0f));
    CHECK(NEAR(fb.refraction_band, 0.0f));
    CHECK(!fb.draw_specular);
    CHECK(fb.tint.a > 0.8f);
    CHECK(NEAR(fb.saturation_gain, 1.0f));
}

static void test_high_contrast()
{
    CASE("高对比度：tint/border 加强、阴影减弱");
    GlassSurface s{Rect{0, 0, 400, 300}, GlassTokens::radius_md, false, GlassQuality::Full};
    Accessibility plain{};
    Accessibility hc{};
    hc.high_contrast = true;

    GlassMaterial a = resolve_glass(s, plain);
    GlassMaterial b = resolve_glass(s, hc);
    CHECK(b.tint.a > a.tint.a);
    CHECK(NEAR(b.tint.a - a.tint.a, GlassTokens::tint_gain_high_contrast));
    CHECK(b.border.a > a.border.a);
    CHECK(b.shadow_color.a < a.shadow_color.a);
}

static void test_specular_limits()
{
    CASE("高光带：小面板不画、比例受限");
    Accessibility a{};
    GlassSurface big{Rect{0, 0, 800, 600}, GlassTokens::radius_lg, true, GlassQuality::Full};
    GlassMaterial mb = resolve_glass(big, a);
    CHECK(mb.draw_specular);
    CHECK(mb.specular_height <= big.frame.h * 0.5f);

    GlassSurface thin{Rect{0, 0, 800, 10}, GlassTokens::radius_sm, true, GlassQuality::Full};
    GlassMaterial mt = resolve_glass(thin, a);
    CHECK(!mt.draw_specular);
}

static void test_dpi()
{
    CASE("DPI 缩放：圆角/模糊/折射按比例");
    Accessibility a{};
    GlassSurface s{Rect{0, 0, 800, 600}, GlassTokens::radius_md, false, GlassQuality::Full};
    GlassMaterial m1 = resolve_glass(s, a, 1.0f);
    GlassMaterial m2 = resolve_glass(s, a, 2.0f);
    CHECK(NEAR(m2.radius, m1.radius * 2.0f));
    CHECK(NEAR(m2.blur_sigma, m1.blur_sigma * 2.0f));
    CHECK(NEAR(m2.refraction_offset, m1.refraction_offset * 2.0f));

    GlassMaterial m3 = resolve_glass(s, a, 0.0f);
    CHECK(NEAR(m3.blur_sigma, m1.blur_sigma));
}

static void test_curve_and_press()
{
    CASE("流体曲线与按压反馈");
    CHECK(NEAR(fluid_curve(0.0f), 0.0f));
    CHECK(NEAR(fluid_curve(1.0f), 1.0f));
    CHECK(NEAR(fluid_curve(-1.0f), 0.0f));
    CHECK(NEAR(fluid_curve(2.0f), 1.0f));

    f32 prev = 0.0f;
    bool monotonic = true;
    for (int i = 0; i <= 100; ++i) {
        f32 v = fluid_curve(i / 100.0f);
        if (v < prev - 1e-3f) monotonic = false;
        prev = v;
    }
    CHECK(monotonic);

    Accessibility a{};
    CHECK(NEAR(press_scale(false, a), 1.0f));
    CHECK(NEAR(press_scale(true, a), GlassTokens::press_scale));
    a.reduce_motion = true;
    CHECK(NEAR(press_scale(true, a), 1.0f));
}

int main()
{
    std::printf("XUI 玻璃材质测试\n================\n");
    test_tokens();
    test_radius_clamp();
    test_quality_tiers();
    test_high_contrast();
    test_specular_limits();
    test_dpi();
    test_curve_and_press();
    std::printf("\n合计: %d 通过, %d 失败\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
