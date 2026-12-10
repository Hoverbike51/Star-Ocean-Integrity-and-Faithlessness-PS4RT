#include "cpu_check.h"
#include <cpuid.h>
#include <stdio.h>
#include <string.h>

enum { CPU_XSAVE = 1u << 26, CPU_OSXSAVE = 1u << 27, CPU_AVX = 1u << 28 };
enum { XCR0_AVX_STATE = (1u << 1) | (1u << 2) }; /* XMM plus YMM state. */

CpuFeatureWords cpu_feature_words(void) {
    CpuFeatureWords words = {0};
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (__get_cpuid(1, &a, &b, &c, &d)) words.leaf1_ecx = c;
    if ((words.leaf1_ecx & (CPU_XSAVE | CPU_OSXSAVE)) == (CPU_XSAVE | CPU_OSXSAVE)) {
        /* XGETBV is legal only when the OS enabled XSAVE. This adds no AVX
         * compiler requirement to the host preflight itself. */
        __asm__ volatile ("xgetbv" : "=a"(words.xcr0_low), "=d"(d) : "c"(0));
    }
    if (__get_cpuid_count(7, 0, &a, &b, &c, &d)) words.leaf7_ebx = b;
    if (__get_cpuid(0x80000001, &a, &b, &c, &d)) words.ext1_ecx = c;
    (void)a; (void)d;
    return words;
}

/* Jaguar's sets beyond the x86-64 baseline that Intel CPUs also have (SSE4A is left out: the
 * game runs on Intel). Each one arrived on Intel with Haswell at the latest. A missing fatal set
 * stops the game; the rewritable ones, which Sandy and Ivy Bridge lack, can be emulated. */
enum { LEAF1, LEAF7, EXT1 };
typedef struct { const char *name; int word; uint32_t bit; unsigned set; } CpuSet;
static const CpuSet fatal_sets[] = {
    {"SSE4.2", LEAF1, 1u << 20, 0}, {"POPCNT", LEAF1, 1u << 23, 0}, {"AVX", LEAF1, CPU_AVX, 0},
};
static const CpuSet rewritable_sets[] = {
    {"MOVBE", LEAF1, 1u << 22, CPU_SET_MOVBE}, {"F16C", LEAF1, 1u << 29, CPU_SET_F16C},
    {"BMI1", LEAF7, 1u << 3, CPU_SET_BMI1},    {"LZCNT", EXT1, 1u << 5, CPU_SET_LZCNT},
};

/* Names the missing sets, comma separated in out; returns how many, and their CPU_SET_* bits in *mask. */
static int missing_sets(CpuFeatureWords words, const CpuSet *sets, size_t count, char *out, size_t size,
                        unsigned *mask) {
    const uint32_t values[] = {words.leaf1_ecx, words.leaf7_ebx, words.ext1_ecx};
    int missing = 0;
    size_t used = 0;
    *mask = 0;
    if (size) out[0] = 0;
    for (size_t i = 0; i < count; ++i) {
        if (values[sets[i].word] & sets[i].bit) continue;
        if (used < size) {
            const int n = snprintf(out + used, size - used, "%s%s", missing ? ", " : "", sets[i].name);
            used = n < 0 ? size : used + (size_t)n;
            if (used >= size) used = size - 1;
        }
        *mask |= sets[i].set;
        ++missing;
    }
    return missing;
}

int cpu_missing_fatal(CpuFeatureWords words, char *out, size_t size) {
    /* The CPUID hardware AVX flag alone does not mean AVX can execute. */
    if ((words.leaf1_ecx & (CPU_XSAVE | CPU_OSXSAVE)) != (CPU_XSAVE | CPU_OSXSAVE) ||
        (words.xcr0_low & XCR0_AVX_STATE) != XCR0_AVX_STATE)
        words.leaf1_ecx &= ~CPU_AVX;
    unsigned mask;
    return missing_sets(words, fatal_sets, sizeof fatal_sets / sizeof *fatal_sets, out, size, &mask);
}

unsigned cpu_missing_rewritable(CpuFeatureWords words, char *out, size_t size) {
    unsigned mask;
    missing_sets(words, rewritable_sets, sizeof rewritable_sets / sizeof *rewritable_sets, out, size, &mask);
    return mask;
}

const char *cpu_rewrite_path(unsigned missing, unsigned enabled, const char *explicit_path,
                             const char *boot_path, char *out, size_t out_size) {
    if (!enabled) return NULL;
    if (explicit_path) return explicit_path;
    if (!missing || !boot_path || !*boot_path || !out) return NULL;
    static const char suffix[] = ".isa";
    const size_t n = strlen(boot_path);
    if (out_size < sizeof suffix || n > out_size - sizeof suffix) return NULL;
    memcpy(out, boot_path, n);
    memcpy(out + n, suffix, sizeof suffix);
    return out;
}
