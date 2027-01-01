// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using UnityEditor;
using UnityEngine;
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        bool FollowerCollider(Transform group, NativeMesh row) =>
            group.parent && group == ColliderGroup(group.parent) && Follows(group.parent.gameObject, row);

        bool Follows(GameObject target, NativeMesh row)
        {
            if (row.level != 0)
            {
                if (!target.transform.parent || Part(target.transform.parent.gameObject,
                    BlendityPart.Level, row.level)?.gameObject != target) return false;
                target = target.transform.parent.gameObject;
            }
            var link = target.GetComponent<BlendityLink>();
            return link && link.ProjectScope == journal && link.Id != row.owner &&
                Objects.TryGetValue(link.Id, out var indexed) && indexed == target &&
                target.scene == root.gameObject.scene && target.transform.IsChildOf(root) &&
                participants.Contains(link.Id) && !Unlinked(link.Id) && !Deleted(link.Id) && !omittedOwners.Contains(link.Id) &&
                link.FollowsMesh(row.level, row.guid);
        }

        static MeshFilter PlacementFilter(GameObject go, int level)
        {
            if (level == 0) return go.GetComponent<MeshFilter>();
            var part = Part(go, BlendityPart.Level, level);
            return part ? part.GetComponent<MeshFilter>() : null;
        }

        static long MeshSource(Json j, long id)
        {
            if (!j.ContainsKey("meshSource")) return id;
            string token = j.GetString("meshSource");
            if (!token.StartsWith("mesh_", StringComparison.Ordinal)) throw new FormatException("Invalid mesh source.");
            return SyncScope.Owner(token.Substring(5));
        }

        // Validate every borrowed level before detaching any of them.
        void DetachPlacement(BlendityLink link)
        {
            for (int i = 0; i < MaxLevels; ++i)
            {
                if (!link.Borrows(i)) continue;
                var filter = PlacementFilter(link.gameObject, i);
                if (!filter || !filter.sharedMesh || !link.FollowsMesh(i,
                    AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(filter.sharedMesh))))
                    throw new InvalidOperationException("Keeping a replaced Unity instance.");
            }
            for (int i = 0; i < MaxLevels; ++i)
            {
                if (!link.Borrows(i)) continue;
                var filter = PlacementFilter(link.gameObject, i);
                filter.sharedMesh = UnityEngine.Object.Instantiate(filter.sharedMesh);
                link.SetBorrowedMesh(i, link.BorrowedGuid(i), filter.sharedMesh);
                PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
            }
            ColliderAgain(link.Id);
        }

        // A route change is permission to replace this reference only. Neither the old
        // asset nor other placements can be rewritten based on the new source token.
        bool VerifiedBorrow(BlendityLink link, int level, Mesh current)
        {
            var row = ReadMesh(link.BorrowedGuid(level));
            return current && row != null && !row.superseded && row.level == level && row.owner != link.Id &&
                link.FollowsMesh(level, row.guid) && VerifiedAsset(row, AssetDatabase.GetAssetPath(current)) &&
                AssetDatabase.LoadMainAssetAtPath(AssetDatabase.GetAssetPath(current)) == current;
        }

        void StartIndependentSlot(BlendityLink link, int level, GlbMesh geometry, Json frame)
        {
            var filter = PlacementFilter(link.gameObject, level);
            var frozen = link.FrozenMesh(level);
            if (!filter || !filter.sharedMesh || frame.GetString("instanceMode") != "follow" ||
                (frozen ? filter.sharedMesh != frozen : !VerifiedBorrow(link, level, filter.sharedMesh)))
                throw new InvalidOperationException("Keeping a replaced or unverified Unity reference.");

            var prior = link.BorrowedGuid(level);
            var mesh = BuildMesh(geometry, link.name + (level == 0 ? "" : "_LOD" + level));
            // StoreMesh creates a fresh journal entry for the elected placement.
            bool wasFrozen = link.MeshFrozen;
            link.SetBorrowedMesh(level, null, null);
            link.MeshFrozen = false;
            try { filter.sharedMesh = StoreMesh(link.gameObject, level, mesh); }
            catch
            {
                link.SetBorrowedMesh(level, prior, frozen);
                link.MeshFrozen = wasFrozen;
                throw;
            }
            if (level == 0)
            {
                ClearPage(link.gameObject);
                topology[link.Id] = frame.GetNumber("topology").ToString("R") + "/" + frame.GetNumber("verts");
            }
            FinishPlacement(link, filter, level, geometry);
        }

        // Only a verified borrower can replace a frozen source. A lower ID returning
        // from freeze may reclaim the same asset. Never promote on a follower frame.
        bool PromotePlacement(BlendityLink next, int level, Json frame, GlbMesh geometry)
        {
            var revision = frame.GetDict("revision126");
            var row = ReadMesh(next.BorrowedGuid(level));
            var filter = PlacementFilter(next.gameObject, level);
            if (row == null || row.level != level || !filter || !filter.sharedMesh ||
                !string.IsNullOrEmpty(next.MeshAssetGuid(level)) ||
                row.owner == next.Id || row.superseded)
                throw new InvalidOperationException("Missing previous Unity mesh owner.");
            string last = EditorPrefs.GetString(journal + row.owner + ".mesh", "");
            if (revision != null && last.Length != 0 &&
                SyncScope.Number(revision.GetString("revision")) < SyncScope.Number(last.Split('/')[0]))
                throw new InvalidOperationException("Stale Unity mesh handoff.");
            foreach (var other in NativeInventory())
                if (!other.superseded && other.owner == next.Id && other.level == level)
                    throw new InvalidOperationException("Occupied Unity mesh slot.");

            Objects.TryGetValue(row.owner, out var go);
            bool retained = !go || !participants.Contains(row.owner) || Deleted(row.owner) ||
                omittedOwners.Contains(row.owner) || Unlinked(row.owner);
            if (!retained) CheckOwner(row.owner);
            var previous = retained ? null : go.GetComponent<BlendityLink>();
            if (retained || (!previous.MeshFrozen && next.Borrows(level)))
            {
                StartIndependentSlot(next, level, geometry, frame);
                return true;
            }
            var origin = PlacementFilter(go, level);
            var frozen = next.FrozenMesh(level);
            if (!origin || !origin.sharedMesh || previous.MeshAssetGuid(level) != row.guid ||
                (frozen ? filter.sharedMesh != frozen : filter.sharedMesh != origin.sharedMesh) ||
                (!previous.MeshFrozen && (!frozen || next.Id >= previous.Id)))
                throw new InvalidOperationException("Keeping the current Unity mesh owner.");
            var active = origin.sharedMesh;
            CheckedMeshSlot(previous, level, active);

            if (row.pathOwner == 0) row.pathOwner = previous.Id;
            row.owner = next.Id;
            SaveMesh(row);
            previous.SetMeshAssetGuid(level, null);
            if (previous.MeshFrozen) origin.sharedMesh = UnityEngine.Object.Instantiate(active);
            previous.SetBorrowedMesh(level, row.guid, previous.MeshFrozen ? origin.sharedMesh : null);
            next.SetBorrowedMesh(level, null, null);
            next.SetMeshAssetGuid(level, row.guid);
            filter.sharedMesh = active;
            if (level == 0)
            {
                appliedMeshes[previous.Id] = origin.sharedMesh;
                appliedMeshes[next.Id] = active;
                ColliderAgain(previous.Id);
                ColliderAgain(next.Id);
            }
            PrefabUtility.RecordPrefabInstancePropertyModifications(origin);
            PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
            SavePlacement(previous);
            SavePlacement(next);
            return false;
        }

        bool ManagedPlacement(Json j, GameObject go, int level, GlbMesh geometry)
        {
            if (scope == null) return false;
            var link = go.GetComponent<BlendityLink>();
            long source = MeshSource(j, link.Id);
            string mode = j.ContainsKey("instanceMode") ? j.GetString("instanceMode") : "follow";
            if (mode != "follow" && mode != "frozen" && mode != "unlinked")
                throw new FormatException("Invalid mesh instance mode.");
            if (source != link.Id && (!participants.Contains(source) || Deleted(source) || Unlinked(source) ||
                !Objects.TryGetValue(source, out var supplied) || !supplied))
                throw new InvalidOperationException("Missing managed mesh source.");
            if (source != link.Id) CheckOwner(source);
            if (j.ContainsKey("instanceMode") && !j.ContainsKey("meshSource"))
                throw new FormatException("A placement mode requires its mesh source.");
            if (mode != "follow")
            {
                // Do not accept a mode change addressed to another source or an empty placement.
                var current = PlacementFilter(go, level);
                if (!current || !current.sharedMesh || (link.Borrows(level) &&
                    source != link.Id && !link.FollowsMesh(level,
                        Objects[source].GetComponent<BlendityLink>()?.MeshAssetGuid(level))))
                    throw new InvalidOperationException("Bind this placement before detaching it.");
                if (!link.Borrows(level) && !link.FrozenMesh(level))
                {
                    if (source != link.Id)
                        throw new InvalidOperationException("Cannot detach a different source.");
                    CheckedMeshSlot(link, level, current.sharedMesh);
                }
                DetachPlacement(link);
                link.MeshFrozen = true;
                if (mode == "unlinked") EditorPrefs.SetBool(journal + link.Id + ".unlink", true);
                SavePlacement(link);
                return true;
            }
            if (link.MeshFrozen && !j.ContainsKey("instanceMode")) return true;
            if (source == link.Id)
            {
                if (link.Borrows(level) || link.FrozenMesh(level))
                {
                    if (!j.ContainsKey("meshSource") || mode != "follow" || geometry.Joints != null ||
                        geometry.Targets.Count != 0 || j.ContainsKey("lightmap") || j.ContainsKey("skin") ||
                        j.ContainsKey("shapes") || go.GetComponent<SkinnedMeshRenderer>())
                        throw new InvalidOperationException("Expected a full static source frame.");
                    if (PromotePlacement(link, level, j, geometry)) return true;
                }
                if (link.MeshFrozen) { link.MeshFrozen = false; SavePlacement(link); }
                return false;
            }

            var owner = Objects[source];
            if (!owner.transform.IsChildOf(root) || owner.GetComponent<SkinnedMeshRenderer>() ||
                owner.scene != go.scene || !owner.TryGetComponent<BlendityLink>(out var original) ||
                original.Id != source || original.ProjectScope != journal || link.ProjectScope != journal ||
                !string.IsNullOrEmpty(link.MeshAssetGuid(level)) || geometry.Joints != null ||
                geometry.Targets.Count != 0 || j.ContainsKey("skin") || j.ContainsKey("shapes") ||
                j.ContainsKey("lightmap") || go.GetComponent<SkinnedMeshRenderer>() ||
                level == 0 && !meshes.ContainsKey(source))
                throw new InvalidOperationException("Expected an active static mesh source and a free placement.");
            var origin = PlacementFilter(owner, level);
            if (!origin || !origin.sharedMesh) throw new InvalidOperationException("Send the source mesh first.");
            var active = origin.sharedMesh;
            var row = CheckedMeshSlot(original, level, active);
            if (original.MeshFrozen || !MatchingMesh(active, geometry))
                throw new InvalidOperationException("Send the current source geometry before its placements.");
            var filter = PlacementFilter(go, level);
            if ((link.Borrows(level) || link.FrozenMesh(level)) && (!filter || !filter.sharedMesh && !link.FollowsMesh(level, row.guid)))
                throw new InvalidOperationException("Keeping a removed Unity reference.");
            if (filter && filter.sharedMesh && filter.sharedMesh != link.FrozenMesh(level) &&
                !VerifiedBorrow(link, level, filter.sharedMesh))
                throw new InvalidOperationException("Keeping a local Unity mesh.");
            if (!filter && level > 0) filter = LevelObject(go, level).GetComponent<MeshFilter>();
            if (!filter) throw new InvalidOperationException("Missing instance filter.");
            filter.sharedMesh = active;
            link.SetBorrowedMesh(level, row.guid, null);
            link.MeshFrozen = false;
            FinishPlacement(link, filter, level, geometry);
            return true;
        }

        void FinishPlacement(BlendityLink link, MeshFilter filter, int level, GlbMesh geometry)
        {
            var go = link.gameObject;
            PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
            SavePlacement(link);
            if (level == 0)
            {
                meshes[link.Id] = geometry;
                appliedMeshes[link.Id] = filter.sharedMesh;
                AssignMaterials(link.Id);
                ColliderAgain(link.Id);
            }
            else SetLods(link.Id, go);
        }

        static void SavePlacement(BlendityLink link)
        {
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            MeshSceneChanged(link.gameObject);
        }
    }
}
