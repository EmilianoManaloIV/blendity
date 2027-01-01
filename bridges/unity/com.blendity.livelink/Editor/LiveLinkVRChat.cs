// SPDX-License-Identifier: GPL-2.0-or-later
// Only explicit native components in vrccomponents select VRChat setup. Resolve SDK types
// by name so the same bridge also runs in projects without the SDK.
using System;
using System.Collections.Generic;
using System.Reflection;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        public const string AvatarDescriptorType = "VRC.SDK3.Avatars.Components.VRCAvatarDescriptor";
        public const string PhysBoneType = "VRC.SDK3.Dynamics.PhysBone.Components.VRCPhysBone";
        public const string SceneDescriptorType = "VRC.SDK3.Components.VRCSceneDescriptor";
        public const string PipelineManagerType = "VRC.Core.PipelineManager";
        public const string PhysBonesName = "Blendity PhysBones";
        const StaticEditorFlags StaticFlags = StaticEditorFlags.ContributeGI | StaticEditorFlags.BatchingStatic | StaticEditorFlags.OccluderStatic |
                                              StaticEditorFlags.OccludeeStatic | StaticEditorFlags.ReflectionProbeStatic;
        readonly HashSet<long> madeStatic = new HashSet<long>();  // (objects whose static flags this link set: only those it clears)
        static Dictionary<string, Type> components;  // (every component type by its full name: made once a domain)

        /// <summary>A component type by its full name (VRChat's SDK, when the project has it), or null.</summary>
        public static Type FindType(string fullName)
        {
            if (components == null)
            {
                components = new Dictionary<string, Type>();
                foreach (var t in TypeCache.GetTypesDerivedFrom<Component>())
                    components[t.FullName ?? t.Name] = t;
            }
            Type found;
            return components.TryGetValue(fullName, out found) ? found : null;
        }

        /* A public field set when it is there and takes the value (an enum by its name); left alone otherwise. */
        static void SetMember(object target, string name, object value)
        {
            var f = target.GetType().GetField(name, BindingFlags.Public | BindingFlags.Instance);
            if (f == null)
                return;
            if (f.FieldType.IsEnum && value is string)
            {
                if (Enum.IsDefined(f.FieldType, value))
                    f.SetValue(target, Enum.Parse(f.FieldType, (string)value));
                return;
            }
            if (value == null ? !f.FieldType.IsValueType : f.FieldType.IsInstanceOfType(value))
                f.SetValue(target, value);
        }

        // ------------------------------------------------------------ static flags

        /* Static flags on an object Blendity marks static; taken off only where this link put them (the user's own stay). */
        void SetStatic(long id, GameObject go, bool on)
        {
            if (!on && !madeStatic.Remove(id))
                return;
            if (on)
                madeStatic.Add(id);
            var flags = GameObjectUtility.GetStaticEditorFlags(go);
            var want = on ? flags | StaticFlags : flags & ~StaticFlags;
            if (want != flags)
                GameObjectUtility.SetStaticEditorFlags(go, want);
        }

        // ------------------------------------------------------------ round 402: the avatar's components in full

        public const string PhysBoneColliderType = "VRC.SDK3.Dynamics.PhysBone.Components.VRCPhysBoneCollider";
        public const string ContactSenderType = "VRC.SDK3.Dynamics.Contact.Components.VRCContactSender";
        public const string ContactReceiverType = "VRC.SDK3.Dynamics.Contact.Components.VRCContactReceiver";
        readonly Dictionary<long, string> vrcWritten = new Dictionary<long, string>();  // (each object's last components message: set again only when it changed)

        /* The avatar's VRChat components as Blendity holds them (round 402, ADR 0100): the descriptor's every field, each
         * PhysBone, PhysBone Collider, Contact Sender / Receiver and VRC Constraint - set on the real SDK's components by
         * reflection (enums by their names, object references by Blendity's ids, assets by their paths); "none" leaves existing
         * components alone. The link owns what it sets: a message equal to the last is left alone. */
        void OnVrcComponents(Dictionary<string, object> j)
        {
            long id = j.GetId("id");
            GameObject go;
            if (!Objects.TryGetValue(id, out go) || go == null)
                return;
            string key = Key(j);
            string last;
            if (vrcWritten.TryGetValue(id, out last) && last == key)
                return;
            vrcWritten[id] = key;
            if (j.GetBool("none"))
                return;
            var list = j.Get("components") as List<object>;
            if (list == null)
                return;
            var counts = new Dictionary<Type, int>();
            foreach (var o in list)
            {
                var c = o as Dictionary<string, object>;
                if (c == null)
                    continue;
                try
                {
                    Component made = null;
                    switch (c.GetString("kind", ""))
                    {
                        case "descriptor": made = SetDescriptor(go, c); break;
                        case "physbone": made = SetPhysBone(go, c, counts); break;
                        case "collider": made = SetPhysBoneCollider(go, c, counts); break;
                        case "sender": made = SetContact(go, c, false, counts); break;
                        case "receiver": made = SetContact(go, c, true, counts); break;
                        case "constraint": made = SetConstraint(go, c, counts); break;
                        case "scenedescriptor": made = SetSceneDescriptor(go, c); break;  // (round 403)
                        case "pipeline": made = SetPipeline(go, c); break;
                    }
                    if (made != null)
                        EditorUtility.SetDirty(made);
                }
                catch (Exception e)
                {
                    Debug.LogWarning("Blendity Live Link: a VRChat component of " + go.name + " not set (" + e.Message + ")");
                }
            }
        }

        static object EnumOf(Type t, string name)
        {
            return t.IsEnum && Enum.IsDefined(t, name) ? Enum.Parse(t, name) : null;
        }

        /* A field set by its name: a number, a bool, a string, an enum by its name, a Transform by Blendity's id, a Vector3
         * / Quaternion from its numbers, an asset by its path. */
        void Set(object target, string field, object value)
        {
            if (target == null)
                return;
            var f = target.GetType().GetField(field, BindingFlags.Public | BindingFlags.Instance);
            if (f == null)
                return;
            var t = f.FieldType;
            object v = null;
            if (t.IsEnum && value is string) v = EnumOf(t, (string)value);
            else if (t == typeof(float) && value is double) v = (float)(double)value;
            else if (t == typeof(int) && value is double) v = (int)(double)value;
            else if (t == typeof(bool) && value is bool) v = value;
            else if (t == typeof(string) && value is string) v = value;
            else if (t == typeof(Transform) && value is double) v = TransformOf((long)(double)value);
            else if (t == typeof(GameObject) && value is double) { var tr0 = TransformOf((long)(double)value); v = tr0 != null ? tr0.gameObject : null; }
            else if (t == typeof(Transform[]) && value is Transform[]) v = value;
            else if (t == typeof(Transform[]) && value is List<object>) { var ts = new List<Transform>(); foreach (var f0 in Floats(value)) { var tr = TransformOf((long)f0); if (tr != null) ts.Add(tr); } v = ts.ToArray(); }
            else if (t == typeof(Vector3) && value is List<object>) { var a = Floats(value); v = a.Length >= 3 ? (object)new Vector3(a[0], a[1], a[2]) : null; }
            else if (t == typeof(Quaternion) && value is List<object>) { var a = Floats(value); v = a.Length >= 4 ? (object)new Quaternion(a[0], a[1], a[2], a[3]) : null; }
            else if (typeof(Component).IsAssignableFrom(t) && value is Component && t.IsInstanceOfType(value)) v = value;
            else if (t == typeof(string[]) && value is List<object>) v = ((List<object>)value).ConvertAll(x => x as string ?? "").ToArray();
            else if (t == typeof(int[]) && value is List<object>) { var a = Floats(value); var ints = new int[a.Length]; for (int i = 0; i < a.Length; i++) ints[i] = (int)a[i]; v = ints; }
            else if (t == typeof(int[]) && value is int[]) v = value;
            else if (t == typeof(string[]) && value is string[]) v = value;
            else if (typeof(UnityEngine.Object).IsAssignableFrom(t) && value is string) v = ((string)value).Length > 0 ? AssetDatabase.LoadAssetAtPath((string)value, t) : null;
            if (v != null)  // (review 402: never a null or an empty path over what Unity holds - a reference Blendity couldn't name stays)
                f.SetValue(target, v);
        }

        static float[] Floats(object value)
        {
            var l = value as List<object>;
            if (l == null)
                return new float[0];
            var a = new float[l.Count];
            for (int i = 0; i < l.Count; i++)
                a[i] = l[i] is double ? (float)(double)l[i] : 0f;
            return a;
        }

        Transform TransformOf(long id)
        {
            GameObject go;
            return id != 0 && Objects.TryGetValue(id, out go) && go != null ? go.transform : null;
        }

        /* Fields from the message's keys with the same names (the SDK's serialized names). */
        void SetAll(object target, Dictionary<string, object> c, params string[] names)
        {
            foreach (var n in names)
                if (c.ContainsKey(n))
                    Set(target, n, c[n]);
        }

        // Never infer ownership from component order on the GameObject. A pre-existing
        // singleton (including one created by the SDK) belongs to Unity until explicitly linked.
        static Component SelectedComponent(GameObject go, Type type, Dictionary<Type, int> counts = null)
        {
            var link = go.GetComponent<BlendityLink>();
            if (link == null || type == null)
                return null;
            int ordinal = 0;
            if (counts != null)
            {
                counts.TryGetValue(type, out ordinal);
                counts[type] = ordinal + 1;
            }
            var slots = link.LinkedSdkComponents ?? Array.Empty<BlendityLink.SdkSelection>();
            var slot = Array.Find(slots, x => x != null && x.TypeName == type.FullName && x.Ordinal == ordinal);
            if (slot != null && slot.Target != null)
                return slot.Target.gameObject == go && slot.Target.GetType() == type ? slot.Target : null;
            if (counts == null && go.GetComponent(type) != null)
            {
                Debug.LogWarning("Blendity Live Link: kept the existing " + type.Name + " on " + go.name, go);
                return null;
            }
            var made = go.AddComponent(type);
            if (made == null)
                return null;
            if (slot == null)
            {
                slot = new BlendityLink.SdkSelection { TypeName = type.FullName, Ordinal = ordinal };
                Array.Resize(ref slots, slots.Length + 1);
                slots[slots.Length - 1] = slot;
                link.LinkedSdkComponents = slots;
            }
            slot.Target = made;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            return made;
        }

        Component SetDescriptor(GameObject go, Dictionary<string, object> c)
        {
            var type = FindType(AvatarDescriptorType);
            if (type == null)
                return null;
            var desc = SelectedComponent(go, type);
            if (desc == null)
                return null;
            if (go.GetComponent<Animator>() == null)
                go.AddComponent<Animator>();
            Set(desc, "ViewPosition", c["view"]);
            Set(desc, "lipSync", c.GetString("lipSync", "Default"));
            Set(desc, "lipSyncJawBone", c["jaw"]);
            Set(desc, "lipSyncJawClosed", c["jawClosed"]);
            Set(desc, "lipSyncJawOpen", c["jawOpen"]);
            var mesh = TransformOf((long)c.GetNumber("visemeMesh", 0));
            Set(desc, "VisemeSkinnedMesh", mesh != null ? mesh.GetComponent<SkinnedMeshRenderer>() : null);
            Set(desc, "MouthOpenBlendShapeName", c.GetString("mouthOpen", ""));
            Set(desc, "lipSyncJawBlendShapeName", c.GetString("jawFlapShape", ""));
            var visemes = c.Get("visemes") as List<object>;
            if (visemes != null)
                Set(desc, "VisemeBlendShapes", visemes.ConvertAll(v => v as string ?? "").ToArray());
            Set(desc, "enableEyeLook", c.GetBool("eyeLook"));
            var field = type.GetField("customEyeLookSettings", BindingFlags.Public | BindingFlags.Instance);
            object settings = field != null ? field.GetValue(desc) : null;
            if (settings != null)
            {
                var move = settings.GetType().GetField("eyeMovement", BindingFlags.Public | BindingFlags.Instance);
                object m = move != null ? move.GetValue(settings) : null;
                if (m != null)
                {
                    Set(m, "confidence", c["confidence"]);
                    Set(m, "excitement", c["excitement"]);
                    move.SetValue(settings, m);
                }
                Set(settings, "leftEye", c["leftEye"]);
                Set(settings, "rightEye", c["rightEye"]);
                string[] looks = { "eyesLookingStraight", "eyesLookingUp", "eyesLookingDown", "eyesLookingLeft", "eyesLookingRight" };
                string[] keys = { "straight", "up", "down", "left", "right" };
                for (int k = 0; k < 5; k++)
                {
                    var lf = settings.GetType().GetField(looks[k], BindingFlags.Public | BindingFlags.Instance);
                    var lj = c.GetDict(keys[k]);
                    object look = lf != null ? lf.GetValue(settings) : null;
                    if (look == null || lj == null)
                        continue;
                    Set(look, "linked", lj.GetBool("linked", true));
                    Set(look, "left", lj["left"]);
                    Set(look, "right", lj["right"]);
                    lf.SetValue(settings, look);
                }
                Set(settings, "eyelidType", c.GetString("eyelidType", "None"));
                var bones = Floats(c.Get("eyelidBones"));
                string[] lids = { "upperLeftEyelid", "upperRightEyelid", "lowerLeftEyelid", "lowerRightEyelid" };
                for (int k = 0; k < 4 && k < bones.Length; k++)
                    Set(settings, lids[k], (double)bones[k]);
                var lidMesh = TransformOf((long)c.GetNumber("eyelidsMesh", 0));
                Set(settings, "eyelidsSkinnedMesh", lidMesh != null ? lidMesh.GetComponent<SkinnedMeshRenderer>() : null);
                var shapes = Floats(c.Get("eyelidShapes"));
                if (shapes.Length >= 3)
                    Set(settings, "eyelidsBlendshapes", new[] { (int)shapes[0], (int)shapes[1], (int)shapes[2] });
                field.SetValue(desc, settings);
            }
            Set(desc, "customizeAnimationLayers", c.GetBool("customizeLayers"));
            SetLayers(desc, c.Get("layers") as List<object>);
            Set(desc, "customExpressions", c.GetBool("customExpressions"));
            Set(desc, "expressionsMenu", c.GetString("menu", ""));
            Set(desc, "expressionParameters", c.GetString("parameters", ""));
            return desc;
        }

        /* The playable layers: the 5 base and 3 special, each a struct of the SDK's CustomAnimLayer. */
        void SetLayers(Component desc, List<object> layers)
        {
            if (layers == null || layers.Count < 8)
                return;
            foreach (var pair in new[] { new { name = "baseAnimationLayers", from = 0, count = 5 }, new { name = "specialAnimationLayers", from = 5, count = 3 } })
            {
                var f = desc.GetType().GetField(pair.name, BindingFlags.Public | BindingFlags.Instance);
                var arr = f != null ? f.GetValue(desc) as Array : null;
                if (arr == null || arr.Length < pair.count)
                    continue;
                for (int k = 0; k < pair.count; k++)
                {
                    var lj = layers[pair.from + k] as Dictionary<string, object>;
                    object layer = arr.GetValue(k);
                    if (lj == null || layer == null)
                        continue;
                    Set(layer, "isEnabled", lj.GetBool("enabled"));
                    var tf = layer.GetType().GetField("type", BindingFlags.Public | BindingFlags.Instance);
                    if (tf != null && tf.FieldType.IsEnum)
                        tf.SetValue(layer, Enum.ToObject(tf.FieldType, (int)lj.GetNumber("type", 0)));
                    Set(layer, "animatorController", lj.GetString("controller", ""));
                    Set(layer, "mask", lj.GetString("mask", ""));
                    Set(layer, "isDefault", lj.GetBool("default", true));
                    arr.SetValue(layer, k);
                }
                f.SetValue(desc, arr);
            }
        }

        Component SetPhysBone(GameObject go, Dictionary<string, object> c, Dictionary<Type, int> counts)
        {
            var pb = SelectedComponent(go, FindType(PhysBoneType), counts);
            if (pb == null)
                return null;
            SetAll(pb, c, "integrationType", "multiChildType", "pull", "spring", "stiffness", "gravity", "gravityFalloff", "immobileType", "immobile", "allowCollision",
                   "radius", "limitType", "maxAngleX", "maxAngleZ", "allowGrabbing", "allowPosing", "grabMovement", "maxStretch", "maxSquish", "stretchMotion",
                   "snapToHand", "isAnimated", "resetWhenDisabled", "parameter", "showGizmos");
            Set(pb, "rootTransform", c["root"]);
            Set(pb, "endpointPosition", c["endpoint"]);
            Set(pb, "limitRotation", c["limitRotation"]);
            SetTransformList(pb, "ignoreTransforms", c.Get("ignore"));
            SetComponentList(pb, "colliders", c.Get("colliders"), FindType(PhysBoneColliderType));
            ((Behaviour)pb).enabled = c.GetBool("enabled", true);
            return pb;
        }

        void SetTransformList(object target, string field, object ids)
        {
            var f = target.GetType().GetField(field, BindingFlags.Public | BindingFlags.Instance);
            if (f == null || !typeof(System.Collections.IList).IsAssignableFrom(f.FieldType))
                return;
            var list = f.GetValue(target) as System.Collections.IList ?? (System.Collections.IList)Activator.CreateInstance(f.FieldType);
            list.Clear();
            foreach (var v in Floats(ids))
            {
                var t = TransformOf((long)v);
                if (t != null)
                    list.Add(t);
            }
            f.SetValue(target, list);
        }

        void SetComponentList(object target, string field, object ids, Type type)
        {
            var f = target.GetType().GetField(field, BindingFlags.Public | BindingFlags.Instance);
            if (f == null || type == null || !typeof(System.Collections.IList).IsAssignableFrom(f.FieldType))
                return;
            var list = f.GetValue(target) as System.Collections.IList ?? (System.Collections.IList)Activator.CreateInstance(f.FieldType);
            list.Clear();
            foreach (var v in Floats(ids))
            {
                var t = TransformOf((long)v);
                var comp = t != null ? t.GetComponent(type) : null;
                if (comp != null)
                    list.Add(comp);
            }
            f.SetValue(target, list);
        }

        Component SetPhysBoneCollider(GameObject go, Dictionary<string, object> c, Dictionary<Type, int> counts)
        {
            var pc = SelectedComponent(go, FindType(PhysBoneColliderType), counts);
            if (pc == null)
                return null;
            SetAll(pc, c, "shapeType", "insideBounds", "radius", "height", "bonesAsSpheres");
            Set(pc, "rootTransform", c["root"]);
            Set(pc, "position", c["position"]);
            Set(pc, "rotation", c["rotation"]);
            ((Behaviour)pc).enabled = c.GetBool("enabled", true);
            return pc;
        }

        Component SetContact(GameObject go, Dictionary<string, object> c, bool receiver, Dictionary<Type, int> counts)
        {
            var ct = SelectedComponent(go, FindType(receiver ? ContactReceiverType : ContactSenderType), counts);
            if (ct == null)
                return null;
            SetAll(ct, c, "shapeType", "radius", "height", "allowSelf", "allowOthers", "localOnly", "receiverType", "parameter", "value", "minVelocity");
            Set(ct, "rootTransform", c["root"]);
            Set(ct, "position", c["position"]);
            Set(ct, "rotation", c["rotation"]);
            var tags = c.Get("tags") as List<object>;
            var tf = ct.GetType().GetField("collisionTags", BindingFlags.Public | BindingFlags.Instance);
            if (tags != null && tf != null)
            {
                var list = tf.GetValue(ct) as System.Collections.IList ?? (System.Collections.IList)Activator.CreateInstance(tf.FieldType);
                list.Clear();
                foreach (var t in tags)
                    if (t is string)
                        list.Add((string)t);
                tf.SetValue(ct, list);
            }
            ((Behaviour)ct).enabled = c.GetBool("enabled", true);
            return ct;
        }

        /* A VRC Constraint of the message's kind: its scalars; the sources through the SDK's keyable list (Clear and Add by
         * reflection, each a VRCConstraintSource with its transform, weight and the Parent offsets). */
        Component SetConstraint(GameObject go, Dictionary<string, object> c, Dictionary<Type, int> counts)
        {
            string kind = c.GetString("constraint", "Parent");
            var type = FindType("VRC.SDK3.Dynamics.Constraint.Components.VRC" + kind + "Constraint");
            var vc = SelectedComponent(go, type, counts);
            if (vc == null)
                return null;
            Set(vc, "IsActive", c.GetBool("isActive", true));
            Set(vc, "GlobalWeight", c["globalWeight"]);
            Set(vc, "TargetTransform", c["target"]);
            Set(vc, "SolveInLocalSpace", c.GetBool("solveInLocalSpace"));
            Set(vc, "FreezeToWorld", c.GetBool("freezeToWorld"));
            Set(vc, "Locked", c.GetBool("locked"));
            Set(vc, "PositionOffset", c["positionOffset"]);
            Set(vc, "PositionAtRest", c["positionAtRest"]);
            Set(vc, "RotationOffset", c["rotationOffset"]);
            Set(vc, "RotationAtRest", c["rotationAtRest"]);
            Set(vc, "ScaleOffset", c["scaleOffset"]);
            Set(vc, "ScaleAtRest", c["scaleAtRest"]);
            var affects = c.Get("affects") as List<object>;
            var affectsRot = c.Get("affectsRotation") as List<object>;
            string part = kind == "Position" || kind == "Parent" ? "Position" : kind == "Rotation" ? "Rotation" : kind == "Scale" ? "Scale" : "";
            if (affects != null && affects.Count >= 3 && part.Length > 0)
                for (int k = 0; k < 3; k++)
                    Set(vc, "Affects" + part + "XYZ"[k], affects[k] is bool ? (bool)affects[k] : true);
            if (kind == "Parent" && affectsRot != null && affectsRot.Count >= 3)
                for (int k = 0; k < 3; k++)
                    Set(vc, "AffectsRotation" + "XYZ"[k], affectsRot[k] is bool ? (bool)affectsRot[k] : true);
            var sf = type.GetField("Sources", BindingFlags.Public | BindingFlags.Instance);
            var sources = c.Get("sources") as List<object>;
            object list = sf != null ? sf.GetValue(vc) : null;
            var srcType = FindSourceType();
            if (list != null && sources != null && srcType != null)
            {
                var clear = list.GetType().GetMethod("Clear", new Type[0]);
                var add = list.GetType().GetMethod("Add", new[] { srcType });
                if (clear != null && add != null)
                {
                    clear.Invoke(list, null);
                    foreach (var o in sources)
                    {
                        var sj = o as Dictionary<string, object>;
                        if (sj == null)
                            continue;
                        object src = Activator.CreateInstance(srcType);
                        Set(src, "SourceTransform", sj["transform"]);
                        Set(src, "Weight", sj["weight"]);
                        Set(src, "ParentPositionOffset", sj["positionOffset"]);
                        Set(src, "ParentRotationOffset", sj["rotationOffset"]);
                        add.Invoke(list, new[] { src });
                    }
                    sf.SetValue(vc, list);
                }
            }
            ((Behaviour)vc).enabled = c.GetBool("enabled", true);
            return vc;
        }

        /* Round 403: the world's Scene Descriptor as Blendity holds it - every field by the SDK's name (spawns by id); the
         * Pipeline Manager's blueprint id and content type. */
        Component SetSceneDescriptor(GameObject go, Dictionary<string, object> c)
        {
            var type = FindType(SceneDescriptorType);
            if (type == null)
                return null;
            var desc = SelectedComponent(go, type);
            if (desc == null)
                return null;
            var spawnIds = Floats(c.Get("spawns"));
            var spawnList = new List<Transform>();
            foreach (var sid in spawnIds) { var st = TransformOf((long)sid); if (st != null) spawnList.Add(st); }
            if (spawnList.Count > 0 && spawnList.Count == spawnIds.Length)  // (review 403: never a shorter list over Unity's)
                Set(desc, "spawns", spawnList.ToArray());
            Set(desc, "spawnOrder", c.GetString("spawnOrder", "First"));
            Set(desc, "spawnOrientation", c.GetString("spawnOrientation", "Default"));
            Set(desc, "ReferenceCamera", c["referenceCamera"]);
            Set(desc, "RespawnHeightY", c["respawnHeight"]);
            Set(desc, "ObjectBehaviourAtRespawnHeight", c.GetString("respawnBehaviour", "Respawn"));
            Set(desc, "ForbidUserPortals", c.GetBool("forbidUserPortals"));
            Set(desc, "interactThruLayers", c["interactThruLayers"]);
            Set(desc, "autoSpatializeAudioSources", c.GetBool("autoSpatialize"));
            Set(desc, "gravity", c["gravity"]);
            Set(desc, "capacity", c["capacity"]);
            Set(desc, "DrawDistance", c["drawDistance"]);
            ((Behaviour)desc).enabled = c.GetBool("enabled", true);
            return desc;
        }

        Component SetPipeline(GameObject go, Dictionary<string, object> c)
        {
            var type = FindType(PipelineManagerType);
            if (type == null)
                return null;
            var pm = SelectedComponent(go, type);
            if (pm == null)
                return null;
            string id = c.GetString("blueprintId", "");
            if (id.Length > 0)
                Set(pm, "blueprintId", id);
            Set(pm, "contentType", c.GetString("contentType", "world"));
            return pm;
        }

        static Type FindSourceType()
        {
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                var t = asm.GetType("VRC.Dynamics.VRCConstraintSource");
                if (t != null)
                    return t;
            }
            return null;
        }

        /* A parsed JSON value as text, to tell when a group's values changed. */
        static string Key(object o)
        {
            var d = o as Dictionary<string, object>;
            if (d != null)
            {
                var parts = new List<string>();
                foreach (var kv in d)
                    parts.Add(kv.Key + ":" + Key(kv.Value));
                return "{" + string.Join(",", parts) + "}";
            }
            var l = o as List<object>;
            if (l != null)
                return "[" + string.Join(",", l.ConvertAll(Key)) + "]";
            return Convert.ToString(o, System.Globalization.CultureInfo.InvariantCulture);
        }
    }
}
