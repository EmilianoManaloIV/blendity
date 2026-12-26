// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkRefreshIdentity.h"
#include <cassert>
#include <limits>

int main()
{
    using BlendityStaticAssets::FRefreshIdentity;
    const FRefreshIdentity saved{"0123456789abcdef0123456789abcdef", "v1/hub/asset/wall", "13908540345111435887", "vertices1", 10, 1};
    auto moved = saved;
    moved.Compound = "7881721945798892143";
    moved.Revision = 3;
    assert(!saved.Accepts(moved)); // new compound reached the old mesh
    moved.Positions = "vertices3";
    assert(saved.Accepts(moved));
    assert(!moved.Accepts(saved));
    assert(!saved.Accepts(saved));
    auto bad = moved;
    bad.Compound = saved.Compound;
    assert(!saved.Accepts(bad));
    bad.Compound.clear();
    assert(!saved.Accepts(bad));
    bad = moved;
    bad.Scene[0] = 'f';
    assert(!saved.Accepts(bad));
    bad = moved;
    bad.Owner++;
    assert(!saved.Accepts(bad));
    bad = moved;
    bad.Family += "2";
    assert(!saved.Accepts(bad));
    bad = moved;
    bad.Revision = 1;
    assert(!saved.Accepts(bad));
    bad.Revision = 0;
    assert(!saved.Accepts(bad));
    bad.Revision = std::numeric_limits<std::uint64_t>::max();
    assert(saved.Accepts(bad));
    auto simple = saved;
    simple.Compound.clear();
    auto next = simple;
    next.Revision = 2;
    next.Positions = "vertices2";
    assert(simple.Accepts(next));
    for (const auto* token : {"", "live_1", "0123456789abcdef0123456789abcdeF"})
    {
        simple.Scene = next.Scene = token;
        assert(!simple.Accepts(next));
    }
}
