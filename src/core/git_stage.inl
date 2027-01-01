// SPDX-License-Identifier: GPL-2.0-or-later
// Included in project_git.cpp after perform's helpers. The caller already
// checked the snapshot, unborn HEAD and every selected literal path.
bool unstage_initial(Session &s, const Request &q, Result &r) {
  const std::set<std::string> selected(q.paths.begin(), q.paths.end());
  const bool edited = std::any_of(r.entries.begin(), r.entries.end(), [&](const StatusEntry &entry) {
    return entry.index == 'A' && entry.working_tree != ' ' && selected.count(entry.path);
  });
  if (!edited) return false;

  // rm --cached refuses to discard an addition whose only copy is staged.
  // Keep the tree reachable through Git GC before publishing a reduced index.
  const auto index = s.repo.dir / "index", lock = s.repo.dir / "index.lock";
  exclusive_file(lock, {});
  Temporary cleanup{lock};
  fs::copy_file(index, lock, fs::copy_options::overwrite_existing);
  Session candidate = s;
  candidate.env["GIT_INDEX_FILE"] = lock.u8string();
  visible_index(candidate);
  const auto tree = line(candidate.run({"write-tree"}));
  require(oid(tree), "Cannot preserve the staged versions");
  Args remove{"update-index", "--force-remove", "--"};
  remove.insert(remove.end(), q.paths.begin(), q.paths.end());
  candidate.run(std::move(remove));
  checked_index(candidate);

  Result current;
  status(s, current);
  if (current.snapshot != q.snapshot) {
    r.stale = true;
    throw std::runtime_error("Project changed. Refresh and review before retrying.");
  }
  const auto ref = "refs/blendity/unstaged/" + tree;
  auto resolve = [&] { return s.call({"rev-parse", "--verify", "--quiet", ref}); };
  auto saved = resolve();
  if (saved.exit_code == 1) {
    s.run({"update-ref", "--no-deref", ref, tree, std::string(40, '0')});
    saved = resolve();
  }
  require(saved.exit_code == 0 && line(saved.out) == tree, "Cannot verify the staged recovery tree");
  s.revalidate();
  replace_file(lock, index);
  cleanup.path.clear();
  r.text = "Earlier staged versions saved in " + ref;
  return true;
}
