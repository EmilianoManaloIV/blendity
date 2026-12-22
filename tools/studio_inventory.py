#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Static Studio routes. Print a TSV or compare it with the 0846 checkout."""
import argparse
from functools import lru_cache
import difflib
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
FROZEN = ROOT / "docs/audits/0846-studio.tsv"
FIELDS = "id label owner routes state tests missing".split()


def location(file, text, at):
    return f"{file}:{text.count(chr(10), 0, at) + 1}"


def enum(header, name):
    body = re.search(r"enum class " + name + r"\s*\{([^}]+)\}", header)[1]
    return [token.strip() for token in body.split(",") if token.strip()]


def candidates():
    """First literal reference in a test body. Ignore titles, helper definitions and comments."""
    found = {}
    pattern = re.compile(r'\bWindowKind::(\w+)|\bDialog::(\w+)|'
                         r'\b(?:command|run_console_command)\((?:std::string\(|strprintf\()?"(\w+)(?=[" ])|'
                         r'"([\w]+\.[\w.]+)"|"window ([^"]+)"')
    for path in sorted((ROOT / "tests").glob("test_*.cpp")):
        text = path.read_text(encoding="utf8")
        for case in re.finditer(r'^  test\("(?:[^"\\]|\\.)*"', text, re.M):
            end = text.find("\n  });", case.end())
            if end < 0:
                continue
            body = re.sub(r'/\*.*?\*/|//[^\n]*', '', text[case.end():end], flags=re.S)
            ref = location("tests/" + path.name, text, case.start())
            for match in pattern.finditer(body):
                kind = ("window", "dialog", "command", "action", "title")[match.lastindex - 1]
                found.setdefault(kind + ":" + match[match.lastindex], ref)
    return found


WINDOWS = {
    "Scene": "viewport, selection and scene edits", "Game": "camera output and Play input",
    "Hierarchy": "scene tree, selection, parenting", "Inspector": "selection, pinned object and component fields",
    "Project": "asset tree, imports and files", "Console": "log, history and commands",
    "Learn": "lessons, references and try-it actions", "Profiler": "frame and resource measurements",
    "Render": "render jobs and output", "UVEditor": "UV selection and coordinates",
    "Materials": "material slots and assets", "Tools": "tool modes and mesh edits",
    "Lighting": "lighting settings and bake jobs", "Textures": "image assets and layers",
    "Rigging": "armature and pose", "Animation": "tracks, keys and timeline",
    "Sequencer": "tracks, cuts and playback", "LiveLink": "external bridge session",
    "Editing": "image document and local undo", "MyTools": "custom panels and commands",
    "Draw": "paper, strokes and canvas", "Layers": "drawing layers and visibility",
    "History": "scene and image undo positions", "Board": "references and local undo",
    "Avatar": "avatar validation and export", "VersionControl": "project checkout and GitHub operations",
    "Network": "session and peers",
}

DIALOGS = {
    "SaveAs": "scene path and save", "OpenScene": "scene replacement", "ImportObj": "asset import",
    "About": "build information", "Preferences": "user settings", "Export": "scene export and output files",
    "ConfirmExport": "confirmed model and sidecar destinations",
    "FirstRunTier": "first-run quality settings", "Update": "release selection", "History": "version history",
    "Libraries": "optional runtime libraries", "MoonRay": "MoonRay setup", "Ai": "AI settings",
    "ImportPreview": "import options and preview", "UnsavedChanges": "dirty scene and pending action",
    "Boolean": "operand order and mesh", "ExportTextures": "texture output", "Report": "report files",
    "Bake": "baking settings and jobs", "SaveSmat": "smart material file", "HairRig": "hair chains and skin",
    "Unbake": "baked mesh replacement", "SourceImport": "Source asset input",
    "Collaboration": "collaboration setup", "ProjectHome": "project selection and recovery",
}

