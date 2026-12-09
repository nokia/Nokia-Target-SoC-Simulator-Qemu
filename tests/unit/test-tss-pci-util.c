#include "tss-pci-util.h"
#include "qemu/osdep.h"

void test_normalize_bar_tag(void);
void test_round_up_power_of_two(void);

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/tss-pci-util/normalize_bar_tag", test_normalize_bar_tag);
    g_test_add_func("/tss-pci-util/round_up_power_of_two", test_round_up_power_of_two);
    return g_test_run();
}

void test_normalize_bar_tag(void) {
    char *result;

    // Test NULL input
    result = normalize_bar_tag(NULL);
    g_assert_null(result);

    // Test standard mappings
    result = normalize_bar_tag("MMIO=0x1000");
    g_assert_cmpstr(result, ==, "MMIO32=0x1000");
    free(result);

    result = normalize_bar_tag("MSI-X=0x2000");
    g_assert_cmpstr(result, ==, "MSI-X32=0x2000");
    free(result);

    // Test already normalized tags
    result = normalize_bar_tag("MMIO32=0x3000");
    g_assert_cmpstr(result, ==, "MMIO32=0x3000");
    free(result);

    result = normalize_bar_tag("MSI-X32=0x4000");
    g_assert_cmpstr(result, ==, "MSI-X32=0x4000");
    free(result);

    result = normalize_bar_tag("MMIO64=0x5000");
    g_assert_cmpstr(result, ==, "MMIO64=0x5000");
    free(result);

    result = normalize_bar_tag("MSI-X64=0x6000");
    g_assert_cmpstr(result, ==, "MSI-X64=0x6000");
    free(result);

    // Test unknown tag
    result = normalize_bar_tag("UNKNOWN=0x7000");
    g_assert_cmpstr(result, ==, "UNKNOWN=0x7000");
    free(result);

    // Test with empty string
    result = normalize_bar_tag("");
    g_assert_cmpstr(result, ==, "");
    free(result);

    // Test gibberish
    result = normalize_bar_tag("sdfds8f7ds8f!aASDfj");
    g_assert_cmpstr(result, ==, "sdfds8f7ds8f!aASDfj");
    free(result);

    // Test with address missing
    result = normalize_bar_tag("MMIO=");
    g_assert_cmpstr(result, ==, "MMIO32=");
    free(result);

    result = normalize_bar_tag("MSI-X=");
    g_assert_cmpstr(result, ==, "MSI-X32=");
    free(result);

    result = normalize_bar_tag("MMIO32=");
    g_assert_cmpstr(result, ==, "MMIO32=");
    free(result);

    result = normalize_bar_tag("MSI-X32=");
    g_assert_cmpstr(result, ==, "MSI-X32=");
    free(result);
}

void test_round_up_power_of_two(void) {
    // Test with 0 (edge case, should return 1)
    g_assert_cmpuint(round_up_power_of_two(0), ==, 1);

    // Test with powers of two
    g_assert_cmpuint(round_up_power_of_two(1), ==, 1);
    g_assert_cmpuint(round_up_power_of_two(2), ==, 2);
    g_assert_cmpuint(round_up_power_of_two(4), ==, 4);
    g_assert_cmpuint(round_up_power_of_two(8), ==, 8);
    g_assert_cmpuint(round_up_power_of_two(16), ==, 16);
    g_assert_cmpuint(round_up_power_of_two(32), ==, 32);
    g_assert_cmpuint(round_up_power_of_two(64), ==, 64);
    g_assert_cmpuint(round_up_power_of_two(128), ==, 128);
    g_assert_cmpuint(round_up_power_of_two(256), ==, 256);
    g_assert_cmpuint(round_up_power_of_two(512), ==, 512);
    g_assert_cmpuint(round_up_power_of_two(1024), ==, 1024);
    g_assert_cmpuint(round_up_power_of_two(4096), ==, 4096);
    g_assert_cmpuint(round_up_power_of_two(65536), ==, 65536);

    // Test with non-powers of two
    g_assert_cmpuint(round_up_power_of_two(3), ==, 4);
    g_assert_cmpuint(round_up_power_of_two(5), ==, 8);
    g_assert_cmpuint(round_up_power_of_two(6), ==, 8);
    g_assert_cmpuint(round_up_power_of_two(7), ==, 8);
    g_assert_cmpuint(round_up_power_of_two(9), ==, 16);
    g_assert_cmpuint(round_up_power_of_two(10), ==, 16);
    g_assert_cmpuint(round_up_power_of_two(15), ==, 16);
    g_assert_cmpuint(round_up_power_of_two(17), ==, 32);
    g_assert_cmpuint(round_up_power_of_two(42), ==, 64);
    g_assert_cmpuint(round_up_power_of_two(100), ==, 128);
    g_assert_cmpuint(round_up_power_of_two(1000), ==, 1024);
    g_assert_cmpuint(round_up_power_of_two(4095), ==, 4096);
    g_assert_cmpuint(round_up_power_of_two(32769), ==, 65536);
}