// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace bl {
class Scene;
namespace collab_scene {

using Records = std::map<std::string, std::string>;  // binary-safe native payloads
using Ids = std::map<std::string, uint64_t>;         // persistent object UUID -> local ID

// Capture with Scene::clone() on the owning thread. Supply the last accepted scene-only
// records for edits (empty for initial publication). Persist ids across captures and
// reloads of the same scene. Reset the binding for an unrelated scene. Missing
// identities are allocated once, then returned in ids. If either revision contains
// scene/opaque, the editor locks/resolves the entire scene as one conflict group.
bool encode(std::unique_ptr<Scene> snapshot, const Records &base, Ids &ids,
            Records &records, std::string &error);

// Rebuild with the native loader. Reuse mapped peer-local IDs where possible for
// supported graphs. Opaque scenes retain the originating IDs. Outputs change on success.
// Trusted local input only. Initialize the native component registry on the editor
// thread before dispatching either decoder to a worker.
bool apply(const Records &records, Ids &ids, Scene &scene, std::string &error);

// For peer revisions, preflight native counts/grammar before decoding, then check
// display references before installing the scene. The caller admits a local resource
// only after verifying its resolved containment and any dependencies. An empty
// callback permits embedded data and built-in grids. No files are read by the codec.
using AssetAdmission = std::function<bool(const std::string &relative_path)>;
bool apply_remote(const Records &records, Ids &ids, Scene &scene, std::string &error,
                  const AssetAdmission &admit = {});

}  // namespace collab_scene
}  // namespace bl
