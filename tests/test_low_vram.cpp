#include "ps4rt_low_vram.h"
#include <cassert>
#include <initializer_list>
int main() {
    using namespace So5LowVram;
    static_assert(!Recommend(0) && !Recommend(4 * GiB, true));
    static_assert(Recommend(4 * GiB) && Recommend(8 * GiB - 1));
    static_assert(!Recommend(8 * GiB) && !Recommend(16 * GiB));
    static_assert(NativeHeight(2160, false) == 2160 && NativeHeight(2160, true) == 1080);
    static_assert(NativeHeight(720, true) == 720);
    static_assert(NativeHeight(0, true) == 1080 && NativeHeight(0, false) == 0);
    for (auto budget : {2 * GiB, 4 * GiB, 8 * GiB, 16 * GiB}) {
        const auto a = CacheThresholds(budget, false), b = CacheThresholds(budget, true);
        assert(b.trigger < b.pressure && b.pressure < b.critical);
        assert(b.trigger < a.trigger && b.pressure < a.pressure && b.critical < a.critical);
    }
}
