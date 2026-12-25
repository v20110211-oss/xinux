# Xinux 构建现状

## 环境
- 宿主：Android aarch64 proot，Ubuntu 24.04，无 root、无 bwrap/landlock。
- 语言矩阵：C11(内核) + Rust no_std(安全模块) + Assembly(入口) + C++20(用户态) + JavaScript(浏览器/工具)。禁用 Python。

## 已具备
| 项 | 状态 |
|---|---|
| gcc/ld（宿主） | ✅ 13.3 |
| rustc/cargo + `*-unknown-none` target | ✅ 1.100.1 |
| 主机侧单元测试（`tools/unit.sh`） | ✅ 66 用例全通过 |
| 主机侧工具 `tools/xtool`（布局校验 / HMAC-SHA384 签名 / aarch64 镜像打包） | ✅ |
| x86_64 / i686 / aarch64 三套 `boot.S` + `linker.ld` | ✅ 已写，待交叉编译验证 |
| 交叉工具链 binutils 2.42 | ⏳ 源码编译中（x86_64 → i686 → aarch64） |
| 交叉工具链 gcc 13.3 | ⏳ 排队 |
| qemu-system（x86 / arm） | ⏳ apt 排队（无 root，需 dpkg 解包） |

## 交叉工具链注意事项（踩坑记录）
1. `configure`/`make` 子进程会读 stdin，后台运行时必须 `exec </dev/null`，否则会长期挂起。
2. 并行度必须 ≤2：本机 dpkg 解包同时占用内存，会出现 `can't create *.o: No such file or directory` 这类假错误。
3. `makeinfo` 缺失会让 doc 目标失败，统一加 `MAKEINFO=true` 并 `--disable-doc`。

## 下一步
1. binutils 三 target 完成后立即 `tools/build.sh x86_64` → `tools/check.sh x86_64`（QEMU 断言 `XINUX: boot ok`）。
2. 补 gcc 交叉编译器，再跑 i686 / aarch64。
3. 通过后进入 G2（XMM 物理页分配 + 内核堆 + 页表 API）。
