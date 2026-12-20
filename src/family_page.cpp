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

Lay lay(int32_t rows, int32_t heads, int32_t headsAbove, int32_t at, float room) {
    const auto titles = [](int32_t n) { return n > 0 ? n * kTitle + (n - 1) * kGap : 0.0f; };
    Lay l{kHighest, 0, 0};
    if (rows <= 0) return l;
    l.pitch = (room - titles(heads)) / rows;
    l.pitch = l.pitch > kHighest ? kHighest : l.pitch < kLowest ? kLowest : l.pitch;
    l.high = titles(heads) + rows * l.pitch;
    const float most = l.high - room;
    if (most <= 0.5f) return l;
    l.up = titles(headsAbove) + (at + 0.5f) * l.pitch - room / 2;  // the focus in the middle
    l.up = l.up < 0 ? 0 : l.up > most ? most : l.up;
    return l;
}

}  // namespace family
