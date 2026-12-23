"""Compare native Godot harness captures with a pre-cleanup reference run."""
import argparse
from pathlib import Path

import accept
import native


def verify(run, reference):
    if run.samefile(reference):
        raise ValueError("use a separate pre-cleanup reference directory")
    for mode in ("generated", "explicit"):
        log = (run / (mode + ".log")).read_text(encoding="utf-8-sig")
        if any(marker in log for marker in ("ERROR:", "WARNING:", "material_get_instance_shader_parameters")):
            raise ValueError(f"{mode} renderer error")
        for marker in ("baseline 0", "edited 0", "released panels with 4 materials held"):
            if log.splitlines().count(marker) != 1:
                raise ValueError(f"{mode} missing or repeated {marker}")

    for stage, explicit in (("baseline", "base2"), ("edited", "edit2")):
        expected = accept.fixture()[stage]
        captures = []
        for directory in (run, reference):
            for name in (stage, explicit):
                path = directory / (name + ".json")
                raw = native.read(path)
                if raw["engine"] != "Godot":
                    raise ValueError(f"{path} wrong engine")
                state = native.normalize(raw)
                if not state["sharedMesh"]:
                    raise ValueError(f"{path} meshes are separate")
                for key in ("panel", "a", "b"):
                    errors = list(accept.compare(expected[key], state[key], f"states.{stage}.{key}", "Godot"))
                    if errors:
                        raise ValueError(f"{path} {errors}")
                for key in ("a", "b"):
                    del raw[key]["mesh"]
                    if raw[key]["t"][3::4] != [1]*3 + [-1]*3:
                        raise ValueError(f"{path} {key} tangent signs")
                if captures and raw != captures[0]:
                    raise ValueError(f"{path} differs from generated capture")
                captures.append(raw)
        print(stage, "shared mesh, panel, overrides and exact capture equality passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("reference", type=Path)
    args = parser.parse_args()
    verify(args.run, args.reference)
