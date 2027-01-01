// SPDX-License-Identifier: GPL-2.0-or-later
// Included inside project_git.cpp so the transaction uses its private Session,
// repository checks, cancellation, exclusive file and atomic replacement helpers.
void stage_partial(Session &s, const Request &q, Result &r) {
  constexpr size_t limit = 8 * 1024 * 1024;
  require(q.editor_ready && !r.merge_pending && q.paths.size() == 1 && q.paths.front() == q.path,
          "Save the scene and select one file outside a merge");
  require(!q.partial_index.empty() && !q.partial_saved.empty() && q.partial_index.size() <= limit &&
          q.partial_saved.size() <= limit && q.partial_candidate.size() <= limit,
          "Review and stage the whole file for scenes outside the preview limit");
  checked_file(s.repo, q.path);
  visible_index(s);
  require(s.run({"ls-files","--cached","--ignored","--exclude-standard","-z","--",q.path}).empty(),
          "Ignored scenes cannot be staged partially");
  const auto index = s.repo.dir / "index", lock = s.repo.dir / "index.lock";
  exclusive_file(lock, {});
  Temporary cleanup{lock};
  fs::copy_file(index, lock, fs::copy_options::overwrite_existing);
  Session partial = s;
  partial.env["GIT_INDEX_FILE"] = lock.u8string();
  const auto entry = partial.run({"ls-files","--stage","-z","--",q.path});
  require(entry.size() == 51 + q.path.size() && entry.back() == '\0' && entry.substr(47,3) == " 0\t" &&
          entry.substr(50,q.path.size()) == q.path && oid(entry.substr(7,40)),
          "Select a tracked scene without conflicts");
  const auto file = s.repo.root / fs::u8path(q.path);
  if (partial.run({"cat-file","blob",entry.substr(7,40)}) != q.partial_index ||
      read(file, limit) != q.partial_saved) {
    r.stale = true;
    throw std::runtime_error("Scene changed. Review the staged and saved versions again.");
  }

  // Avoid Git clean filters and never put intermediate bytes in the worktree.
  const auto temp = s.repo.dir / ("blendity-scene-" + std::to_string(std::random_device{}()));
  exclusive_file(temp, q.partial_candidate);
  Temporary remove_temp{temp};
  const auto id = line(partial.run({"hash-object","-w","--no-filters","--",temp.u8string()}));
  require(oid(id) && partial.run({"cat-file","blob",id}) == q.partial_candidate,
          "Git could not verify the staged scene");
  partial.run({"update-index","--cacheinfo",entry.substr(0,6),id,q.path});
  checked_index(partial);
  Result current;
  status(s, current);
  if (current.snapshot != q.snapshot || read(file, limit) != q.partial_saved) {
    r.stale = true;
    throw std::runtime_error("Project changed. Refresh and review before retrying.");
  }
  s.revalidate();
  replace_file(lock, index);
  cleanup.path.clear();
}
