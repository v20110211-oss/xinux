# G12 图形系统（XGS）与桌面 —— 仿 iOS Liquid Glass

## 1. 视觉基调（已确认）
桌面采用**仿 iOS 26 Liquid Glass**：半透明玻璃面板 + 实时背景模糊 + 边缘高光 +
轻微折射色散；动效以"流体响应"为主，手指/光标按下时面板有弹性缩放与高光位移。

**这是视觉方向，不是照搬素材**：所有尺寸、圆角、模糊半径、色值均为自有定义。

## 2. 设计令牌（冻结）

| 令牌 | 值 | 说明 |
|---|---|---|
| `glass_radius_lg` | 34 px | 大面板（控制中心、通知中心） |
| `glass_radius_md` | 22 px | 卡片、弹窗 |
| `glass_radius_sm` | 14 px | 小组件、菜单项 |
| `glass_blur_sigma` | 24 | 高斯模糊 σ（1080p 基准，按 DPI 线性缩放） |
| `glass_tint_light` | rgba(255,255,255,0.14) | 亮色模式白涂层 |
| `glass_tint_dark` | rgba(20,20,22,0.42) | 暗色模式黑涂层 |
| `glass_border` | rgba(255,255,255,0.28) | 1 px 内描边 |
| `glass_specular` | 线性渐变 12%→0% | 顶部高光带，模拟液面反射 |
| `glass_refraction` | 2 px 位移采样 | 边缘内侧的折射偏移 |
| `glass_shadow` | 0 18px 48px rgba(0,0,0,0.28) | 悬浮阴影 |

### 2.1 分层顺序（每块玻璃必定遵守）
```
1. 背景采样（桌面壁纸/窗口内容） → 高斯模糊
2. 饱和度提升 +8%（iOS 玻璃会把透过来的颜色"提亮"）
3. 折射偏移采样（仅边缘 6 px 带）
4. 着色层 tint
5. 内描边 border
6. 顶部高光带 specular
7. 内容（图标/文字/控件）
8. 阴影（仅投射到玻璃**下方**，不进内容层）
```

## 3. 模块与层次（对应架构文档 17.2）
```
XUI          ← 控件与布局 API（本次先做 C++20 头文件契约）
  |
XDesktop     ← 桌面、Dock、控制中心、通知
  |
XWindow / XCompositor / XRender / XInput
  |
XGFX
  |
XGPU / XSoftRender
  |
XDK / XHAL
```

## 4. 本阶段交付
1. `tree/user/include/xui/xui.hpp`：Liquid Glass 面板、Dock、浮层、动画曲线的**接口契约**（C++20）。
2. `tree/user/src/desktop/glass.cpp`：玻璃材质参数计算（圆角裁剪路径、模糊层级、高光几何），
   纯数学、可主机测试，不依赖 GPU。
3. `tools/glass-preview.html`：用 HTML/CSS 渲染同一套令牌的**视觉预览**，用于校验观感；
   样式变量与 `xui.hpp` 中的数值一一对应（有脚本比对）。

## 5. 可降级与无障碍
- GPU 不可用 → 玻璃退化为"纯色 + 描边"（`GlassProfile::fallback`），圆角与层次保留。
- 低性能档：模糊 σ 减半，关闭折射与高光带，帧率优先。
- 减弱动态效果：关闭按压缩放与高光位移，仅保留颜色过渡。
- 提高对比度：tint 不透明度 +18%，border 提至 0.5。

## 6. 性能预算（1080p）
| 项 | 预算 |
|---|---|
| 单帧玻璃层模糊 | ≤ 4 ms（GPU）/ ≤ 12 ms（软渲染） |
| 同屏玻璃层数 | ≤ 6 |
| 动画 | 60 fps，掉帧自动降级 |

## 7. 测试点
- 令牌数值一致性（`xui.hpp` ↔ `glass-preview.html` ↔ `glass.cpp`）。
- 圆角裁剪：面板尺寸 < 2×radius 时不出现负半径或异常路径。
- 降级路径：`fallback` 下不得访问模糊/折射入口。
- 动画曲线：单调、端点精确（0→1），可被无障碍模式跳过。

## 8. 未决项
- Vulkan / OpenGL 兼容范围（架构文档 29.11）。
- 是否引入着色器级的真实折射（当前为位移采样近似）。
