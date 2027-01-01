#!/usr/bin/env python3
"""The coverage map (task 0177, ADR 0056): every console command, keymap action and window against the tests that
exercise it, so a test that goes can be checked against what it was the last test of.

A console command counts as covered when a test calls `command("<name>` (or `"<name> ...` as a console line); a keymap
action when a test names its id or runs the console command run_action maps it to; a window when a test opens it
(`window <title>`, `dock_open(WindowKind::X)` or `WindowKind::X`). Usage, from the repository's blendity folder:

    python tools/test_coverage_map.py            # the table on stdout (Markdown), empty entries first
    python tools/test_coverage_map.py --check    # exit 1 when an entry is empty (CI can run it)
    python tools/test_coverage_map.py --check --widgets   # fail on any uncovered widget label (task 0251)
    python tools/test_coverage_map.py --check --widget-baseline   # require the tracked widget gaps to match (ADR 0166)
"""
import argparse
import collections
import json
import os
from pathlib import Path
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src", "editor")
TESTS = os.path.join(ROOT, "tests")
WIDGET_BASELINE = os.path.join(ROOT, "tools", "widget_coverage_baseline.json")
CONTROLS_SOURCE = "test_controls_1633.cpp"
CONTROLS_BUTTONS = "test_controls_1633_buttons.inl"

def read(p):
    with open(p, encoding="utf-8", errors="replace") as f: return f.read()

EXTERNAL = {"manual": "opens the manual in the browser: not driven by a test"}  # (listed, never counted empty)

def console_commands():
    t = read(os.path.join(SRC, "editor_commands.cpp"))
    body = t[t.index("void Editor::run_console_command("):]
    return sorted(set(re.findall(r'\bc == "([a-z_0-9]+)"', body)))

def keymap_actions():
    """The action ids, and for each the test-visible things its run_action branch does: a console command it runs, an
    Edit Mode tool or operator (`edittool x` / `editop x` on the console), a modal operator, a window it opens, a draw
    shape; a test that drives any of those covers the action."""
    t = read(os.path.join(SRC, "keymap.cpp"))
    ids = sorted(set(re.findall(r'\bb\("([a-z_.0-9]+)"', t)))
    body = t[t.index("bool Editor::run_action("):]
    branches = re.split(r'(?:else )?if \(id == "([a-z_.0-9]+)"\)', body)
    mapped = collections.defaultdict(list)
    for k in range(1, len(branches) - 1, 2):
        aid, text = branches[k], branches[k + 1]
        text = text.split("else if (id ==")[0]
        for m in re.finditer(r'command\("([a-z_]+)', text): mapped[aid].append(r'command\("' + m.group(1) + r'(["\s])')
        for m in re.finditer(r'(?:edit_tool|edit_op|modal_begin)\("([a-z_]+)"', text):
            mapped[aid].append(r'"(?:edittool|editop|modal) ' + m.group(1) + r'\b')
            mapped[aid].append(r'(?:edit_tool|edit_op|modal_begin)\("' + m.group(1) + r'"')
        for m in re.finditer(r"dock_open\(WindowKind::(\w+)\)", text): mapped[aid].append(r"WindowKind::" + m.group(1) + r"\b")
        if aid.startswith("draw."): mapped[aid].append(r'"draw ' + aid[5:] + r'\b')
    return ids, mapped

def windows():
    t = read(os.path.join(SRC, "editor.h"))
    m = re.search(r"enum class WindowKind \{([^}]*)\}", t)
    return [w.strip() for w in m.group(1).split(",") if w.strip() and w.strip() != "Count"]

def window_titles():
    """The module registry's rows (task 0235): kind -> title."""
    t = read(os.path.join(SRC, "modules.cpp"))
    rows = re.findall(r'\{WindowKind::(\w+), "([^"]+)"', t)
    return {k: title for k, title in rows}

