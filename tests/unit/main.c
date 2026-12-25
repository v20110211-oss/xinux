#include "xunit.h"

extern int g_pass, g_fail;


void xinux_unit_run(void);

int main(void)
{
    printf("Xinux 单元测试\n==============\n");
    xinux_unit_run();
    printf("\n合计: %d 通过, %d 失败\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
