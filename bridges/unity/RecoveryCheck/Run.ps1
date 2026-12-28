# SPDX-License-Identifier: GPL-2.0-or-later
# Run in fresh pwsh. Compile the actual dependency-free Unity storage code and
# simulate Unity's interrupted publish in a private disposable directory.
$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot '../com.blendity.livelink/Editor/RecoveryBundle.cs'
$test = @"
namespace Blendity.LiveLink
{
    public static class RecoveryCheck
    {
        static int checks;
        static void Check(bool condition, string label)
        {
            if (!condition) throw new InvalidOperationException(label);
            checks++;
        }

        static void Reject(Action attempt, string label)
        {
            try { attempt(); }
            catch (IOException) { checks++; return; }
            throw new InvalidOperationException(label);
        }

        public static int Run(string root)
        {
            string path = Path.Combine(root, "room.asset"), side = path + ".meta";
            string pack = Path.Combine(root, "Recovery", "room.recovery");
            const string identity = "guid: 0a381d460a39a69479e2177dc877a1ff";
            byte[] mesh = new byte[174815];
            new Random(1316).NextBytes(mesh);
            File.WriteAllBytes(path, mesh);
            File.WriteAllText(side, identity);
            string data = RecoveryBundle.Digest(path), meta = RecoveryBundle.Digest(side);
            File.AppendAllText(path, "edit");
            Reject(() => RecoveryBundle.Pack(path, pack, data, meta), "edited mesh admitted");
            File.WriteAllBytes(path, mesh);
            File.AppendAllText(side, "edit");
            Reject(() => RecoveryBundle.Pack(path, pack, data, meta), "edited metadata admitted");
            File.WriteAllText(side, identity);
            string digest = RecoveryBundle.Pack(path, pack, data, meta);
            Check(RecoveryBundle.Same(path, data, meta), "original changed on pack");
            Reject(() => RecoveryBundle.Pack(path, pack, data, meta), "overwrote a package");
            Check(RecoveryBundle.Digest(pack) == digest, "conflict changed package");

            string restored = Path.Combine(root, "reopened.asset");
            string restoredMeta = restored + ".meta";
            Action restore = () => RecoveryBundle.Restore(restored, pack, digest, data, meta);
            File.WriteAllText(restoredMeta, "foreign");
            Reject(restore, "foreign metadata overwritten");
            Check(File.ReadAllText(restoredMeta) == "foreign" && !File.Exists(restored), "partial conflict");
            // Simulate interruption after metadata publication, before mesh publication.
            File.WriteAllText(restoredMeta, identity);
            restore();
            Check(RecoveryBundle.Same(restored, data, meta), "reopened package lost GUID or bytes");
            File.WriteAllText(restored, "local edit");
            Reject(restore, "overwrote local edit");
            Check(File.ReadAllText(restored) == "local edit", "changed local edit");
            File.Delete(restored);
            File.Delete(restoredMeta);
            restore();
            Check(RecoveryBundle.Same(restored, data, meta), "fresh restore lost GUID or bytes");

            const long start = 1000, due = start + 7L * 86400;
            bool Expire(long now, int days, Func<bool> authority) =>
                RecoveryBundle.Expire(pack, digest, start, now, days, authority);
            Check(!RecoveryBundle.Expire(pack, digest, start, due, 7, () => true, () => false), "stale session at expiry");
            Check(!Expire(start - 1, 0, () => true), "clock rollback");
            Check(!Expire(due - 1, 7, () => true), "expired early");
            Check(!Expire(due, 8, () => true), "ignored changed retention");
            Check(!Expire(due, -1, () => true), "accepted invalid retention");
            Check(!Expire(due, 7, () => false), "ignored revoked local authority");
            Check(!Expire(due, 7, () => { File.AppendAllText(pack, "edited"); return true; }),
                "deleted package changed during final authorization");
            Check(!Expire(due, 7, () => true), "deleted edited package");
            Reject(() => RecoveryBundle.Verify(pack, digest, data, meta), "accepted corrupt package");
            File.WriteAllBytes(pack, new byte[7]);
            Reject(() => RecoveryBundle.Verify(pack, RecoveryBundle.Digest(pack), data, meta), "accepted truncated header");
            File.Delete(pack);
            digest = RecoveryBundle.Pack(path, pack, data, meta);
            Check(Expire(due, 7, () => true) && !File.Exists(pack), "expected expiry at seven days");
            Check(RecoveryBundle.Same(path, data, meta), "expiry touched native pair");
            return checks;
        }
    }
}
"@
Add-Type -TypeDefinition ((Get-Content -LiteralPath $source -Raw) + "`n" + $test)
$leaf = 'scratch-' + [guid]::NewGuid().ToString('N')
$root = (New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot $leaf)).FullName
try {
    $count = [Blendity.LiveLink.RecoveryCheck]::Run($root)
    Write-Output "$count Unity RecoveryBundle checks passed"
} finally {
    $actual = (Resolve-Path -LiteralPath $root).Path
    if ($actual -eq (Join-Path $PSScriptRoot $leaf)) {
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
}