def widgets():
    """Task 0251 (ADR 0085): the controls a test can drive by label through record_buttons - u.button(rect, "Label"),
    InspectorReflector fields br.field("Name" ...) / br.color / br.enumeration / br.text. A test covers one when it names the
    label (click_until(ed, "Label"), button_rect_for_test("Label"), "field:Name"). Widget checks are enabled by
    --widgets or --widget-baseline. The scan excludes button_grid labels and section headers."""
    out = set()
    for n in sorted(os.listdir(SRC)):
        if not n.endswith(".cpp"): continue
        t = read(os.path.join(SRC, n))
        for m in re.finditer(r'\bu\.button(?:_enabled)?\(\{[^}]*\},\s*"([^"\\%]{1,40})"', t): out.add(("button", m.group(1)))  # (the label as the second argument, not a format string)
        for m in re.finditer(r'\bbr\.(?:field|color|enumeration|text)\("([^"\\%]{1,40})"', t): out.add(("field", m.group(1)))
        # Face assignment uses a local rectangle that can move to the next row.
        for m in re.finditer(r'\bu\.button\(assign,\s*"([^"\\%]{1,40})"', t):
            out.add(("button", m.group(1)))
        # Workspace Control rows hold {id, label, detail, ...}. Only the label is a button.
        # Strip complete commented calls too. Preserve quoted URLs in descriptions.
        source = without_comments(t)
        for call in re.finditer(r'\bworkspace_controls\(\s*\w+,\s*"[^"]+",\s*\{(.*?)\}\s*\)\s*;', source, re.S):
            rows = call.group(1)
            for label in re.findall(r'\{\s*"[^"]+"\s*,\s*"([^"\\%]{1,40})"\s*[,}]', rows):
                out.add(("button", label))
    return sorted(out)  # (the Tools window's section headers are labels with a hover press, not in button_rects: no row for them yet)

def reach_rows():
    """Task 0290: the console-reach table in tests/test_editor.cpp - a verb and the control that reaches it."""
    t = read(os.path.join(TESTS, "test_editor.cpp"))
    m = re.search(r"kConsoleReach\[\] = \{(.*?)\n\};", t, re.S)
    if not m: return []
    return re.findall(r'\{"([^"]+)", "[^"]*", "([^"]+)"\}', m.group(1))

def test_sources():
    """Mirror the test source lists in build.sh and build.bat."""
    root = Path(TESTS)
    patterns = ("*.cpp", "ac123/test_*.cpp", "ll125/test_[0-9][0-9][0-9][0-9].cpp",
                "vg124/test_[0-9][0-9][0-9][0-9].cpp",
                "vg124/journeys/*.cpp", "vg124/baked/*.cpp", "vg124/accessibility/*.cpp",
                "artist126/*/a126_*.cpp")
    for pattern in patterns:
        for path in sorted(root.glob(pattern)):
            if path.is_file():
                yield path.relative_to(root).as_posix()
    # This file is compiled through its parent, not by the *.cpp glob.
    parent = root / CONTROLS_SOURCE
    if parent.is_file() and (root / CONTROLS_BUTTONS).is_file():
        source = without_comments(read(parent))
        if (re.search(r'^\s*#include\s+"test_controls_1633_buttons\.inl"', source, re.M)
                and re.search(r'\brun_controls_1633_buttons\s*\(\s*\)\s*;', source)):
            yield CONTROLS_BUTTONS

CPP_STRING = r'"(?:\\.|[^"\\])*"'
CPP_LITERAL = (r'R"(?P<delimiter>[^()\s\\]{0,16})\((?s:.*?)\)(?P=delimiter)"|'
               + CPP_STRING + r"|(?<!\w)'(?:\\.|[^'\\\n])*'")
CPP_TOKEN = re.compile(CPP_LITERAL + r'|[(){}]')
TEST_CALL = re.compile(CPP_LITERAL + r'|\btest\s*\(\s*(?P<title>(?:' + CPP_STRING + r'\s*)+),')

def without_comments(text):
    return re.sub(CPP_LITERAL + r'|/\*.*?\*/|//[^\n]*',
                  lambda m: ' ' if m[0].startswith(('/', 'R"')) else m[0], text, flags=re.S)

