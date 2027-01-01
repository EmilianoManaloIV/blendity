// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "scene.h"
#include <unordered_set>

namespace bl::edge_path {

struct Path {
  std::vector<uint32_t> vertices;
  bool closed = false;
};

struct Review {
  Path path;
  std::vector<Vec3> positions;
  uint64_t topology = 0;
};

struct Link : ComponentBase<Link> {
  static constexpr const char *kName = "EdgePath";
  std::string source, indices, topology, shape;
  KeptCache<Review> preview;
  void reflect(Reflector &r) override {
    r.text("Source ID", source);
    r.text("Indices", indices);
    r.text("Topology", topology);
    r.text("Shape", shape);
  }
};

std::vector<Path> paths(const Mesh &mesh, const std::unordered_set<uint64_t> &selection);
GameObject *create(Scene &scene, GameObject &source, const Path &path, const std::string &name, bool linked);
GameObject *source_of(const Link &link);
void refresh(GameObject &object);
bool preview(GameObject &object);
bool accept(GameObject &object);
bool detach(GameObject &object);

}  // namespace bl::edge_path
