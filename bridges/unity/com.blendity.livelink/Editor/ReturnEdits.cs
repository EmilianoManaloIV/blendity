// SPDX-License-Identifier: GPL-2.0-or-later
// Editor-only, read-only sampling. Blendity validates and commits the entire proposal.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        [Serializable]
        sealed class ReturnChange
        {
            public string target, field, @base, value;
        }

        [Serializable]
        sealed class ReturnPacket
        {
            public string t = "ll125_proposal", feature = "edits", kind = "proposal";
            public int v = 1, version = 1;
            public string project, origin, sequence, scene, peer, session;
            public ReturnChange[] changes;
        }

        sealed class ReturnSource
        {
            public long Id;
            public string Target;
            public GameObject Object;
            public Mesh Geometry;
            public int[] Indices;
            public int VertexCount;
            public Transform Parent;
            public Material Paint;
            public readonly Dictionary<string, ReturnChange> Fields = new Dictionary<string, ReturnChange>();
        }

        readonly Dictionary<long, ReturnSource> editSources = new Dictionary<long, ReturnSource>();
        readonly Dictionary<string, ReturnSource> editTargets = new Dictionary<string, ReturnSource>();
        static LiveLinkApplier offlineEditor;
        string editScene, editPeer, editSession, editSequence;
        ulong highestSequence, consumedSequence;
        string editNotice = "";
        bool liveTransforms;
        double nextSample;

        string PendingKey => "Blendity.1097." + editScene;
        string OfflineKey => PendingKey + "/offline";

        partial void Offer1097(Dictionary<string, int> features) { features["edits"] = 1; }

        static bool Positive(string value)
        {
            return ulong.TryParse(value, NumberStyles.None, CultureInfo.InvariantCulture, out var n)
                && n > 0 && value[0] != '0';
        }

        static bool EditTarget(string key, string scene)
        {
            if (key.Length > 518) return false;
            var parts = key.Split('/');
            if (parts.Length != 5 || parts[0] != "v1" || parts[1] != scene) return false;
            foreach (string part in parts)
            {
                if (part.Length == 0 || part.Length > 128) return false;
                foreach (char c in part)
                    if (!(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' ||
                          c >= '0' && c <= '9' || c == '_' || c == '-')) return false;
            }
            return true;
        }

        bool Managed(ReturnSource s)
        {
            if (s.Object == null || root == null || !s.Object.transform.IsChildOf(root)
                || EditorUtility.IsPersistent(s.Object) || !Objects.TryGetValue(s.Id, out var current)
                || current != s.Object) return false;
            var link = current.GetComponent<BlendityLink>();
            return link != null && link.Id == s.Id;
        }

        static string Numbers(params float[] values)
        {
            var b = new StringBuilder("[");
            foreach (float f in values)
            {
                if (float.IsNaN(f) || float.IsInfinity(f)) return null;
                if (b.Length > 1) b.Append(',');
                b.Append(f.ToString("R", CultureInfo.InvariantCulture));
            }
            return b.Append(']').ToString();
        }

        // Small, readable, temporary meshes only. Never instantiate or mutate a shared asset.
        static string Vertices(ReturnSource s, bool baseline)
        {
            var filter = s.Object.GetComponent<MeshFilter>();
            var mesh = filter == null ? null : filter.sharedMesh;
            if (mesh == null || EditorUtility.IsPersistent(mesh) || !mesh.isReadable ||
                mesh.subMeshCount != 1 || mesh.GetTopology(0) != MeshTopology.Triangles || mesh.vertexCount < 3 || mesh.vertexCount > 64 ||
                mesh.GetIndexCount(0) == 0 || mesh.GetIndexCount(0) > 384) return null;
            var indices = mesh.triangles;
            if (baseline) { s.Geometry = mesh; s.VertexCount = mesh.vertexCount; s.Indices = indices; }
            if (mesh != s.Geometry || mesh.vertexCount != s.VertexCount || indices.Length != s.Indices.Length) return null;
            for (int i = 0; i < indices.Length; i++)
                if (indices[i] != s.Indices[i]) return null;
            var points = mesh.vertices;
            var values = new float[points.Length * 3];
            for (int i = 0; i < points.Length; i++)
            {
                values[i * 3] = points[i].x;
                values[i * 3 + 1] = points[i].y;
                values[i * 3 + 2] = points[i].z;
            }
            return Numbers(values);
        }

        string SampleReturn(ReturnSource s, string field, bool baseline)
        {
            var go = s.Object;
            var tr = go.transform;
            switch (field)
            {
                case "transform":
                    if (baseline) s.Parent = tr.parent;
                    if (s.Parent != tr.parent && !s.Fields.ContainsKey("hierarchy")) return null;
                    var p = tr.localPosition;
                    var q = tr.localRotation;
                    var scale = tr.localScale;
                    return Numbers(p.x, p.y, p.z, q.x, q.y, q.z, q.w, scale.x, scale.y, scale.z);
                case "hierarchy":
                    if (tr.parent == root) return "root";
                    foreach (var parent in editSources.Values)
                        if (parent.Object != null && parent.Object.transform == tr.parent && Managed(parent))
                            return parent.Target;
                    return null;
                case "light":
                    var lamp = go.GetComponent<Light>();
                    return lamp == null ? null : Numbers(lamp.intensity, lamp.range);
                case "camera":
                    var cam = go.GetComponent<Camera>();
                    return cam == null || cam.orthographic ? null :
                        Numbers(cam.fieldOfView, cam.nearClipPlane, cam.farClipPlane);
                case "material":
                    var renderer = go.GetComponent<Renderer>();
                    var mat = renderer == null ? null : renderer.sharedMaterial;
                    if (mat == null || EditorUtility.IsPersistent(mat)) return null;
                    if (baseline) s.Paint = mat;
                    if (mat != s.Paint) return null;
                    string property = mat.HasProperty("_BaseColor") ? "_BaseColor" : "_Color";
                    if (!mat.HasProperty(property)) return null;
                    var color = mat.GetColor(property);
                    return Numbers(color.r, color.g, color.b, color.a);
                case "collider":
                    var box = go.GetComponent<BoxCollider>();
                    if (box == null) return null;
                    var c = box.center;
                    var size = box.size;
                    return Numbers(c.x, c.y, c.z, size.x, size.y, size.z, box.isTrigger ? 1 : 0);
                case "mesh": return Vertices(s, baseline);
                default: return null;
            }
        }

        void ResetReturns()
        {
            editSources.Clear();
            editTargets.Clear();
            editSequence = null;
            liveTransforms = false;
        }

        void ImportBase(Dictionary<string, object> j)
        {
            string target = j.GetString("target"), field = j.GetString("field");
            string revision = j.GetString("base"), sequence = j.GetString("sequence");
            if (Scene.StartsWith("live_", StringComparison.Ordinal) || !Positive(revision) || !Positive(sequence) || !EditTarget(target, Scene)
                || !long.TryParse(j.GetString("id"), NumberStyles.None, CultureInfo.InvariantCulture, out var id)
                || id <= 0 || !Objects.TryGetValue(id, out var go)) return;
            ulong incoming = ulong.Parse(sequence, CultureInfo.InvariantCulture);
            if (incoming < highestSequence || incoming <= consumedSequence) return;
            if (editSequence != null && sequence != editSequence) ResetReturns();
            if (!editSources.TryGetValue(id, out var source))
            {
                if (editSources.Count >= 1024 || editTargets.ContainsKey(target)) return;
                source = new ReturnSource { Id = id, Target = target, Object = go };
                if (!Managed(source)) return;
                editSources.Add(id, source);
                editTargets.Add(target, source);
            }
            if (source.Target != target || !Managed(source)) return;
            if (source.Fields.TryGetValue(field, out var old) &&
                ulong.Parse(old.@base) >= ulong.Parse(revision)) return;
            source.Fields.Remove(field);
            var value = SampleReturn(source, field, true);
            if (value == null) return;
            highestSequence = incoming;
            editSequence = sequence;
            source.Fields[field] = new ReturnChange { target = target, field = field, @base = revision, value = value };
        }

        ReturnPacket Pending()
        {
            var json = SessionState.GetString(PendingKey, "");
            return json.Length == 0 ? null : JsonUtility.FromJson<ReturnPacket>(json);
        }

        void Acknowledge(Dictionary<string, object> j)
        {
            var packet = Pending();
            if (packet == null || packet.origin != Peer || SessionState.GetString(OfflineKey, "") != ""
                || j.GetString("kind") != "ack" || j.GetNumber("version") != 1 ||
                j.GetString("project") != editScene || j.GetString("origin") != editPeer ||
                j.GetString("sequence") != packet.sequence || !Positive(j.GetString("revision"))) return;
            string status = j.GetString("status");
            switch (status)
            {
                case "review": editNotice = "Awaiting Blendity review"; return;
                case "applied": case "unchanged": case "replay": case "conflict":
                case "invalid": case "forbidden": case "rejected": case "disabled":
                    SessionState.EraseString(PendingKey);
                    SessionState.EraseString(OfflineKey);
                    // Conflicts and validation failures may leave the sender receipt unchanged.
                    if (status == "applied" || status == "unchanged" || status == "replay" || status == "rejected")
                        consumedSequence = Math.Max(consumedSequence, ulong.Parse(packet.sequence, CultureInfo.InvariantCulture));
                    bool resume = liveTransforms && (status == "applied" || status == "unchanged");
                    ResetReturns(); // A subset may have committed. Require fresh authoritative fields.
                    liveTransforms = resume;
                    editNotice = "Blendity returned " + status;
                    break;
            }
        }

        partial void Receive1097(LiveLinkMessage m, ref bool handled)
        {
            offlineEditor = null;
            if (m.Type == "sync" || m.Type == "play") ResetReturns();
            if (m.Type != "ll125_edit_base" && m.Type != "ll125_ack")
            {
                // Invalidate before legacy imports. Never classify a remote write as a local edit.
                switch (m.Type)
                {
                    case "material": case "texture": case "ll125_material": case "ll125_materials":
                        foreach (var entry in editSources.Values) entry.Fields.Remove("material");
                        break;
                    case "ll125_lights":
                        if (long.TryParse(m.Json.GetString("owner"), out long owner) &&
                            editSources.TryGetValue(owner, out var lamp)) lamp.Fields.Remove("light");
                        break;
                    case "pose":
                        foreach (var item in m.Json.GetList("bones"))
                            if (item is List<object> bone && bone.Count > 0 && bone[0] is double id &&
                                editSources.TryGetValue((long)id, out var node)) node.Fields.Remove("transform");
                        break;
                    case "object": case "delete":
                        // Creating or removing a parent can reparent already linked children.
                        foreach (var entry in editSources.Values) entry.Fields.Remove("hierarchy");
                        if (editSources.TryGetValue(m.Json.GetId("id"), out var removed))
                        {
                            editSources.Remove(removed.Id);
                            editTargets.Remove(removed.Target);
                        }
                        break;
                    case "transform": case "light": case "camera": case "mesh":
                    case "deform": case "collider": case "colliderSet":
                        if (editSources.TryGetValue(m.Json.GetId("id"), out var s))
                            s.Fields.Remove(m.Type == "deform" ? "mesh" : m.Type == "colliderSet" ? "collider" : m.Type);
                        break;
                }
                return;
            }
            handled = true;
            var j = m.Json;
            if (!Bound || Playing || j.GetString("feature") != "edits" || j.GetNumber("v") != 1 ||
                j.GetString("scene") != Scene || j.GetString("peer") != Peer || j.GetString("session") != Session)
                return;
            if (editSession != Session || editScene != Scene || editPeer != Peer)
            {
                ResetReturns();
                highestSequence = consumedSequence = 0;
                editSession = Session;
                editScene = Scene;
                editPeer = Peer;
            }
            if (m.Type == "ll125_ack") Acknowledge(j);
            else ImportBase(j);
        }

        bool CurrentReturnSession => Bound && !Playing && !EditorApplication.isPlayingOrWillChangePlaymode
            && editScene == Scene && editPeer == Peer && editSession == Session;

        void SendReturn(ReturnPacket packet)
        {
            if (!CurrentReturnSession || packet == null || packet.project != Scene || editSequence == null) return;
            bool staged = SessionState.GetString(OfflineKey, "") != "";
            if (!staged && packet.origin != Peer)
            {
                editNotice = "Peer changed. Check the earlier batch in Blendity before discarding.";
                return;
            }
            foreach (var change in packet.changes)
            {
                if (!editTargets.TryGetValue(change.target, out var s) || !Managed(s)
                    || !s.Fields.ContainsKey(change.field))
                {
                    editNotice = "Waiting for matching linked fields";
                    return;
                }
            }
            // Only an unsent offline batch may acquire a new origin. Keep its original field bases.
            if (staged)
            {
                packet.origin = packet.peer = Peer;
                packet.sequence = editSequence;
            }
            packet.session = Session;
            var line = JsonUtility.ToJson(packet);
            if (Encoding.UTF8.GetByteCount(line) >= 4096)
            {
                editNotice = "Batch exceeds the new session limit";
                return;
            }
            SessionState.SetString(PendingKey, line);
            SessionState.EraseString(OfflineKey);
            editNotice = LiveLinkClient.SendExtension(this, line)
                ? "Sent batch " + packet.sequence + " for review" : "Batch retained for retry";
        }

        void CaptureReturns(bool transformsOnly, bool offline)
        {
            if (editSequence == null || Pending() != null || Playing || EditorApplication.isPlayingOrWillChangePlaymode)
                return;
            var selected = Selection.gameObjects;
            if (selected.Length > 32) { editNotice = "Select at most 32 objects"; return; }
            var changes = new List<ReturnChange>();
            var seen = new HashSet<long>();
            foreach (var go in selected)
            {
                var link = go == null ? null : go.GetComponent<BlendityLink>();
                if (link == null || !editSources.TryGetValue(link.Id, out var s) || s.Object != go
                    || !Managed(s) || !seen.Add(s.Id)) continue;
                foreach (var old in s.Fields.Values)
                {
                    if (transformsOnly && (old.field != "transform" || s.Parent != go.transform.parent)) continue;
                    var value = SampleReturn(s, old.field, false);
                    if (value == null)
                    {
                        editNotice = "Unsupported change to " + old.field + ". Refresh the linked object.";
                        return;
                    }
                    if (value != old.value)
                        changes.Add(new ReturnChange { target = s.Target, field = old.field, @base = old.@base, value = value });
                }
            }
            if (changes.Count == 0) { editNotice = "No changed linked fields selected"; return; }
            var packet = new ReturnPacket {
                scene = editScene, project = editScene, origin = editPeer, peer = editPeer,
                session = editSession, sequence = editSequence, changes = changes.ToArray()
            };
            var line = JsonUtility.ToJson(packet);
            if (Encoding.UTF8.GetByteCount(line) >= 4096)
            {
                editNotice = "Batch exceeds 4095 bytes. Select fewer objects.";
                return;
            }
            SessionState.SetString(PendingKey, line);
            editNotice = "Offline edits staged for retry";
            if (offline) SessionState.SetString(OfflineKey, "staged");
            else SendReturn(packet);
        }

        partial void Inspect1097()
        {
            if (!CurrentReturnSession) return;
            var packet = Pending();
            if (packet != null)
            {
                EditorGUILayout.LabelField("Pending Unity edits " + packet.sequence);
                if (GUILayout.Button("Retry pending edits")) SendReturn(packet);
                if (GUILayout.Button("Discard pending edits"))
                {
                    SessionState.EraseString(PendingKey);
                    SessionState.EraseString(OfflineKey);
                    ResetReturns();
                    editNotice = "Local queue cleared. Refresh before sending again.";
                }
            }
            else if (editSequence != null)
            {
                if (GUILayout.Button("Send selected edits")) CaptureReturns(false, false);
                liveTransforms = GUILayout.Toggle(liveTransforms, "Send selected transforms continuously");
                if (liveTransforms && EditorApplication.timeSinceStartup >= nextSample)
                {
                    nextSample = EditorApplication.timeSinceStartup + 0.25;
                    CaptureReturns(true, false);
                }
            }
            if (editNotice.Length != 0) EditorGUILayout.LabelField(editNotice);
        }

        partial void Close1097()
        {
            liveTransforms = false;
            offlineEditor = editSequence == null ? null : this;
        }

        [MenuItem("Tools/Blendity/Stage selected offline edits")]
        static void StageOffline1097()
        {
            if (offlineEditor == null || offlineEditor.Bound) return;
            offlineEditor.CaptureReturns(false, true);
            Debug.Log(offlineEditor.editNotice);
        }
    }
}
