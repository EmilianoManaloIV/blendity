"""Check the first-sync worksheet and links without opening an editor."""

import csv
import io
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
GUIDE = ROOT / "docs/guides/live-link-125.md"
PROFILES = {
    "Unity": ("Built-in", "URP", "HDRP"),
    "Unreal": ("Lumen", "Static lighting", "Path tracing"),
    "Godot": ("Forward+", "Mobile", "Compatibility"),
    "Blender": ("EEVEE", "Cycles"),
}


def check_presets(data):
    rows = csv.reader(io.StringIO(data))
    if next(rows, []) != ["destination", "profile", "route", "fallback"]:
        raise ValueError("Wrong preset columns")
    remaining = {(app, profile) for app, group in PROFILES.items() for profile in group}
    for app, profile, route, fallback in rows:
        if (app, profile) not in remaining:
            raise ValueError(f"Unexpected or duplicate profile {app} {profile}")
        remaining.remove((app, profile))
        if route not in ("native", "imported", "live"):
            raise ValueError(f"Unknown route {route}")
        if route == "imported" and (app != "Unity" or profile == "HDRP"):
            raise ValueError("Use a qualified color-page example")
        if fallback != ("preview" if route == "live" else "live"):
            raise ValueError(f"Unexpected fallback for {profile}")
    if remaining:
        raise ValueError(f"Missing profiles {sorted(remaining)}")


def check_links():
    guide = GUIDE.read_text(encoding="utf-8")
    for link in re.findall(r"\]\(([^)]+)\)", guide):
        path, _, anchor = link.partition("#")
        target = GUIDE.parent / path
        if not target.is_file():
            raise ValueError(f"Broken guide link {link}")
        if anchor:
            headings = re.findall(r"^## (.+)$", target.read_text(encoding="utf-8"), re.M)
            if anchor not in [h.lower().replace(" ", "-") for h in headings]:
                raise ValueError(f"Missing section {link}")
    for app in PROFILES:
        name = app.lower()
        readme = (ROOT / "bridges" / name / "README.md").read_text(encoding="utf-8")
        if f"### {app}\n" not in guide or f"](../../docs/guides/{GUIDE.name}#{name})" not in readme:
            raise ValueError(f"Missing entry point for {app}")
    if f"](guides/{GUIDE.name})" not in (ROOT / "docs/LIVELINK.md").read_text(encoding="utf-8"):
        raise ValueError("Missing protocol entry point")


if __name__ == "__main__":
    source = (HERE / "presets.csv").read_text(encoding="utf-8")
    check_links()
    check_presets(source)
    for broken in (source.splitlines()[0], source + source.splitlines()[1],
                   source.replace("Unreal,Lumen,live", "Unreal,Lumen,imported")):
        try:
            check_presets(broken)
        except ValueError:
            continue
        raise RuntimeError("Invalid example accepted")
    check_presets(source)
    print("Guide links and 11 profiles passed, 3 invalid copies rejected, original rechecked")
