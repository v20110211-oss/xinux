# XWebEngine 浏览器内核

## 1. 定位
Xinux 的自主网页引擎，目标不是"立刻兼容全部现代网站"，而是**一个结构正确、
可逐步扩展的渲染引擎**。分阶段推进（见 spec/18 §5）。

## 2. 流水线

```
HTML 字节流
   ↓ 解码（UTF-8 / GBK / latin1 探测）
Tokenizer（标签 / 属性 / 文本 / 注释 / DOCTYPE）
   ↓
DOM 树构建（含隐式闭合、树构建状态机）
   ↓
样式：UA 默认样式 + <style> + style 属性
   ↓ CSS Tokenizer → Parser → 级联（specificity）→ 计算值
Layout（盒模型 / 块 / 行内 / 文字度量）
   ↓
Paint（绘制列表）
   ↓
光栅化（帧缓冲）
```

## 3. 本阶段实现范围

| 模块 | 本阶段 | 后续 |
|---|---|---|
| HTML Tokenizer | 完整（标签/属性/文本/注释/DOCTYPE/自闭合） | — |
| DOM | 元素/文本节点、父子兄弟、属性、查询 | DOM API 供 JS 用 |
| CSS Tokenizer | 选择器/声明/数值/颜色/关键字 | @media/@font-face |
| CSS 级联 | tag / class / id / 内联，specificity 排序 | 继承、!important |
| Layout | 块级、行内、inline-block、margin 折叠、行盒 | Flex / Grid |
| Text | 逐字度量、行断点（中文按字、西文按空格） | 双向文本、字体回退 |
| Paint | 背景色、边框、文本、图片占位 | 渐变、阴影、变换 |

## 4. 关键数据结构

```c
/* DOM */
typedef enum { NODE_ELEMENT, NODE_TEXT, NODE_DOCUMENT, NODE_COMMENT } node_type_t;
typedef struct dom_node {
    node_type_t type;
    char *name;                /* 元素名（小写）或文本内容 */
    struct dom_node *parent, *first_child, *next_sibling;
    struct dom_attr *attrs;
    struct css_style *style;   /* 计算后的样式 */
    struct box *box;           /* layout 产生的盒 */
} dom_node_t;

/* 样式 */
typedef struct css_style {
    u32 color, background;
    i32 font_size;             /* px */
    u8  bold, italic, underline;
    i32 margin[4], padding[4], border[4];
    u8  display;               /* block / inline / none */
    u32 text_align;
} css_style_t;

/* 盒 */
typedef struct box {
    i32 x, y, w, h;
    i32 content_x, content_y, content_w, content_h;
    struct box *first_child, *next_sibling;
    dom_node_t *node;
} box_t;
```

## 5. 不变量
1. **Tokenizer 永不崩溃**：任何字节序列都必须能产出"某种"结果，坏标签就地丢弃。
2. **DOM 树始终合法**：父指针与子链一致，无环。
3. **Layout 幂等**：同一输入两次 layout 结果逐字段相同。
4. **Paint 不越界**：所有绘制矩形必须裁剪到视口内。
5. 文本度量失败 → 用默认字宽回退，**不允许**布局出现 0 宽度塌陷。

## 6. 测试点
- Tokenizer：属性无引号、标签未闭合、注释含 `-->`、自闭合、`<script>` 内 `<` 不误判。
- DOM：畸形嵌套自动修复，父链完整。
- CSS：选择器匹配、specificity 排序（`#id` > `.class` > `tag`）、内联优先级。
- Layout：块级垂直堆叠、行内换行、margin 折叠、百分比宽度。
- Paint：输出绘制指令数量与内容。
- **幂等性**：连续两次 layout 结果一致。

## 7. 与 Android APK 的关系
浏览器内核用 C 实现，通过 JNI 暴露给 Android 浏览器外壳（WebView 替代品）。
APK 外壳负责：地址栏、标签页、书签、权限、下载；内核负责解析与绘制到 Surface。
