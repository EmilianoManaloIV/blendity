// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace BlendityLighting
{
using XYZ = std::array<double, 3>;

struct BoxPlacement
{
	XYZ Center;
	XYZ HalfExtent;
	XYZ EyeOffset;
	double Transition;
};

inline BoxPlacement PlaceBox(const XYZ& Center, const XYZ& Size, const XYZ& Eye, double Blend)
{
	BoxPlacement Box{};
	for (std::size_t Axis = 0; Axis < Center.size(); ++Axis)
	{
		const std::size_t Source = (Axis + 2) % Center.size();
		Box.Center[Axis] = Center[Source] * 100;
		Box.HalfExtent[Axis] = Size[Source] * 50;
		Box.EyeOffset[Axis] = Eye[Source] * 100 - Box.Center[Axis];
	}
	Box.Transition = std::min(Blend * 100, *std::min_element(Box.HalfExtent.begin(), Box.HalfExtent.end()));
	return Box;
}
}
