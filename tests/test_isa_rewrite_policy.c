#include "isa_rewrite.h"
#include <assert.h>
#include <string.h>

int main(void) {
    unsigned char image[64] = {0}, stubs[2 * ISA_STUB_BYTES] = {0};
    uint64_t hits[2] = {0};
    IsaSite sites[2] = {
        {.offset = 0, .kind = ISA_LZCNT, .length = 4, .mode = ISA_MODE_INT3,
         .original = {0xf3, 0x0f, 0xbd, 0xc1}},
        {.offset = 16, .kind = ISA_VCVTPH2PS, .length = 5, .mode = ISA_MODE_JMP,
         .original = {0xc4, 0xe2, 0x79, 0x13, 0xc1}},
    };
    IsaTable table = {.sites = sites, .hits = hits, .count = 2, .image_size = sizeof image};
    memcpy(image, sites[0].original, sites[0].length);
    memcpy(image + 16, sites[1].original, sites[1].length);
    unsigned char before[sizeof image];
    memcpy(before, image, sizeof image);
    IsaReport result = isa_rewrite_apply(&table, image, stubs, CPU_SET_LZCNT | CPU_SET_F16C);
    assert(result.unsupported_needed == 1 && result.rewritten == 0);
    assert(!memcmp(image, before, sizeof image));
    result = isa_rewrite_apply(&table, image, stubs, CPU_SET_LZCNT);
    assert(result.unsupported_needed == 0 && result.rewritten == 1 && result.int3 == 1);
    assert(image[0] == 0xcc && !memcmp(image + 16, before + 16, sizeof image - 16));
    // The test never executes the guest instruction or trap.
    image[0] = 0x90;
    result = isa_rewrite_apply(&table, image, stubs, CPU_SET_LZCNT);
    assert(result.rewritten == 0 && result.skipped == 1 && result.skipped_sets == CPU_SET_LZCNT);
    assert(image[0] == 0x90);
    return 0;
}
