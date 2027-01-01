// SPDX-License-Identifier: GPL-2.0-or-later
// On every GameObject Blendity's Live Link made: the Editor bridge finds its objects again by Id. With VRChat's SDK in the
// project it is one of VRChat's editor-only components (round 396: the SDK's checks had refused an avatar carrying it -
// "will be removed by the client"); its builds drop it without a word.
using UnityEngine;

namespace Blendity.LiveLink
{
    [DisallowMultipleComponent]
    public sealed class BlendityLink : MonoBehaviour
#if BLENDITY_VRCSDK
        , VRC.SDKBase.IEditorOnly
#endif
    {
        [Tooltip("The object's id in Blendity (stable through undo and Play).")]
        public long Id;
        [HideInInspector] public string ProjectScope;
        [HideInInspector] public string LastSourceLabel, LastWrittenLabel;
        [HideInInspector] public bool KeepLocalLabel;
        [HideInInspector] public bool ArchivedByLink;
        [HideInInspector] public Texture[] ProjectTextures;
        [HideInInspector] public string ProjectSurfaceState;
        [Tooltip("mesh, light, camera, armature or empty.")]
        public string Kind = "empty";
        [Tooltip("The armature object this bone belongs to (0: not a bone).")]
        public long BoneOf;
        [HideInInspector] public bool HiddenHelper;
        [HideInInspector] public bool RendererHiddenByLink;
        [HideInInspector] public bool WrappedDecal;
        [HideInInspector] public MeshRenderer WrappedDecalRenderer;
        [HideInInspector] public Matrix4x4 WrappedDecalPose;
        [HideInInspector] public Transform WrappedDecalParent;
        // Only these exact generated materials and shaders can be replaced after a domain reload.
        [HideInInspector] public Material[] LinkedMaterials;
        [HideInInspector] public Shader[] LinkedShaders;
        // This reference, never a name lookup, distinguishes generated collision from user children.
        [HideInInspector] public Transform ColliderRoot;
        // Native component frames identify selections by SDK type and order within that type.
        // Keep the slot even if Unity deletes its target, so later selections never shift.
        [System.Serializable]
        public sealed class SdkSelection
        {
            public string TypeName;
            public int Ordinal;
            public Component Target;
        }
        [HideInInspector] public SdkSelection[] LinkedSdkComponents;

        // Parallel references retain stable wire identities and distinguish user-added boxes.
        [HideInInspector] public BoxCollider[] PackedBoxes;
        [HideInInspector] public string[] PackedBoxIds;
        [SerializeField, HideInInspector]
        string[] meshAssetGuids;

        // Ordinals identify owned lights even after a rename or a scene reload.
        // A null first slot means the source component carries the first pose.
        [HideInInspector] public Light[] LinkedPlacementLights;
        [HideInInspector] public bool PlacementSourceEnabled, PlacementUsesOwner;
        [HideInInspector] public string PlacementSourceStamp;
        [HideInInspector] public Light LinkedMeshLight;
        [HideInInspector] public string MeshLightStamp;
        [HideInInspector] public string[] PlacementStamps;

        // Only update the original generated component while its last imported settings match.
        [HideInInspector] public Component LinkedProbeGroup;
        [HideInInspector] public Vector3[] LinkedProbePositions;
        [HideInInspector] public bool HasLinkedProbeGroup, LinkedProbeEnabled, LinkedProbeDering;
        [HideInInspector] public ReflectionProbe LinkedReflectionProbe;
        [HideInInspector] public string LinkedReflectionStamp;
        [HideInInspector] public Texture LinkedReflectionBake, LinkedReflectionCustom;

        // The renderer index is scene-global and transient. Persist the pair, never a slot number.
        [HideInInspector] public Texture2D BakedPage;
        [HideInInspector] public Mesh BakedMesh;
        [HideInInspector] public Matrix4x4 BakedTransform;
        [HideInInspector] public string BakedGeometry;
        [HideInInspector] public BlendityLink[] BakedDirectLights;
        // Unity may rebuild Light.bakingOutput on scene load. Keep the original non-baked
        // state separately so disconnect/reopen followed by a clear restores the same light.
        [HideInInspector] public bool UsesLinkedBake;
        // Only a lighting copy explicitly opts into following an unchanged light across restarts.
        [HideInInspector] public string LightingCopyStamp;
        [HideInInspector] public LightmapBakeType OriginalBakeType;
        [HideInInspector] public MixedLightingMode OriginalMixedMode;
        [HideInInspector] public int OriginalMaskChannel, OriginalProbeIndex;

        // Shared placements borrow a GUID. Only the source claims ownership.
        [HideInInspector] public bool MeshFrozen;
        [SerializeField, HideInInspector] string[] borrowedGuids;
        [SerializeField, HideInInspector] Mesh[] frozenMeshes;

        public string BorrowedGuid(int level) => borrowedGuids != null && level < borrowedGuids.Length
            ? borrowedGuids[level] : null;
        public bool Borrows(int level) => !FrozenMesh(level) && !string.IsNullOrEmpty(BorrowedGuid(level));
        public bool FollowsMesh(int level, string guid) => !MeshFrozen && Borrows(level) &&
            borrowedGuids[level] == guid && string.IsNullOrEmpty(MeshAssetGuid(level));
        public Mesh FrozenMesh(int level) => frozenMeshes != null && level < frozenMeshes.Length ? frozenMeshes[level] : null;

        public void SetBorrowedMesh(int level, string guid, Mesh frozen)
        {
            if (borrowedGuids == null || level >= borrowedGuids.Length)
                System.Array.Resize(ref borrowedGuids, level + 1);
            if (frozenMeshes == null || level >= frozenMeshes.Length)
                System.Array.Resize(ref frozenMeshes, level + 1);
            borrowedGuids[level] = guid;
            frozenMeshes[level] = frozen;
        }

        public string MeshAssetGuid(int level)
        {
            return meshAssetGuids != null && level < meshAssetGuids.Length ? meshAssetGuids[level] : null;
        }

        public void SetMeshAssetGuid(int level, string guid)
        {
            if (meshAssetGuids == null || level >= meshAssetGuids.Length)
                System.Array.Resize(ref meshAssetGuids, level + 1);
            meshAssetGuids[level] = guid;
        }
    }
}
