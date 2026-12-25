/* Multiboot2 头（C 实现，便于参与编译流程）
 *
 * 必须位于镜像前 32KiB 内且 8 字节对齐，否则引导器拒绝加载。
 * 规范：Multiboot2 Specification v1.0。
 */
#include <xinux/types.h>

#define MB2_HEADER_MAGIC   0xE85250D0u
#define MB2_ARCH_I386      0u

struct mb2_header {
    u32 magic;
    u32 architecture;
    u32 header_length;
    u32 checksum;
    struct {
        u16 type;
        u16 flags;
        u32 size;
        u32 tags[3];
    } info_req;
    struct {
        u16 type;
        u16 flags;
        u32 size;
    } end;
} __attribute__((packed));

__attribute__((section(".multiboot"), used, aligned(8)))
const struct mb2_header xinux_multiboot2_header = {
    .magic = MB2_HEADER_MAGIC,
    .architecture = MB2_ARCH_I386,
    .header_length = (u32)sizeof(struct mb2_header),
    .checksum = (u32)(0u - (MB2_HEADER_MAGIC + MB2_ARCH_I386 +
                            (u32)sizeof(struct mb2_header))),
    .info_req = { .type = 1, .flags = 0, .size = 8 + 3 * 4, .tags = { 4, 5, 6 } },
    .end = { .type = 0, .flags = 0, .size = 8 },
};
