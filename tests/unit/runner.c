#include "xunit.h"
#include "xac_c.inc"

void test_log_fmt(void); void test_log_ring(void);
void test_domain_lifecycle(void); void test_domain_default_deny(void);
void test_domain_share_revoke(void); void test_domain_destroy(void);
void test_xac_matrix(void); void test_xac_derive(void);
void test_l10n(void); void test_legal(void); void test_oobe(void);
void test_xhandle(void); void test_xdk(void); void test_xns(void); void test_xfs(void);
void test_buddy_basic(void); void test_buddy_orders(void);
void test_buddy_merge(void); void test_buddy_rejects(void);
void test_buddy_stress(void); void test_buddy_domain_quota(void);
void test_driver_virtio(void);
void test_splash_lifecycle(void); void test_splash_guards(void);
void test_splash_failure(void); void test_splash_text_and_localization(void);
void test_splash_backend_fallback(void);
void test_xic_basic(void); void test_xic_enable(void);
void test_xic_ack(void); void test_xic_repeat(void);

void xinux_unit_run(void)
{
    test_log_fmt();
    test_log_ring();
    test_domain_lifecycle();
    test_domain_default_deny();
    test_domain_share_revoke();
    test_domain_destroy();
    test_xac_matrix();
    test_xac_derive();
    test_l10n();
    test_legal();
    test_oobe();
    test_xhandle();
    test_xdk();
    test_xns();
    test_xfs();
    test_buddy_basic();
    test_buddy_orders();
    test_buddy_merge();
    test_buddy_rejects();
    test_buddy_stress();
    test_buddy_domain_quota();
    test_driver_virtio();
    test_splash_lifecycle();
    test_splash_guards();
    test_splash_failure();
    test_splash_text_and_localization();
    test_splash_backend_fallback();
    test_xic_basic();
    test_xic_enable();
    test_xic_ack();
    test_xic_repeat();
}
