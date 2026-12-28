# SPDX-License-Identifier: GPL-2.0-or-later
# Isolated PowerShell process. Compile production C# with explicit native seams.
param([Parameter(Mandatory)][string]$JoinExe)
$ErrorActionPreference = 'Stop'
$editor = Resolve-Path "$PSScriptRoot/../../../../bridges/unity/com.blendity.livelink/Editor"
$catalog = Get-Content -Raw "$editor/LiveLinkCatalog.cs"
function Get-CatalogMethod([string]$signature) {
    $start = $catalog.IndexOf("        $signature(", [StringComparison]::Ordinal)
    if ($start -lt 0) { throw "Missing $signature" }
    $end = $catalog.IndexOf("`n        }", $start, [StringComparison]::Ordinal)
    if ($end -lt 0) { throw "Incomplete $signature" }
    return $catalog.Substring($start, $end + 10 - $start)
}
$adapter = @"
using System;
using System.Collections.Generic;
using System.Text;
using Json = System.Collections.Generic.Dictionary<string, object>;
namespace Blendity.LiveLink {
public class Probe {
    readonly ReceiverSession receiver = new ReceiverSession("unity-a");
    readonly SyncScope scope;
    public Probe() {
        scope = new SyncScope(new string('a',32)+"/"+new string('b',32)+"/"+new string('c',32), receiver);
    }
    public string Hello() {
        return Encoding.UTF8.GetString(scope.Hello(Encoding.UTF8.GetBytes("{\"t\":\"client\"}"), "urp")).TrimEnd();
    }
    string Peer => receiver.Peer;
    string Session => receiver.Session;

    // Native state and socket stand-ins. No Unity APIs or local preferences.
    const string localKey = "fixture";
    static class Hash128 { public static string Compute(string key) => new string('d',32); }
    static class LiveLinkClient {
        public static bool SendCatalog(Probe p, string line) {
            if (!p.receiver.Matches((Json)MiniJson.Parse(line,true))) throw new Exception("wrong binding");
            p.lines.Add(line);
            return true;
        }
    }
    readonly List<string> lines = new List<string>();
    bool Current() => catalogRevision != null && scope.Ready;
    class Owner {
        public int GetInstanceID() => 5;
        public static bool operator !(Owner o) => o == null;
    }
    readonly Dictionary<long,Owner> Objects = new Dictionary<long,Owner>{{17,new Owner()}};
    readonly HashSet<long> participants = new HashSet<long>{17};
    readonly Dictionary<long,string> removals = new Dictionary<long,string>();
    readonly Dictionary<int,long> liveOwners = new Dictionary<int,long>();
    string catalogRevision, inventoryReceipt;
    int days, expectedObjects = 1, nextMaintenance = 1;
    bool Deleted(long id) => false;
    bool Unlinked(long id) => false;
    void NativeInventory() {}
    void InvalidateCatalog() { throw new Exception("catalog invalidated"); }
$(Get-CatalogMethod 'bool Submit')
$(Get-CatalogMethod 'void AcceptCatalog')
    public string[] Run(string[] frames) {
        var stream = new LiveLinkStream();
        var data = Encoding.UTF8.GetBytes(string.Join("\n",frames));
        stream.Feed(data,data.Length);
        receiver.Receive(stream.Next());
        scope.Bind(stream.Next().Json);
        if (stream.Next()!=null || lines.Count!=0) throw new Exception("early inventory");
        stream.Feed(new byte[]{10},1);
        var j = stream.Next().Json;
        var ids = scope.Inventory(j);
        if (!ids.SetEquals(participants) || stream.PendingBytes!=0) throw new Exception("membership");
        AcceptCatalog(j,ids,"10/17");
        if (days!=7 || inventoryReceipt!="10/17" || nextMaintenance!=0 || lines.Count!=1 ||
            liveOwners[5]!=17) throw new Exception("ready");
        removals[17]="1";
        if (!Submit("reverse",17) || !Submit("cancel",17)) throw new Exception("submission");
        return lines.ToArray();
    }
}
}
"@
$temp = Join-Path ([IO.Path]::GetTempPath()) "$([guid]::NewGuid()).cs"
try {
    Set-Content -LiteralPath $temp -Value $adapter
    Add-Type -Path @("$editor/MiniJson.cs","$editor/LiveLinkStream.cs","$editor/SyncScope.cs",$temp)
    $probe = [Blendity.LiveLink.Probe]::new()
    $hello = $probe.Hello()
    $frames = $hello | & $JoinExe emit unity-a socket-1 two_way 10
    if ($LASTEXITCODE -ne 0) { throw "Unity sender failed" }
    $reply = $probe.Run($frames)
    @($hello) + $reply | & $JoinExe reverse unity-a socket-1 two_way 10
    if ($LASTEXITCODE -ne 0) { throw "Unity reply failed" }
    Write-Output 'Unity framing, scope and catalog methods passed (native and socket doubles)'
} finally {
    Remove-Item -LiteralPath $temp
}