def delimited(text, start, opening, closing):
    """Read one call or block, ignoring delimiters inside quoted literals."""
    depth = 1
    for token in CPP_TOKEN.finditer(text, start):
        if token[0] == opening:
            depth += 1
        elif token[0] == closing:
            depth -= 1
            if not depth:
                return text[start:token.start()]
    return ""

def test_index():
    """Index literal registrations. Named callbacks need their own evidence."""
    tests = {}
    for n in test_sources():
        t = without_comments(read(os.path.join(TESTS, n)))
        for m in TEST_CALL.finditer(t):
            if m["title"] is not None:
                title = "".join(s[1:-1] for s in re.findall(CPP_STRING, m["title"]))
                tests[n, title, m.start()] = delimited(t, m.end(), "(", ")")
    return tests

def interaction_labels(body):
    """Recognize the 1633 event helpers, keeping button and field names distinct.

    A recorded rectangle, a tooltip or a menu lookup alone is not an interaction.
    The field helpers enter values, choose a menu item or press a toggle and
    check the resulting state. Only the first argument identifies the field.
    """
    labels = set()
    for match in re.finditer(r'\bp\.click\(\s*"([^"\\]+)"\s*(?:,\s*"button")?\s*\)', body):
        label = match[1]
        labels.add(("field", label[6:]) if label.startswith("field:") else ("button", label))
    for field in re.findall(r'\b(?:p\.(?:set|toggle|pick|number|read_back|color)|channel)'
                            r'\(\s*"field:([^"\\]+)"\s*,', body):
        labels.add(("field", field))
    for field in re.findall(r'\bp\.change_swatch\(\s*"field:([^"\\]+)"\s*\)', body):
        labels.add(("field", field))
    for label in re.findall(r'\bbutton1633_click\(\s*ed,\s*button1633_preference\(\s*ed,\s*"([^"\\]+)"'
                            r'(?:,\s*\d+)?\s*\)\s*\)', body):
        labels.add(("button", label))
    # A loop of checkbox labels shares one click. Follow the loop variable,
    # not the other widget names in the same test.
    for values, loop in re.findall(r'for\s*\(const auto \*label\s*:\s*\{([^}]+)\}\)\s*\{([^}]*)\}', body):
        if re.search(r'\bp\.click\(label\)', loop):
            labels.update(("field", name) for name in re.findall(r'"field:([^"]+)"', values))
    # A generated layout name and the avatar checklist each identify a specific
    # button. Keep the layout prefix's trailing space as part of the key.
    if re.search(r'\bclick\("Delete " \+ std::string\("[^"]+"\)\)', body):
        labels.add(("button", "Delete "))
    if re.search(r'c\.label == "Fix" && c\.r\.y == y\) fix = c\.r;'
                 r'(?:(?!\bfix\s*=).)*?\bp\.press\(fix\)', body, re.S):
        labels.add(("button", "Fix"))
    for label, target in re.findall(r'\bed\.button_rect_for_test\("([^"]+)",\s*(\w+)\)', body):
        if re.search(r'\bbutton1633_click\(ed,\s*' + re.escape(target) + r'\)', body):
            labels.add(("button", label))
    return labels

