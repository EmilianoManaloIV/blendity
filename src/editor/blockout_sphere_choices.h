// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace bl {
struct BlockoutSphereChoice {
  const char *label, *kind, *tip;
};
inline constexpr BlockoutSphereChoice kDomedCeiling{
    "Domed Ceiling", "Dome", "Open underneath. Adjust Sphere Height and Cut Angle to fit the room below."};
inline constexpr BlockoutSphereChoice kObservatory{
    "Observatory", "Observatory", "A hollow dome with a floor. Adjust Pole Opening for the aperture."};
inline constexpr BlockoutSphereChoice kBlockoutSphereChoices[] = {
    {"Add Sphere", "Sphere", "Solid sphere. Adjust its radius, height, segments and rings."},
    {"Subtract Sphere", "Subtract Sphere", "Cut a sphere out of the current Blockout."},
    {"Room (Sphere)", "Room Sphere", "Hollow sphere with adjustable wall thickness."},
    {"Hemisphere", "Hemisphere", "Solid half sphere. Adjust the cut or turn it upside down."},
    {"Room (Hemisphere)", "Room Hemisphere", "Hollow hemisphere with a flat floor. Open Rim removes the floor."},
    kDomedCeiling, kObservatory};
}  // namespace bl