# State domains are conservative. A subcommand may only inspect its domain.
DOMAINS = {
    "project and scene files": "new newscene save open import export exportoptions unity world benchscene",
    "external manual in browser": "manual",
    "asset and material files": "deleteasset deletemat matdelete mkfolder moveasset renameasset texdelete texlist newmat newtex smat",
    "mesh topology, selection or attributes": "autosmooth bevelprofile boolean colorattr curve customnormals drawfillet drawpoint drawproject edit editop edittool esel hs flatten fsel insetmode join loopcuts meshdeform meshop ngon overlaps points proportional pushpull seam separate set_extrude_individual smooth subdivide vgroup vsel zfight",
    "scene objects and components": "activecamera aimlight applymods armature blockout camera component create delete droponsurface duplicate origin pointcloud position rotate scale scatter set shape splat strokeobj surfacealign",
    "materials, textures and paint": "animemat assignmat brush develop facemat facenormals filters filter matset material meshmaps newslotmat paint removeslot removeunusedslots settex surface texlayer texture toonstyle vpaint vpautomask vpblend vpbrush vpcolor vpset vpstroke",
    "rig, skin and animation": "anim assist autopose autorig avatar body bone fk hair ik motioncheck pose rig skin spring visemes walk weightpaint wpautomask wpbrush wpclean wpfalloff wpfront wpmirror wpnormalize wpstroke",
    "viewport and camera controls": "alignview camerapreview clearguides drawmode draw guide guides guidesfromedges navbuttons overlay pickfocus pilot preview quality raster redraw shading snap stats tool viewport views viewscale viewshape",
    "render, light and output jobs": "bake bakedialog baketex device engine gpu jobs lighting moonray probes render renderanim rendersequence samples saverender screenshot threads",
    "diagnostics and console": "bench budget clear help perf report stress toast where",
    "editor preferences, tools and docks": "ai alltools dock favorite feel focus fps inspector keymap layout layoutguide lesson libs palette panel preferences quickmenu references refimage research shortcut tabletmode tabs theme ui update wheel window",
    "drawing, paper and reference board": "board paper sketch sketchbuild sketchcanvas sketchcircle sketchguide sketchlift sketchline sketchproject sketchstroke sketchtrace",
    "UV selection and coordinates": "uv uvsel uvxf", "sculpt and brush": "sculpt",
    "external connections and devices": "blender collaboration livelink vr",
    "scene selection": "select selectadd selectall", "Play session": "play stop",
    "undo stack": "undo redo", "sequencer": "seq",
}


