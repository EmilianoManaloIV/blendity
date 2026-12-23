// SPDX-License-Identifier: GPL-2.0-or-later
// Colliders for worlds (round 362, task 0339): an object's physics shape chosen apart from its mesh - Unity's Box,
// Sphere, Capsule and Mesh Colliders (Convex the hull) - used by Jolt in Play, drawn as a wire in the Scene view, and
// written into exports the way each engine reads them (a `_Collider` mesh for Unity's bridge, UCX_ for Unreal, -colonly
// for Godot), so a VRChat world's walls and floors come out with their collision.
#pragma once

#include "../core/math.h"

#include <memory>
#include <vector>
#include <cstdint>
#include <limits>
#include <string>

namespace bl {

struct Mesh;
struct ColliderComponent;

enum class ColliderShape { Box = 0, Sphere = 1, Capsule = 2, Convex = 3, Mesh = 4 };

// ADR 0196. Owner = g.id. Part ID is local to this owner. Full dimensions, Y capsule, local transform.
class GameObject;
struct ColliderPart {
  uint64_t id = 0;
  int shape = 0;
  Vec3 center, size;
  Quat rotation;
  float radius = 0, height = 0;
  bool manual = false;
};
constexpr int kCompoundLimit = std::numeric_limits<int>::max();  // Automatic, never an allocation size.
struct ColliderFit {
  uint64_t owner = 0, source = 0, mesh_uid = 0, mesh_version = 0;
  std::string previous;
  std::vector<ColliderPart> parts;
  int limit = 32;
  float padding = 0;
  bool sampled = false;
};
// Export may use a different mesh when modifiers are disabled. Only emit a matching fit.
bool compound_parts(const GameObject &g, std::vector<ColliderPart> &out, const Mesh *export_mesh = nullptr);
bool collider_source_current(const GameObject &g);
bool preview_compound(const GameObject &g, int limit, float padding, ColliderFit &preview, std::string &error);
bool apply_compound(GameObject &g, const ColliderFit &preview, std::string &error);
bool collider_contains(const ColliderPart &p, Vec3 local);
bool collider_world_part(const Mat4 &matrix, const ColliderPart &local, ColliderPart &world);

/* The collider sized to the mesh's bounds: its center the bounds', a box their size, a sphere the largest half side, a
 * capsule up Y as tall as the mesh and as wide as its wider side. */
void fit_collider(ColliderComponent &c, const Mesh &m);

/* The collider as a mesh in the object's own space (a box, a sphere, a capsule; Convex and Mesh: the mesh's bounds box
 * and the mesh itself) - what the wire draws and what an export writes. Null when there's nothing to make. */
std::shared_ptr<Mesh> collider_mesh(const ColliderComponent &c, const Mesh &m);

/* How an export names a collider for its engine (ExportOptions::collider_names): 0 none, 1 Unity ("<name>_Collider", or
 * "<name>_MeshCollider" for a Mesh shape - the Unity bridge's BlendityColliderPostprocessor makes each a MeshCollider),
 * 2 Unreal ("UCX_<name>_00", convex only: a Mesh collider is the mesh's own, Unreal's
 * "use complex as simple"; Unreal reads UCX_ from FBX), 3 Godot ("<name>-convcolonly" for the convex shapes,
 * "<name>-colonly" for Mesh: Godot's import hints). "" when this engine takes none. */
std::string collider_export_name(int engine, int shape, const std::string &object);

}  // namespace bl
