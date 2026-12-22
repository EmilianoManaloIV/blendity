// SPDX-License-Identifier: GPL-2.0-or-later
// Play-mode physics backends: Jolt Physics when built with Blender's
// libraries (physics_jolt.cpp), otherwise Blendity's sphere physics
// (physics_step in scene.cpp).
#pragma once

#include <memory>

namespace bl {

class Scene;
class GameObject;
struct Rigidbody;
struct PhysicsWorld;

bool physics_jolt_available();
/* Builds a Jolt world for the scene's Rigidbody objects and explicit colliders
 * (nullptr without Jolt or without rigid bodies). */
std::shared_ptr<PhysicsWorld> physics_create(Scene &scene);
void physics_refresh_components(Scene &scene);
void physics_free_step(GameObject &g, Rigidbody &rb, float dt);
/* Returns false when the controller uses ordinary transform movement. */
bool physics_move_player(PhysicsWorld &world, GameObject &g, float forward_speed, float dt);
void physics_world_step(PhysicsWorld &world, float dt);
/* Jolt's factory and types, once (the Play world and the active ragdoll share them; nothing without Jolt). */
void physics_jolt_init();

}  // namespace bl
