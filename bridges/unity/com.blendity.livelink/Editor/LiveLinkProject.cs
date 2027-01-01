// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        SyncScope scope;
        string localKey, journal;
        bool snapshotStarted;
        readonly HashSet<long> omittedOwners = new HashSet<long>();
        readonly HashSet<long> participants = new HashSet<long>();
        readonly HashSet<long> retired = new HashSet<long>();

        internal static string SceneKey()
        {
            var guid = AssetDatabase.AssetPathToGUID(SceneManager.GetActiveScene().path);
            return string.IsNullOrEmpty(guid) ? "" : "Blendity.Pair." + Hash128.Compute(Application.dataPath + "/" + guid);
        }

        static string pendingPair, pendingKey, approved, pairProblem;
        static int pendingPort;
        string proposedPair, previousPair, previousOwner;
        List<BlendityLink> toAdopt;

        internal static string MatchKey(string s)
        {
            return new string(Array.FindAll((s ?? "").ToLowerInvariant().ToCharArray(), char.IsLetterOrDigit));
        }

        internal void MatchLocalProject(int port)
        {
            string key = SceneKey();
            var offer = LiveLinkDiscovery.Read();
            pendingKey = key;
            pendingPort = port;
            pairProblem = pendingPair = null;
            string confirmation = approved;
            approved = null;
            if (key == "" || offer == null || offer.Port != port || string.IsNullOrEmpty(offer.Pair)) return;
            var candidate = new SyncScope(offer.Pair, receiver);
            string pair = candidate.Pair;
            string prior = EditorPrefs.GetString(key, "");
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            string other = EditorPrefs.GetString(owner, "");
            string expected = key + "." + Hash128.Compute(pair) + ".";
            var legacy = new List<BlendityLink>();
            foreach (var go in Objects.Values)
            {
                var link = go.GetComponent<BlendityLink>();
                if (string.IsNullOrEmpty(link.ProjectScope)) legacy.Add(link);
                else if (link.ProjectScope != expected)
                {
                    pairProblem = "Existing objects belong to another pair. Reconnect the original scene or use a separate scene.";
                    LiveLinkClient.Held = true;
                    throw new FormatException(pairProblem);
                }
            }
            var active = SceneManager.GetActiveScene();
            string scene = MatchKey(active.name);
            string project = new System.IO.DirectoryInfo(Application.dataPath).Parent.FullName;
            bool matching = scene.Length != 0 && scene == MatchKey(offer.Scene) &&
                !string.IsNullOrEmpty(offer.UnityProject) &&
                string.Equals(project.Replace('\\','/'), offer.UnityProject.Replace('\\','/').TrimEnd('/'),
                    Application.platform == RuntimePlatform.WindowsEditor ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal);
            if (confirmation != key + ":" + pair &&
                ((prior != pair && (!matching || prior != "")) || (other != "" && other != key) || legacy.Count > 0))
            {
                pendingPair = pair;
                pairProblem = "Pairing paused. Check " + active.name + " and " + offer.Scene + " before connecting. " +
                              legacy.Count + " unpaired Blendity objects.";
                LiveLinkClient.Held = true;
                throw new FormatException(pairProblem);
            }
            proposedPair = pair;
            previousPair = prior;
            previousOwner = other;
            toAdopt = legacy;
        }

        // Only a validated acknowledgement can commit an automatic match.
        void CommitPair()
        {
            if (proposedPair == null) return;
            string key = localKey, pair = proposedPair, expected = journal;
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            var legacy = toAdopt;
            if (EditorPrefs.GetString(owner, "") != previousOwner ||
                legacy.Exists(l => !l || !string.IsNullOrEmpty(l.ProjectScope)))
                throw new FormatException("Ownership changed during pairing. Review and reconnect.");
            if (legacy.Count > 0)
            {
                Undo.RecordObjects(legacy.ToArray(), "Pair existing Blendity objects");
                foreach (var link in legacy)
                {
                    if (link.TryGetComponent<Renderer>(out var renderer) && link.LinkedMaterials != null)
                    {
                        var materials = renderer.sharedMaterials;
                        link.ProjectTextures = ProjectMaps(materials);
                        link.ProjectSurfaceState = SurfaceState(materials);
                    }
                    // Legacy assets have no verified revision catalog. Keep the old
                    // files intact and allocate managed slots on the first paired update.
                    for (int level = 0; level < MaxLevels; ++level)
                        if (!string.IsNullOrEmpty(link.MeshAssetGuid(level)))
                            link.SetMeshAssetGuid(level, "");
                    link.ProjectScope = expected;
                    EditorUtility.SetDirty(link);
                }
            }
            EditorPrefs.SetString(key, pair);
            EditorPrefs.SetString(owner, key);
            proposedPair = null;
            toAdopt = null;
        }

        internal static void PairSettings()
        {
            string key = SceneKey();
            if (key == "") return;
            using (new EditorGUI.DisabledScope(LiveLinkClient.Busy))
            {
                string pair = EditorPrefs.GetString(key, "");
                if (!LiveLinkClient.Busy && !string.IsNullOrEmpty(pairProblem))
                {
                    EditorGUILayout.HelpBox(pairProblem, MessageType.Warning);
                    if (pendingPair != null && pendingKey == key &&
                        GUILayout.Button("Review pairing..."))
                    {
                        var offer = LiveLinkDiscovery.Read();
                        if (offer != null && pendingPair == offer.Pair && pendingPort == offer.Port &&
                            EditorUtility.DisplayDialog("Pair this scene?",
                            SceneManager.GetActiveScene().path + " ↔ " + offer.Scene +
                            "\n" + offer.Pair + "\nPair existing Blendity objects and create managed meshes? Prior mesh assets will stay on disk. " +
                            "Review the scene before saving. Previously paired objects are protected.", "Pair and connect", "Cancel"))
                        {
                            LiveLinkClient.Held = false;
                            approved = key + ":" + offer.Pair;
                            LiveLinkClient.Connect(offer.Port, offer.Scene);
                        }
                    }
                }
                else if (LiveLinkClient.Connected && pair == "")
                    EditorGUILayout.HelpBox("One-way delivery. Save both scenes and reconnect for Unity references.", MessageType.Info);
                string next = EditorGUILayout.DelayedTextField(new GUIContent("Project pairing",
                    "Paste project/branch/scene from Blendity into an empty saved scene. Blank uses legacy delivery."), pair).Trim();
                if (next != pair) EditorPrefs.SetString(key, next);
                if (pair == "") return;
                string archive = key + ".archive." + Hash128.Compute(pair);
                bool enabled = EditorPrefs.GetBool(archive, false);
                bool value = EditorGUILayout.Toggle("Deactivate source deletions", enabled);
                if (enabled != value) EditorPrefs.SetBool(archive, value);
                string pending = key + ".missing." + Hash128.Compute(pair);
                if (!EditorPrefs.HasKey(pending)) return;
                string id = EditorPrefs.GetString(pending);
                EditorGUILayout.HelpBox("Missing linked object " + id +
                    ". Restore on reconnect or unlink this object. Offline absence cannot request source deletion.",
                    MessageType.Warning);
                if (GUILayout.Button("Restore on reconnect"))
                {
                    EditorPrefs.SetBool(pending + "." + id, true);
                    EditorPrefs.DeleteKey(pending);
                }
                if (GUILayout.Button("Unlink this object"))
                {
                    EditorPrefs.SetBool(key + "." + Hash128.Compute(pair) + "." + SyncScope.Owner(id) + ".unlink", true);
                    EditorPrefs.DeleteKey(pending);
                }
            }
        }

        byte[] ProjectHello(byte[] legacy)
        {
            localKey = SceneKey();
            string pair = proposedPair ?? (localKey == "" ? "" : EditorPrefs.GetString(localKey, ""));
            if (pair == "")
            {
                foreach (var go in Objects.Values)
                    if (!string.IsNullOrEmpty(go.GetComponent<BlendityLink>().ProjectScope))
                        throw new FormatException("Reconnect with the original project pairing.");
                return receiver.Hello(legacy, Pipeline);
            }
            if (proposedPair == null && EditorPrefs.GetString("Blendity.PairOwner." + Hash128.Compute(pair), localKey) != localKey)
            {
                LiveLinkClient.Held = true;
                throw new FormatException("Another saved scene owns this pair. Review the original connection before reconnecting.");
            }
            scope = new SyncScope(pair, receiver);
            journal = localKey + "." + Hash128.Compute(pair) + ".";
            foreach (var go in Objects.Values)
            {
                var link = go.GetComponent<BlendityLink>();
                if (link.ProjectScope != journal && (toAdopt == null || !toAdopt.Contains(link)))
                    throw new FormatException("Use an empty scene or reconnect with the original pairing.");
                if (Deleted(link.Id)) retired.Add(link.Id);
            }
            return scope.Hello(legacy, Pipeline);
        }

        bool Deleted(long id) => EditorPrefs.GetString(journal + id + ".root", "").Contains("/delete/");

        static string SurfaceState(Material[] materials)
        {
            var state = new System.Text.StringBuilder();
            foreach (var material in materials)
                state.AppendLine(material ? EditorJsonUtility.ToJson(material) : "-");
            return Hash128.Compute(state.ToString()).ToString();
        }

        static Texture[] ProjectMaps(Material[] materials)
        {
            var result = new List<Texture>();
            foreach (var material in materials)
                if (material)
                    foreach (int property in material.GetTexturePropertyNameIDs())
                    {
                        // Unity may return a null-like wrapper for an unused shader slot.
                        // Preserve real objects so subsequent destruction still counts as an edit.
                        var texture = material.GetTexture(property);
                        result.Add(texture ? texture : null);
                    }
            return result.ToArray();
        }

        void CheckProjectMaterials(GameObject go)
        {
            if (scope == null || !go || !go.TryGetComponent<Renderer>(out var renderer)) return;
            var link = go.GetComponent<BlendityLink>();
            var original = link.LinkedMaterials;
            if (original == null || original.Length == 0) return;
            var current = renderer.sharedMaterials;
            if (current.Length != original.Length) throw new FormatException("Keeping local material slots.");
            for (int i = 0; i < current.Length; i++)
                if (current[i] != original[i] || (current[i] && (link.LinkedShaders == null ||
                    i >= link.LinkedShaders.Length || current[i].shader != link.LinkedShaders[i])))
                    throw new FormatException("Keeping local material or shader.");
            if (link.ProjectSurfaceState != SurfaceState(current))
                throw new FormatException("Keeping locally edited material.");
            var maps = ProjectMaps(current);
            var saved = link.ProjectTextures;
            if (saved == null || saved.Length != maps.Length) throw new FormatException("Unknown local textures.");
            for (int i = 0; i < maps.Length; ++i)
                if ((!ReferenceEquals(saved[i], null) && !saved[i] && saved[i].GetInstanceID() != 0) || maps[i] != saved[i])
                    throw new FormatException("Keeping local texture on " + go.name + " slot " + i + " (" + (ReferenceEquals(saved[i],null) ? 0 : saved[i].GetInstanceID()) + " vs " + (maps[i] ? maps[i].GetInstanceID() : 0) + ").");
        }

        internal sealed class PairingChanged : FormatException
        {
            internal PairingChanged(string reason) :
                base(reason + " Review the pairing in Blendity Live Link and reconnect.") { }
        }

        void CheckLocal()
        {
            // A missing root is expected only until the first paired acknowledgement.
            // A destroyed Unity object still has a managed reference.
            bool awaitingRoot = !scope.Ready && ReferenceEquals(root, null);
            if (origin != SceneManager.GetActiveScene() || localKey != SceneKey() ||
                (!awaitingRoot && (!root || root.gameObject.scene != origin)))
                throw new PairingChanged("The active Unity scene or its linked root changed.");
            if (EditorPrefs.GetString(localKey, "") != (proposedPair == null ? scope.Pair : previousPair))
                throw new PairingChanged("The saved Unity pairing changed.");
            if (proposedPair == null && EditorPrefs.GetString("Blendity.PairOwner." + Hash128.Compute(scope.Pair), localKey) != localKey)
                throw new PairingChanged("Another Unity scene owns this pairing.");
        }

        void CheckMissing(long id)
        {
            if (Unlinked(id) || Objects.TryGetValue(id, out var go) && go) return;
            if (!EditorPrefs.GetBool(journal + id + ".created", false) || scope.Mode == "automatic") return;
            string pending = localKey + ".missing." + Hash128.Compute(scope.Pair);
            if (EditorPrefs.GetBool(pending + "." + id, false)) return;
            EditorPrefs.SetString(pending, id.ToString());
            if (LiveLinkClient.Applier == this) LiveLinkClient.Held = true;
            throw new FormatException("Linked object missing. Open Blendity Live Link to restore or unlink.");
        }

        void MarkCreated(long id, BlendityLink link)
        {
            if (scope == null) return;
            link.ProjectScope = journal;
            EditorUtility.SetDirty(link);
            EditorPrefs.SetBool(journal + id + ".created", true);
            EditorPrefs.DeleteKey(localKey + ".missing." + Hash128.Compute(scope.Pair) + "." + id);
        }

        double nextCheck;
        // Revalidate linked owners on a saved edit or an asset change. The
        // socket tick must not walk the entire hierarchy while the user is idle.
        bool checkSavedOwners = true;
        internal void InvalidateSavedOwners() => checkSavedOwners = true;

        internal bool NeedsSnapshot()
        {
            if (scope == null || !scope.Ready || !snapshotStarted || seen != null ||
                EditorApplication.timeSinceStartup < nextCheck) return false;
            nextCheck = EditorApplication.timeSinceStartup + 1;
            CheckLocal();
            if (forceRepair) { forceRepair = false; return true; }
            if (catalogRevision != null && EditorApplication.timeSinceStartup >= nextMaintenance && Current())
                MaintainRecovery();
            if (saveOnly && !checkSavedOwners) return false;
            checkSavedOwners = false;
            foreach (var item in Objects)
            {
                if (!participants.Contains(item.Key) || retired.Contains(item.Key)) continue;
                if (Unlinked(item.Key)) continue;
                if (removals.ContainsKey(item.Key))
                {
                    if (MissingNow(item.Key)) continue;
                    InvalidateCatalog();
                    return true;
                }
                if (item.Value)
                {
                    CheckOwner(item.Key);
                    if (NeedsMeshRepair(item.Value.GetComponent<BlendityLink>())) return true;
                    continue;
                }
                CheckMissing(item.Key);
                return true;
            }
            return false;
        }

        static Matrix4x4 DecalPose(Transform t) => Matrix4x4.TRS(t.localPosition, t.localRotation, t.localScale);

        static void RecordDecalPose(GameObject go)
        {
            var link = go.GetComponent<BlendityLink>();
            if (!link || !link.WrappedDecal) return;
            var pose = DecalPose(go.transform);
            if (link.WrappedDecalParent == go.transform.parent && link.WrappedDecalPose == pose) return;
            link.WrappedDecalParent = go.transform.parent;
            link.WrappedDecalPose = pose;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
        }

        static void RecordWrappedDecal(GameObject go, bool wrapped)
        {
            var link = go.GetComponent<BlendityLink>();
            if (link.WrappedDecal != wrapped)
            {
                link.WrappedDecal = wrapped;
                link.WrappedDecalRenderer = wrapped ? go.GetComponent<MeshRenderer>() : null;
                link.WrappedDecalParent = null;
                EditorUtility.SetDirty(link);
                PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            }
            if (wrapped) RecordDecalPose(go);
        }

        static HashSet<long> ConvertedDecals(Json j, HashSet<long> ids)
        {
            if (!j.ContainsKey("uvOnlyDecals")) return null;
            if (!(j.Get("uvOnlyDecals") is List<object> values)) throw new FormatException("Invalid UV decal inventory.");
            var converted = new HashSet<long>();
            foreach (var value in values)
            {
                long id = SyncScope.Owner(value as string);
                if (ids.Contains(id) || !converted.Add(id)) throw new FormatException("Conflicting UV decal owner.");
            }
            return converted;
        }

        bool HideConvertedDecal(long id, Lazy<MeshOwnerLookup> lookup)
        {
            if (Unlinked(id) || Deleted(id) || retired.Contains(id) || removals.ContainsKey(id) ||
                !Objects.TryGetValue(id, out var go) || !go || !go.activeSelf || go.scene != origin) return false;
            var link = go.GetComponent<BlendityLink>();
            if (!link.WrappedDecal || link.Kind != "mesh" || link.ArchivedByLink || link.HiddenHelper ||
                link.KeepLocalLabel || link.LastWrittenLabel != go.name ||
                link.WrappedDecalParent != go.transform.parent || link.WrappedDecalPose != DecalPose(go.transform))
                return false;
            var renderer = link.WrappedDecalRenderer;
            if (!renderer || renderer != go.GetComponent<MeshRenderer>() || !renderer.enabled || renderer.HasPropertyBlock() ||
                link.RendererHiddenByLink || link.LinkedMaterials == null || link.LinkedMaterials.Length == 0) return false;
            try { CheckProjectMaterials(go); }
            catch (FormatException) { return false; }
            var row = ReadMesh(link.MeshAssetGuid(0));
            if (row == null || row.owner != id || row.level != 0 ||
                !LocalMeshOwnersMatch(row, go, OwnMesh(go), false, false, lookup?.Value)) return false;
            // The UV layer belongs to its host. Keep the original object and asset for a later wrap.
            Undo.RecordObjects(new UnityEngine.Object[] { renderer, link }, "Hide converted Blendity decal");
            renderer.enabled = false;
            link.RendererHiddenByLink = true;
            EditorUtility.SetDirty(link);
            EditorUtility.SetDirty(renderer);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);
            EditorSceneManager.MarkSceneDirty(go.scene);
            return true;
        }

        void Reconcile(Json j)
        {
            var ids = scope.Inventory(j);
            ulong revision = SyncScope.Number(j.GetString("revision"));
            string prior = EditorPrefs.GetString(journal + "inventory", "");
            if (prior != "" && revision <= SyncScope.Number(prior.Split('/')[0])) return;
            var converted = ConvertedDecals(j, ids);
            InvalidateCatalog();
            bool complete = participants.SetEquals(ids);
            if (!complete) expectedObjects = -1;
            int omitted = 0;
            foreach (long id in Objects.Keys)
            {
                CheckOwner(id);
                if (!ids.Contains(id)) ++omitted;
            }
            foreach (long id in ids)
                if (!Deleted(id)) CheckMissing(id);
            foreach (long id in Objects.Keys)
            {
                if (ids.Contains(id)) continue;
                omittedOwners.Add(id);
                participants.Remove(id);
                ChangeMembership(id);
                slots.Remove(id);
                if (previewId == id) ClearPreview();
            }
            string receipt = revision + "/" + string.Join(",", ids);
            EditorPrefs.SetString(journal + "inventory", receipt);
            if (complete) AcceptCatalog(j, ids, receipt);
            if (converted != null && ids.IsSubsetOf(participants))
            {
                var lookup = converted.Count > 1 ? new Lazy<MeshOwnerLookup>(() => new MeshOwnerLookup()) : null;
                foreach (long id in converted)
                    if (HideConvertedDecal(id, lookup)) --omitted;
            }
            receiver.Report = ids.Count + " source objects. " + omitted + " omitted objects retained.";
        }

        bool RouteProject(LiveLinkMessage m)
        {
            if (m.Type == "save1549" || m.Type == "savedAck1549")
            {
                SavedControl(m);
                return true;
            }
            if (m.Type == "referencePoll127")
            {
                PollReferences(m);
                return true;
            }
            if (scope == null)
            {
                if (m.Type == "sync126" || m.Type == "inventory126" || m.Type == "restore126")
                    throw new FormatException("Pair this Unity scene before project synchronization.");
                return false;
            }
            if (m.Json.GetString("type") == "revision126") throw new FormatException("Expected a nested revision.");
            CheckLocal();
            var j = m.Json;
            if (j.ContainsKey("revision126") && (m.Type == "ll125" || m.Type == "sync126" || m.Type == "sync"))
                throw new FormatException("Unexpected session revision.");
            if (m.Type == "ll125")
            {
                if (Bound && (!receiver.Matches(j) || !j.GetBool("ready") || j.GetNumber("v") != 1 || j.ContainsKey("bin")))
                    throw new FormatException("Reconnect before changing sessions.");
                return false;
            }
            if (m.Type == "sync126")
            {
                if (ReferenceEquals(root, null))
                    foreach (var candidate in origin.GetRootGameObjects())
                        if (candidate.name == RootName)
                            throw new PairingChanged("A linked root appeared during pairing.");
                scope.Bind(j);
                CommitPair();
                CreateRoot();
                receiver.Report = "";
                return true;
            }
            if (!scope.Ready)
            {
                // A legacy sender can start streaming before it reads the client hello.
                // Drop those frames and wait for an explicitly paired full replay.
                receiver.Report = "Waiting for a paired Blendity sender. No scene updates applied.";
                return true;
            }
            if (m.Type == "sync")
            {
                if (seen != null) throw new FormatException("Incomplete paired snapshot.");
                InvalidateCatalog();
                participants.Clear();
                snapshotStarted = true;
                InvalidateSavedOwners();
                ClearPreview();
            }
            if (!snapshotStarted && m.Type != "delete" && m.Type != "restore126") throw new FormatException("Missing paired snapshot.");
            if (j.ContainsKey("revision126"))
            {
                if (seen != null) throw new FormatException("Unexpected revision inside a snapshot.");
                Deliver(m);
                return true;
            }
            if (m.Type == "inventory126")
            {
                if (seen != null) throw new FormatException("Inventory before snapshot end.");
                Reconcile(j);
                return true;
            }
            if (m.Type == "delete" || m.Type == "restore126") throw new FormatException("Missing root revision.");
            if (!Bound || j.ContainsKey("session") && j.GetString("session") != Session ||
                j.ContainsKey("peer") && j.GetString("peer") != Peer)
                throw new FormatException("Foreign paired frame.");
            long id = j.GetId("id");
            if (id > 0 && (Unlinked(id) || removals.ContainsKey(id)))
            {
                if (m.Type == "mesh" && !j.ContainsKey("lightmap")) SkipBase(id);
                if (m.Type == "object")
                {
                    CheckSceneTarget(m);
                    seen?.Add(id);
                    participants.Add(id);
                }
                return true;
            }
            if (id > 0 && omittedOwners.Contains(id) && m.Type != "object") return true;
            if (id > 0 && (retired.Contains(id) || Deleted(id)))
            {
                if (m.Type == "mesh" && !j.ContainsKey("lightmap")) SkipBase(id);
                // Keep the session open for an explicit Restore Selected after reconnect.
                if (m.Type == "object" && seen != null)
                {
                    CheckSceneTarget(m);
                    seen.Add(id);
                }
                receiver.Report = "A deleted owner needs explicit restore.";
                return true;
            }
            if (id > 0 && m.Type != "object" && !participants.Contains(id) &&
                (m.Type == "mesh" || m.Type == "transform" || m.Type == "deform" || m.Type == "lodmesh"))
                throw new FormatException("Owner missing from current snapshot.");
            if (m.Type == "material")
            {
                int alias = SurfaceBytes.Integer(j.GetNumber("key"), 1, int.MaxValue);
                if (materialMsgs.TryGetValue(alias, out var prior) &&
                    prior.GetString("material126") != j.GetString("material126"))
                    throw new FormatException("Material identity changed. Reconnect before reusing an alias.");
            }
            if (m.Type == "object")
            {
                if (!participants.Contains(id))
                {
                    InvalidateCatalog();
                    if (seen == null) expectedBases = -1;
                }
                CheckMissing(SceneNumber(j, "id"));
                omittedOwners.Remove(id);
                participants.Add(id);
                if (Objects.TryGetValue(id, out var go) && go && go.GetComponent<BlendityLink>().Kind != j.GetString("kind", "empty"))
                    throw new FormatException("Unlink before changing a paired object kind.");
            }
            if ((m.Type == "mesh" || m.Type == "object") && Objects.TryGetValue(id, out var current))
                CheckProjectMaterials(current);
            if (m.Type == "mesh" || m.Type == "object" || m.Type == "material" || m.Type == "texture" ||
                m.Type == "deform") ClearPreview();
            return false;
        }

        // A resolved export must match the actual PNG before Unity allocates pixels.
        // Paired maps are transient textures, so there is no importer to reconfigure.
        static void CheckExportedMap(LiveLinkMessage m)
        {
            var b = m.Bin;
            uint Read(int i) => ((uint)b[i] << 24) | ((uint)b[i + 1] << 16) |
                                ((uint)b[i + 2] << 8) | b[i + 3];
            if (m.Json.GetString("format") != "png" || b == null || b.Length < 33 ||
                Read(0) != 0x89504e47 || Read(4) != 0x0d0a1a0a || Read(8) != 13 ||
                Read(12) != 0x49484452 || Read(16) == 0 || Read(20) == 0 ||
                Read(16) != m.Json.GetNumber("width") || Read(20) != m.Json.GetNumber("height"))
                throw new FormatException("Expected PNG at the exported resolution.");
        }

        void Deliver(LiveLinkMessage m)
        {
            Json j = scope.Envelope(m.Json);
            long id = SyncScope.Owner(j.GetString("object"));
            string op = j.GetString("op"), component = j.GetString("component");
            if (Unlinked(id))
            {
                if (m.Type == "mesh" && op == "final") SkipBase(id);
                return;
            }
            bool history = m.Json.ContainsKey("history127");
            bool prepare = m.Json.Get("prepare127") is bool prepareRequested && prepareRequested;
            if (m.Json.ContainsKey("prepare127") && (!history || !prepare)) return;
            if (history && (!receiver.Features.ContainsKey("history127") ||
                !(m.Json.Get("history127") is bool selected && selected) || m.Type != "mesh" ||
                op != (prepare ? "preview" : "final") || m.Json.GetString("meshSource") != "mesh_" + j.GetString("object") ||
                m.Json.GetString("instanceMode") != "follow")) return;
            string key = journal + id + ".", lane = key + component;
            ulong n = SyncScope.Number(j.GetString("revision"));
            string high = EditorPrefs.GetString(key + "max", "");
            string barrier = EditorPrefs.GetString(key + "root", "");
            bool guarded = history && m.Json.GetBool("guard127");
            string prior = EditorPrefs.GetString(lane, "");
            if (guarded && !prepare && prior == n + "/rejected/mesh")
            {
                SkipBase(id);
                HistoryReceipt(j, "rejected", "final");
                return;
            }
            if (!SyncScope.Advances(prior, j) ||
                (barrier != "" && n <= SyncScope.Number(barrier.Split('/')[0]))) return;
            Objects.TryGetValue(id, out var go);
            GlbMesh checkedMesh = null;
            if (guarded && !prepare)
            {
                // Only validation failures are definitive. OnMesh can already have
                // published when an exception escapes, so keep it outside the catch.
                try
                {
                    CheckOwner(id);
                    if (!go || Deleted(id) || omittedOwners.Contains(id) || !participants.Contains(id))
                        throw new FormatException("Missing restore target.");
                    checkedMesh = ValidateDelivery(id, m);
                }
                catch (Exception error) when (error is FormatException || error is InvalidOperationException ||
                                              error is MissingReferenceException)
                {
                    EditorPrefs.SetString(lane, n + "/rejected/mesh");
                    if (high == "" || n > SyncScope.Number(high)) EditorPrefs.SetString(key + "max", n.ToString());
                    SkipBase(id);
                    HistoryReceipt(j, "rejected", "final");
                    return;
                }
            }
            else CheckOwner(id);
            if (component == "root")
            {
                if (high != "" && n <= SyncScope.Number(high)) return;
                if (requested == id && op == "delete") requested = 0;
                InvalidateCatalog();
                ClearPreview();
                if (op == "delete")
                {
                    participants.Remove(id);
                    ChangeMembership(id);
                    retired.Add(id);
                    slots.Remove(id);
                    if (go && go.activeSelf && go.transform.childCount == 0 &&
                        EditorPrefs.GetBool(localKey + ".archive." + Hash128.Compute(scope.Pair), false))
                    {
                        Undo.RecordObject(go, "Archive Blendity object");
                        go.SetActive(false);
                        go.GetComponent<BlendityLink>().ArchivedByLink = true;
                        EditorUtility.SetDirty(go.GetComponent<BlendityLink>());
                    }
                }
                else
                {
                    if (!Deleted(id)) return;
                    retired.Remove(id);
                    if (go && go.GetComponent<BlendityLink>().ArchivedByLink)
                    {
                        go.SetActive(true);
                        go.GetComponent<BlendityLink>().ArchivedByLink = false;
                        EditorUtility.SetDirty(go.GetComponent<BlendityLink>());
                    }
                }
            }
            else
            {
                if (!go || Deleted(id) || omittedOwners.Contains(id))
                {
                    if (m.Type == "mesh" && op == "final" && !omittedOwners.Contains(id)) SkipBase(id);
                    return;
                }
                if (!participants.Contains(id))
                    throw new FormatException("Revision outside current snapshot.");
                if (m.Type == "texture")
                {
                    if (op != "cancel") CheckExportedMap(m);
                    DeliverMap(id, m, j);
                }
                else DeliverMesh(id, m, op, prepare, checkedMesh);
                if (prepare)
                {
                    HistoryReceipt(j, "prepared", guarded ? "prepare" : "");
                    return;
                }
            }
            EditorPrefs.SetString(lane, n + "/" + op + "/" + component);
            if (high == "" || n > SyncScope.Number(high)) EditorPrefs.SetString(key + "max", n.ToString());
            if (component == "root") RecordRoot(id, n, op);
            if (history) HistoryReceipt(j, "applied");
        }

        [Serializable]
        sealed class MeshReceipt
        {
            public string t = "ll125_ack", feature, peer, scene, session, owner, revision, status, phase;
            public int v = 1, version = 1;
        }

        void HistoryReceipt(Json j, string status, string phase = "")
        {
            var receipt = new MeshReceipt {
                phase = phase, feature = "history127", peer = Peer, scene = Scene, session = Session,
                owner = j.GetString("object"), revision = j.GetString("revision"), status = status
            };
            if (!LiveLinkClient.SendExtension(this, JsonUtility.ToJson(receipt)))
                receiver.Report = "Restore receipt interrupted. Reconnect to refresh the session.";
        }
    }
}
