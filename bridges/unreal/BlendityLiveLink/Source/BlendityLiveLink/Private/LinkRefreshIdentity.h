// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>

namespace BlendityStaticAssets
{
// A connection identifier changes at reconnect. Only the persistent project scene
// token, actor's receiver ID and exact staged asset family survive that boundary.
struct FRefreshIdentity
{
	std::string Scene, Family, Compound, Positions;
	std::int64_t Owner = 0;
	std::uint64_t Revision = 0;

	bool Accepts(const FRefreshIdentity& Next) const
	{
		return Scene.size() == 32 && Scene.find_first_not_of("0123456789abcdef") == std::string::npos &&
			Next.Scene == Scene && Owner > 0 && Owner == Next.Owner && !Family.empty() &&
			Family == Next.Family && Compound.empty() == Next.Compound.empty() &&
			!Positions.empty() && !Next.Positions.empty() && Positions != Next.Positions &&
			(Compound.empty() || Compound != Next.Compound) && Revision > 0 && Next.Revision > Revision;
	}
};
}
