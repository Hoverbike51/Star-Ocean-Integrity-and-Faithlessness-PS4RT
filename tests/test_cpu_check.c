#include "cpu_check.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const uint32_t sse42 = 1u << 20, popcnt = 1u << 23;
    const uint32_t xsave = 1u << 26, osxsave = 1u << 27, avx = 1u << 28;
    char missing[96];
    const CpuFeatureWords avx1 = {
        .leaf1_ecx = sse42 | popcnt | xsave | osxsave | avx,
        .leaf7_ebx = 0, /* No AVX2, no BMI1. */
        .ext1_ecx = 0,
        .xcr0_low = 6,
    };
    assert(!cpu_missing_fatal(avx1, missing, sizeof missing));
    assert(!*missing);
    assert(cpu_missing_rewritable(avx1, missing, sizeof missing) ==
           (CPU_SET_MOVBE | CPU_SET_F16C | CPU_SET_BMI1 | CPU_SET_LZCNT));
    assert(!strcmp(missing, "MOVBE, F16C, BMI1, LZCNT"));

    /* A CPUID AVX bit isn't enough: test independent missing prerequisites. */
    const uint32_t prerequisites[] = {avx, xsave, osxsave};
    for (size_t i = 0; i < sizeof prerequisites / sizeof *prerequisites; ++i) {
        CpuFeatureWords absent = avx1;
        absent.leaf1_ecx &= ~prerequisites[i];
        assert(cpu_missing_fatal(absent, missing, sizeof missing) == 1);
        assert(!strcmp(missing, "AVX"));
    }
    const uint32_t unusable_xcr0[] = {0, 1, 2, 4};
    for (size_t i = 0; i < sizeof unusable_xcr0 / sizeof *unusable_xcr0; ++i) {
        CpuFeatureWords absent = avx1;
        absent.xcr0_low = unusable_xcr0[i];
        assert(cpu_missing_fatal(absent, missing, sizeof missing) == 1);
        assert(!strcmp(missing, "AVX"));
    }
    assert(cpu_missing_fatal((CpuFeatureWords){0}, missing, sizeof missing) == 3);
    assert(!strcmp(missing, "SSE4.2, POPCNT, AVX"));
    char short_output[2] = {0, '!'};
    assert(cpu_missing_fatal((CpuFeatureWords){0}, short_output, sizeof short_output) == 3);
    assert(!strcmp(short_output, "S"));
    assert(cpu_missing_fatal((CpuFeatureWords){0}, NULL, 0) == 3);

    char table[96];
    const unsigned legacy = cpu_missing_rewritable(avx1, NULL, 0);
    const char boot[] = "G:/Test build/boot-linked.bin";
    const char sidecar[] = "G:/Test build/boot-linked.bin.isa";
    const char custom[] = "other.isa";
    assert(!cpu_rewrite_path(0, 0, NULL, boot, table, sizeof table));
    assert(!cpu_rewrite_path(0, ~0u, NULL, boot, table, sizeof table));
    assert(!cpu_rewrite_path(legacy, 0, custom, boot, table, sizeof table));
    assert(cpu_rewrite_path(legacy, legacy, custom, boot, NULL, 0) == custom);
    assert(cpu_rewrite_path(legacy, legacy, NULL, boot, table, sizeof sidecar) == table);
    assert(!strcmp(table, sidecar));
    assert(!cpu_rewrite_path(legacy, legacy, NULL, boot, table, sizeof sidecar - 1));
    assert(!cpu_rewrite_path(legacy, legacy, NULL, "", table, sizeof table));

    const CpuFeatureWords host = cpu_feature_words();
    const int host_missing = cpu_missing_fatal(host, missing, sizeof missing);
    printf("Live preflight: %s\n", host_missing ? missing : "required instruction sets available");
    puts("PASS: synthetic AVX/OS-state/rewritable-feature coverage");
    return 0;
}
