# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise branch, commit and rejected-push recovery with disposable local Git."""
import os
from pathlib import Path
import subprocess
import tempfile


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def exercise(root):
    remote = root / "remote.git"
    artist = root / "artist"
    peer = root / "peer"
    hooks = root / "empty-hooks"
    hooks.mkdir()

    env = {key: value for key, value in os.environ.items() if not key.upper().startswith("GIT_")}
    env.update(
        GIT_ALLOW_PROTOCOL="file",
        GIT_CONFIG_NOSYSTEM="1",
        GIT_CONFIG_GLOBAL=os.devnull,
        GIT_TERMINAL_PROMPT="0",
        LC_ALL="C",
    )

    def git(repo, *args, expected=0):
        result = subprocess.run(
            [
                "git",
                "-c", f"core.hooksPath={hooks.as_posix()}",
                "-c", "core.autocrlf=false",
                "-c", "user.name=Connected Fixture",
                "-c", "user.email=fixture@example.invalid",
                "-c", "commit.gpgSign=false",
                *args,
            ],
            cwd=repo, env=env, capture_output=True, timeout=30, check=False,
        )
        if result.returncode != expected:
            raise RuntimeError(
                f"git {args} in {repo.name} exited {result.returncode}; expected {expected}\n"
                + (result.stdout + result.stderr).decode(errors="replace")
            )
        return result.stdout

    def write(repo, name, content):
        (repo / name).write_bytes(content)

    branch = "fixture-review"
    ref = f"refs/heads/{branch}"
    tracking = f"refs/remotes/origin/{branch}"

    git(root, "init", "--bare", "--template=", "-b", "fixture-base", remote)
    git(root, "clone", "--template=", "--no-local", remote, artist)
    write(artist, ".gitignore", b"cache.tmp\n")
    write(artist, "scene.txt", b"original scene\n")
    git(artist, "add", "--", ".gitignore", "scene.txt")
    git(artist, "commit", "-qm", "Fixture baseline")
    base = git(artist, "rev-parse", "HEAD").strip()
    git(artist, "push", "origin", "HEAD:refs/heads/fixture-base")
    git(artist, "switch", "-c", branch)
    git(artist, "push", "origin", f"HEAD:{ref}")
    git(root, "clone", "--template=", "--no-local", "--branch", branch, remote, peer)
    require(git(peer, "rev-parse", "HEAD").strip() == base, "Peer did not receive the new branch")

    staged = b"staged scene version\n"
    working = b"working scene version\n"
    untracked = b"local untracked note\n"
    ignored = b"local ignored cache\n"
    write(artist, "scene.txt", staged)
    git(artist, "add", "--", "scene.txt")
    write(artist, "scene.txt", working)
    write(artist, "notes.txt", untracked)
    write(artist, "cache.tmp", ignored)
    status_args = ("status", "--porcelain=v1", "-z", "--ignored", "--untracked-files=all")
    before = set(git(artist, *status_args).split(b"\0"))
    require(before == {b"MM scene.txt", b"?? notes.txt", b"!! cache.tmp", b""},
            f"Unexpected pre-commit status: {before!r}")
    git(artist, "commit", "-qm", "Commit staged scene version")
    local = git(artist, "rev-parse", "HEAD").strip()
    require(git(artist, "show", "HEAD:scene.txt") == staged, "Commit used the working version")
    require(set(git(artist, *status_args).split(b"\0"))
            == {b" M scene.txt", b"?? notes.txt", b"!! cache.tmp", b""},
            "Commit changed the excluded working, untracked or ignored entries")
    # Set local files aside for the clean integration, then verify restoration after retry.
    git(artist, "stash", "push", "--all", "-qm", "Fixture local-only files")
    require(not git(artist, *status_args), "Integration fixture must start clean")

    write(peer, "review.txt", b"peer branch edit\n")
    git(peer, "add", "--", "review.txt")
    git(peer, "commit", "-qm", "Peer review edit")
    upstream = git(peer, "rev-parse", "HEAD").strip()
    git(peer, "push", "origin", f"HEAD:{ref}")

    rejected = git(artist, "push", "--porcelain", "origin", f"HEAD:{ref}", expected=1)
    require(b"[rejected]" in rejected and (b"(fetch first)" in rejected or b"(non-fast-forward)" in rejected),
            f"Unexpected push failure: {rejected!r}")
    require(git(remote, "rev-parse", ref).strip() == upstream, "Rejected push changed remote HEAD")
    require(git(artist, "rev-parse", "HEAD").strip() == local, "Rejected push changed local HEAD")

    git(artist, "fetch", "--no-tags", "origin", f"{ref}:{tracking}")
    require(git(artist, "rev-parse", tracking).strip() == upstream, "Fetch missed the peer commit")
    require(git(artist, "rev-list", "--left-right", "--count", f"HEAD...{tracking}").split()
            == [b"1", b"1"], "Expected the local and remote branches to diverge")
    git(artist, "merge", "--no-edit", "--no-commit", "--no-overwrite-ignore", tracking)
    require(git(artist, "rev-parse", "MERGE_HEAD").strip() == upstream,
            "Unexpected merge parent")
    require(git(artist, "rev-parse", "HEAD").strip() == local,
            "Integration committed before review")
    git(artist, "commit", "-qm", "Integrate peer review edit")
    merged = git(artist, "rev-parse", "HEAD").strip()
    require(git(artist, "rev-list", "--parents", "-1", "HEAD").split() == [merged, local, upstream],
            "Merge did not retain both commits")
    git(artist, "push", "origin", f"HEAD:{ref}")
    require(git(remote, "rev-parse", ref).strip() == merged, "Retry did not update remote HEAD")
    require(git(remote, "rev-parse", "refs/heads/fixture-base").strip() == base,
            "Feature branch operations changed the base branch")

    git(peer, "fetch", "--no-tags", "origin", f"{ref}:{tracking}")
    git(peer, "merge", "--ff-only", tracking)
    require(git(peer, "rev-parse", "HEAD").strip() == merged, "Peer could not fetch the retried push")
    require((peer / "scene.txt").read_bytes() == staged, "Peer did not receive the staged version")
    require((peer / "review.txt").read_bytes() == b"peer branch edit\n", "Peer's edit was lost")
    require(git(peer, "ls-tree", "-r", "--name-only", "HEAD").splitlines()
            == [b".gitignore", b"review.txt", b"scene.txt"], "Push leaked local-only files")

    git(artist, "stash", "pop", "-q")
    require(set(git(artist, *status_args).split(b"\0"))
            == {b" M scene.txt", b"?? notes.txt", b"!! cache.tmp", b""},
            "Restoring local files changed index, untracked or ignored status")
    for name, content in (("scene.txt", working), ("notes.txt", untracked), ("cache.tmp", ignored)):
        require((artist / name).read_bytes() == content, f"Local content changed: {name}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="connected-", dir=Path(__file__).resolve().parent) as tmp:
        exercise(Path(tmp))
    print("Connected Git fixture passed: staged content, rejection, fetch, merge and retry.")
