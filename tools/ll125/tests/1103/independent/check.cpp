// SPDX-License-Identifier: GPL-2.0-or-later
#define BLENDITY_BAKE_CPU_TEST
#include "../../../../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkBake.cpp"
#include <cassert>
#include <cstdio>
using namespace BlendityBake;
int main()
{
    for (unsigned i = 0; i < 128; ++i) {
        Stage s{bool(i&1),bool(i&2),bool(i&4),bool(i&8),bool(i&16),bool(i&32),bool(i&64)};
        assert((Reject(s) == nullptr) == (i == 89));
    }
    Bytes p(72), b(56);
    memcpy(p.data(),"BAP1",4);
    memcpy(b.data(),"BAB1",4);
    p[4]=1; p[8]=2; p[51]=64; p[66]=128; p[67]=63;
    b[12]=11; b[20]=12; b[28]=13; b[39]=65; b[38]=128;
    b[42]=b[46]=128; b[43]=b[47]=63;
    auto sign = [&]{
        uint64_t h=14695981039346656037ULL;
        for(auto c:p) h=(h^c)*1099511628211ULL;
        memcpy(b.data()+4,&h,8);
        return h;
    };
    assert(sign()==0x0f75d26558ca5ea1ULL);
    Preview out;
    auto run = [&](bool cancelled=false){return Inspect(p,b,{11,12,13},out,std::atomic<bool>{cancelled});};
    assert(!run() && !out.Direct && out.Bitmap.size()==62);
    assert(out.Bitmap[22]==2 && out.Bitmap[56]==213 && out.Bitmap[59]==188);
    p[12]=4; assert(run()); sign(); assert(!run() && out.Direct);
    auto good=out.Bitmap;
    assert(run(true));
    for (int i : {0,4,12,20,28,51,55}) {
        b[i]^=1;
        if(i==51 || i==55) b[i]=63;
        assert(run());
        b[i]=(i==51 || i==55)?0:b[i]^1;
    }
    p[12]=1; sign(); assert(run());
    p[12]=4; p[51]=255; p[50]=192; sign(); assert(run());
    p[50]=0; p[51]=64; sign();
    assert(!run());
    unsigned failures=0;
    for (int i : {36,40,44,48,52}) for(uint32_t v : {0x7f800000u,0x7fc00000u}) {
        auto copy=b; memcpy(b.data()+i,&v,4);
        if(!run()) {printf("accepted malformed float offset %d %x\n",i,v); failures++;}
        b=copy;
    }
    assert(out.Direct && out.Bitmap==good);
    printf("invalid acceptances %u\n",failures);
    return failures>0;
}
