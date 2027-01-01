// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
using JsonObject = System.Collections.Generic.Dictionary<string, object>;
#if UNITY_6000_0_OR_NEWER
using Surface = UnityEngine.PhysicsMaterial;
#else
using Surface = UnityEngine.PhysicMaterial;
#endif

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        // Keep tombstones until the next full sync, even through object deletion.
        readonly Dictionary<long, (ulong sequence, string digest)> colliderVersions =
            new Dictionary<long, (ulong, string)>();

        readonly HashSet<GameObject> installedSets = new HashSet<GameObject>();

        void ResetColliderSets()
        {
            colliderVersions.Clear();
            installedSets.Clear();
            // Clear the old replay cache immediately. Wait for a complete snapshot
            // before treating an omitted collider as a removal.
            colliderMsgs.Clear();
            colliderStale.Clear();
        }

        void FinishColliderSync()
        {
            foreach (var owner in Objects)
                if ((scope == null || participants.Contains(owner.Key)) && owner.Value && !colliderMsgs.ContainsKey(owner.Key) && !colliderVersions.ContainsKey(owner.Key))
                    RetireColliders(owner.Value, owner.Key);
        }

        static void RequireSet(bool valid, string reason)
        {
            if (!valid) throw new System.FormatException("Auto Colliders: " + reason);
        }

        static ulong DecimalId(string s)
        {
            ulong value;
            RequireSet(ulong.TryParse(s, out value) && value != 0 &&
                value.ToString(System.Globalization.CultureInfo.InvariantCulture) == s, "invalid decimal ID");
            return value;
        }

        // Component centers express translation, but independent rotations, layers and
        // per-trigger callbacks need the original child transforms.
        static bool PackSolidBoxes(List<object> parts)
        {
            if (parts.Count < 2) return false;
            double layer = -1;
            foreach (var item in parts)
            {
                var p = item as JsonObject;
                if (p == null || p.GetString("shape") != "box" || p.GetBool("trigger") ||
                    !ColliderVector(p, "rotation", 4)) return false;
                var q = p.GetFloats("rotation");
                if (q[0] != 0 || q[1] != 0 || q[2] != 0) return false;
                if (layer < 0) layer = p.GetNumber("layer", -1);
                if (layer != p.GetNumber("layer", -1)) return false;
            }
            return true;
        }

        void OnColliderSet(LiveLinkMessage message)
        {
            var j = message.Json;
            long id = j.GetId("id");
            ulong seq = DecimalId(j.GetString("seq"));
            string op = j.GetString("op");
            RequireSet(j.GetNumber("v") == 2 && id > 0 && id <= 9007199254740991L &&
                j.GetNumber("id") == id && message.ColliderDigest != null &&
                (op == "set" || (op == "remove" && j.Count == 5) ||
                (op == "unavailable" && j.Count == 6 && System.Text.RegularExpressions.Regex.IsMatch(
                    j.GetString("reason"), @"\A[A-Za-z0-9_-]{1,64}\z"))),
                "invalid envelope, reconnect");
            if (colliderVersions.TryGetValue(id, out var last) && seq <= last.sequence)
            {
                RequireSet(seq < last.sequence || last.digest == message.ColliderDigest, "conflicting sequence, reconnect");
                return;
            }
            colliderVersions[id] = (seq, message.ColliderDigest);
            string label = "Auto Colliders " + id + " #" + seq + " ";
            if (!Objects.TryGetValue(id, out var owner) || !owner)
            {
                RequireSet(op != "set", "missing owner, reconnect");
                return;
            }
            if (op != "set")
            {
                RetireColliders(owner, id);
                Debug.Log(label + op + " " + j.GetString("reason"));
                return;
            }

            // Prepare an inactive hierarchy, then transfer only a complete, validated set.
            var stage = new GameObject("Blendity collider staging");
            stage.SetActive(false);
            try
            {
                DecimalId(j.GetString("source"));
                var parts = j.GetList("parts");
                RequireSet(j.Count == 8 && j.GetString("motion") == "static" &&
                    !owner.GetComponentInParent<Rigidbody>(true) && !owner.GetComponentInParent<ArticulationBody>(true),
                    "requires a static owner");
                RequireSet(parts.Count >= 1, "part count");
                bool packed = PackSolidBoxes(parts);
                var boxes = packed ? new BoxCollider[parts.Count] : null;
                var ids = packed ? new string[parts.Count] : null;
                int index = 0;
                ulong previous = 0;
                foreach (var item in parts)
                {
                    var p = item as JsonObject;
                    RequireSet(p != null, "invalid part");
                    ulong key = DecimalId(p.GetString("part"));
                    RequireSet(key > previous, "unordered or duplicate parts");
                    previous = key;
                    var box = StagePart(stage, owner.transform, p, packed);
                    if (packed)
                    {
                        boxes[index] = box;
                        ids[index++] = p.GetString("part");
                    }
                }
                var retained = packed ? null : MatchTriggers(owner, stage.transform);
                RetireColliders(owner, id, retained == null ? null : new HashSet<BlendityPart>(retained.Values));
                Transform group;
                if (packed)
                {
                    var link = owner.GetComponent<BlendityLink>();
                    RequireSet(link && index == parts.Count, "incomplete box set");
                    group = stage.transform;
                    group.SetParent(owner.transform, false);
                    RequireSet(group.parent == owner.transform, "cannot attach colliders");
                    stage.name = "Colliders";
                    link.ColliderRoot = group;
                    link.PackedBoxes = boxes;
                    link.PackedBoxIds = ids;
                    stage.SetActive(true);
                    stage = null; // The owner now handles cleanup, including failed validation.
                    EditorUtility.SetDirty(link);
                    PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                }
                else
                {
                    RequireSet(stage.transform.childCount == parts.Count, "incomplete staging");
                    group = EnsureColliderGroup(owner);
                    for (int i = 0; i < parts.Count; ++i)
                    {
                        var child = stage.transform.GetChild(0);
                        var staged = child.GetComponent<BlendityPart>();
                        if (retained.TryGetValue(staged.ColliderId, out var existing))
                        {
                            UpdateTrigger(existing, staged);
                            Object.DestroyImmediate(child.gameObject);
                            child = existing.transform;
                        }
                        else child.SetParent(group, false);
                        RequireSet(child.parent == group, "cannot attach part");
                        child.SetSiblingIndex(i);
                    }
                }
                var counts = CheckInstalledSet(owner);
                installedSets.Add(owner);
                volumeSources[id] = j.GetString("source");
                Debug.Log(label + "applied in " + owner.scene.name + " on " + owner.name + "/" + group.name +
                    ": " + parts.Count + " parts, " + counts.boxes + " BoxCollider, " +
                    counts.active + " active solid boxes, " + counts.triggers + " trigger boxes" +
                    (packed ? ", one GameObject" : ""), owner);
            }
            catch (System.Exception e)
            {
                RetireColliders(owner, id);
                Debug.LogWarning(label + "rejected: " + e.Message);
            }
            finally
            {
                if (stage)
                {
                    RetireColliders(stage, id);
                    Object.DestroyImmediate(stage);
                }
            }
        }

        // Match only the saved owner's direct children. Names alone cannot identify
        // a generated collider, and a holder may also have a manual collider.
        static Dictionary<string, BlendityPart> MatchTriggers(GameObject owner, Transform stage)
        {
            var result = new Dictionary<string, BlendityPart>();
            var group = ColliderGroup(owner.transform);
            if (!group || group.parent != owner.transform || !group.gameObject.activeSelf ||
                group.localPosition != Vector3.zero || group.localRotation != Quaternion.identity ||
                group.localScale != Vector3.one || group.GetComponents<Component>().Length != 1)
                return result;

            var incoming = new Dictionary<string, Collider>();
            foreach (Transform child in stage)
            {
                var part = child.GetComponent<BlendityPart>();
                var collider = part.GeneratedCollider;
                if (collider.isTrigger && !(collider is MeshCollider))
                    incoming.Add(part.ColliderId, collider);
            }
            var seen = new HashSet<string>();
            foreach (Transform child in group)
            {
                var part = child.GetComponent<BlendityPart>();
                if (!part || part.Role != BlendityPart.ColliderRole || string.IsNullOrEmpty(part.ColliderId) ||
                    !incoming.TryGetValue(part.ColliderId, out var next)) continue;
                if (!seen.Add(part.ColliderId))
                {
                    result.Remove(part.ColliderId);
                    continue;
                }
                var current = part.GeneratedCollider;
                if (!current || current.gameObject != child.gameObject || !current.isTrigger ||
                    current.attachedRigidbody || current.attachedArticulationBody ||
                    current.GetType() != next.GetType() || child.GetComponent<BlendityLink>() ||
                    !child.gameObject.activeSelf || child.localScale != Vector3.one) continue;
                result.Add(part.ColliderId, part);
            }
            return result;
        }

        static void UpdateTrigger(BlendityPart existing, BlendityPart staged)
        {
            var current = existing.GeneratedCollider;
            var next = staged.GeneratedCollider;
            var holder = existing.transform;
            if (!holder.localPosition.Equals(staged.transform.localPosition))
                holder.localPosition = staged.transform.localPosition;
            if (!holder.localRotation.Equals(staged.transform.localRotation))
                holder.localRotation = staged.transform.localRotation;
            if (holder.gameObject.layer != staged.gameObject.layer) holder.gameObject.layer = staged.gameObject.layer;
            if (current.excludeLayers.value != next.excludeLayers.value) current.excludeLayers = next.excludeLayers;
            if (current.sharedMaterial != next.sharedMaterial) current.sharedMaterial = next.sharedMaterial;
            if (!current.enabled) current.enabled = true;
            if (current is BoxCollider box && next is BoxCollider updatedBox)
            {
                if (!box.center.Equals(updatedBox.center)) box.center = updatedBox.center;
                if (!box.size.Equals(updatedBox.size)) box.size = updatedBox.size;
            }
            else if (current is SphereCollider sphere && next is SphereCollider updatedSphere)
            {
                if (!sphere.center.Equals(updatedSphere.center)) sphere.center = updatedSphere.center;
                if (sphere.radius != updatedSphere.radius) sphere.radius = updatedSphere.radius;
            }
            else if (current is CapsuleCollider capsule && next is CapsuleCollider updatedCapsule)
            {
                if (!capsule.center.Equals(updatedCapsule.center)) capsule.center = updatedCapsule.center;
                if (capsule.radius != updatedCapsule.radius) capsule.radius = updatedCapsule.radius;
                if (capsule.height != updatedCapsule.height) capsule.height = updatedCapsule.height;
                if (capsule.direction != updatedCapsule.direction) capsule.direction = updatedCapsule.direction;
            }
            PrefabUtility.RecordPrefabInstancePropertyModifications(holder);
            PrefabUtility.RecordPrefabInstancePropertyModifications(holder.gameObject);
            PrefabUtility.RecordPrefabInstancePropertyModifications(current);
        }

        static void CheckPartMatrix(Matrix4x4 world, bool round)
        {
            Vector3 x = world.GetColumn(0), y = world.GetColumn(1), z = world.GetColumn(2);
            float min = Mathf.Min(x.magnitude, y.magnitude, z.magnitude);
            RequireSet(min > 1e-5f && Mathf.Abs(Vector3.Dot(x.normalized, y.normalized)) < 1e-5f &&
                Mathf.Abs(Vector3.Dot(y.normalized, z.normalized)) < 1e-5f &&
                Mathf.Abs(Vector3.Dot(x.normalized, z.normalized)) < 1e-5f, "sheared or singular transform");
            if (round)
                RequireSet(Mathf.Max(x.magnitude, y.magnitude, z.magnitude) <= min * 1.000001f,
                    "nonuniform round shape");
        }

        static (int boxes, int active, int triggers) CheckInstalledSet(GameObject owner)
        {
            int boxes = 0, active = 0, triggers = 0;
            var group = ColliderGroup(owner.transform);
            var link = owner.GetComponent<BlendityLink>();
            if (link && link.PackedBoxes != null && link.PackedBoxes.Length > 0)
            {
                RequireSet(group && group.parent == owner.transform, "missing box group");
                CheckPartMatrix(group.localToWorldMatrix, false);
                foreach (var box in link.PackedBoxes)
                {
                    RequireSet(box && box.transform == group && !box.attachedRigidbody &&
                        !box.attachedArticulationBody && !box.isTrigger, "missing or nonstatic box");
                    ++boxes;
                    if (box.enabled && group.gameObject.activeInHierarchy) ++active;
                }
            }
            foreach (Transform child in group ?? owner.transform)
            {
                var marker = child.GetComponent<BlendityPart>();
                if (!marker || marker.Role != BlendityPart.ColliderRole) continue;
                var collider = marker.GeneratedCollider;
                RequireSet(collider && !collider.attachedRigidbody && !collider.attachedArticulationBody,
                    "missing collider or nonstatic owner");
                if (collider is BoxCollider)
                {
                    ++boxes;
                    if (collider.isTrigger) ++triggers;
                    else if (collider.enabled && child.gameObject.activeInHierarchy) ++active;
                }
                CheckPartMatrix(child.localToWorldMatrix, collider is SphereCollider || collider is CapsuleCollider);
                if (marker.GeneratedHull && child.gameObject.activeInHierarchy)
                    RequireSet(collider.bounds.size.sqrMagnitude > 0, "convex cooking failed");
            }
            return (boxes, active, triggers);
        }

        // Transform-only updates can change a descendant's effective scale without a new set.
        void RecheckColliderSets(GameObject changed)
        {
            if (installedSets.Count == 0) return;
            foreach (var link in changed.GetComponentsInChildren<BlendityLink>(true))
            {
                if (!installedSets.Contains(link.gameObject)) continue;
                try { CheckInstalledSet(link.gameObject); }
                catch (System.FormatException e)
                {
                    RetireColliders(link.gameObject, link.Id);
                    Debug.LogWarning("Auto Colliders " + link.Id + " retired: " + e.Message);
                }
            }
        }

        static BoxCollider StagePart(GameObject stage, Transform owner, JsonObject p, bool packed)
        {
            RequireSet(ColliderVector(p, "center", 3) && ColliderVector(p, "rotation", 4) &&
                p.Get("trigger") is bool && p.Get("material") is string, "invalid part fields");
            var q = Rotation(p.GetFloats("rotation"));
            RequireSet(Mathf.Abs(Quaternion.Dot(q, q) - 1) <= 0.000002f, "rotation");
            string shape = p.GetString("shape");
            CheckPartMatrix(owner.localToWorldMatrix * Matrix4x4.Rotate(q.normalized),
                shape == "sphere" || shape == "capsule");
            if (shape == "box")
            {
                RequireSet(p.Count == 9 && ColliderVector(p, "size", 3) &&
                    Mathf.Min(p.GetFloats("size")) >= 0.002f, "box size");
            }
            else if (shape == "sphere" || shape == "capsule")
            {
                float r = (float)p.GetNumber("radius"), h = (float)p.GetNumber("height");
                RequireSet(r >= 0.001f && r <= 1e6f && (shape == "sphere" ? p.Count == 9 :
                    p.Count == 10 && h > 2 * r && h <= 1e6f), "radius or height");
            }
            else RequireSet(shape == "hull" && p.Count == 10, "unknown geometry");

            double l = p.GetNumber("layer", -1), m = p.GetNumber("mask", -1);
            RequireSet(l >= 0 && l <= 31 && (int)l == l && m >= 0 && m <= uint.MaxValue && (uint)m == m,
                "invalid layer or mask");
            // The wire default imposes no extra exclusions. Unity still applies its project
            // matrix (including VRChat's reserved layers). Never force-enable ignored pairs.
            if ((uint)m != uint.MaxValue)
            {
                for (int i = 0; i < 32; ++i)
                    RequireSet(((uint)m & (1u << i)) == 0 || !Physics.GetIgnoreLayerCollision((int)l, i),
                        "project layer matrix excludes requested collisions");
            }
            string key = p.GetString("material");
            Surface surface = key.Length == 0 ? null : ResolveSurface(key);
            Collider collider;
            if (packed)
            {
                stage.layer = (int)l;
                var box = stage.AddComponent<BoxCollider>();
                box.center = Position(p.GetFloats("center"));
                box.size = Scale(p.GetFloats("size"));
                collider = box;
            }
            else
            {
                var marker = MakeCollider(stage, p, true);
                marker.gameObject.layer = (int)l;
                collider = marker.GeneratedCollider;
            }
            collider.excludeLayers = unchecked((int)~(uint)m);
            collider.sharedMaterial = surface;
            collider.isTrigger = p.GetBool("trigger");
            return collider as BoxCollider;
        }

        // Labels opt an asset into a cross-engine key. Never select by display name or search order.
        static Surface ResolveSurface(string key)
        {
            Surface result = null;
            if (System.Guid.TryParseExact(key, "N", out _))
                result = AssetDatabase.LoadAssetAtPath<Surface>(AssetDatabase.GUIDToAssetPath(key));
            else
            {
                RequireSet(System.Text.RegularExpressions.Regex.IsMatch(key, @"\A[A-Za-z0-9_-]{1,64}\z"),
                    "unsupported material key");
                string label = "BlendityCollider-" + key;
                foreach (string guid in AssetDatabase.FindAssets("l:" + label))
                {
                    var candidate = AssetDatabase.LoadAssetAtPath<Surface>(AssetDatabase.GUIDToAssetPath(guid));
                    if (!candidate || System.Array.IndexOf(AssetDatabase.GetLabels(candidate), label) < 0) continue;
                    RequireSet(!result, "ambiguous material " + key);
                    result = candidate;
                }
            }
            RequireSet(result != null, "missing physics material " + key);
            return result;
        }

        static Mesh BuildHull(JsonObject p)
        {
            var vertices = p.GetList("vertices");
            var triangles = p.GetList("triangles");
            int n = vertices.Count;
            RequireSet(n >= 4 && n <= 64 && triangles.Count == 2 * n - 4, "hull counts");
            var points = new Vector3[n];
            for (int i = 0; i < n; ++i)
            {
                var v = vertices[i] as List<object>;
                RequireSet(v != null && v.Count == 3 && v.TrueForAll(a => a is double && System.Math.Abs((double)a) <= 1e6),
                    "hull vertex");
                points[i] = new Vector3(-(float)(double)v[0], (float)(double)v[1], (float)(double)v[2]);
                for (int k = 0; k < i; ++k)
                    RequireSet((points[i] - points[k]).sqrMagnitude > 1e-12f, "duplicate vertex");
            }
            var indices = new int[3 * triangles.Count];
            var edges = new HashSet<int>();
            var used = new HashSet<int>();
            int offset = 0;
            foreach (var face in triangles)
            {
                var t = face as List<object>;
                RequireSet(t != null && t.Count == 3 && t.TrueForAll(a => a is double &&
                    (double)a >= 0 && (double)a < n && (int)(double)a == (double)a), "hull index");
                // Reflect X once, reversing the triangle to keep outward winding.
                int a0 = (int)(double)t[0], b = (int)(double)t[2], c = (int)(double)t[1];
                indices[offset++] = a0;
                indices[offset++] = b;
                indices[offset++] = c;
                RequireSet(edges.Add(a0 * n + b) && edges.Add(b * n + c) && edges.Add(c * n + a0), "repeated edge");
                used.Add(a0);
                used.Add(b);
                used.Add(c);
                var normal = Vector3.Cross(points[b] - points[a0], points[c] - points[a0]);
                float length = normal.magnitude;
                RequireSet(length > 1e-12f, "degenerate face");
                float depth = 0;
                foreach (var point in points)
                {
                    float d = Vector3.Dot(normal / length, point - points[a0]);
                    RequireSet(d <= 1e-6f, "nonconvex or reversed hull");
                    depth = Mathf.Min(depth, d);
                }
                RequireSet(depth < -1e-6f, "flat hull");
            }
            RequireSet(used.Count == n, "unused vertex");
            foreach (int edge in edges)
                RequireSet(edges.Contains(edge % n * n + edge / n), "open hull");
            return new Mesh { name = "Blendity hull", vertices = points, triangles = indices };
        }
    }
}
