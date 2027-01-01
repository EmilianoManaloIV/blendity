// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Globalization;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
#if UNITY_6000_5_OR_NEWER
using OwnerKey = UnityEngine.EntityId;
#else
using OwnerKey = System.Int32;
#endif
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        string catalogRevision, inventoryReceipt;
        int days;
        readonly Dictionary<OwnerKey, long> liveOwners = new Dictionary<OwnerKey, long>();
        readonly Dictionary<long, string> removals = new Dictionary<long, string>();
        long requested;
        string PendingRemovalKey => localKey + ".missing." + Hash128.Compute(scope.Pair);
        bool Unlinked(long id) => EditorPrefs.GetBool(journal + id + ".unlink", false);

        bool Current()
        {
            return catalogRevision != null && scope.Ready && Bound && seen == null &&
                LiveLinkClient.Applier == this && LiveLinkClient.Connected && !EditorApplication.isPlayingOrWillChangePlaymode &&
                !Playing && !EditorApplication.isCompiling && !EditorApplication.isUpdating && Pipeline == CurrentPipeline() &&
                root && root.gameObject.scene == SceneManager.GetActiveScene() && SceneKey() == localKey &&
                EditorPrefs.GetString(localKey) == scope.Pair && EditorPrefs.GetString(journal + "inventory") == inventoryReceipt;
        }

        bool Submit(string action, long id = 0)
        {
            if (!Current()) return false;
            string[] p = scope.Pair.Split('/');
            // Pair and session tokens were restricted to ASCII at handshake.
            string line = "{'t':'catalog126','v':1,'project':'" + p[0] + "','branch':'" + p[1] +
                "','scene':'" + p[2] + "','peer':'" + Peer + "','session':'" + Session +
                "','destination':'unity_" + Hash128.Compute(localKey) + "','revision':'" + catalogRevision +
                "','action':'" + action + "'";
            if (id > 0) line += ",'owner':'" + id + "','event':'" + removals[id] + "'";
            return LiveLinkClient.SendCatalog(this, (line + "}").Replace('\'', '"'));
        }

        void InvalidateCatalog()
        {
            if (requested != 0) Submit("cancel", requested);
            requested = 0;
            registration = null;
            catalogRevision = null;
            liveOwners.Clear();
            removals.Clear();
        }

        void AcceptCatalog(Json j, HashSet<long> ids, string receipt)
        {
            double retention = j.GetNumber("retention_days", -1);
            if (j.GetNumber("catalog126") != 1 || retention < 0 || retention > int.MaxValue ||
                retention != Math.Floor(retention) || expectedObjects < 0 || !participants.SetEquals(ids)) return;
            foreach (long id in ids)
            {
                if (Unlinked(id)) continue;
                if (Deleted(id) || !Objects.TryGetValue(id, out var go) || !go) return;
#if UNITY_6000_5_OR_NEWER
                liveOwners.Add(go.GetEntityId(), id);
#else
                liveOwners.Add(go.GetInstanceID(), id);
#endif
            }
            NativeInventory(); // Validate every record before announcing readiness.
            days = (int)retention;
            inventoryReceipt = receipt;
            catalogRevision = j.GetString("revision");
            if (!Submit("ready")) { InvalidateCatalog(); return; }
            nextMaintenance = 0; // Wait for the scoped replay and any buffered root operations to drain.
        }

        internal void ObserveDestruction(OwnerKey instance)
        {
            if (scope == null || scope.Mode == "automatic" || !Current() ||
                !liveOwners.TryGetValue(instance, out long id) || !participants.Contains(id) ||
                Objects[id] || Deleted(id) || Unlinked(id) || removals.ContainsKey(id)) return;
            string key = journal + id + ".event";
            if (!ulong.TryParse(EditorPrefs.GetString(key, "0"), NumberStyles.None,
                CultureInfo.InvariantCulture, out var prior) || prior == ulong.MaxValue) return;
            string next = (prior + 1).ToString(CultureInfo.InvariantCulture);
            EditorPrefs.SetString(key, next);
            if (EditorPrefs.GetString(key) == next) removals.Add(id, next);
        }

        bool MissingNow(long id)
        {
            if (!Current() || !removals.ContainsKey(id) || !participants.Contains(id) ||
                Deleted(id) || Unlinked(id) || Objects[id]) return false;
            foreach (var link in Resources.FindObjectsOfTypeAll<BlendityLink>())
                if (link && link.ProjectScope == journal && link.Id == id) return false;
            return true;
        }

        internal void CatalogSettings()
        {
            if (scope == null || !Current()) return;
            RecoverySettings();
            foreach (var item in removals)
            {
                long id = item.Key;
                if (!MissingNow(id) || requested != 0 && requested != id) continue;
                EditorGUILayout.HelpBox("Unity removed linked object " + id + " in " + scope.Pair, MessageType.Warning);
                if (requested == id)
                {
                    if (GUILayout.Button("Cancel source request and disconnect"))
                    {
                        InvalidateCatalog();
                        LiveLinkClient.Hold();
                    }
                    else EditorGUILayout.LabelField("Waiting for separate Blendity confirmation");
                    return;
                }
                if (GUILayout.Button("Restore on reconnect"))
                {
                    EditorPrefs.SetBool(PendingRemovalKey + "." + id, true);
                    LiveLinkClient.Hold();
                }
                else if (GUILayout.Button("Unlink this object"))
                {
                    EditorPrefs.SetBool(journal + id + ".unlink", true);
                    LiveLinkClient.Hold();
                }
                else if (scope.Mode == "two_way" && GUILayout.Button("Request deletion in Blendity…") &&
                    EditorUtility.DisplayDialog("Request source deletion?",
                        "Ask Blendity to delete object " + id + " in " + scope.Pair +
                        " and its linked copies. Confirm separately in Blendity.", "Request deletion", "Cancel") &&
                    MissingNow(id) && LiveLinkClient.Drained(this) && Submit("reverse", id)) requested = id;
                return;
            }
        }
    }
}
