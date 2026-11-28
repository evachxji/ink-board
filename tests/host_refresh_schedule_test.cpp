#include <cassert>
#include <cstdint>
#include <cstdio>
#include "refresh_schedule.h"

int main() {
    assert(refresh_due(0, 1, 1000));
    assert(!refresh_due(1000, 1999, 1000));
    assert(refresh_due(1000, 2000, 1000));
    assert(refresh_due(100, 50, 1000));  // Monotonic counter restart/overflow is safe.
    assert(kSntpIntervalUs == 30LL * 60 * 1000000);
    assert(kLocationIntervalUs == 24LL * 60 * 60 * 1000000);

    assert(!parallel_fetch_available(kParallelFetchMinFreeBytes - 1, true));
    assert(parallel_fetch_available(kParallelFetchMinFreeBytes, true));
    assert(parallel_fetch_available(kParallelFetchMinFreeBytes * 2, true));
    assert(!parallel_fetch_available(kParallelFetchMinFreeBytes * 2, false));

    KeyDebounce key;
    assert(!key.update(true, 100));
    assert(!key.update(true, 139));
    assert(key.update(true, 140));
    assert(!key.update(true, 200));
    assert(!key.update(false, 210));
    assert(!key.update(false, 250));
    assert(!key.update(true, 260));
    assert(!key.update(false, 270));  // Bounce before 40 ms: no press event.
    assert(!key.update(true, 300));
    assert(key.update(true, 340));

    std::puts("refresh_schedule tests passed");
    return 0;
}
