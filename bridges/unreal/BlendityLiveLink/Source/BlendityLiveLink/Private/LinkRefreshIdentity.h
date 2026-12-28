// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>

namespace BlendityStaticAssets
{
// Reconnect changes the peer and session. Retain the validated project/branch/scene
// binding across that boundary. An empty pair means a legacy connection only.
struct FRefreshIdentity
{
	std::string Scene, Family, Compound, Positions;
	std::int64_t Owner = 0;
	std::uint64_t Revision = 0;
	std::string Pair{};

	bool SameSource(const std::string& CurrentScene, const std::string& CurrentPair) const
	{
		return Scene == CurrentScene && Pair == CurrentPair;
	}

	bool Accepts(const FRefreshIdentity& Next) const
	{
		return Scene.size() == 32 && Scene.find_first_not_of("0123456789abcdef") == std::string::npos &&
			SameSource(Next.Scene, Next.Pair) && Owner > 0 && Owner == Next.Owner && !Family.empty() &&
			Family == Next.Family && Compound.empty() == Next.Compound.empty() &&
			!Positions.empty() && !Next.Positions.empty() && Positions != Next.Positions &&
			(Compound.empty() || Compound != Next.Compound) && Revision > 0 && Next.Revision > Revision;
	}
};
}
