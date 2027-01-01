// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene/reference_recovery.h"
#include "artist126/syncsender/a126_syncsender.h"

#include <functional>
#include <memory>

namespace bl::ui { class Context; struct Layout; }

namespace bl::reference_session {

using Size = std::function<std::optional<uint64_t>(const reference_recovery::Entry &)>;
using Visitor = std::function<bool(reference_recovery::Store &, const Size &)>;

// U6 pins the destination and owns committing the closed scene after a change.
bool visit(Scene &scene, const std::string &storage, const link_identity::Scope &scope,
           const Visitor &visitor, bool &changed, bool expire = true);

class Session {
 public:
  Session();
  ~Session();
  using Reserve = std::function<std::optional<uint64_t>()>;
  // Call only for negotiated, active sync126 peers. A poll grants 16 return lines.
  std::string poll(Scene &scene, const std::string &storage, const std::string &root,
                   int client, const artist126::syncsender::Peer &peer, const std::string &app,
                   double now, const Reserve &reserve, const std::function<bool()> &current, bool &changed, bool on_save = false);
  bool receive(int client, const std::string &line);
  void forget(int client);
  void clear();
  bool busy() const;
  bool draw(ui::Context &u, ui::Layout &layout, Scene &scene, const std::string &storage,
            const std::string &root, const link_identity::Scope &scope, const std::function<bool()> &current,
            bool *saved = nullptr);
  bool command(Scene &scene, const std::string &storage, const std::string &root,
               const link_identity::Scope &scope, const std::vector<std::string> &args, bool &changed);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace bl::reference_session
