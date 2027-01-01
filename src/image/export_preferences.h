// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace bl::project_settings {
class Store;
}

namespace bl::export_preferences {

// Use project setting values verbatim. Only an empty field means inherit.
struct Fields {
  std::string resolution, format, compression;
};

struct Preferences {
  Fields texture, lightmap;
};

struct Asset {
  Preferences shared;
  std::map<std::string, Preferences, std::less<>> platforms;
};

// The caller selects the engine profile. An empty platform requests shared values.
// Unset fields remain empty so the exporter can choose its existing defaults.
Preferences resolve(const Preferences &global, const project_settings::Store &project,
                    const Preferences &engine, const Asset &asset, std::string_view platform);
Preferences resolve(const Preferences &global, const project_settings::Store &project,
                    const Preferences &engine, const Asset &asset, std::string_view platform,
                    std::string_view category);

}  // namespace bl::export_preferences
