// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace bl {
class Scene;
class GameObject;

namespace blockout_pair {
struct Pair {
  GameObject *source = nullptr;
  GameObject *mesh = nullptr;
};

Pair resolve(const Scene &scene, const GameObject &member);
bool complete_surface(const GameObject &source);
// Call after the editor has settled pending builds. Never replace an existing partner.
GameObject *convert(Scene &scene, GameObject &source);
bool show(const Scene &scene, GameObject &member, bool show_source);
// Read geometry from member, placement identity from the returned object. Null skips this member.
const GameObject *export_owner(const Scene &scene, const GameObject &member);
}  // namespace blockout_pair
}  // namespace bl
