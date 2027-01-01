// SPDX-License-Identifier: GPL-2.0-or-later
// Applies Live Link messages (docs/LIVELINK.md) to the open scene: the objects live under a root "Blendity Live Link"
// and carry a BlendityLink with their Blendity id; nothing else in the scene is touched. Live Link sends glTF's axes
// (Blendity's left-handed Y up mirrored in X): mirroring back gives Unity's - Blendity's own numbers - exactly.
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        public const string RootName = "Blendity Live Link";
        public readonly Dictionary<long, GameObject> Objects = new Dictionary<long, GameObject>();
        public readonly Dictionary<string, int> Counts = new Dictionary<string, int>();
        public bool Playing { get; private set; }

        readonly Dictionary<long, long> parents = new Dictionary<long, long>();
        readonly Dictionary<long, HashSet<long>> children = new Dictionary<long, HashSet<long>>();
        readonly Dictionary<long, int[]> slots = new Dictionary<long, int[]>();
        readonly Dictionary<long, GlbMesh> meshes = new Dictionary<long, GlbMesh>();
        readonly Dictionary<long, string> topology = new Dictionary<long, string>();
        readonly Dictionary<long, Mesh> appliedMeshes = new Dictionary<long, Mesh>();
        readonly Dictionary<int, Material> materials = new Dictionary<int, Material>();
        readonly Dictionary<int, string> toonFields = new Dictionary<int, string>();
        readonly Dictionary<string, Texture2D> textures = new Dictionary<string, Texture2D>();
        readonly Dictionary<int, Texture2D> texByKey = new Dictionary<int, Texture2D>();  // (round 377: from PNG bytes)
        readonly Dictionary<int, Dictionary<string, object>> materialMsgs = new Dictionary<int, Dictionary<string, object>>();
        HashSet<long> seen;
        int expectedObjects;
        readonly HashSet<long> importedBases = new HashSet<long>();
        readonly HashSet<long> skippedBases = new HashSet<long>();
        HashSet<long> snapshotOwners;
        int expectedBases = -1;
        int ResolvedBases => importedBases.Count + skippedBases.Count;
        bool receivedSnapshot, initialImport;

        // A snapshot registers the objects before its worker finishes the GLBs.
        // A count of committed base meshes is independent of texture, LOD and bake delivery.
        internal bool InitialImport => initialImport;
        bool DeferredWork => meshStale.Count != 0 || colliderStale.Count != 0 || pendingLabels.Count != 0 ||
            receiver.HasPendingTransfer || bindings.Count != 0 || deadlines.Count != 0;

        public string ImportProgress
        {
            get
            {
                if (!receivedSnapshot) return "";
                if (seen != null)
                    return "Registering objects " + seen.Count + (expectedObjects < 0 ? "" : " / " + expectedObjects);
                string count = importedBases.Count + (expectedBases < 0 ? "" : " / " + expectedBases);
                if (skippedBases.Count != 0)
                    count += " (" + skippedBases.Count + " skipped)";
                if (incidents.Keys.Any(key => key.Item1 == journal && key.Item3 == 0 &&
                    participants.Contains(key.Item2) && !retired.Contains(key.Item2)))
                    return "Meshes applied " + count + "\nReview mesh recovery below";
                if (expectedBases >= 0 && ResolvedBases < expectedBases)
                    return "Applying meshes " + count;
                if (DeferredWork)
                    return "Meshes applied " + count + "\nFinishing colliders and assets";
                return "Meshes applied " + count;
            }
        }

        void TrackBase(long id, GameObject go)
        {
            if (!receivedSnapshot || !appliedMeshes.TryGetValue(id, out var mesh) || !mesh ||
                OwnMesh(go) != mesh || go.GetComponent<BlendityLink>().MeshFrozen) return;
            skippedBases.Remove(id);
            importedBases.Add(id);
            if (expectedBases >= 0 && ResolvedBases > expectedBases) expectedBases = -1;
        }

        void SkipBase(long id)
        {
            if (!receivedSnapshot || !(seen ?? snapshotOwners).Contains(id)) return;
            importedBases.Remove(id);
            skippedBases.Add(id);
            if (expectedBases >= 0 && ResolvedBases > expectedBases) expectedBases = -1;
        }

        void ChangeMembership(long id)
        {
            importedBases.Remove(id);
            skippedBases.Remove(id);
            snapshotOwners?.Remove(id);
            // A delta carries no replacement total for the old snapshot.
            if (seen == null) expectedBases = -1;
        }
        const long MaxSceneId = 9007199254740991L; // MiniJson stores numeric IDs as doubles.
        Transform root;
        readonly UnityEngine.SceneManagement.Scene origin;

        readonly ReceiverSession receiver;
        public string Peer { get { return receiver.Peer; } }
        public string Scene { get { return receiver.Scene; } }
        public string Session { get { return receiver.Session; } }
        public bool Bound { get { return receiver.Bound; } }
        public string Pipeline { get; private set; }
        internal string Report { get { return receiver.Report; } }

        internal static string CurrentPipeline()
        {
            var asset = GraphicsSettings.currentRenderPipeline;
            if (!asset) return "builtin";
            switch (asset.GetType().Name)
            {
                case "UniversalRenderPipelineAsset": return "urp";
                case "HDRenderPipelineAsset": return "hdrp";
                default: return "custom";
            }
        }

        // Optional modules share this instance, never static importer state.
        partial void Offer1092(Dictionary<string, int> features);
        partial void Receive1092(LiveLinkMessage m, ref bool handled);
        partial void Close1092();
        partial void Inspect1092();
        partial void Offer1093(Dictionary<string, int> features);
        partial void Receive1093(LiveLinkMessage m, ref bool handled);
        partial void Close1093();
        partial void Inspect1093();
        partial void Offer1094(Dictionary<string, int> features);
        partial void Receive1094(LiveLinkMessage m, ref bool handled);
        partial void Close1094();
        partial void Inspect1094();
        partial void Offer1095(Dictionary<string, int> features);
        partial void Receive1095(LiveLinkMessage m, ref bool handled);
        partial void Close1095();
        partial void Inspect1095();
        partial void Offer1096(Dictionary<string, int> features);
        partial void Receive1096(LiveLinkMessage m, ref bool handled);
        partial void Close1096();
        partial void Inspect1096();
        partial void Offer1097(Dictionary<string, int> features);
        partial void Receive1097(LiveLinkMessage m, ref bool handled);
        partial void Close1097();
        partial void Inspect1097();
        partial void Offer1098(Dictionary<string, int> features);
        partial void Receive1098(LiveLinkMessage m, ref bool handled);
        partial void Close1098();
        partial void Inspect1098();
        partial void Resolve1093(int key, Material existing, ref Material incoming);

        internal byte[] Hello()
        {
            var features = receiver.Features;
            features["ack"] = 1;
            if (Pipeline == "builtin" || Pipeline == "urp")
            {
                features["assets"] = 1;
                features["atlas"] = features["bake127"] = 1;
            }
            Offer1092(features);
            Offer1093(features);
            Offer1094(features);
            Offer1095(features);
            Offer1096(features);
            Offer1097(features);
            Offer1098(features);
            return ProjectHello(LiveLinkDiscovery.Hello("Unity " + Application.unityVersion));
        }

        internal bool Matches(Dictionary<string, object> json) { return receiver.Matches(json); }

        internal void InspectModules()
        {
            Inspect1092();
            Inspect1093();
            Inspect1094();
            Inspect1095();
            Inspect1096();
            Inspect1097();
            Inspect1098();
        }

        void CloseModules()
        {
            ResetBulk();
            Close1092();
            Close1093();
            Close1094();
            Close1095();
            Close1096();
            Close1097();
            Close1098();
        }

        internal void CloseReceiver()
        {
            AbortMansionCapture();
            ClearPreview();
            receiver.Clear();
            CloseModules();
        }

        public LiveLinkApplier() : this(false) { }

        internal LiveLinkApplier(bool deferRoot)
        {
            const string peerKey = "Blendity.LiveLink.Peer";
            string saved = UnityEditor.SessionState.GetString(peerKey, "");
            receiver = new ReceiverSession(saved.Length == 0 ? null : saved);
            if (saved.Length == 0) UnityEditor.SessionState.SetString(peerKey, Peer);
            Pipeline = CurrentPipeline();
            origin = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
            GameObject go = null;
            foreach (var candidate in origin.GetRootGameObjects())
            {
                if (candidate.name != RootName) continue;
                if (go != null) throw new System.InvalidOperationException("Multiple Live Link roots in active scene");
                go = candidate;
            }
            if (!go)
            {
                if (!deferRoot) CreateRoot();
                return;
            }
            root = go.transform;
            IndexVolumes();
            var claimed = new HashSet<string>(System.StringComparer.OrdinalIgnoreCase);
            foreach (var link in go.GetComponentsInChildren<BlendityLink>(true))
            {
                // Duplicating a linked hierarchy copies its serialized ownership records.
                // Traversal order must never decide which copy receives edits or deletes.
                if (link.transform == root || link.Id <= 0 || link.Id > MaxSceneId || Objects.ContainsKey(link.Id))
                    throw new System.InvalidOperationException("Invalid or duplicate BlendityLink ID " + link.Id +
                        ". Resolve the copied link before reconnecting.");
                for (int level = 0; level < MaxLevels; level++)
                {
                    string guid = link.MeshAssetGuid(level);
                    if (!string.IsNullOrEmpty(guid) && !claimed.Add(guid))
                        throw new System.InvalidOperationException("Multiple linked mesh slots claim " + guid +
                            ". Resolve the copied link before reconnecting.");
                }
                Objects.Add(link.Id, link.gameObject);
                if (!link.BakedPage || link.BakedDirectLights == null) continue;
                foreach (var lamp in link.BakedDirectLights)
                {
                    if (!lamp) continue;
                    lightUsers.TryGetValue(lamp, out int count);
                    lightUsers[lamp] = count + 1;
                }
            }
        }

        // Legacy delivery has no pairing acknowledgement to wait for.
        internal void CreateLegacyRoot()
        {
            if (scope == null) CreateRoot();
        }

        void CreateRoot()
        {
            if (!root) root = new GameObject(RootName).transform;
        }

        [System.Serializable]
        sealed class Receipt
        {
            public string t = "ll125_ack", feature, peer, scene, session, owner, revision, status;
            public int v = 1, version = 1;
        }

        readonly Dictionary<(long owner, int key), ulong> materialRevisions = new Dictionary<(long, int), ulong>();

        void Reply(LiveLinkMessage m, bool applied)
        {
            // Never emit a receipt for incomplete chunks or stale/unbound frames.
            if (LiveLinkClient.Applier != this || !receiver.Matches(m.Json)) return;
            var receipt = new Receipt {
                feature = m.Json.GetString("feature"), peer = Peer, scene = Scene, session = Session,
                owner = m.Json.GetString("owner"), revision = m.Json.GetString("revision"),
                status = applied ? "applied" : "rejected"
            };
            if (!LiveLinkClient.SendExtension(this, JsonUtility.ToJson(receipt)))
                receiver.Report = "Receipt could not be sent. Reconnect to refresh the session.";
        }

        bool AppliedMaterial(long owner, int key)
        {
            if (key <= 0 || !translated1093.TryGetValue(key, out var material) || !material ||
                !Objects.TryGetValue(owner, out var go) || !go || !slots.TryGetValue(owner, out var keys) ||
                keys.Length == 0 || !go.TryGetComponent<Renderer>(out var renderer)) return false;
            meshes.TryGetValue(owner, out var mesh);
            var assigned = renderer.sharedMaterials;
            bool found = false;
            for (int i = 0; i < assigned.Length; i++)
            {
                int slot = mesh == null ? i : mesh.Slots[i];
                if (keys[Mathf.Clamp(slot, 0, keys.Length - 1)] != key) continue;
                if (assigned[i] != material) return false;
                found = true;
            }
            return found;
        }

        public void Apply(LiveLinkMessage m)
        {
            if (mansion != null && (mansion.Frozen || m.Type == "sync" || m.Type == "ll125"))
                AbortMansionCapture();
            if (RouteProject(m)) return;
            if (m.Type == "ll125")
            {
                // Repeating the ready announcement must not reset revision checks.
                if (receiver.Matches(m.Json) && m.Json.GetNumber("v") == 1 && m.Json.GetBool("ready") &&
                    !m.Json.ContainsKey("bin")) return;
                if (Bound) CloseModules();
                materialRevisions.Clear();
                environmentRevision = 0;
                receiver.Receive(m);
                // The source sends the initial snapshot before its session announcement.
                if (Bound && Pipeline != "custom")
                    foreach (long id in slots.Keys) AssignMaterials(id);
                return;
            }
            if (m.Type == "sync") ResetBulk(false);
            m = receiver.Receive(m);
            if (m == null) return;
            // Owner zero describes the scene, never an object or a probe.
            if (m.Type == "ll125_lights" && m.Json.GetDict("body").GetString("type") == "environment")
            {
                Reply(m, ApplyEnvironment(m));
                return;
            }
            if (m.Type == "ll125_assets" || m.Type == "ll125_atlas")
            {
                Reply(m, ApplyBulk(m));
                return;
            }
            if (m.Type == "ll125_lights" || m.Type == "ll125_materials" || m.Type == "ll125_material")
            {
                var frame = m.Json;
                bool light = m.Type == "ll125_lights";
                string type = light ? frame.GetDict("body").GetString("type") : "";
                var revisions = type == "probe_group" ? groupRevisions :
                    type == "probe" ? probeRevisions : lightRevisions;
                int key = (int)frame.GetNumber("key");
                if (!long.TryParse(frame.GetString("owner"), out long owner) || owner <= 0 ||
                    !ulong.TryParse(frame.GetString("revision"), out ulong revision) || revision == 0 ||
                    (light ? revisions.TryGetValue(owner, out var last) && revision <= last :
                        key <= 0 || key != frame.GetNumber("key") ||
                        !slots.TryGetValue(owner, out var keys) || System.Array.IndexOf(keys, key) < 0 ||
                        materialRevisions.TryGetValue((owner, key), out var prior) && revision <= prior))
                {
                    Reply(m, false);
                    return;
                }
                Dispatch(m);
                bool applied = light ? revisions.TryGetValue(owner, out var current) && current == revision :
                    resolvedKey1093 == key && AppliedMaterial(owner, key);
                if (!light && resolvedKey1093 == key) materialRevisions[(owner, key)] = revision;
                Reply(m, applied);
                return;
            }
            Dispatch(m);
        }

        void Dispatch(LiveLinkMessage m)
        {
            bool handled = false;
            CheckSceneTarget(m);
            // Invalidate return baselines even when another module consumes the update.
            Receive1097(m, ref handled);
            if (!handled) Receive1092(m, ref handled);
            if (!handled) Receive1093(m, ref handled);
            if (!handled) Receive1094(m, ref handled);
            if (!handled) Receive1095(m, ref handled);
            if (!handled) Receive1096(m, ref handled);
            if (!handled) Receive1098(m, ref handled);
            if (handled) return;
            string t = m.Type;
            if (t.StartsWith("ll125_", System.StringComparison.Ordinal))
            {
                receiver.Report = "No module handled this extension. Check bridge versions.";
                return;
            }
            int n;
            Counts.TryGetValue(t, out n);
            Counts[t] = n + 1;
            var j = m.Json;
            switch (t)
            {
                case "vg1": OnVolumeGroup(m); break;
                case "sync": BeginSync(j); break;
                case "sync_end": EndSync(j); break;
                case "play": Playing = j.GetBool("playing"); break;
                case "object": OnObject(j); break;
                case "transform": OnTransform(j); break;
                case "pose": OnPose(j); break;
                case "delete": Remove(j.GetId("id")); break;
                case "lightmap": ReadPage(j, m.Bin); break;
                case "lightmapdrop": DropPage(j.GetString("page")); break;
                case "lightmapbind": BindPage(j); break;
                case "mesh": OnMesh(j, m.Bin); break;
                case "deform": OnDeform(j, m.Bin); break;
                case "material": OnMaterial(j); break;
                case "texture": OnTexture(j, m.Bin); break;  // (round 377)
                case "weights": OnWeights(j); break;  // (round 378)
                case "clip": OnClip(j, m.Bin); break;  // (round 379: LiveLinkClips.cs)
                case "lod": OnLod(j); break;  // (round 380: LiveLinkWorld.cs)
                case "lodmesh": OnLodMesh(j, m.Bin); break;
                case "colliderSet": OnColliderSet(m); break;
                case "collider": OnCollider(j); break;
                case "lightvolume": OnLightVolume(j); break;  // (round 397)
                case "reflectionprobe": OnReflectionProbe(j); break;  // (round 401: LiveLinkWorld.cs)
                case "lightvolumebake": OnLightVolumeBake(j, m.Bin); break;  // (round 398)
                // Inferred rig and spring metadata never requests SDK components, even from older senders.
                case "avatar":
                case "springs": break;
                case "vrccomponents": OnVrcComponents(j); break;  // (round 402: LiveLinkVRChat.cs)
                case "light": OnLight(j); break;
                case "camera": OnCamera(j); break;
                case "world": OnWorld(j); break;  // (round 376: LiveLinkLook.cs)
                case "render": OnRender(j); break;
                case "filters": OnFilters(j); break;
                default: break;  // (unknown messages are ignored: the protocol grows by adding)
            }
        }

        // ------------------------------------------------------------ objects

        static Vector3 Position(float[] p) { return new Vector3(-p[0], p[1], p[2]); }
        static Quaternion Rotation(float[] q) { return new Quaternion(q[0], -q[1], -q[2], q[3]); }
        static Vector3 Scale(float[] s) { return new Vector3(s[0], s[1], s[2]); }

        void CheckOwner(long id)
        {
            if (!Objects.TryGetValue(id, out var go) || !go) return;
            var link = go.GetComponent<BlendityLink>();
            if (!link || link.Id != id || !root || !go.transform.IsChildOf(root) ||
                (scope != null && link.ProjectScope != journal))
                throw new System.InvalidOperationException("Linked object " + id + " changed ownership. Reconnect.");
        }

        static long SceneNumber(Dictionary<string, object> j, string key, bool optional = false)
        {
            if (optional && !j.ContainsKey(key)) return 0;
            double value = j.GetNumber(key, -1);
            if (value < (optional ? 0 : 1) || value > MaxSceneId || value != (long)value)
                throw new System.FormatException("Invalid Live Link " + key + ". Reconnect.");
            return (long)value;
        }

        void CheckSceneTarget(LiveLinkMessage m)
        {
            switch (m.Type)
            {
                case "object":
                    if (seen != null && (seen.Contains(SceneNumber(m.Json, "id")) ||
                        (expectedObjects >= 0 && seen.Count >= expectedObjects)))
                        throw new System.FormatException("Duplicate or unexpected object in Live Link snapshot.");
                    CheckOwner(SceneNumber(m.Json, "parent", true));
                    goto case "mesh";
                case "transform": case "delete": case "lod": case "lodmesh":
                case "deform": case "collider": case "colliderSet": case "weights":
                case "mesh":
                    CheckOwner(SceneNumber(m.Json, "id"));
                    break;
            }
        }

        void BeginSync(Dictionary<string, object> j)
        {
            initialImport = !receivedSnapshot;
            receivedSnapshot = true;
            importedBases.Clear();
            skippedBases.Clear();
            snapshotOwners = null;
            expectedBases = -1;
            expectedObjects = j.ContainsKey("objects") ? checked((int)SceneNumber(j, "objects", true)) : -1;
            foreach (var id in Objects.Keys)
                CheckOwner(id);
            // A paired snapshot can omit protected owners. Never reset their saved lighting or volume groups.
            if (scope == null)
            {
                ResetVolumeGroups();
                ResetLightmaps();
            }
            else
            {
                // Material frames precede membership. Discard all previous snapshot aliases
                // before any of those frames can target omitted renderers.
                slots.Clear();
                materialMsgs.Clear();
                materials.Clear();
                texByKey.Clear();
                toonFields.Clear();
                Close1093();
            }
            ResetColliderSets();
            seen = new HashSet<long>();
            Playing = j.GetBool("playing");
        }

        void EndSync(Dictionary<string, object> j)
        {
            if (seen == null) return;
            if (j.ContainsKey("baseMeshes"))
            {
                long count = SceneNumber(j, "baseMeshes", true);
                if (count > seen.Count || count < ResolvedBases)
                    throw new System.FormatException("Invalid Live Link base mesh count. Reconnect.");
                expectedBases = (int)count;
            }
            // A truncated snapshot cannot authorize pruning objects omitted from the stream.
            if (expectedObjects >= 0 && seen.Count != expectedObjects)
                throw new System.FormatException("Incomplete Live Link scene. Reconnect before deleting objects.");
            var gone = new List<long>();
            foreach (var id in Objects.Keys)
                if (!seen.Contains(id))
                    gone.Add(id);
            foreach (var id in Objects.Keys)
                CheckOwner(id);
            if (scope == null)
                foreach (var id in gone) Remove(id);
            FinishColliderSync();
            snapshotOwners = seen;
            seen = null;
        }

        GameObject Create(long id, Dictionary<string, object> j, string kind)
        {
            var go = new GameObject(j.GetString("name", "Object"));
            var link = go.AddComponent<BlendityLink>();
            link.Id = id;
            MarkCreated(id, link);
            link.Kind = kind;
            link.BoneOf = j.GetId("bone_of");
            if (kind == "mesh")
            {
                go.AddComponent<MeshFilter>();
                go.AddComponent<MeshRenderer>();
            }
            else if (kind == "light")
                go.AddComponent<Light>();
            else if (kind == "camera")
                go.AddComponent<Camera>().enabled = false;  // (it doesn't take over the Game view)
            go.transform.SetParent(root, false);
            return go;
        }

        void OnObject(Dictionary<string, object> j)
        {
            long id = j.GetId("id");
            if (seen != null)
                seen.Add(id);
            else if (!Objects.ContainsKey(id)) expectedBases = -1;
            string kind = j.GetString("kind", "empty");
            GameObject go;
            if (Objects.TryGetValue(id, out go) && go != null && go.GetComponent<BlendityLink>().Kind != kind)
            {
                Remove(id);
                go = null;
            }
            if (go == null)
            {
                go = Create(id, j, kind);
                Objects[id] = go;
            }
            // A trigger's fitting mesh remains after its collision component is turned off.
            // Do not infer visibility from a name, the collider state, or an empty material slot.
            if (kind == "mesh" && j.ContainsKey("renderMesh"))
            {
                var marker = go.GetComponent<BlendityLink>();
                var renderer = go.GetComponent<MeshRenderer>();
                bool hide = !j.GetBool("renderMesh", true);
                if (renderer && (hide || marker.HiddenHelper || marker.RendererHiddenByLink)) renderer.enabled = !hide;
                marker.HiddenHelper = hide && !j.GetBool("hasRenderer", false);
                marker.RendererHiddenByLink = hide && !marker.HiddenHelper;
                if (hide) slots.Remove(id);
            }
            // Older senders omit this key. Only an explicit false retires offline edits.
            if (!j.GetBool("hasCollider", true))
                RetireColliders(go, id);
            UpdateSourceLabel(go, j.GetString("name"));
            go.SetActive(j.GetBool("active", true));
            SetParentId(id, j.GetId("parent"));
            SetTrs(go.transform, j.GetFloats("position", 0, 0, 0), j.GetFloats("rotation", 0, 0, 0, 1), j.GetFloats("scale", 1, 1, 1));
            if (scope != null && kind == "mesh" && j.Get("wrappedDecal") is bool wrapped)
                RecordWrappedDecal(go, wrapped);
            Reparent(id);
            SetStatic(id, go, j.GetBool("static"));  // (round 381: Contribute GI)
            HashSet<long> kids;
            if (children.TryGetValue(id, out kids))
                foreach (var child in kids)
                    Reparent(child);  // (children that came before their parent)
            RecheckColliderSets(go);
            if (j.Get("materials") == null)
                return;
            var keys = j.GetList("materials");
            var s = new int[keys.Count];
            for (int i = 0; i < s.Length; i++)
                s[i] = (int)(double)keys[i];
            slots[id] = s;
            AssignMaterials(id);
        }

        void SetParentId(long id, long parent)
        {
            long old;
            HashSet<long> set;
            if (parents.TryGetValue(id, out old) && children.TryGetValue(old, out set))
                set.Remove(id);
            parents[id] = parent;
            if (!children.TryGetValue(parent, out set))
                children[parent] = set = new HashSet<long>();
            set.Add(id);
        }

        static void SetTrs(Transform t, float[] p, float[] q, float[] s)
        {
            SetTrsOnly(t, p, q, s);
            if (FindType(LightVolumeType) != null)  // (round 397: a volume's or light's package data follows; only with the package there)
                RefreshMoved(t.gameObject);
        }

        static void SetTrsOnly(Transform t, float[] p, float[] q, float[] s)
        {
            t.localPosition = Position(p);
            t.localRotation = Rotation(q);
            t.localScale = Scale(s);
        }

        void Reparent(long id)
        {
            GameObject go, parent = null;
            long pid;
            if (!Objects.TryGetValue(id, out go) || go == null)
                return;
            parents.TryGetValue(id, out pid);
            if (pid != 0 && !Objects.TryGetValue(pid, out parent))
                return;  // (its parent comes later)
            var to = parent != null ? parent.transform : root;
            if (go.transform.parent != to)
            {
                go.transform.SetParent(to, false);
                RecordDecalPose(go);
            }
        }

        void OnTransform(Dictionary<string, object> j)
        {
            GameObject go;
            if (Objects.TryGetValue(j.GetId("id"), out go) && go != null)
            {
                SetTrs(go.transform, j.GetFloats("position", 0, 0, 0), j.GetFloats("rotation", 0, 0, 0, 1), j.GetFloats("scale", 1, 1, 1));
                RecordDecalPose(go);
                RecheckColliderSets(go);
            }
        }

        void OnPose(Dictionary<string, object> j)
        {
            foreach (List<object> b in j.GetList("bones"))
            {
                GameObject go;
                if (b.Count < 11 || !Objects.TryGetValue((long)(double)b[0], out go) || go == null)
                    continue;
                var f = new float[11];
                for (int i = 0; i < 11; i++)
                    f[i] = (float)(double)b[i];
                SetTrsOnly(go.transform, new[] { f[1], f[2], f[3] }, new[] { f[4], f[5], f[6], f[7] }, new[] { f[8], f[9], f[10] });  // (a pose: bones hold no volume)
                RecheckColliderSets(go);
            }
        }

        void Remove(long id)
        {
            GameObject go;
            if (Objects.TryGetValue(id, out go) && go != null)
            {
                ClearPage(go);
                InvalidateVolumes(go, true);
                RetireColliders(go, id);
                Destroy(go);
                MeshSceneChanged(root.gameObject);
            }
            if (scope != null)
                for (int i = 0; i < MaxLevels; ++i) incidents.Remove((journal, id, i));
            bindings.Remove(id);
            Objects.Remove(id);
            SetParentId(id, 0);
            children[0].Remove(id);
            parents.Remove(id);
            slots.Remove(id);
            meshes.Remove(id);
            topology.Remove(id);
            appliedMeshes.Remove(id);
            ChangeMembership(id);
            shapeWeights.Remove(id);
            lodScreens.Remove(id);
            lodCull.Remove(id);
            colliderMsgs.Remove(id);
            colliderStale.Remove(id);
            vrcWritten.Remove(id);
            madeStatic.Remove(id);
        }

        /* A deleted object's child: one the bridge made for it (an LOD level, its collider) goes with it; any other - one
         * of Blendity's, or the user's own - waits at the root (review 380: the user's children had been deleted). */
        void MoveOrDrop(Transform child)
        {
            var part = child.GetComponent<BlendityPart>();
            if (part && part.Role != LightPlacementRole)
            {
                Object.DestroyImmediate(child.gameObject);
                return;
            }
            child.SetParent(root, true);
        }

        void Destroy(GameObject go)
        {
            var owner = go.GetComponent<BlendityLink>();
            if (owner && owner.LinkedPlacementLights != null)
                RetirePlacements(owner, 0);
            var kids = new List<Transform>();
            foreach (Transform child in go.transform)
                kids.Add(child);
            foreach (var child in kids)
                MoveOrDrop(child);
            Object.DestroyImmediate(go);
        }

        // ------------------------------------------------------------ meshes

        void OnMesh(Dictionary<string, object> j, byte[] bin, GlbMesh decoded = null)
        {
            long id = j.GetId("id");
            GameObject go;
            if (!Objects.TryGetValue(id, out go) || go == null || (go.GetComponent<MeshFilter>() == null && go.GetComponent<SkinnedMeshRenderer>() == null))
                return;  // (a mesh for an object already gone)
            string page = j.GetString("lightmap");
            bool baked = page.Length != 0;
            bool replace = baked && !Playing && OverrideEnabled(go.scene) && go.transform.IsChildOf(root) &&
                go.GetComponent<MeshRenderer>() && go.GetComponent<BlendityLink>()?.Id == id;
            if (baked)
            {
                if (!ExpectsPage(id, page, j.GetString("binding"))) return;
                bindings.Remove(id);
                // Supplemental GLBs rewrite the persistent mesh. Reject a foreign slot before
                // decoding or writing anything, even if the renderer changed since the bind.
                if (replace)
                {
                    if (j.GetDict("skin") != null || j.GetList("shapes")?.Count > 0) return;
                    try { TargetMesh(id, out _); }
                    catch (System.FormatException) { return; }
                }
                if (replace && !NeedsSceneDetach() && LightmapSettings.lightmaps.Length >= 65534) return;
                if (!SupportsDirect(page, replace) || (!replace && !CanInstall(go, pages[page], false))) return;
            }
            NewBase fresh = null;
            newBases?.TryGetValue(id, out fresh);
            GlbMesh gm;
            try { gm = fresh?.Geometry ?? decoded ?? GlbReader.ReadMesh(bin); }
            catch (System.FormatException e) when (initialImport && !baked)
            {
                SkipBase(id);
                receiver.Report = "Mesh " + id + " was rejected. " + e.Message + ". Check the source and reconnect.";
                return;
            }
            if (baked && !ValidChart(gm)) return;
            var link = go.GetComponent<BlendityLink>();
            bool ordinary = scope != null && !baked && !j.ContainsKey("lightmap") &&
                !j.ContainsKey("skin") && !j.ContainsKey("shapes") && gm.Joints == null &&
                gm.Targets.Count == 0 && link && !link.MeshFrozen && !link.Borrows(0) && !link.FrozenMesh(0);
            if (ManagedPlacement(j, go, 0, gm))
            {
                if (link.MeshFrozen) SkipBase(id);
                else TrackBase(id, go);
                return;
            }

            // An ordinary GLB precedes the optional lightmap binding. Do not destroy
            // a Unity bake before that later message gets its own admission check.
            bool skinned = false;
            bool keepPage = false;
            if (fresh != null)
            {
                if (OwnMesh(go) || !string.IsNullOrEmpty(link.MeshAssetGuid(0)) ||
                    !go.transform.IsChildOf(root) || go.scene != origin)
                    throw new System.InvalidOperationException("Mesh owner changed during import.");
                link.SetMeshAssetGuid(0, fresh.Guid);
                UnityEditor.EditorUtility.SetDirty(link);
                UnityEditor.PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                BindStoredMesh(go, fresh.Mesh);
            }
            else if (baked || !KeepNativeMesh(id, go, gm, ordinary, out keepPage))
            {
                var mesh = BuildMesh(gm, go.name);
                skinned = Skin(go, j, gm, mesh);
                if (!skinned)
                {
                    var ownedMesh = StoreMeshAsset(go, 0, mesh, ordinary, out bool reused);
                    if (!reused) BindStoredMesh(go, ownedMesh);
                }
            }
            if (!keepPage) ClearPage(go); // Only after ownership and storage succeeded.
            meshes.TryGetValue(id, out var previousGeometry);
            meshes[id] = gm;
            appliedMeshes[id] = OwnMesh(go);
            if (replace && !skinned) OverridePage(go, appliedMeshes[id], page);
            else if (baked && !skinned) ApplyPage(go, appliedMeshes[id], page);
            topology[id] = j.GetNumber("topology").ToString("R") + "/" + j.GetNumber("verts");
            AssignMaterials(id, skinned ? null : previousGeometry);
            ColliderAgain(id, preserveSlot: true);
            MeshSceneChanged(go);
            if (skinned)
                ApplyWeights(id);
            TrackBase(id, go);
        }

        void BindStoredMesh(GameObject go, Mesh ownedMesh)
        {
            var filter = Unskin(go);
            var previousSlot = filter.sharedMesh;
            filter.sharedMesh = ownedMesh;
            // On adoption the existing collider can precede its first wire
            // message. Only move a generated single that followed this exact
            // renderer. A separately assigned collision mesh stays local.
            if (scope != null && previousSlot && previousSlot != ownedMesh &&
                ColliderGroup(go.transform) is Transform group && group && group.parent == go.transform)
            {
                foreach (var part in group.GetComponentsInChildren<BlendityPart>(true))
                {
                    if (part.transform.parent != group || part.Role != BlendityPart.ColliderRole ||
                        part.ColliderId != "single" || !(part.GeneratedCollider is MeshCollider collision) ||
                        !collision || collision.gameObject != part.gameObject || collision.sharedMesh != previousSlot) continue;
                    collision.sharedMesh = ownedMesh;
                    UnityEditor.PrefabUtility.RecordPrefabInstancePropertyModifications(collision);
                }
            }
            UnityEditor.PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
        }

        static Mesh BuildMesh(GlbMesh gm, string name, Vector4[] chartTangents = null)
        {
            var mesh = new Mesh { name = name };
            if (gm.VertexCount > 65535)
                mesh.indexFormat = IndexFormat.UInt32;
            var positions = ToVectors(gm.Positions);
            var normals = ToVectors(gm.Normals);
            mesh.vertices = positions;
            mesh.normals = normals;
            var uv = new Vector2[gm.VertexCount];
            for (int i = 0; i < uv.Length; i++)
                uv[i] = new Vector2(gm.Uvs[i * 2], gm.Uvs[i * 2 + 1]);
            mesh.uv = uv;
            if (gm.LightmapUvs.Count == uv.Length * 2)
            {
                var chart = new Vector2[uv.Length];
                for (int i = 0; i < uv.Length; i++)
                    chart[i] = new Vector2(gm.LightmapUvs[2 * i], gm.LightmapUvs[2 * i + 1]);
                mesh.uv2 = chart;
            }
            mesh.subMeshCount = gm.Submeshes.Count;
            for (int i = 0; i < gm.Submeshes.Count; i++)
                mesh.SetTriangles(gm.Submeshes[i], i);
            mesh.RecalculateBounds();
            if (chartTangents == null) RefreshTangents(mesh, gm, positions, normals, uv);
            else mesh.tangents = chartTangents;
            return mesh;
        }

        // Missing GLB channels arrive as zero-filled arrays. Only ask Unity for a
        // tangent frame when a triangle spans a surface and its material UVs.
        static bool HasTangentBasis(GlbMesh source, Vector3[] positions, Vector3[] normals, Vector2[] uv)
        {
            if (uv.Length != positions.Length || normals.Length != positions.Length) return false;
            foreach (var triangles in source.Submeshes)
            {
                for (int i = 0; i < triangles.Length; i += 3)
                {
                    int a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
                    if (normals[a].sqrMagnitude == 0 || normals[b].sqrMagnitude == 0 || normals[c].sqrMagnitude == 0)
                        continue;
                    var u = uv[b] - uv[a];
                    var v = uv[c] - uv[a];
                    if (u.x * v.y == u.y * v.x) continue;
                    if (Vector3.Cross(positions[b] - positions[a], positions[c] - positions[a]).sqrMagnitude > 0)
                        return true;
                }
            }
            return false;
        }

        static bool RefreshTangents(Mesh mesh, GlbMesh source, Vector3[] positions, Vector3[] normals, Vector2[] uv)
        {
            if (HasTangentBasis(source, positions, normals, uv))
                mesh.RecalculateTangents();
            else if (mesh.HasVertexAttribute(VertexAttribute.Tangent))
                mesh.tangents = System.Array.Empty<Vector4>();
            else return false;
            return true;
        }

        /* Round 378: a mesh Live Link sent at rest with its skin ("skin": its joints the bone objects) or shape keys
         * ("shapes"): its MeshFilter and MeshRenderer give way to a SkinnedMeshRenderer, the bones its joints' objects, the
         * bind poses glTF's inverse bind matrices in Unity's axes (X mirrored on both sides), each key a blend shape.
         * False for a mesh with neither. */
        bool Skin(GameObject go, Dictionary<string, object> j, GlbMesh gm, Mesh mesh)
        {
            var skin = j.GetDict("skin");
            var shapes = j.GetList("shapes");
            if ((skin == null || gm.Joints == null || gm.InverseBinds == null) && (shapes == null || shapes.Count == 0))
                return false;
            var joints = skin != null && gm.Joints != null && gm.InverseBinds != null ? skin.GetList("joints") : null;
            int jn = joints != null ? joints.Count : 0;
            var bones = new Transform[jn];
            var binds = new Matrix4x4[jn];
            for (int b = 0; b < jn; b++)
            {
                GameObject bone;
                bones[b] = Objects.TryGetValue(System.Convert.ToInt64(joints[b]), out bone) && bone != null ? bone.transform : go.transform;
                binds[b] = BindPose(gm, b);
            }
            if (jn > 0)
            {
                mesh.boneWeights = BoneWeights(gm);
                mesh.bindposes = binds;
            }
            for (int t = 0; shapes != null && t < shapes.Count && t < gm.Targets.Count; t++)
                mesh.AddBlendShapeFrame(System.Convert.ToString(shapes[t]), 100f, ToVectors(gm.Targets[t]), null, null);
            var ownedMesh = StoreMesh(go, 0, mesh);
            var mf = go.GetComponent<MeshFilter>();
            if (mf != null)
                Object.DestroyImmediate(mf);
            var mr = go.GetComponent<MeshRenderer>();
            if (mr != null)
                Object.DestroyImmediate(mr);
            var smr = go.GetComponent<SkinnedMeshRenderer>();
            if (!smr)  // (not ??: a destroyed Unity object isn't null to it)
                smr = go.AddComponent<SkinnedMeshRenderer>();
            smr.sharedMesh = ownedMesh;
            smr.bones = bones;
            smr.rootBone = jn > 0 ? bones[0] : go.transform;
            smr.updateWhenOffscreen = true;
            UnityEditor.PrefabUtility.RecordPrefabInstancePropertyModifications(smr);
            return true;
        }

        /* Joint b's inverse bind matrix (column-major) in Unity's axes: X mirrored on both sides. */
        static Matrix4x4 BindPose(GlbMesh gm, int b)
        {
            var m = new Matrix4x4();
            for (int i = 0; i < 16; i++)
                m[i % 4, i / 4] = gm.InverseBinds[b * 16 + i] * ((i % 4 == 0) != (i / 4 == 0) ? -1f : 1f);
            return m;
        }

        static BoneWeight[] BoneWeights(GlbMesh gm)
        {
            var weights = new BoneWeight[gm.VertexCount];
            for (int v = 0; v < weights.Length; v++)
            {
                int o = v * 4;
                weights[v] = new BoneWeight
                {
                    boneIndex0 = (int)gm.Joints[o], weight0 = gm.Weights[o], boneIndex1 = (int)gm.Joints[o + 1], weight1 = gm.Weights[o + 1],
                    boneIndex2 = (int)gm.Joints[o + 2], weight2 = gm.Weights[o + 2], boneIndex3 = (int)gm.Joints[o + 3], weight3 = gm.Weights[o + 3]
                };
            }
            return weights;
        }

        /* A mesh that is no longer a rig: its SkinnedMeshRenderer gives way to a MeshFilter and a
         * MeshRenderer again. */
        static MeshFilter Unskin(GameObject go)
        {
            var smr = go.GetComponent<SkinnedMeshRenderer>();
            if (smr)
                Object.DestroyImmediate(smr);
            var mf = go.GetComponent<MeshFilter>();
            if (!mf)
                mf = go.AddComponent<MeshFilter>();
            if (!go.GetComponent<MeshRenderer>())
            {
                var marker = go.GetComponent<BlendityLink>();
                go.AddComponent<MeshRenderer>().enabled = !(marker.HiddenHelper || marker.RendererHiddenByLink);
            }
            return mf;
        }

        /* Round 378: a keyed mesh's shape weights (0-1, Unity's 0-100), in its keys' order; kept, since they can come
         * before the mesh (built off Blendity's main thread) and are set when it does. */
        readonly Dictionary<long, List<object>> shapeWeights = new Dictionary<long, List<object>>();

        void OnWeights(Dictionary<string, object> j)
        {
            long id = j.GetId("id");
            shapeWeights[id] = j.GetList("weights");
            ApplyWeights(id);
        }

        void ApplyWeights(long id)
        {
            GameObject go;
            List<object> w;
            if (!Objects.TryGetValue(id, out go) || go == null || !shapeWeights.TryGetValue(id, out w) || w == null)
                return;
            var smr = go.GetComponent<SkinnedMeshRenderer>();
            for (int i = 0; smr && smr.sharedMesh && i < w.Count && i < smr.sharedMesh.blendShapeCount; i++)
                smr.SetBlendShapeWeight(i, 100f * System.Convert.ToSingle(w[i]));
        }

        static Vector3[] ToVectors(float[] f)
        {
            var v = new Vector3[f.Length / 3];
            for (int i = 0; i < v.Length; i++)
                v[i] = new Vector3(f[i * 3], f[i * 3 + 1], f[i * 3 + 2]);
            return v;
        }

        void OnDeform(Dictionary<string, object> j, byte[] bin)
        {
            long id = j.GetId("id");
            GameObject go;
            GlbMesh gm;
            string topo;
            if (!Objects.TryGetValue(id, out go) || go == null || !meshes.TryGetValue(id, out gm) || !topology.TryGetValue(id, out topo))
                return;
            if (topo != j.GetNumber("topology").ToString("R") + "/" + j.GetNumber("verts"))
                return;  // (a newer mesh is on its way; a deform follows it)
            if (go.GetComponent<SkinnedMeshRenderer>() != null)
                return;  // (round 378: it skins itself on its bones)
            var mesh = OwnMesh(go);
            if (!mesh || !appliedMeshes.TryGetValue(id, out var applied) || mesh != applied || mesh.vertexCount != gm.VertexCount)
                return;
            var into = new float[gm.Positions.Length];
            if (!GlbReader.Deform(gm, bin, into))
                return;
            NativeMesh row = null;
            if (scope != null)
            {
                if (MeshSource(j, id) != id || go.GetComponent<BlendityLink>().MeshFrozen ||
                    j.ContainsKey("instanceMode") && j.GetString("instanceMode") != "follow") return;
                row = ReadMesh(go.GetComponent<BlendityLink>().MeshAssetGuid(0));
                if (row == null || row.owner != id || row.level != 0 || !CanUpdate(row, go, mesh)) return;
            }
            var positions = ToVectors(into);
            var normals = ToVectors(GlbReader.SmoothNormals(gm, into));
            if (mesh.vertices.SequenceEqual(positions) && mesh.normals.SequenceEqual(normals)) return;
            bindings.Remove(id);
            ClearPage(go);
            mesh.vertices = positions;
            mesh.normals = normals;  // (not RecalculateNormals: UV seams stay smooth)
            RefreshTangents(mesh, gm, positions, normals, mesh.uv);
            mesh.RecalculateBounds();
            PersistChange(row, mesh);
            ColliderDeformed(id);  // (review 380: a Mesh or Convex collider cooked again once it stands still)
        }

        // ------------------------------------------------------------ materials

        // Old scenes predate LinkedMaterials. Only recover the empty Standard fallback,
        // never a project asset, a textured surface or an edited Unity material.
        static bool BlankLegacySurface(Material mat)
        {
            const string prefix = "Blendity surface ";
            if (!mat || !mat.shader || mat.shader.name != "Standard" || UnityEditor.EditorUtility.IsPersistent(mat) ||
                !mat.name.StartsWith(prefix, System.StringComparison.Ordinal) ||
                !int.TryParse(mat.name.Substring(prefix.Length), out int number) || number <= 0 ||
                mat.name != prefix + number || mat.shaderKeywords.Length != 0 ||
                mat.enableInstancing || mat.doubleSidedGI || mat.renderQueue != mat.shader.renderQueue ||
                mat.GetFloat("_Metallic") != 0 || mat.GetFloat("_Glossiness") != .5f ||
                mat.GetFloat("_Mode") != 0 || mat.mainTextureScale != Vector2.one || mat.mainTextureOffset != Vector2.zero ||
                mat.color != new Color(.8f, .8f, .8f, 1).gamma || mat.GetColor("_EmissionColor") != Color.black)
                return false;
            foreach (var property in mat.GetTexturePropertyNames())
                if (mat.GetTexture(property)) return false;
            return true;
        }

        // Ordinary and UV2 meshes carry slot indices. Only a material update should
        // supersede an unchanged bulk binding. Legacy keys and bulk handles are distinct.
        bool KeepBulkSlot(long id, GlbMesh previousGeometry, int index, int slot, Material current)
        {
            return current && previousGeometry != null && index < previousGeometry.Slots.Count &&
                previousGeometry.Slots[index] == slot && assignments.TryGetValue(id, out var assignment) &&
                slot >= 0 && slot < assignment.Keys.Length &&
                instances.TryGetValue(assignment.Keys[slot], out var applied) && applied == current;
        }

        void AssignMaterials(long id, GlbMesh previousGeometry = null)
        {
            GameObject go;
            int[] keys;
            if (!Objects.TryGetValue(id, out go) || go == null || !slots.TryGetValue(id, out keys))
                return;
            Renderer mr = go.GetComponent<MeshRenderer>();
            if (mr == null)
                mr = go.GetComponent<SkinnedMeshRenderer>();  // (round 378)
            if (mr == null)
                return;
            GlbMesh gm;
            meshes.TryGetValue(id, out gm);
            int count = gm != null ? gm.Submeshes.Count : keys.Length;
            var existing = mr.sharedMaterials;
            var owner = go.GetComponent<BlendityLink>();
            CheckProjectMaterials(go);
            var priorMaterials = owner.LinkedMaterials;
            var priorShaders = owner.LinkedShaders;
            var mats = new Material[count];
            var toon = new string[count];
            bool anyToon = false;
            for (int i = 0; i < count; i++)
            {
                int slot = gm != null ? gm.Slots[i] : i;
                int key = keys.Length > 0 ? keys[Mathf.Clamp(slot, 0, keys.Length - 1)] : 0;
                Material m;
                materials.TryGetValue(key, out m);
                var previous = i < existing.Length ? existing[i] : null;
                if (previous && priorMaterials != null && priorShaders != null &&
                    i < priorMaterials.Length && i < priorShaders.Length &&
                    priorMaterials[i] == previous && previous.shader && priorShaders[i] == previous.shader)
                {
                    owned1093.GetValue(previous, mat => mat.shader);
                    if (scope != null && owner.ProjectScope == journal)
                        RememberReplay(key, previous);
                }
                if (m && m.mainTexture && previous && !owned1093.TryGetValue(previous, out _) &&
                    (priorMaterials == null || i >= priorMaterials.Length || !priorMaterials[i]) &&
                    BlankLegacySurface(previous))
                    previous = null;
                if (KeepBulkSlot(id, previousGeometry, i, slot, previous))
                    m = previous;
                else
                    Resolve1093(key, previous, ref m);
                mats[i] = m;
                string f;
                toon[i] = toonFields.TryGetValue(key, out f) ? f : "";
                anyToon |= toon[i].Length > 0;
            }
            mr.sharedMaterials = mats;
            owner.LinkedMaterials = new Material[count];
            owner.LinkedShaders = new Shader[count];
            for (int i = 0; i < count; ++i)
                if (mats[i] && owned1093.TryGetValue(mats[i], out var shader) && shader == mats[i].shader)
                {
                    owner.LinkedMaterials[i] = mats[i];
                    owner.LinkedShaders[i] = shader;
                }
            UnityEditor.EditorUtility.SetDirty(owner);
            UnityEditor.PrefabUtility.RecordPrefabInstancePropertyModifications(owner);
            if (scope != null)
            {
                owner.ProjectTextures = ProjectMaps(mats);
                owner.ProjectSurfaceState = SurfaceState(mats);
            }
            RememberSlots(mr, mats);
            var bt = go.GetComponent<BlendityToon>();
            if (anyToon && bt == null)
                bt = go.AddComponent<BlendityToon>();
            if (bt != null)
                bt.SlotFields = toon;
            SetLods(id, go);  // (round 380: its levels wear the same)
        }

        /* Round 402 (ADR 0100): a material whose lilToon block is on becomes a lilToon material when the project has the
         * shader (its cutout / transparent variants by the surface) - every field of the block by lilToon's property name,
         * the colours as gamma (Material.SetColor linearises them), the vectors as they are; its textures stay the ones the
         * main maps carried (the block's own textures aren't sent). Without lilToon in the project the Standard / URP Lit
         * material stands, with the toon JSON as before. */
        static readonly string[,] LilFloats = {
            {"Lil Light Min Limit", "_LightMinLimit"}, {"Lil Light Max Limit", "_LightMaxLimit"}, {"Lil Monochrome Lighting", "_MonochromeLighting"}, {"Lil As Unlit", "_AsUnlit"},
            {"Lil Shadow Env Strength", "_ShadowEnvStrength"}, {"Lil Shadow Border", "_ShadowBorder"}, {"Lil Shadow Blur", "_ShadowBlur"}, {"Lil Shadow Strength", "_ShadowStrength"},
            {"Lil Shadow Receive", "_ShadowReceive"}, {"Lil Shadow Main Strength", "_ShadowMainStrength"}, {"Lil Shadow Border Range", "_ShadowBorderRange"},
            {"Lil Shadow 2nd Border", "_Shadow2ndBorder"}, {"Lil Shadow 2nd Blur", "_Shadow2ndBlur"}, {"Lil Shadow 2nd Receive", "_Shadow2ndReceive"},
            {"Lil Backface Force Shadow", "_BackfaceForceShadow"}, {"Lil Rim Main Strength", "_RimMainStrength"}, {"Lil Rim Fresnel Power", "_RimFresnelPower"},
            {"Lil Rim Border", "_RimBorder"}, {"Lil Rim Blur", "_RimBlur"}, {"Lil Rim Enable Lighting", "_RimEnableLighting"}, {"Lil Rim Shadow Mask", "_RimShadowMask"},
            {"Lil Rim Backface Mask", "_RimBackfaceMask"}, {"Lil Rim Dir Strength", "_RimDirStrength"}, {"Lil Rim Dir Range", "_RimDirRange"}, {"Lil Rim Indir Range", "_RimIndirRange"},
            {"Lil Rim Indir Border", "_RimIndirBorder"}, {"Lil Rim Indir Blur", "_RimIndirBlur"}, {"Lil Rim Blend Mode", "_RimBlendMode"},
            {"Lil Backlight Main Strength", "_BacklightMainStrength"}, {"Lil Backlight Receive Shadow", "_BacklightReceiveShadow"}, {"Lil Backlight Backface Mask", "_BacklightBackfaceMask"},
            {"Lil Backlight Border", "_BacklightBorder"}, {"Lil Backlight Blur", "_BacklightBlur"}, {"Lil Backlight Directivity", "_BacklightDirectivity"}, {"Lil Backlight View Strength", "_BacklightViewStrength"},
            {"Lil MatCap Blend", "_MatCapBlend"}, {"Lil MatCap Blend Mode", "_MatCapBlendMode"}, {"Lil MatCap Enable Lighting", "_MatCapEnableLighting"}, {"Lil MatCap Shadow Mask", "_MatCapShadowMask"},
            {"Lil MatCap Backface Mask", "_MatCapBackfaceMask"}, {"Lil MatCap Main Strength", "_MatCapMainStrength"}, {"Lil Emission Blend", "_EmissionBlend"}, {"Lil Emission Blend Mode", "_EmissionBlendMode"},
            {"Lil Emission Main Strength", "_EmissionMainStrength"}, {"Lil Smoothness", "_Smoothness"}, {"Lil Metallic", "_Metallic"}, {"Lil Reflectance", "_Reflectance"},
            {"Lil Specular Border", "_SpecularBorder"}, {"Lil Specular Blur", "_SpecularBlur"},
        };
        static readonly string[,] LilToggles = {
            {"Lil Use Shadow", "_UseShadow"}, {"Lil Shadow Post AO", "_ShadowPostAO"}, {"Lil Use Rim", "_UseRim"}, {"Lil Use Backlight", "_UseBacklight"}, {"Lil Use MatCap", "_UseMatCap"},
            {"Lil Use Emission", "_UseEmission"}, {"Lil Use Reflection", "_UseReflection"}, {"Lil Apply Specular", "_ApplySpecular"}, {"Lil Apply Reflection", "_ApplyReflection"},
            {"Lil Specular Toon", "_SpecularToon"},
        };
        static readonly string[,] LilColors = {  // (the colour's key, its alpha's key, lilToon's property)
            {"Lil Shadow Color", "", "_ShadowColor"}, {"Lil Shadow 2nd Color", "Lil Shadow 2nd Weight", "_Shadow2ndColor"}, {"Lil Shadow Border Color", "", "_ShadowBorderColor"},
            {"Lil Rim Color", "Lil Rim Alpha", "_RimColor"}, {"Lil Rim Indir Color", "Lil Rim Indir Alpha", "_RimIndirColor"}, {"Lil Backlight Color", "Lil Backlight Alpha", "_BacklightColor"},
            {"Lil MatCap Color", "Lil MatCap Alpha", "_MatCapColor"}, {"Lil Emission Color", "Lil Emission Alpha", "_EmissionColor"},
        };
        static void LilToonMaterial(Material m, Dictionary<string, object> toon)
        {
            if (toon == null || !toon.GetBool("lilToon"))
                return;
            var shader = Shader.Find("lilToon");
            if (shader == null)
                return;
            string mode = m.GetFloat("_Mode") >= 2f ? "Hidden/lilToonTransparent" : m.GetFloat("_Mode") >= 1f ? "Hidden/lilToonCutout" : "lilToon";  // (lilToon's variants are hidden shaders; Fade is transparent too)
            var variant = Shader.Find(mode) ?? shader;
            if (m.shader != variant)
                m.shader = variant;
            for (int k = 0; k < LilFloats.GetLength(0); k++)
                if (toon.ContainsKey(LilFloats[k, 0]) && m.HasProperty(LilFloats[k, 1]))
                    m.SetFloat(LilFloats[k, 1], (float)toon.GetNumber(LilFloats[k, 0], 0));
            for (int k = 0; k < LilToggles.GetLength(0); k++)
                if (toon.ContainsKey(LilToggles[k, 0]) && m.HasProperty(LilToggles[k, 1]))
                    m.SetFloat(LilToggles[k, 1], toon.GetBool(LilToggles[k, 0]) ? 1f : 0f);
            for (int k = 0; k < LilColors.GetLength(0); k++)
            {
                if (!toon.ContainsKey(LilColors[k, 0]) || !m.HasProperty(LilColors[k, 2]))
                    continue;
                var c = toon.GetFloats(LilColors[k, 0], 1f, 1f, 1f);
                var color = new Color(c[0], c[1], c[2]).gamma;  // (linear in Blendity; a Color property takes gamma)
                color.a = LilColors[k, 1].Length > 0 ? (float)toon.GetNumber(LilColors[k, 1], 1) : 1f;
                m.SetColor(LilColors[k, 2], color);
            }
            var hsv = toon.GetFloats("Lil Main HSV", 0f, 1f, 1f);
            if (m.HasProperty("_MainTexHSVG"))
                m.SetVector("_MainTexHSVG", new Vector4(hsv[0], hsv[1], hsv[2], (float)toon.GetNumber("Lil Main Gamma", 1)));
            if (m.HasProperty("_Cull"))
                m.SetFloat("_Cull", m.GetFloat("_Cull"));  // (as SetSurface left it)
        }

        static Shader LitShader()
        {
            bool srp = GraphicsSettings.currentRenderPipeline != null;
            return Shader.Find(srp ? "Universal Render Pipeline/Lit" : "Standard") ?? Shader.Find("Standard");
        }

        void OnMaterial(Dictionary<string, object> j)
        {
            int key = (int)j.GetNumber("key");
            if (scope != null)
                foreach (var owner in slots)
                    if (System.Array.IndexOf(owner.Value, key) >= 0 && Objects.TryGetValue(owner.Key, out var target))
                        CheckProjectMaterials(target);
            Material m;
            // A retired renderer can still display the old material. Never mutate it in place.
            if (scope != null || !materials.TryGetValue(key, out m) || m == null)
            {
                m = new Material(LitShader());
                materials[key] = m;
            }
            m.name = j.GetString("name", "Material");
            explicit1093.Remove(key);
            materialMsgs[key] = j;
            var gltf = j.GetDict("gltf") ?? new Dictionary<string, object>();
            var pbr = gltf.GetDict("pbrMetallicRoughness") ?? new Dictionary<string, object>();
            var c = pbr.GetFloats("baseColorFactor", 0.8f, 0.8f, 0.8f, 1f);
            var color = new Color(c[0], c[1], c[2]).gamma;  // (Live Link's colours are linear; a material's are set as gamma)
            color.a = c[3];
            float metallic = (float)pbr.GetNumber("metallicFactor", 0), smooth = 1f - (float)pbr.GetNumber("roughnessFactor", 0.5);
            m.SetColor("_BaseColor", color);
            m.SetColor("_Color", color);
            m.SetFloat("_Metallic", metallic);
            m.SetFloat("_Smoothness", smooth);
            m.SetFloat("_Glossiness", smooth);
            var e = gltf.GetFloats("emissiveFactor", 0, 0, 0);
            var ext = gltf.GetDict("extensions");
            float strength = ext != null && ext.GetDict("KHR_materials_emissive_strength") != null
                                 ? (float)ext.GetDict("KHR_materials_emissive_strength").GetNumber("emissiveStrength", 1) : 1f;
            var emission = (new Color(e[0], e[1], e[2]) * strength).gamma;
            m.SetColor("_EmissionColor", emission);
            SetSurface(m, gltf.GetString("alphaMode", "OPAQUE"), (float)gltf.GetNumber("alphaCutoff", 0.5), gltf.GetBool("doubleSided"));
            var maps = j.GetDict("maps");
            // The legacy path is also used while waiting for the richer material profile.
            var scale = j.GetFloats("scale", 1, 1);
            var offset = j.GetFloats("offset", 0, 0);
            string main = m.HasProperty("_BaseMap") ? "_BaseMap" : "_MainTex";
            if (m.HasProperty(main))
            {
                m.SetTextureScale(main, new Vector2(scale[0], scale[1]));
                m.SetTextureOffset(main, new Vector2(offset[0], offset[1]));
            }
            SetTexture(m, maps, "Base Map", "_BaseMap", "_MainTex", false);
            SetTexture(m, maps, "Normal Map", "_BumpMap", "_BumpMap", true);
            bool metal = SetTexture(m, maps, "Metallic Map", "_MetallicGlossMap", "_MetallicGlossMap", false);  // (round 377: every map Unity's Lit has)
            SetKeyword(m, "_METALLICSPECGLOSSMAP", metal);  // (URP's)
            SetKeyword(m, "_METALLICGLOSSMAP", metal);      // (the built-in Standard's - review 377)
            SetTexture(m, maps, "Emission Map", "_EmissionMap", "_EmissionMap", false);
            // The map multiplies the emission color. Black stays black even with a map.
            bool emitting = emission.maxColorComponent > 0;
            // Standard validates this provisional material while other maps are pending.
            // A black GI flag would make Unity clear the keyword before the mesh arrives.
            SetKeyword(m, "_EMISSION", emitting);
            m.globalIlluminationFlags = emitting ? MaterialGlobalIlluminationFlags.BakedEmissive :
                MaterialGlobalIlluminationFlags.EmissiveIsBlack;
            var toon = ext != null ? ext.GetDict("BLENDITY_toon") : null;
            toonFields[key] = toon != null ? Serialize(toon) : "";
            LilToonMaterial(m, toon);  // (round 402: a lilToon material when the block is on and the project has lilToon)
            foreach (var kv in slots)
                if (System.Array.IndexOf(kv.Value, key) >= 0)
                    AssignMaterials(kv.Key);
        }

        /// <summary>Opaque, cutout (MASK) or transparent (BLEND), and culling, for URP Lit and Standard alike.</summary>
        static void SetSurface(Material m, string mode, float cutoff, bool doubleSided)
        {
            bool blend = mode == "BLEND", clip = mode == "MASK";
            m.SetFloat("_Cull", doubleSided ? 0f : 2f);
            m.SetFloat("_Cutoff", cutoff);
            m.SetFloat("_AlphaClip", clip ? 1f : 0f);
            m.SetFloat("_Surface", blend ? 1f : 0f);  // (URP)
            // Standard validates materials during asset import. SrcAlpha uses Fade,
            // while Transparent would rewrite the source factor and keyword to premultiplied.
            m.SetFloat("_Mode", blend ? 2f : clip ? 1f : 0f);
            if (m.shader.name == "Standard")
                m.SetOverrideTag("RenderType", blend ? "Transparent" : clip ? "TransparentCutout" : "");
            m.SetFloat("_SrcBlend", blend ? (float)BlendMode.SrcAlpha : (float)BlendMode.One);
            m.SetFloat("_DstBlend", blend ? (float)BlendMode.OneMinusSrcAlpha : (float)BlendMode.Zero);
            m.SetFloat("_ZWrite", blend ? 0f : 1f);
            SetKeyword(m, "_ALPHATEST_ON", clip);
            SetKeyword(m, "_SURFACE_TYPE_TRANSPARENT", blend);
            SetKeyword(m, "_ALPHABLEND_ON", blend);
            m.renderQueue = blend ? (int)RenderQueue.Transparent : clip ? (int)RenderQueue.AlphaTest : -1;
        }

        static void SetKeyword(Material m, string k, bool on)
        {
            if (on)
                m.EnableKeyword(k);
            else
                m.DisableKeyword(k);
        }

        /* A map's texture: the one Live Link sent its bytes for (round 377: no stale copy cached by path), else the file
         * at its path. True when one was set. */
        bool SetTexture(Material m, Dictionary<string, object> maps, string slot, string urp, string builtin, bool normal)
        {
            var entry = maps != null ? maps.GetDict(slot) : null;
            if (entry == null)
            {
                m.SetTexture(urp, null);  // (a map taken off in Blendity: not kept - review 377)
                m.SetTexture(builtin, null);
                return false;
            }
            Texture2D tex;
            if (!texByKey.TryGetValue((int)entry.GetNumber("texture", 0), out tex) || tex == null)
                tex = scope == null ? LoadTexture(entry.GetString("path"), normal || entry.GetBool("non_color")) : null;
            if (tex == null)
                return false;
            m.SetTexture(urp, tex);
            m.SetTexture(builtin, tex);
            if (normal)
                m.EnableKeyword("_NORMALMAP");
            return true;
        }

        /* Round 377: a texture's pixels as PNG bytes (painted, generated or a file's), loaded into a texture of its own
         * (the same one when it comes again); the materials naming its key built again. */
        void OnTexture(Dictionary<string, object> j, byte[] png)
        {
            int key = (int)j.GetNumber("key");
            bool linear = j.GetBool("non_color");
            Texture2D tex;
            if (scope != null || !texByKey.TryGetValue(key, out tex) || tex == null || tex.isDataSRGB == linear)
            {
                tex = new Texture2D(2, 2, TextureFormat.RGBA32, true, linear);
                texByKey[key] = tex;
            }
            tex.name = j.GetString("name", "Texture");
            if (png == null || !tex.LoadImage(png))
                return;
            var again = new List<Dictionary<string, object>>();
            foreach (var kv in materialMsgs)
            {
                var maps = kv.Value.GetDict("maps");
                if (maps == null)
                    continue;
                foreach (var entry in maps.Values)
                {
                    var e = entry as Dictionary<string, object>;
                    if (e != null && (int)e.GetNumber("texture", 0) == key)
                    {
                        again.Add(kv.Value);
                        break;
                    }
                }
            }
            foreach (var msg in again)
                OnMaterial(msg);
        }

        Texture2D LoadTexture(string path, bool linear)
        {
            Texture2D tex;
            if (textures.TryGetValue(path, out tex) && tex != null)
                return tex;
            if (!File.Exists(path))
                return null;  // (a path this computer doesn't have)
            tex = new Texture2D(2, 2, TextureFormat.RGBA32, true, linear) { name = Path.GetFileName(path) };
            if (!tex.LoadImage(File.ReadAllBytes(path)))
                return null;
            textures[path] = tex;
            return tex;
        }

        static string Serialize(Dictionary<string, object> d)
        {
            var parts = new List<string>();
            foreach (var kv in d)
                parts.Add("\"" + kv.Key.Replace("\"", "\\\"") + "\":" + Value(kv.Value));
            return "{" + string.Join(",", parts.ToArray()) + "}";
        }

        static string Value(object v)
        {
            if (v == null) return "null";
            if (v is bool) return (bool)v ? "true" : "false";
            if (v is double) return ((double)v).ToString("R", System.Globalization.CultureInfo.InvariantCulture);
            var s = v as string;
            if (s != null) return "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
            var list = v as List<object>;
            if (list != null) return "[" + string.Join(",", list.ConvertAll(Value).ToArray()) + "]";
            var dict = v as Dictionary<string, object>;
            return dict != null ? Serialize(dict) : "null";
        }

        // ------------------------------------------------------------ lights and cameras

