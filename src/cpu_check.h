/* The guest code (eboot.bin, libc.prx) is compiled for the PS4's Jaguar CPU and runs on the host
 * CPU as it is. A host without one of Jaguar's instruction sets stops with an illegal
 * instruction somewhere inside the game (#33, #66); this check names the missing sets at start. */
#ifndef PS4RT_CPU_CHECK_H
#define PS4RT_CPU_CHECK_H
#include <stddef.h>
#include <stdint.h>

/* CPUID words: leaf 1 ECX, leaf 7 subleaf 0 EBX, leaf 0x80000001 ECX. */
typedef struct {
    uint32_t leaf1_ecx, leaf7_ebx, ext1_ecx;
    uint32_t xcr0_low; /* 0 if OSXSAVE is unavailable. */
} CpuFeatureWords;

CpuFeatureWords cpu_feature_words(void);
enum { CPU_SET_MOVBE = 1u << 0, CPU_SET_BMI1 = 1u << 1, CPU_SET_LZCNT = 1u << 2, CPU_SET_F16C = 1u << 3 };
/* Fatal sets the host lacks (SSE4.2, POPCNT, usable AVX), comma separated in out; returns how many. */
int cpu_missing_fatal(CpuFeatureWords words, char *out, size_t size);
/* Rewritable sets the host lacks (MOVBE, F16C, BMI1, LZCNT): CPU_SET_* mask; names in out. */
unsigned cpu_missing_rewritable(CpuFeatureWords words, char *out, size_t size);

/* Select the explicit table, or <boot_path>.isa only when rewriting is enabled
 * and the CPU lacks a guest ISA set. NULL keeps the standard launch untouched. */
const char *cpu_rewrite_path(unsigned missing, unsigned enabled, const char *explicit_path,
                             const char *boot_path, char *out, size_t out_size);

#endif
