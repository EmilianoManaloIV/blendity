#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What CI runs (round 492, ADR 0133): the sanitizer job's shards, and whether a pull request needs a build at all.

    python tools/dev/test_shards.py --check                 every test group is in exactly one shard
    python tools/dev/test_shards.py --check --binary dist/linux/blendity_tests
                                                            the same against what the built runner lists
    python tools/dev/test_shards.py --shard 3               shard 3's groups, comma separated (for --group)
    python tools/dev/test_shards.py --matrix                the shard numbers as JSON (the workflow's matrix)
    python tools/dev/test_shards.py --needs-build FILE      "true" or "false" for a list of changed paths, one a line
    python tools/dev/test_shards.py --self-test             this file's own cases

The groups are the rows of kTestGroups in tests/test_main.cpp (`blendity_tests --list-groups`). A group added there
and not here fails --check, so a new group is never silently left out of the sanitizer run.
"""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEST_MAIN = os.path.join(ROOT, "tests", "test_main.cpp")

# The sanitizer shards, balanced by the minutes each group took under ASan + UBSan on CI (2026-11-11, 2,157 tests,
# 78.6 minutes in one process): lighting 20.5, editor 12.9, blockout 12.6, render 9.7, modeling 6.9, assets 4.2,
# animation 4.2, livelink 2.1, sketch 1.4, physics 1.1, input 0.8, sculpt 0.6, hci 0.6, vr 0.6, gpu 0.4, board 0.2.
# A group is the smallest piece (one process runs whole groups), so the lighting shard sets the pace; a group that
# grows past it gets a shard to itself. Re-balance from a run's "[ ok ] ... (N ms)" lines when a shard passes 25 minutes.
SHARDS = [
    ["lighting"],                                               # 20.5 min
    ["editor"],                                                 # 12.9
    ["blockout"],                                               # 12.6 (Pass 23 is adding to it)
    ["render", "sketch", "gpu", "board", "splats_trace", "splats_gpu"],  # 11.6 (splats_trace: round 533; splats_gpu: round 534 - seconds each)
    ["modeling", "animation", "physics"],                       # 12.2
    ["assets", "livelink", "input", "sculpt", "hci", "vr", "runner", "blockout_modifiers", "blockout_join", "blockout_piece_modifiers", "splats", "splats_raster", "blockout_opening_modifiers", "collaboration"],  # 8.9 (runner: new in round 492, seconds; blockout_modifiers: round 502; blockout_join: round 501; blockout_piece_modifiers: round 514; splats: round 530, seconds; splats_raster: round 532, seconds)
]

# Keep these explicit and independent of kTestGroups so a new suite needs a
# deliberate assignment. Leave lighting alone and avoid adding to the shard
# already carrying the earlier passes' generated suites.
SHARDS[1].extend([
    "p127_common_controls", "p127_hub_editors", "p127_hub_github", "p127_hub_install",
    "p127_hub_live", "p127_hub_newproject", "p127_hub_open", "p127_hub_projects",
    "p127_hub_projects_page", "p127_hub_recovery", "p127_hub_recovery_page",
    "p127_hub_settings", "p127_hub_shell", "p127_hub_templates", "p127_hub_versions",
    "p127_project_settings", "p127_startup_route", "crash_monitor", "report_integration",
    "decal_access", "controls_1633",
])
SHARDS[2].extend([
    "p127_artist_flow127", "p127_blockout_compound", "p127_blockout_dome",
    "p127_blockout_extract", "p127_blockout_intersections", "p127_blockout_pair",
    "p127_blockout_reapply", "p127_blockout_review", "p127_blockout_sections",
    "p127_blockout_selection", "p127_blockout_snap", "p127_blockout_sphere",
    "p127_blockout_transfer", "p127_blockout_union", "p127_connected_room127",
    "decal_architecture",
])
SHARDS[3].extend([
    "p127_bake_revision", "p127_export_preferences", "p127_export_presets",
    "p127_export_results", "p127_export_session", "p127_export_support",
    "p127_import_overrides", "p127_lightmap_export", "p127_texture_export",
    "p127_reference_apply", "p127_reference_apply_session", "p127_reference_exclusion",
    "p127_reference_filters", "p127_reference_geometry", "p127_reference_identity",
    "p127_reference_inventory", "p127_reference_recovery",
    "decal_material", "decal_workflows",
])
SHARDS[4].extend([
    "p127_git_author", "p127_git_change_panel", "p127_git_dependencies",
    "p127_git_partial", "p127_git_stage", "p127_git_workflow", "p127_repository_state",
    "p127_scene_git_diff", "p127_history_budget", "p127_history_failure",
    "p127_history_restore", "p127_revision_journal", "p127_link_capabilities",
    "p127_link_duplicates", "p127_link_history", "p127_link_history_session",
    "p127_link_identity", "p127_link_instances", "p127_link_update",
    "decal_geometry", "decal_attachment", "decal_editor",
])

# These suites arrive on separate branches of the Workshop pass. A source is
# registered as soon as its test file is present in the current checkout.
WORKSHOP_GROUPS = ("source_content", "source1_model", "source1_map", "source2_model", "source2_map", "source_workshop")
SHARDS[-1].extend(g for g in WORKSHOP_GROUPS if os.path.isfile(os.path.join(ROOT, "tests", f"test_{g}.cpp")))

# Discover Auto Collider providers independently of the runner table so a
# new test file without a corresponding group fails --check.
AC123_GROUPS = sorted("ac123_" + path.stem[5:] for path in Path(ROOT, "tests", "ac123").glob("test_*.cpp")
                      if path.is_file())
SHARDS[-1].extend(AC123_GROUPS)

# The runner includes generated VG124_TEST entries after the explicit table.
VG124_GROUPS = sorted("vg124_" + path.stem[5:] for path in Path(ROOT, "tests", "vg124").glob("test_*.cpp")
                      if path.is_file() and re.fullmatch(r"test_[0-9]{4}", path.stem))
SHARDS[-1].extend(VG124_GROUPS)

LL125_GROUPS = sorted("ll125_" + path.stem[5:] for path in Path(ROOT, "tests", "ll125").glob("*.cpp")
                      if path.is_file() and re.fullmatch(r"test_[0-9]{4}", path.stem))
SHARDS[-1].extend(LL125_GROUPS)

A126_GROUPS = sorted({"a126_" + path.parent.name for path in Path(ROOT, "tests", "artist126").glob("*/a126_*.cpp")
                      if path.is_file()})
SHARDS[-1].extend(A126_GROUPS)

# A pull request needs no native build when every changed path is documentation or agent metadata.
# The changes job separately validates the known Codex configuration files.
# Anything else builds - a path this list has never heard of included. Left out on purpose, because the unit tests or
# the linux job's checks read them: README.md, CREDITS.md, docs/MANUAL.md, docs/guides/, docs/book/, the books' PDFs
# (tests "docs: the manual ..." and "the books ..."), licenses/ (shipped beside the programs). The linux job's
# make_books.py --check-cited reads only docs/book/, which builds.
NO_BUILD_FILES = {
    "AGENTS.md", "CLAUDE.md", "CHANGELOG.md", ".github/pull_request_template.md",
    ".codex/agents/implementer.toml", ".codex/agents/test-engineer.toml",
    ".codex/agents/code-reviewer.toml", ".codex/rules/blendity.rules",
}
NO_BUILD_FOLDERS = ("changelog.d/", "docs/decisions/", "docs/tasks/", "docs/hci/", ".claude/")
NO_BUILD_DOCS = re.compile(r"docs/[A-Za-z0-9_.-]+\.md$")  # (docs/ARCHITECTURE.md, USABILITY.md, PERFORMANCE.md, ...)
BUILD_DOCS = {"docs/MANUAL.md"}
GITHUB_FILE_LIMIT = 3000  # (the pull request files API lists no more: a list that long is taken as "everything")


def groups_in_source(path=TEST_MAIN):
    """The names in kTestGroups, in order."""
    text = Path(path).read_text(encoding="utf-8")
    table = re.search(r"kTestGroups\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    if not table:
        sys.exit(f"test_shards: no kTestGroups table in {path}")
    names = re.findall(r'\{\s*"([a-z0-9_]+)"\s*,', table.group(1))
    if '#include "vg124_groups.inc"' in table.group(1):
        names.extend(VG124_GROUPS)
    if '#include "ll125_groups.inc"' in table.group(1):
        names.extend(LL125_GROUPS)
    if '#include "a126_groups.inc"' in table.group(1):
        names.extend(A126_GROUPS)
    # Match the runner's __has_include guards on partially integrated rounds.
    names = [g for g in names if not g.startswith("ac123_") or g in AC123_GROUPS]
    return [g for g in names if g not in WORKSHOP_GROUPS or os.path.isfile(os.path.join(ROOT, "tests", f"test_{g}.cpp"))]


def groups_in_binary(binary):
    out = subprocess.run([binary, "--list-groups"], capture_output=True, text=True, check=True).stdout
    return [line.strip() for line in out.splitlines() if line.strip()]


def problems(groups, shards):
    """What is wrong with the table for these groups: one line each, none when every group is in exactly one shard."""
    found = []
    seen = {}
    for n, shard in enumerate(shards, 1):
        if not shard:
            found.append(f"shard {n} is empty")
        for g in shard:
            if g in seen:
                found.append(f"group '{g}' is in shard {seen[g]} and in shard {n}")
            seen.setdefault(g, n)
    for g in groups:
        if g not in seen:
            found.append(f"group '{g}' is in no shard (add it to SHARDS in tools/dev/test_shards.py)")
    for g in seen:
        if g not in groups:
            found.append(f"shard {seen[g]} names '{g}', which is not a test group")
    if len(set(groups)) != len(groups):
        found.append("the runner lists a group twice")
    return found


def needs_build(paths):
    """False only when every changed path is known to require no native build."""
    paths = [p.strip().replace("\\", "/") for p in paths if p.strip()]
    if not paths or len(paths) >= GITHUB_FILE_LIMIT:
        return True
    for p in paths:
        if p in BUILD_DOCS or ".." in p.split("/"):
            return True
        if p in NO_BUILD_FILES or p.startswith(NO_BUILD_FOLDERS) or NO_BUILD_DOCS.match(p):
            continue
        return True
    return False


def self_test():
    failed = []

    def expect(what, got, want):
        if got != want:
            failed.append(f"{what}: got {got!r}, wanted {want!r}")

    groups = ["a", "b", "c"]
    expect("a full table", problems(groups, [["a"], ["b", "c"]]), [])
    expect("a group in no shard", len(problems(groups, [["a"], ["b"]])), 1)
    expect("a group in no shard is named", "'c' is in no shard" in problems(groups, [["a"], ["b"]])[0], True)
    expect("a group in two shards", len(problems(groups, [["a", "b"], ["b", "c"]])), 1)
    expect("a group twice in one shard", len(problems(groups, [["a", "a"], ["b", "c"]])), 1)
    expect("a name that is no group", len(problems(groups, [["a"], ["b", "c", "d"]])), 1)
    expect("an empty shard", len(problems(groups, [["a", "b", "c"], []])), 1)
    expect("no shards at all", len(problems(groups, [])), 3)
    # The real table against the real runner, then with one group taken out of the table and one put in twice.
    real = groups_in_source()
    expect("the real table", problems(real, SHARDS), [])
    expect("one runner entry per Auto Collider provider",
           sorted(g for g in real if g.startswith("ac123_")), AC123_GROUPS)
    expect("one runner entry per artist test owner",
           [g for g in real if g.startswith("a126_")], A126_GROUPS)
    expect("at least the 17 groups of round 492", len(real) >= 17, True)
    without = [[g for g in shard if g != "blockout"] or ["x"] for shard in SHARDS]
    expect("blockout removed is caught", any("'blockout' is in no shard" in p for p in problems(real, without)), True)
    twice = [list(shard) for shard in SHARDS]
    twice[0].append(SHARDS[-1][0])
    expect("a group listed twice is caught", len(problems(real, twice)), 1)
    expect("every shard as --group takes it", all("," not in g and g for shard in SHARDS for g in shard), True)

    expect("a changelog fragment and a spec", needs_build(["changelog.d/491-exe-rule.md", "docs/tasks/0467-x.md", "CLAUDE.md"]), False)
    expect("an ADR", needs_build(["docs/decisions/0133-x.md"]), False)
    expect("Claude and Codex role and rule metadata", needs_build([
        "AGENTS.md", ".claude/settings.json", ".codex/agents/implementer.toml",
        ".codex/agents/test-engineer.toml", ".codex/agents/code-reviewer.toml",
        ".codex/rules/blendity.rules",
    ]), False)
    expect("Codex metadata mixed with product code",
           needs_build([".codex/rules/blendity.rules", "src/core/math.cpp"]), True)
    expect("Codex metadata mixed with build config",
           needs_build([".codex/agents/code-reviewer.toml", ".github/workflows/build.yml"]), True)
    for path in [".codex/config.toml", ".codex/hooks.json", ".codex/agents/new.toml",
                 ".codex/rules/new.rules", ".codex/agents/implementer.toml.bak"]:
        expect(f"unregistered Codex path {path} builds", needs_build([path]), True)
    expect("a shared doc", needs_build(["docs/ARCHITECTURE.md", "docs/USABILITY.md"]), False)
    for p in ["src/core/math.cpp", "tests/test_editor.cpp", "stress/stress_main.cpp", "extern/ufbx/ufbx.c",
              "tools/dev/chain.sh", "build.bat", "build.sh", ".github/workflows/build.yml", "CMakeLists.txt",
              "VERSION", "README.md", "CREDITS.md", "docs/MANUAL.md", "docs/guides/lighting.md",
              "docs/book/refs.bib", "docs/Blendity-User-Guide.pdf", "licenses/README.md", "packaging/x.sh",
              "bridges/unity/a.cs", "Assets/Scenes/SampleScene.scene", "a-new-folder/file.txt", "docs/tasks/../../src/x.cpp"]:
        expect(f"{p} builds", needs_build(["docs/tasks/0001-x.md", p]), True)
    expect("no paths", needs_build([]), True)
    expect("blank lines only", needs_build(["", "  "]), True)
    expect("a list at the API's limit", needs_build(["docs/tasks/a.md"] * GITHUB_FILE_LIMIT), True)
    expect("Windows separators", needs_build(["docs\\tasks\\a.md"]), False)

    for f in failed:
        print("FAIL " + f)
    print(f"test_shards self-test: {len(failed)} failed")
    return 1 if failed else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--matrix" in argv:
        print(json.dumps(list(range(1, len(SHARDS) + 1))))
        return 0
    if "--shard" in argv:
        n = int(argv[argv.index("--shard") + 1])
        if not 1 <= n <= len(SHARDS):
            sys.exit(f"test_shards: no shard {n} (1 to {len(SHARDS)})")
        print(",".join(SHARDS[n - 1]))
        return 0
    if "--needs-build" in argv:
        with open(argv[argv.index("--needs-build") + 1], encoding="utf-8") as f:
            print("true" if needs_build(f.read().splitlines()) else "false")
        return 0
    if "--check" in argv:
        groups = groups_in_binary(argv[argv.index("--binary") + 1]) if "--binary" in argv else groups_in_source()
        found = problems(groups, SHARDS)
        for p in found:
            print("test_shards: " + p)
        if not found:
            print(f"test_shards: {len(groups)} groups in {len(SHARDS)} shards, each in exactly one")
        return 1 if found else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