def inventory():
    files = {p.name: p.read_text(encoding="utf8") for p in sorted((ROOT / "src/editor").glob("*.cpp"))}
    header = (ROOT / "src/editor/editor.h").read_text(encoding="utf8")
    tests = candidates()
    rows = {}

    def loc(file, needle):
        return location("src/editor/" + file, files[file], files[file].index(needle))

    def add(key, label, owner, routes, state, gap, candidate=None):
        if key in rows:
            raise ValueError("duplicate ID " + key)
        evidence = candidate or tests.get(key, "none located")
        if evidence == "none located":
            gap = "direct fixture; " + gap
        rows[key] = (key, label, owner, routes, state, evidence, gap)

    @lru_cache(None)
    def fixture(name, marker):
        path = "tests/test_" + name + ".cpp"
        text = (ROOT / path).read_text(encoding="utf8")
        return location(path, text, text.index(marker)) + " (shared)"

    mods = re.findall(r'\{WindowKind::(\w+), "([^"]+)", Icon::\w+, "[^"]+", [^,]+, (true|false), '
                      r'(?:true|false), ("[^"]+"|nullptr)\}', files["modules.cpp"])
    if [m[0] for m in mods] + ["Count"] != enum(header, "WindowKind"):
        raise ValueError("module rows disagree with WindowKind")
    draw = dict(re.findall(r'case WindowKind::(\w+): (draw_\w+)\(r\);', files["editor.cpp"]))
    if set(draw) != set(WINDOWS) or len(mods) != len(WINDOWS) + 1 or mods[7][0] != "Research":
        raise ValueError("review active and retired windows")
    secondary = fixture("editor", "ed.step_window_headless(")
    for kind, title, duplicate, action in mods:
        key = "window:" + kind
        owner = loc("modules.cpp", "{WindowKind::" + kind + ",")
        if kind == "Research":
            add(key, title, owner, "retired; dock_open redirects to Learn references", "reserved dock slot 7",
                "old layout migration", fixture("hci", "k < (int)WindowKind::Count"))
            continue
        function = draw[kind]
        source = next(name for name, text in files.items() if "void Editor::" + function + "(" in text)
        owner += " / " + loc(source, "void Editor::" + function + "(")
        routes = "Window; palette" + ("; " + action.strip('"') if action != "nullptr" else "")
        add(key, title, owner, routes, WINDOWS[kind], "actual focus, input and outcome",
            tests.get(key) or tests.get("title:" + title))
        moves = "tab drag; Move to New Window; Move to Main Window"
        if duplicate == "true":
            moves += "; Duplicate into New Window"
        if kind in ("Game", "Render"):
            moves += "; Render Only"
        state = ("independent view; " if duplicate == "true" else "singleton moved; ") + WINDOWS[kind]
        add("detached:" + kind, title, loc("editor_windows.cpp", "void Editor::draw_tab_menu_windows"),
            moves, state, "per-kind native focus, monitor scale, close and restore", secondary)

    triggers = {}
    for file, text in files.items():
        for match in re.finditer(r"dialog_ = Dialog::(\w+)", text):
            if match[1] != "None":
                triggers.setdefault(match[1], []).append(location("src/editor/" + file, text, match.start()))

    tests["dialog:ConfirmExport"] = fixture("editor", "0860: export review preserves")

    def dialog_row(name, state):
        owner = loc("editor.cpp", "case Dialog::" + name + ":")
        input_hint = {
            "SaveAs": "Save Scene As fallback", "ImportObj": "Import fallback", "OpenScene": "Open Scene fallback",
            "ConfirmExport": "Review export destinations", "Export": "Export scene", "About": "About Blendity", "Preferences": "Preferences or console",
            "FirstRunTier": "Welcome", "History": "Changelog", "Update": "Update check", "Libraries": "Libraries",
            "MoonRay": "MoonRay setup", "Ai": "AI tools", "ImportPreview": "Import asset",
            "UnsavedChanges": "Replace dirty scene", "Boolean": "Boolean tool", "ExportTextures": "Export textures",
            "Report": "Show report", "Bake": "Bake or bakedialog", "SaveSmat": "Save smart material",
            "HairRig": "Rig Hair from Mesh", "Unbake": "Unbake edited mesh", "SourceImport": "Import Source",
            "Collaboration": "File > Collaboration", "ProjectHome": "startup or File > Projects and Recovery"
        }
        routes = input_hint[name] + " via " + ", ".join(triggers[name])
        add("dialog:" + name, name, owner, routes, state, "valid setup, accept, cancel and focus return",
            tests.get("dialog:" + name) or fixture("hci", "ed.open_dialog_for_test(k)"))

    for name in enum(header, "Dialog"):
        if name != "None":
            dialog_row(name, DIALOGS[name])
    for name, file, method, route, state in [
        ("SaveLayout", "workspaces.cpp", "draw_layout_dialogs", "Save Layout", "named layout"),
        ("DeleteLayout", "workspaces.cpp", "draw_layout_dialogs", "Delete Layout", "saved layouts"),
        ("ExportBoard", "board_window.cpp", "draw_board_export_dialog", "Board export", "board image file"),
    ]:
        add("dialog:" + name, name, loc(file, "void Editor::" + method), route, state, "confirm, cancel and focus",
            fixture("board", "board export: two images") if name == "ExportBoard" else fixture("animation", "layouts: Save Layout"))

    # Track every native picker call site, including the reusable path fields.
    for name, text in files.items():
        for match in re.finditer(r'(?<!::)\bpick_(open_path|save_path|folder)\(((?:"[^"\n]*"|[^",\n])+),', text):
            arg = match[2]
            if arg.startswith('"'):
                label = arg.strip('"')
            elif '?' in arg:
                label = " / ".join(re.findall(r'"([^"]+)"', arg))
            else:
                label = {"livelink_install.cpp": "bridge location", "ui_pickers.cpp": "image or path field"}[name]
            key = "picker:" + name[:-4] + "/" + match[1] + "/" + label.replace(" ", "_")
            if key in rows:
                key += "/browse"
            add(key, label, location("src/editor/" + name, text, match.start()), "native " + match[1],
                label + " path", "OS picker, cancellation and target change",
                fixture("editor", "the console round's foundations"))

    for name, label, state in [
        ("Updates", "Check for Updates", "release metadata"), ("History", "Changelog", "release history"),
        ("Previous", "Previous", "bookmark page"), ("Next", "Next", "bookmark page"),
        ("OpenBookmark", "Continue", "current or bookmarked project"), ("Pin", "Unpin", "bookmark order"),
        ("Forget", "Forget", "recent list"), ("New", "New Project...", "new project files"),
        ("Open", "Open Project...", "project root"), ("Save", "Save Project", "project files"),
        ("Setup", "Set Up GitHub...", "repository setup"), ("Clone", "Clone from GitHub...", "clone destination"),
        ("Recovery", "action(fs::filename(path))", "recovered scene"),
        ("Older", "Browse older copies...", "recovery picker"), ("Close", "Close", "dialog visibility"),
    ]:
        anchor = label if name == "Recovery" else '"' + label + '"'
        label = {"Recovery": "Recovery copy", "OpenBookmark": "Continue / Open", "Pin": "Pin / Unpin"}.get(name, label)
        marker = {"Previous": "0837: Blendity Hub Next", "Next": "0837: Blendity Hub Next",
                  "Pin": "0837: Blendity Hub pins", "Forget": "0837: Blendity Hub pins",
                  "OpenBookmark": "0837: Blendity Hub pins", "Older": "0835: ten minutes of dirty",
                  "Recovery": "0835: ten minutes of dirty"}.get(name, "0835: the Projects and Recovery")
        add("hub:" + name, label, loc("project_home.cpp", anchor), "startup or File > Projects and Recovery > " + label,
            state, "conditional visibility and outcome", fixture("editor", marker))

    keymap = files["keymap.cpp"]
    body = keymap.split("ShortcutAction> acts = {")[1].split("};")[0]
    actions = re.findall(r'\{"([\w.]+)", "([^"]+)", "([^"]+)", (CTX_\w+)\}', body)
    if len(actions) != body.count('{"'):
        raise ValueError("unparsed keymap row")
    bindings = {}
    for name, keys in re.findall(r'\bb\("([\w.]+)", \{([^}]*)\}', keymap):
        bindings.setdefault(name, set()).update(re.findall(r'"([^"]+)"', keys))
    numbered = re.findall(r'"(window\.\w+)"', keymap.split("char *wins[] = {")[1].split("};")[0])
    for index, name in enumerate(numbered, 1):
        bindings.setdefault(name, set()).add(f"Ctrl+{index}")
    if bindings.keys() - {a[0] for a in actions}:
        raise ValueError("unknown binding")
    for name, label, category, context in actions:
        chords = ", ".join(sorted(bindings.get(name, [])))
        route = "rebindable " + context + ("; preset examples: " + chords if chords else "; no literal binding found")
        state = category + " / " + label
        if name in ("edit.undo", "edit.redo"):
            state = "focused history including Board, Paper and Editing"
        add("action:" + name, label, loc("keymap.cpp", '{"' + name + '",'), route, state,
            "effective chord, focus and postcondition", tests.get("action:" + name) or fixture("editor", "command palette: Ctrl+K"))

    code = files["editor_commands.cpp"]
    catalog = set(re.findall(r'"(\w+)"', re.search(r'kConsoleCommands\[\] = \{([^}]*)\}', code)[1]))
    scopes = {verb: domain for domain, names in DOMAINS.items() for verb in names.split()}
    direct = {m[1]: m[0] for m in re.finditer(r'\b(?:c|t\[0\]) == "(\w+)"', code)}
    related = {"sketchcircle": fixture("hci", "sketchcircle -2"), "manual": "external browser (not driven)"}
    for verb in sorted(catalog | direct.keys()):
        if verb.startswith("sketch"):
            handler = next(n for n, text in files.items() if n.startswith("sketch") and n != "sketch_pad.cpp" and '"' + verb + '"' in text)
            owner = loc(handler, '"' + verb + '"')
        else:
            owner = loc("editor_commands.cpp", direct[verb])
        route = "Console" + ("; help catalogue" if verb in catalog else "; absent from help catalogue")
        add("command:" + verb, verb, owner, route, scopes[verb], "arguments, refusal and state change", related.get(verb))
    palette = files["command_palette.cpp"]
    for table in re.findall(r'const Curated \w+\[\] = \{(.*?)\};', palette, re.S):
        for label, category, command in re.findall(r'\{"([^"]+)", "([^"]+)", "[^"]*", "([^"]+)"\}', table):
            key = "command:" + command.split()[0]
            add("palette:" + command, label, loc("command_palette.cpp", '{"' + label + '",'),
                "palette > " + command, category + " / " + rows[key][4], "name collision and activation",
                fixture("editor", "command palette: Ctrl+K"))
    return rows


def render(rows):
    lines = ["\t".join(FIELDS)] + ["\t".join(rows[key]) for key in sorted(rows)]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = render(inventory())
    if not args.check:
        sys.stdout.buffer.write(text.encode("utf8"))
        return 0
    old = FROZEN.read_text(encoding="utf8")
    if old == text:
        print("0846 inventory matches")
        return 0
    sys.stderr.writelines(difflib.unified_diff(old.splitlines(True), text.splitlines(True), "0846", "current"))
    return 1


if __name__ == "__main__":
    sys.exit(main())
