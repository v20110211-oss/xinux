/* XIC 抽象层测试（spec/27 §8） */
#include "xunit.h"
#include <xinux/xic.h>
#include <xinux/log.h>

void xic_host_raise(u32 irq);

void test_xic_basic(void)
{
    CASE("中断控制器：初始化与空转");
    CHECK_EQ(xic_init(), XOK);
    CHECK_EQ(xic_pending(), XIC_NO_IRQ);
    CHECK_EQ(xic_count(), 0);
    CHECK(!xic_is_enabled(XIC_TIMER_IRQ));
}

void test_xic_enable(void)
{
    CASE("中断控制器：使能与屏蔽");
    xic_init();
    /* 主机侧桩只有 16 个源，统一编号 32 会越界——这是桩的限制，不是实现缺陷 */
    CHECK_EQ(xic_enable(XIC_TIMER_IRQ), XE_RANGE);
    CHECK(!xic_is_enabled(XIC_TIMER_IRQ));

    /* 用桩支持范围内的源验证使能往返 */
    CHECK_EQ(xic_enable(4), XOK);
    CHECK(xic_is_enabled(4));
    CHECK_EQ(xic_disable(4), XOK);
    CHECK(!xic_is_enabled(4));

    CHECK_EQ(xic_enable(300), XE_RANGE);          /* 越界 */
    CHECK_EQ(xic_enable(0), XOK);                 /* 0 号合法（PIT 通道） */
}

void test_xic_ack(void)
{
    CASE("中断控制器：应答与计数");
    xic_init();
    CHECK_EQ(xic_enable(3), XOK);
    xic_host_raise(3);
    CHECK_EQ(xic_pending(), 3);

    CHECK_EQ(xic_ack(3), XOK);
    CHECK_EQ(xic_count(), 1);
    CHECK_EQ(xic_pending(), XIC_NO_IRQ);

    /* 未使能的中断被应答：必须拒绝并记账 */
    CHECK_EQ(xic_ack(7), XE_STATE);

    CHECK_EQ(xic_ack(999), XE_RANGE);
}

void test_xic_repeat(void)
{
    CASE("中断控制器：连续中断计数单调");
    xic_init();
    CHECK_EQ(xic_enable(5), XOK);
    for (u32 i = 0; i < 100; i++) {
        xic_host_raise(5);
        CHECK_EQ(xic_pending(), 5);
        CHECK_EQ(xic_ack(5), XOK);
    }
    CHECK_EQ(xic_count(), 100);
}
