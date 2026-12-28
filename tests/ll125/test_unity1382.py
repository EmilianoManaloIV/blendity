# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU source controls for the disposable Unity probe. Native acceptance stays with Hub.

Pin the original snapshot and Freight route alongside supplemental queries,
trace journal fields to native observations or explicit gaps, enforce EOF before
reconnect and ack after observation, and guard offline reimport against network,
Play mode, stale saves and changed manual or generated identities.
"""
from pathlib import Path
import re
import unittest


PROBE = Path(__file__).resolve().parents[2] / "tools/ll125/volumes/probes/VGProbe.cs"
SOURCE = PROBE.read_text(encoding="utf8")


def method(name):
    # Match the closing brace at the declaration's indentation, ignoring JSON braces.
    match = re.search(r"^( +)(?:public )?static \w+(?:\[\])? " + name +
                      r"\([^\n]*?\)\s*\{(.*?)^\1\}", SOURCE, re.M | re.S)
    if not match:
        raise AssertionError(f"Missing probe method {name}")
    return re.sub(r"\s+", "", match[2])


class UnityVolumeControls(unittest.TestCase):
    def ordered(self, code, *steps):
        for step in steps:
            self.assertIn(step, code)
            code = code.split(step, 1)[1]

    def test_baseline_still_snapshots_before_supplement_and_ack(self):
        self.assertIn('Env("SUPPLEMENT")=="1"', SOURCE)
        self.ordered(method("Update"), "t!=tick", "varsnap=Snapshot()",
                     'File.WriteAllText(FileAt(f+".json"),snap)', 'if(Evidence.Enabled)Evidence.Baseline()',
                     'File.WriteAllText(FileAt(f+".ok"),"")')
        self.assertIn('tick==2&&name!="mixed"?Edited()', method("Snapshot"))
        self.assertIn('name=="freight"?48:', method("Edited"))
        self.ordered(method("Baseline"), "Physics.SyncTransforms()", "Physics.RaycastAll(",
                     "h.collider==independent", 'Record("mixed"', "tick==2)Cross()")
        self.ordered(method("Cross"), "Physics.OverlapSphere(", ".Contains(sensor)", "Physics.Simulate(")

    def test_raw_provenance_precedes_journal(self):
        record = method("Record")
        self.ordered(record, "Create(FileAt(raw),details)", "File.AppendAllText(")
        for field in "engine case phase tick session generation pid raw data".split():
            self.assertIn(fr'\"{field}\":', record)
        self.assertIn("FileMode.CreateNew", method("Create"))
        self.assertIn("File.Move(", method("Publish"))

    def test_controls_and_callbacks_require_native_observers(self):
        self.ordered(method("Site"), "Physics.RaycastAll(", "L.Applier.Objects.TryGetValue(",
                     "hits.Any(h=>h.collider==c)", "c.isTrigger", "cisMeshCollider")
        for event in ("enter", "stay", "exit", "cancel"):
            self.assertIn(f"binding.{event}.AddListener(", method("Bind"))
        self.ordered(method("Cross"), "callbacks.Count", "Site(20+i,", "Physics.Simulate(",
                     "callbacks.Skip(first)", 'Record("toggles"', "if(ready)", 'Record("events"', "Gap(")
        self.ordered(method("Profiles"), "Effects(group)", "Row(group.GroupId,effect.id)", "Gap(")

    def test_legacy_hello_and_received_traffic(self):
        self.ordered(method("Connect"), "Applier.Hello()", "Evidence.Begin(hello)", "Write(hello,")
        self.ordered(method("Begin"), 'name=="legacy"', 'hello.Replace(",\\"vg\\":1","")')
        self.ordered(method("Pump"), "Applier.Apply(msg)", "Evidence.Message(msg)")
        self.ordered(method("Cross"), 'Record("legacy"', "L.Messages>0", "L.Applier.Objects.Count>0", "Gap(")

    def test_stale_barriers_and_early_done_are_rejected(self):
        self.ordered(method("Prepare"), '!Directory.Exists(Dir(""))', '!File.Exists(FileAt("done.txt"))',
                     '!File.Exists(FileAt("unity.closed"))', '!Directory.EnumerateFiles(root,"unity-*.ok").Any()')
        self.assertIn('tick!=(name=="mixed"?7:3)', method("Update"))
        self.assertIn("tick==plan.phases.Length+1", method("Barrier"))

    def test_eof_and_new_stream_before_next_generation(self):
        # Read readiness alone can also mean a reset. Only an actual EOF qualifies.
        self.assertRegex(SOURCE.split("bool Eof", 1)[1].split(";", 1)[0], r'\.Read\([^;\n]*?\)\s*==\s*0|\.ReadByte\(\)\s*(?:<\s*0|==\s*-1)')
        self.ordered(method("Barrier"), "L.Eof", "L.Disconnect()", 'Publish(FileAt("unity.closed"),Token)',
                     "Generation++", "state=0")
        self.ordered(method("Update"), "Evidence.Barrier()", 'Generation==2?"port2.txt":"port.txt"',
                     "L.Connect(port)", "t!=tick", "Evidence.Observe()")
        self.ordered(method("Connect"), "newTcpClient(", "newLiveLinkStream()", "newLiveLinkApplier()")
        self.ordered(method("Observe"), "Receipt()", "Wall()", "Cross()", 'Publish(FileAt("unity-"+tick+".ok"),Token)', "tick++")

    def test_offline_stops_before_play_and_network(self):
        self.assertIn("Application.isBatchMode", SOURCE)
        self.assertIn(".blendity-smoke-project", SOURCE)
        self.ordered(method("Start"), "if(!Safe)", "if(Evidence.Prepare())return;", "EditorApplication.EnterPlaymode()")
        prepare = method("Prepare")
        self.ordered(prepare, "LiveLinkClient.Held=true", 'Env("OFFLINE")=="1"', "if(Offline)",
                     "tick=4", "Generation=0", "Reopen()", "Wall()", "returntrue;", "EditorApplication.update+=Update")
        offline = prepare.split("if(Offline)", 1)[1].split("returntrue;", 1)[0] + method("Reopen")
        self.assertNotRegex(offline, r'EnterPlaymode|\.Connect\(|Publish\(|SaveScene\(')
        self.ordered(method("Reopen"), "seal.pid!=Pid", "seal.session==plan.reconnectedSession",
                     "seal.sha==Digest(ScenePath)", "seal.sha==Digest(FileAt(CopyPath))",
                     "AssetDatabase.ImportAsset(", "ForceSynchronousImport", "EditorSceneManager.OpenScene(",
                     "!LiveLinkClient.Busy", "!L.Connected")

    def test_saved_wall_rejects_replacement_movement_and_managed_control(self):
        wall = method("Wall")
        self.ordered(wall, "owner.PackedBoxes.Distinct().Count()==66", "Identity(owner.transform)",
                     "Identity(generated)", "if(!Offline)", "EditorSceneManager.SaveScene(",
                     "GetGlobalObjectIdSlow(local)", "id==manualId", "manual==local",
                     "Solid(local,owner.transform,newVector3(.125f,0,0)", "Require(!managed",
                     "tick>=3&&i%11==0?.25f:0", "owner.PackedBoxIds[i]==(i+1).ToString()",
                     "Solid(box,generated,newVector3(x,i/11+.5f,0),newVector3(.75f,.75f,.25f))",
                     "File.Copy(ScenePath,", 'Record("wall"')
        self.ordered(method("Solid"), "box.enabled", "!box.isTrigger", "box.center==center", "box.size==size")


if __name__ == "__main__":
    unittest.main()
