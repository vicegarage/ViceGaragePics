#include "family.h"

namespace family {

Page::Does Page::key(Key k, const Row* rows, int32_t count) {
    if (at >= count) {  // the row is gone
        at = 0, asking = false;
        if (k != kBack) return nothing;
    }
    if (asking) {
        if (k == kLeft || k == kRight) yes = !yes;
        if (k != kSelect && k != kBack) return nothing;
        asking = false;
        return k == kSelect && yes ? press : nothing;
    }
    if (k == kBack) return close;
    if (!count) return nothing;
    if (k == kUp) at = (at + count - 1) % count;
    if (k == kDown) at = (at + 1) % count;
    if ((k == kLeft || k == kRight) && rows[at].does & kCanChange) return press;
    if (k != kSelect || !(rows[at].does & kCanSelect)) return nothing;
    if (!rows[at].ask[0]) return press;
    asking = true, yes = false;
    return nothing;
}

}  // namespace family
