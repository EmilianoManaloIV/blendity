// SPDX-License-Identifier: GPL-2.0-or-later
#define BLENDITY_BAKE_CPU_TEST
#include "../../../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkBake.cpp"
#include <cassert>
#include <fstream>
#include <iterator>

using namespace BlendityBake;

static Bytes Load(const char* Path)
{
	std::ifstream Input(Path, std::ios::binary);
	return Bytes(std::istreambuf_iterator<char>(Input), {});
}

int main()
{
	Stage Room{true, false, false, true, true, false, true};
	assert(!Reject(Room));
	for (auto Flag : {&Stage::Saved, &Stage::Partition, &Stage::Lumen, &Stage::StaticLighting,
	                  &Stage::Mesh, &Stage::InvalidMesh, &Stage::Light})
	{
		Stage Test = Room;
		Test.*Flag = !(Room.*Flag);
		assert(Reject(Test));
	}
	const Expected Current{11, 12, 13};
	auto Page = Load("Room.bap"), Binding = Load("Room.bab");
	Preview Result;
	std::atomic<bool> Stop{false};
	assert(!Inspect(Page, Binding, Current, Result, Stop));
	assert(!Result.Direct && Result.Bitmap.size() == 62);
	assert(Result.Bitmap[56] == 213 && Result.Bitmap[59] == 188);
	const Bytes Saved = Result.Bitmap;
	Stop = true;
	assert(Inspect(Page, Binding, Current, Result, Stop));
	Stop = false;
	assert(Inspect(Page, Binding, {11, 12, 14}, Result, Stop));
	for (const char* Stem : {"Mask", "Negative", "Infinite", "Oversized"})
	{
		const std::string Name(Stem);
		assert(Inspect(Load((Name + ".bap").c_str()), Load((Name + ".bab").c_str()), Current, Result, Stop));
	}
	Binding[4] ^= 1;
	assert(Inspect(Page, Binding, Current, Result, Stop));
	assert(Result.Bitmap == Saved);
	assert(!Inspect(Load("Room.bap"), Load("Room.bab"), Current, Result, Stop));
	assert(Result.Bitmap == Saved);
	assert(!Inspect(Load("Direct.bap"), Load("Direct.bab"), Current, Result, Stop));
	assert(Result.Direct);
}
