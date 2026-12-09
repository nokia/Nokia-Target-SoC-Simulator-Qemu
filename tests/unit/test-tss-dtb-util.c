/**
 * @file test-tss-dtb-util.c
 * @brief Unit tests of utility functions for parsing and formatting
 *        DTB properties in QEMU.
 *
 * @author Oskari Heinonen, Nokia 2025
 */

#include "qemu/osdep.h"
#include "tss-dtb-util.h"


void test_strip_str(void);
void test_tss_dtb_parse_str_props(void);
void test_tss_dtb_parse_int_props(void);

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/tss-dtb-util/strip_str", test_strip_str);
    g_test_add_func("/tss-dtb-util/tss_dtb_parse_str_props", test_tss_dtb_parse_str_props);
    g_test_add_func("/tss-dtb-util/tss_dtb_parse_int_props", test_tss_dtb_parse_int_props);
    return g_test_run();
}

void test_strip_str(void) {
    char *result;

    // Test: basic whitespace stripping
    result = strip_str("  hello  world  ");
    g_assert_cmpstr(result, ==, "helloworld");
    g_free(result);

    // Test: empty string
    result = strip_str("");
    g_assert_cmpstr(result, ==, "");
    g_free(result);

    // Test: string with only whitespace
    result = strip_str("   \t\n   ");
    g_assert_cmpstr(result, ==, "");
    g_free(result);

    // Test: string with mixed whitespace
    result = strip_str("hello\tworld\ntest");
    g_assert_cmpstr(result, ==, "helloworldtest");
    g_free(result);

    // Test: string with no whitespace
    result = strip_str("hello");
    g_assert_cmpstr(result, ==, "hello");
    g_free(result);
}

void test_tss_dtb_parse_str_props(void) {
    uint32_t num_props;
    DtbStrProp* props = NULL;

    // Test: Basic property parsing
    num_props = tss_dtb_parse_str_props("prop1=value1:value2;prop2=value3", &props);
    g_assert_cmpuint(num_props, ==, 2);
    g_assert_cmpstr(props[0].name, ==, "prop1");
    g_assert_cmpuint(props[0].num, ==, 2);
    g_assert_cmpstr(props[0].values[0], ==, "value1");
    g_assert_cmpstr(props[0].values[1], ==, "value2");
    g_assert_cmpstr(props[1].name, ==, "prop2");
    g_assert_cmpuint(props[1].num, ==, 1);
    g_assert_cmpstr(props[1].values[0], ==, "value3");

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_strfreev(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Properties with whitespace
    num_props = tss_dtb_parse_str_props("  prop1 = value1 : value2 ; prop2 = value3  ", &props);
    g_assert_cmpuint(num_props, ==, 2);
    g_assert_cmpstr(props[0].name, ==, "prop1");
    g_assert_cmpuint(props[0].num, ==, 2);
    g_assert_cmpstr(props[0].values[0], ==, "value1");
    g_assert_cmpstr(props[0].values[1], ==, "value2");
    g_assert_cmpstr(props[1].name, ==, "prop2");
    g_assert_cmpuint(props[1].num, ==, 1);
    g_assert_cmpstr(props[1].values[0], ==, "value3");

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_strfreev(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Property without value
    num_props = tss_dtb_parse_str_props("dma-coherent;prop1=value1", &props);
    g_assert_cmpuint(num_props, ==, 2);
    g_assert_cmpstr(props[0].name, ==, "dma-coherent");
    g_assert_cmpuint(props[0].num, ==, 0);
    g_assert_null(props[0].values);
    g_assert_cmpstr(props[1].name, ==, "prop1");
    g_assert_cmpuint(props[1].num, ==, 1);
    g_assert_cmpstr(props[1].values[0], ==, "value1");

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_strfreev(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Empty string
    num_props = tss_dtb_parse_str_props("", &props);
    g_assert_cmpuint(num_props, ==, 0);
    g_assert_null(props);

    // Test: NULL string
    num_props = tss_dtb_parse_str_props(NULL, &props);
    g_assert_cmpuint(num_props, ==, 0);
    g_assert_null(props);
}

void test_tss_dtb_parse_int_props(void) {
    uint32_t num_props;
    DtbIntProp* props;

    // Test: Basic integer property parsing
    num_props = tss_dtb_parse_int_props("prop1=42:99;prop2=0xFF", &props);
    g_assert_cmpuint(num_props, ==, 2);
    g_assert_cmpstr(props[0].name, ==, "prop1");
    g_assert_cmpuint(props[0].num, ==, 2);
    g_assert_cmpuint(props[0].values[0], ==, 42);
    g_assert_cmpuint(props[0].values[1], ==, 99);
    g_assert_cmpstr(props[1].name, ==, "prop2");
    g_assert_cmpuint(props[1].num, ==, 1);
    g_assert_cmpuint(props[1].values[0], ==, 0xFF);

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_free(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Different number formats
    num_props = tss_dtb_parse_int_props("hex=0x1234:0xABCD;dec=1234:5678;oct=0777", &props);
    g_assert_cmpuint(num_props, ==, 3);
    g_assert_cmpstr(props[0].name, ==, "hex");
    g_assert_cmpuint(props[0].num, ==, 2);
    g_assert_cmpuint(props[0].values[0], ==, 0x1234);
    g_assert_cmpuint(props[0].values[1], ==, 0xABCD);
    g_assert_cmpstr(props[1].name, ==, "dec");
    g_assert_cmpuint(props[1].num, ==, 2);
    g_assert_cmpuint(props[1].values[0], ==, 1234);
    g_assert_cmpuint(props[1].values[1], ==, 5678);
    g_assert_cmpstr(props[2].name, ==, "oct");
    g_assert_cmpuint(props[2].num, ==, 1);
    g_assert_cmpuint(props[2].values[0], ==, 0777);

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_free(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Property without value
    num_props = tss_dtb_parse_int_props("flag;prop=123", &props);
    g_assert_cmpuint(num_props, ==, 2);
    g_assert_cmpstr(props[0].name, ==, "flag");
    g_assert_cmpuint(props[0].num, ==, 0);
    g_assert_null(props[0].values);
    g_assert_cmpstr(props[1].name, ==, "prop");
    g_assert_cmpuint(props[1].num, ==, 1);
    g_assert_cmpuint(props[1].values[0], ==, 123);

    // Free memory
    for (uint32_t i = 0; i < num_props; i++) {
        g_free(props[i].name);
        g_free(props[i].values);
    }
    g_free(props);
    props = NULL;

    // Test: Empty string
    num_props = tss_dtb_parse_int_props("", &props);
    g_assert_cmpuint(num_props, ==, 0);
    g_assert_null(props);

    // Test: NULL string
    num_props = tss_dtb_parse_int_props(NULL, &props);
    g_assert_cmpuint(num_props, ==, 0);
    g_assert_null(props);
}
