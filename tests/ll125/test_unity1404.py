# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU checks of the disposable alarm observer. No native Unity receipts."""
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_unity1382 import SOURCE, method


class AlarmWindows(unittest.TestCase):
    def ordered(self, code, *steps):
        for step in steps:
            self.assertIn(step, code)
            code = code.split(step, 1)[1]

    def test_listeners_precede_apply_and_survive_disconnect(self):
        self.ordered(method("Connect"), 'if(Evidence.Enabled&&name=="controls")Evidence.Arm()',
                     'newLiveLinkApplier()', 'Applier.Hello()')
        self.ordered(method("Arm"), 'if(Generation==1)Bind()', 'CheckListeners()')
        self.ordered(method("Pump"), 'CheckListeners()', 'Applier.Apply(msg)', 'Evidence.Message(msg)')
        self.assertIn('CheckListeners()', method("Message"))
        self.ordered(method("Barrier"), 'L.Disconnect()', 'CheckListeners()', 'Generation++')
        self.ordered(method("End"), 'L.Disconnect()', 'Evidence.Finish()', 'EditorApplication.Exit(code)')
        self.ordered(method("Finish"), 'CheckListeners()', 'Require(cursor==callbacks.Count')
        bind = method("Bind")
        self.assertIn('new[]{"101","200"}', bind)
        self.assertNotRegex(bind, r'AddComponent<(?!G>)|\.Configure\(|\.Activate\(|Record\(|\.Invoke\(')
        self.assertIn('listeners.Count==2&&listeners.All(check=>check())', method("CheckListeners"))
        for check in ('group.isActiveAndEnabled', 'group.GroupId==id', 'group.bindings[0]==binding',
                      'binding.key=="alarm"', 'hooks.SequenceEqual(', 'Contains(actions[i])'):
            self.assertIn(check, bind)

    def test_sync_and_crossings_retain_separate_ordered_evidence(self):
        bind = method("Bind")
        for event in ("Enter", "Stay", "Exit", "Cancel"):
            self.assertIn(f'binding.{event.lower()}.AddListener(a=>Capture("{event}",a))', bind)
        self.ordered(bind, 'DateTime.UtcNow', 'tick.ToString()', 'group.GroupId,binding.key,kind,actor?', '}.Select(Str)',
                     'Trace("site="+siteIndex+""+row)', 'callbacks.Add(kind)', 'actor!=crossing||id!=target||siteIndex!=0')
        cross = method("Cross")
        self.ordered(cross, 'CheckListeners()', 'intfirst=callbacks.Count', 'Physics.Simulate(',
                     'callbacks.Skip(first).ToArray()', 'CheckListeners()',
                     'callbacks.Skip(cursor).Take(first-cursor).ToArray()',
                     'sync=mansion||Phase=="disabledReconnect"', 'raw.Append(window)',
                     'A(prior.Select(Str))', 'A(kinds.Select(Str))', '+syncData',
                     'audit.Accept(disabled,ready,retired,hit[0],otherActor,prior,kinds)',
                     'Gap(', 'cursor=callbacks.Count')
        self.assertNotRegex(cross, r'\.Distinct\(|\.OrderBy\(|callbacks.Clear\(')
        self.assertNotIn('Record("events"', method("Receipt"))

    def test_ready_alarm_and_retired_site_require_physical_checks(self):
        self.ordered(method("Observe"), 'Profiles()', 'if(name!="effects")Cross()', 'Publish(')
        self.ordered(method("Cross"), 'target=mansion?"101":"200"', '==slots[target]',
                     'e.id=="43"&&e.key=="alarm"&&e.purpose=="trigger"',
                     'status==BlendityVolumeStatus.Ready', 'Physics.OverlapSphere(', '.Contains(trigger)',
                     'Site(20+i,', 'mansion?newVGCallbackAudit():siteAudit',
                     '!group.Active&&group.Triggers.Length==0&&Effects(group).Length==0',
                     'Phase=="triggerOff"||Phase=="disabled"||Phase=="disabledReconnect"',
                     'if(ready)Record("events"', 'elseif(disabled&&retired&&audit.Proven&&!hit[0])Record("events"',
                     'elseGap(', 'elseGap(')
        self.ordered(method("Site"), 'Physics.RaycastAll(', 'Require(id!=20||name!="controls"',
                     'slots["200"].Triggers.Contains(', 'triggers.Length==0&&!',
                     'GetComponentsInChildren<Collider>().Any(c=>c.enabled&&c.isTrigger)')
        self.assertIn('name!="controls"', method("Receipt"))
        self.assertNotIn('Arm()', method("Prepare") + method("Reopen"))

    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell 7 required for in-memory C# checks")
    def test_audit_rejects_unproven_silence_and_corrupt_crossings(self):
        audit = SOURCE.split("public sealed class VGCallbackAudit", 1)[1].split("\n}", 1)[0]
        script = """
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System.Linq;
public sealed class VGCallbackAudit""" + audit + """
}
'@
$a = [VGCallbackAudit]::new()
$edges = @('Enter','Exit')
$a.Accept($true,$false,$true,$false,$false,@(),@())
foreach ($bad in @('','Enter','Exit','Exit,Enter','Enter,Enter,Exit','Enter,Stay,Exit','Enter,Cancel')) {
    $a.Accept($false,$true,$false,$true,$false,@(),($bad.Split(',', [StringSplitOptions]::RemoveEmptyEntries)))
    $a.Proven
}
$a.Accept($false,$false,$false,$true,$false,@(),$edges)
$a.Accept($false,$true,$false,$false,$false,@(),$edges)
$a.Accept($false,$true,$false,$true,$true,@(),$edges)
$a.Accept($false,$true,$false,$true,$false,@('Cancel'),$edges)
$a.Proven
$a.Accept($false,$true,$false,$true,$false,@(),$edges)
$a.Proven
$a.Accept($true,$true,$true,$false,$false,@(),@())
$a.Accept($true,$false,$false,$false,$false,@(),@())
$a.Accept($true,$false,$true,$true,$false,@(),@())
$a.Accept($true,$false,$true,$false,$false,@('Enter'),@())
$a.Accept($true,$false,$true,$false,$false,@(),@('Exit'))
$a.Accept($true,$false,$true,$false,$false,@(),@())
$a.Accept($true,$false,$true,$false,$false,@(),@())
$a.Accept($false,$true,$false,$true,$false,@(),@())
$a.Accept($false,$true,$false,$true,$false,@(),$edges)
"""
        run = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                             capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.splitlines(), ["False"] * 20 + ["True"] * 2 +
                         ["False"] * 5 + ["True", "True", "False", "True"])


if __name__ == "__main__":
    unittest.main()