def library_interactions(tests, evidence):
    """Only the registered Libraries fixture drives the Preferences download."""
    text = without_comments(read(os.path.join(TESTS, "test_editor.cpp")))
    fixture = re.search(r'\bstruct LibraryDownloadTests\s*\{', text)
    editor = re.search(r'\bvoid run_editor_tests\(\)\s*\{', text)
    if not fixture or not editor:
        return
    if not re.search(r'\b(?:bl::)?LibraryDownloadTests::run\(\);', delimited(text, editor.end(), "{", "}")):
        return
    source = delimited(text, fixture.end(), "{", "}")
    check = re.search(r'\bstatic void check\([^)]*\)\s*\{', source)
    run = re.search(r'\bstatic void run\(\)\s*\{', source)
    if not check or not run:
        return
    body = delimited(source, check.end(), "{", "}")
    # The earlier click at the same coordinates tests the disabled control.
    # Require the enabled click and its request, not just a rectangle lookup.
    request = re.search(r'button_rect_for_test\("Download\.\.\.",\s*download\)'
                        r'.*?\bx = download\.x \+ download\.w / 2,\s*y = download\.y \+ download\.h / 2'
                        r'.*?switch_libraries\(true\);(?:(?!switch_libraries\(false\);).)*?'
                        r'r34_click\(ed,\s*x,\s*y\);\s*CHECK\s*\(([^;]*)\)\s*;', body, re.S)
    # Only a positive term in a flat conjunction proves the request was set.
    if not request or re.search(r'[()?]|\|\|', request[1]):
        return
    if "ed.upd_.want_libs" not in [term.strip() for term in request[1].split("&&")]:
        return
    start = fixture.end() + run.end()
    end = start + len(delimited(source, run.end(), "{", "}"))
    for key, test in tests.items():
        if (key[0] == "test_editor.cpp" and start <= key[2] < end
                and re.fullmatch(r'\s*\[\]\s*\{\s*check\([^;]*\);\s*\}\s*', test)):
            evidence[key] = {("button", "Download...")}

def editor_interactions(tests):
    """Only associate a helper's actions with tests that actually call it."""
    sources = {CONTROLS_SOURCE, CONTROLS_BUTTONS}
    helpers = {}
    for source in {key[0] for key in tests if key[0] in sources}:
        text = without_comments(read(os.path.join(TESTS, source)))
        for match in re.finditer(r'^void (\w+)\((?:Controls &p(?:, [^)]*)?|bool parent)\) \{(.*?)^\}',
                                 text, re.M | re.S):
            helpers[match[1]] = match[2]
    evidence = {}
    for key, body in tests.items():
        if key[0] not in sources:
            continue
        pending, seen = [body], set()
        labels = evidence[key] = set()
        while pending:
            current = pending.pop()
            labels.update(interaction_labels(current))
            for name, flag in re.findall(r'\b(\w+)\s*\(\s*(true|false)?', current):
                if name not in helpers or (name, flag) in seen:
                    continue
                seen.add((name, flag))
                helper = helpers[name]
                # A call with one flag only exercises that side of the scale button.
                if flag:
                    helper = re.sub(r'parent\s*\?\s*("[^"]+")\s*:\s*("[^"]+")',
                                    r'\1' if flag == "true" else r'\2', helper)
                pending.append(helper)
    if any(key[0] == "test_editor.cpp" for key in tests):
        library_interactions(tests, evidence)
    return evidence

def read_widget_baseline():
    with open(WIDGET_BASELINE, encoding="utf-8") as f:
        entries = json.load(f)
    if not isinstance(entries, list):
        raise ValueError("expected an array of [kind, label] entries")
    keys = set()
    for index, entry in enumerate(entries, start=1):
        if (not isinstance(entry, list) or len(entry) != 2 or entry[0] not in ("button", "field")
                or not isinstance(entry[1], str) or not entry[1]):
            raise ValueError(f"entry {index} must be [kind, label] with kind 'button' or 'field' and a nonempty label")
        kind, label = entry
        key = (kind, label)
        if key in keys:
            raise ValueError(f"duplicate widget key at entry {index}: {kind} {label!r}")
        keys.add(key)
    return keys

def check_widget_baseline(widget_empty):
    try:
        known = read_widget_baseline()
    except (OSError, ValueError) as error:
        print(f"Invalid widget coverage baseline {WIDGET_BASELINE}: {error}", file=sys.stderr)
        return False
    new = widget_empty - known
    stale = known - widget_empty
    for kind, label in sorted(new):
        print(f"New uncovered widget: {kind} {label!r}", file=sys.stderr)
    for kind, label in sorted(stale):
        print(f"Stale widget baseline entry: {kind} {label!r}", file=sys.stderr)
    return not (new or stale)

