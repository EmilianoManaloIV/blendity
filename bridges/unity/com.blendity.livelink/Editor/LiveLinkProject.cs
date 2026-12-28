// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEditor;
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

        internal static void PairSettings()
        {
            string key = SceneKey();
            if (key == "") return;
            using (new EditorGUI.DisabledScope(LiveLinkClient.Busy))
            {
                string pair = EditorPrefs.GetString(key, "");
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
            string pair = localKey == "" ? "" : EditorPrefs.GetString(localKey, "");
            if (pair == "")
            {
                foreach (var go in Objects.Values)
                    if (!string.IsNullOrEmpty(go.GetComponent<BlendityLink>().ProjectScope))
                        throw new FormatException("Reconnect with the original project pairing.");
                return receiver.Hello(legacy, Pipeline);
            }
            scope = new SyncScope(pair, receiver);
            journal = localKey + "." + Hash128.Compute(pair) + ".";
            foreach (var go in Objects.Values)
            {
                var link = go.GetComponent<BlendityLink>();
                if (link.ProjectScope != journal)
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
                        result.Add(material.GetTexture(property));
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
                if ((!ReferenceEquals(saved[i], null) && !saved[i]) || maps[i] != saved[i])
                    throw new FormatException("Keeping local texture.");
        }

        void CheckLocal()
        {
            if (!root || root.gameObject.scene != SceneManager.GetActiveScene() || localKey != SceneKey() ||
                EditorPrefs.GetString(localKey, "") != scope.Pair)
                throw new FormatException("Active Unity pairing changed. Reconnect.");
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
        internal bool NeedsSnapshot()
        {
            if (scope == null || !scope.Ready || !snapshotStarted || seen != null ||
                EditorApplication.timeSinceStartup < nextCheck) return false;
            nextCheck = EditorApplication.timeSinceStartup + 1;
            CheckLocal();
            if (catalogRevision != null && EditorApplication.timeSinceStartup >= nextMaintenance && Current())
                MaintainRecovery();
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
                if (item.Value) { CheckOwner(item.Key); continue; }
                CheckMissing(item.Key);
                return true;
            }
            return false;
        }

        void Reconcile(Json j)
        {
            InvalidateCatalog();
            var ids = scope.Inventory(j);
            ulong revision = SyncScope.Number(j.GetString("revision"));
            string prior = EditorPrefs.GetString(journal + "inventory", "");
            if (prior != "" && revision <= SyncScope.Number(prior.Split('/')[0])) return;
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
                slots.Remove(id);
                if (previewId == id) ClearPreview();
            }
            string receipt = revision + "/" + string.Join(",", ids);
            EditorPrefs.SetString(journal + "inventory", receipt);
            if (complete) AcceptCatalog(j, ids, receipt);
            receiver.Report = ids.Count + " source objects. " + omitted + " omitted objects retained.";
        }

        bool RouteProject(LiveLinkMessage m)
        {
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
                scope.Bind(j);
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
                if (!participants.Contains(id)) InvalidateCatalog();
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

        void Deliver(LiveLinkMessage m)
        {
            Json j = scope.Envelope(m.Json);
            long id = SyncScope.Owner(j.GetString("object"));
            if (Unlinked(id)) return;
            string op = j.GetString("op"), component = j.GetString("component");
            string key = journal + id + ".", lane = key + component;
            ulong n = SyncScope.Number(j.GetString("revision"));
            string high = EditorPrefs.GetString(key + "max", "");
            string barrier = EditorPrefs.GetString(key + "root", "");
            if (!SyncScope.Advances(EditorPrefs.GetString(lane, ""), j) ||
                (barrier != "" && n <= SyncScope.Number(barrier.Split('/')[0]))) return;
            CheckOwner(id);
            Objects.TryGetValue(id, out var go);
            if (component == "root")
            {
                if (high != "" && n <= SyncScope.Number(high)) return;
                if (requested == id && op == "delete") requested = 0;
                InvalidateCatalog();
                ClearPreview();
                if (op == "delete")
                {
                    participants.Remove(id);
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
                if (!go || Deleted(id) || omittedOwners.Contains(id)) return;
                if (!participants.Contains(id))
                    throw new FormatException("Revision outside current snapshot.");
                if (m.Type == "texture") DeliverMap(id, m, j);
                else DeliverMesh(id, m, op);
            }
            EditorPrefs.SetString(lane, n + "/" + op + "/" + component);
            if (high == "" || n > SyncScope.Number(high)) EditorPrefs.SetString(key + "max", n.ToString());
            if (component == "root") RecordRoot(id, n, op);
        }
    }
}