#if UNITY_2023_1_OR_NEWER
        const LightType RectangleLight = LightType.Rectangle;
#else
        const LightType RectangleLight = LightType.Area;  // (named Rectangle from Unity 2023.1)
#endif

        const string LightPlacementRole = "light-placement";

        static bool ReadPlacements(Dictionary<string, object> j, out Pose[] poses)
        {
            poses = null;
            if (!j.ContainsKey("sourceEnabled")) return !j.ContainsKey("placements");
            if (!(j.Get("sourceEnabled") is bool)) return false;
            if (!j.ContainsKey("placements")) return true;
            if (!(j.Get("placements") is List<object> rows) || rows.Count < 1 || rows.Count > 1000)
                return false;
            poses = new Pose[rows.Count];
            for (int i = 0; i < rows.Count; ++i)
            {
                if (!(rows[i] is List<object> row) || row.Count != 9) return false;
                // These frames are in Blendity world space, already using Unity's axes.
                var position = new Vector3(Photometry.Element(row, 0), Photometry.Element(row, 1), Photometry.Element(row, 2));
                var forward = new Vector3(Photometry.Element(row, 3), Photometry.Element(row, 4), Photometry.Element(row, 5));
                var right = new Vector3(Photometry.Element(row, 6), Photometry.Element(row, 7), Photometry.Element(row, 8));
                if (Mathf.Abs(forward.sqrMagnitude - 1) > .0001f || Mathf.Abs(right.sqrMagnitude - 1) > .0001f ||
                    Mathf.Abs(Vector3.Dot(forward, right)) > .0001f) return false;
                poses[i] = new Pose(position, Quaternion.LookRotation(forward, Vector3.Cross(forward, right)));
            }
            return true;
        }

        static bool OwnedPlacement(BlendityLink owner, Light lamp, int ordinal)
        {
            if (!lamp || lamp.transform.parent != owner.transform) return false;
            var part = lamp.GetComponent<BlendityPart>();
            return part && part.Role == LightPlacementRole && part.Number == ordinal;
        }

        static IEnumerable<Light> PlacementLights(BlendityLink owner)
        {
            var slots = owner.LinkedPlacementLights;
            if (slots == null) yield break;
            for (int i = 0; i < slots.Length; ++i)
                if (OwnedPlacement(owner, slots[i], i)) yield return slots[i];
        }

        // Instance IDs and temporary bake output change across reloads. Compare
        // imported settings and, for generated lights only, their local pose.
        [System.Serializable]
        struct PlacementSettings
        {
            public bool enabled;
            public int type, shadows, cullingMask, bakeType;
            public float radius, angle;
            public Color color;
            public float intensity, range, spotAngle, innerSpotAngle, strength, bounce;
            public Vector2 area;
            public Vector3 position, scale;
            public Quaternion rotation;
        }

        static string PlacementStamp(Light lamp, bool generated)
        {
            var values = new PlacementSettings {
                enabled = lamp.enabled, type = (int)lamp.type, shadows = (int)lamp.shadows,
                cullingMask = lamp.cullingMask, color = lamp.color, intensity = lamp.intensity,
                range = lamp.range, spotAngle = lamp.spotAngle, innerSpotAngle = lamp.innerSpotAngle,
                radius = lamp.shadowRadius, angle = lamp.shadowAngle, bakeType = (int)lamp.lightmapBakeType,
                strength = lamp.shadowStrength, bounce = lamp.bounceIntensity, area = lamp.areaSize
            };
            if (generated)
            {
                values.position = lamp.transform.localPosition;
                values.rotation = lamp.transform.localRotation;
                values.scale = lamp.transform.localScale;
                // Mesh-owned lights can be retired independently of their parent.
                var parent = lamp.transform.parent;
                if (parent && parent.GetComponent<BlendityLink>()?.Kind == "mesh")
                    return Hash128.Compute(JsonUtility.ToJson(values) + UnityEditor.EditorJsonUtility.ToJson(lamp)).ToString();
            }
            return Hash128.Compute(JsonUtility.ToJson(values)).ToString();
        }

        static bool PlacementWasEdited(BlendityLink owner, int ordinal)
        {
            var lamp = owner.LinkedPlacementLights[ordinal];
            if (!lamp) return false;
            if (!OwnedPlacement(owner, lamp, ordinal)) return true;
            var stamps = owner.PlacementStamps;
            return stamps != null && ordinal < stamps.Length && !string.IsNullOrEmpty(stamps[ordinal]) &&
                stamps[ordinal] != PlacementStamp(lamp, true);
        }

        static bool HasPlacementEdits(BlendityLink owner)
        {
            if (!owner || owner.LinkedPlacementLights == null) return false;
            for (int i = 0; i < owner.LinkedPlacementLights.Length; ++i)
                if (PlacementWasEdited(owner, i)) return true;
            return false;
        }

        static void RetirePlacement(BlendityLink owner, int ordinal)
        {
            var lamp = owner.LinkedPlacementLights[ordinal];
            if (!OwnedPlacement(owner, lamp, ordinal)) return;
            var child = lamp.gameObject;
            if (PlacementWasEdited(owner, ordinal))
            {
                Object.DestroyImmediate(child.GetComponent<BlendityPart>());
                return;
            }
            // Removing a generated light must not remove a user's additions.
            if (child.transform.childCount != 0 || child.GetComponents<Component>().Length != 3)
            {
                Object.DestroyImmediate(child.GetComponent<BlendityPart>());
                Object.DestroyImmediate(lamp);
            }
            else Object.DestroyImmediate(child);
            owner.LinkedPlacementLights[ordinal] = null;
        }

        static void RetirePlacements(BlendityLink owner, int first)
        {
            for (int i = first; i < owner.LinkedPlacementLights.Length; ++i)
                RetirePlacement(owner, i);
        }

        static void CopyPlacementSettings(Light source, Light lamp, bool enabled)
        {
            lamp.type = source.type;
            lamp.color = source.color;
            lamp.intensity = source.intensity;
            lamp.range = source.range;
            lamp.spotAngle = source.spotAngle;
            lamp.innerSpotAngle = source.innerSpotAngle;
            lamp.areaSize = source.areaSize;
            lamp.shadows = source.shadows;
            lamp.shadowStrength = source.shadowStrength;
            lamp.bounceIntensity = source.bounceIntensity;
            lamp.shadowRadius = source.shadowRadius;
            lamp.shadowAngle = source.shadowAngle;
            lamp.lightmapBakeType = source.lightmapBakeType;
            lamp.bakingOutput = source.bakingOutput;
            lamp.enabled = enabled;
            UnityEditor.EditorUtility.SetDirty(lamp);
        }

        static void ApplyPlacements(BlendityLink owner, Light source, Pose[] poses, bool enabled)
        {
            int count = poses?.Length ?? 0;
            bool primary = count == 0 || ((poses[0].position - source.transform.position).sqrMagnitude < 1e-10f &&
                (poses[0].rotation * Vector3.forward - source.transform.forward).sqrMagnitude < 1e-10f &&
                (poses[0].rotation * Vector3.right - source.transform.right).sqrMagnitude < 1e-10f);
            if (owner.LinkedPlacementLights != null)
            {
                RetirePlacements(owner, count);
                if (primary && owner.LinkedPlacementLights.Length != 0) RetirePlacement(owner, 0);
            }
            System.Array.Resize(ref owner.LinkedPlacementLights, count);
            System.Array.Resize(ref owner.PlacementStamps, count);
            if (primary && count > 0) owner.PlacementStamps[0] = null;
            owner.PlacementSourceEnabled = enabled;
            owner.PlacementUsesOwner = primary;
            source.enabled = enabled && primary;
            for (int i = primary ? 1 : 0; i < count; ++i)
            {
                var lamp = owner.LinkedPlacementLights[i];
                if (!OwnedPlacement(owner, lamp, i))
                {
                    var child = new GameObject("Blendity Light " + (i + 1));
                    child.transform.SetParent(owner.transform, false);
                    var marker = child.AddComponent<BlendityPart>();
                    marker.Role = LightPlacementRole;
                    marker.Number = i;
                    owner.LinkedPlacementLights[i] = lamp = child.AddComponent<Light>();
                }
                lamp.transform.SetPositionAndRotation(poses[i].position, poses[i].rotation);
                CopyPlacementSettings(source, lamp, enabled);
                owner.PlacementStamps[i] = PlacementStamp(lamp, true);
            }
            UnityEditor.EditorUtility.SetDirty(owner);
            MeshSceneChanged(owner.gameObject);
        }

        void OnLight(Dictionary<string, object> j)
        {
            GameObject go;
            if (!Objects.TryGetValue(j.GetId("id"), out go) || go == null)
                return;
            var l = go.GetComponent<Light>();
            if (l == null)
                return;
            string type = j.GetString("type", "point");
            l.type = type == "directional" ? LightType.Directional : type == "spot" ? LightType.Spot
                   : type == "area" ? (j.GetBool("disc") ? LightType.Disc : RectangleLight) : LightType.Point;
            var c = j.GetFloats("color", 1, 1, 1);
            l.color = new Color(c[0], c[1], c[2]).gamma;  // (Live Link's colours are linear)
            l.intensity = (float)j.GetNumber("intensity", 1);  // (Blendity's intensity is Unity's)
            l.range = (float)j.GetNumber("range", 10);
            l.spotAngle = (float)j.GetNumber("spot_angle", 30);
            l.innerSpotAngle = (float)j.GetNumber("inner_spot_angle", 21.8);
            var a = j.GetFloats("area", 1, 1);
#if UNITY_EDITOR
            l.areaSize = new Vector2(a[0], a[1]);
#endif
            int shadows = (int)j.GetNumber("shadows", 2);  // (round 401: Unity's Shadow Type and Strength, the Indirect Multiplier)
            l.shadows = shadows == 0 ? LightShadows.None : shadows == 1 ? LightShadows.Hard : LightShadows.Soft;
            l.shadowStrength = (float)j.GetNumber("shadow_strength", 1);
            l.bounceIntensity = (float)j.GetNumber("bounce_intensity", 1);
            OnLightVolumeLight(go, j, type);  // (round 397: VRC Light Volumes' light beside it, when Light Volume is on)
        }

        void OnCamera(Dictionary<string, object> j)
        {
            GameObject go;
            if (!Objects.TryGetValue(j.GetId("id"), out go) || go == null)
                return;
            var cam = go.GetComponent<Camera>();
            if (cam == null)
                return;
            cam.nearClipPlane = (float)j.GetNumber("near", 0.3);
            cam.farClipPlane = (float)j.GetNumber("far", 1000);
            cam.orthographic = j.GetBool("orthographic");
            cam.orthographicSize = (float)j.GetNumber("ortho_size", 5);
            cam.usePhysicalProperties = j.GetBool("physical");
            if (cam.usePhysicalProperties)
            {
                var s = j.GetFloats("sensor", 36, 24);
                cam.sensorSize = new Vector2(s[0], s[1]);
                cam.focalLength = (float)j.GetNumber("focal_length", 50);
            }
            else
                cam.fieldOfView = (float)j.GetNumber("fov", 60);
        }
    }
}