def main():
    parser = argparse.ArgumentParser(description="List the tests that cover required routes and widget labels.",
                                     allow_abbrev=False)
    parser.add_argument("--check", action="store_true", help="fail on uncovered required routes")
    widget_mode = parser.add_mutually_exclusive_group()
    widget_mode.add_argument("--widgets", action="store_true", help="with --check, fail on any uncovered widget")
    widget_mode.add_argument("--widget-baseline", action="store_true",
                             help="with --check, fail when uncovered widgets differ from the tracked baseline")
    args = parser.parse_args()
    if args.widget_baseline and not args.check:
        parser.error("--widget-baseline requires --check")
    tests = test_index()
    rows = []  # (kind, name, [tests])
    def users(patterns, excluded=(), literal=""):
        found = []
        rx = re.compile("|".join(patterns))
        for key, text in tests.items():
            if key not in excluded and literal in text and rx.search(text): found.append(key[1])
        return found
    for c in console_commands():
        rows.append(("command", c, users([r'(?:command|run_console_command)\((?:std::string\(|strprintf\()?"' + re.escape(c) + r'["\s]'], literal=c)))
    ids, mapped = keymap_actions()
    for a in ids:
        rows.append(("action", a, users(['"' + re.escape(a) + '"'] + mapped.get(a, []))))
    titles = window_titles()
    for w in windows():
        pats = [r"WindowKind::" + w + r"\b"]
        if w in titles: pats.append(r'"window ' + re.escape(titles[w]) + '"')
        rows.append(("window", w, users(pats)))
    rows = [(k, n, ts if n not in EXTERNAL else ["(" + EXTERNAL[n] + ")"]) for k, n, ts in rows]
    reach = reach_rows()  # (task 0290: a verb's control, by the table test)
    for verb, path in reach:
        rows.append(("reach", verb + " -> " + path.split(">")[-1], users([r"kConsoleReach"])))
    widget_rows = []
    widget_empty = set()
    interactions = editor_interactions(tests)
    for kind, label in widgets():
        pats = [r'click_until\([^,]+,\s*"' + re.escape(label) + r'"', r'button_rect_for_test\("' + re.escape(label) + r'"', r'"field:' + re.escape(label) + r'"', r'"menu:' + re.escape(label) + r'"']
        if kind == "button":
            pats.append(r'focus_first_in\(fixture\.rect\("' + re.escape(label) + r'"\)\)')
            # The floating pane test looks up this rectangle through its local find helper.
            # Require the click too, so a visibility check alone cannot cover it.
            if label == "Assign to Faces":
                pats = [
                    r'(?s:ui\.button_rects\.find\(name\).*?\bfind\("Assign to Faces",\s*assign\)'
                    r'.*?for\s*\(auto\s+event\s*:\s*\{(?:R34ET::MouseMove,\s*)?'
                    r'R34ET::MouseDown,\s*R34ET::MouseUp\}\)\s*'
                    r'step\(\{r34_mouse\(event,\s*assign\.x[^,;()]*,\s*assign\.y[^,;()]*\)\}\))'
                ]
            if label == "Download...":
                pats = []
        test_users = users(pats, excluded=interactions, literal=label) if pats else []
        test_users.extend(key[1] for key, labels in interactions.items() if (kind, label) in labels)
        widget_rows.append(("widget:" + kind, label, test_users))
        if not test_users:
            widget_empty.add((kind, label))
    empty = [r for r in rows if not r[2]]
    rows = rows + widget_rows
    print("| kind | name | tests | first test |")
    print("|---|---|---|---|")
    for kind, name, ts in sorted(rows, key=lambda r: (len(r[2]) > 0, r[0], r[1])):
        first = ts[0] if ts else "-"
        if len(first) > 70: first = first[:67] + "..."
        print(f"| {kind} | `{name}` | {len(ts)} | {first} |")
    print()
    print(f"{len(rows) - len(widget_rows)} entries, {len(empty)} empty; {len(widget_rows)} widgets, {len(widget_empty)} not driven by label; {len(tests)} tests read",
          flush=args.widget_baseline)
    failed = args.check and (bool(empty) or (args.widgets and bool(widget_empty)))
    if args.widget_baseline:
        failed = not check_widget_baseline(widget_empty) or failed
    return int(failed)

if __name__ == "__main__":
    sys.exit(main())
