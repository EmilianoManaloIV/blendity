# SPDX-License-Identifier: GPL-2.0-or-later
"""Static Unreal volume integration checks. Native behavior needs Unreal automation."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[4]
SOURCE = ROOT / "bridges/unreal/BlendityLiveLink/Source"
GROUP = SOURCE / "BlendityVolumes"
HEADER = (GROUP / "Public/BlendityVolumeGroup.h").read_text(encoding="utf-8")
RUNTIME = (GROUP / "Private/BlendityVolumeGroup.cpp").read_text(encoding="utf-8")
EDITOR = (SOURCE / "BlendityLiveLink/Private/BlendityLinkVolumes.cpp").read_text(encoding="utf-8")


def body(method):
    return RUNTIME.split("ABlendityVolumeGroup::" + method + "(", 1)[1].split("\n}", 1)[0]


class VolumeContract(unittest.TestCase):
    def test_adr_hall_approval_covers_effective_profile(self):
        adr = next((ROOT / "docs/decisions").glob("0209-*.md"))
        hall = next(json.loads(line) for line in adr.read_text(encoding="utf-8").splitlines()
                    if line.startswith('{"t":"vg1","op":"set","group":"12"'))
        effect = hall["effects"][0]
        self.assertEqual(effect["fields"]["gain"], {"type": "number", "value": 0.5})
        approval = body("MatchesApproval")
        for source, prop in (("id", "ProfileId"), ("purpose", "Purpose"), ("key", "Key"),
                             ("version", "Version"), ("fields", "FieldsJson")):
            self.assertIn(source, effect)
            self.assertIn("Effect." + prop, approval)
            self.assertIn("E." + prop, EDITOR)
        self.assertIn('vg1::encode(Effect["fields"])', EDITOR)
        self.assertIn("Pin.GroupId != GroupId", approval)
        self.assertIn("Match || !Pin.bEnabled", approval)
        self.assertIn("Approved.FieldsJson.Equals(Effect.FieldsJson, ESearchCase::CaseSensitive)", approval)
        self.assertIn("!MatchesApproval(Effect)", body("IsEffectBound"))
        self.assertIn("!IsEffectBound(Effect)", body("Notify"))

    def test_blueprint_handlers_are_recipient_specific(self):
        routes = {}
        for line in body("Adapter").splitlines():
            target = re.search(r"Recipient = ERecipient::(\w+)", line)
            if target:
                recipient = target[1]
            route = re.search(r'Purpose == TEXT\("(\w+)"\)\) return &(On\w+)', line)
            if route:
                routes[route[1]] = (recipient, route[2])
                self.assertRegex(HEADER, rf"BlueprintAssignable,.* FBlendityWeight {route[2]};")
        self.assertEqual(routes, {
            "audio": ("Listener", "OnAudio"), "post_processing": ("Camera", "OnPostProcess"),
            "water": ("Camera", "OnWater"), "environment": ("Camera", "OnWeather"),
            "navigation": ("Actor", "OnNavigation"), "streaming": ("Actor", "OnStreaming"),
        })
        self.assertIn("Handler->IsBound()", body("IsEffectBound"))
        self.assertLess(body("Notify").index("if (Recipient != Expected) continue;"),
                        body("Notify").index("Handler->Broadcast"))

    def test_one_actor_visit_and_cell_retirement(self):
        tick = body("Tick")
        self.assertLess(tick.index("!bCellLoaded"), tick.index("GetOverlappingComponents"))
        self.assertIn("bCellLoaded", body("UpdateCollision"))
        self.assertIn("UpdateCollision()", body("SetCellLoaded"))
        self.assertIn("ResetVisits()", body("SetCellLoaded"))
        self.assertIn("Depths.FindOrAdd(Target)", RUNTIME)
        self.assertLess(tick.index("union_depth"), tick.index("State.advance"))
        self.assertEqual(tick.count("State.advance"), 1)
        self.assertIn("OnCancel", body("ResetVisits"))
        self.assertIn("Generation != VisitGeneration", tick)

    def test_only_explicit_bake_can_spawn_runtime_actor_and_keeps_local_data(self):
        preview, bake = EDITOR.split("FBlendityLinkApplier::BakeVolumes()", 1)
        self.assertIn("Preview->bIsEditorOnlyActor = true", preview)
        self.assertNotIn("SpawnActor<ABlendityVolumeGroup>", preview)
        self.assertIn("SpawnActor<ABlendityVolumeGroup>", bake)
        for prop in ("LocalBindings", "PinnedEffects", "bRequirePinnedBindings"):
            self.assertNotIn(prop, EDITOR)
            self.assertRegex(HEADER, rf"UPROPERTY\(EditAnywhere,.* {prop}\b")


if __name__ == "__main__":
    unittest.main()
