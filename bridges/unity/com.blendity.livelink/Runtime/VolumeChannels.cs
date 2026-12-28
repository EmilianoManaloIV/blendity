// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using System.Reflection;
using UnityEngine;

namespace Blendity.LiveLink
{
    // One live baseline across groups. Recompose immediately when a group retires.
    internal sealed class VolumeChannels
    {
        sealed class Layer
        {
            public ulong group;
            public int priority;
            public float progress, spatial, value;
            public bool used;
        }

        sealed class Channel
        {
            public Component target;
            public FieldInfo field;
            public readonly List<Layer> layers = new List<Layer>();
            public float baseline, last;

            public float Read() => field == null ? ((AudioSource)target).volume : (float)field.GetValue(target);

            static int Compare(Layer a, Layer b) => a.priority != b.priority
                ? a.priority.CompareTo(b.priority) : b.group.CompareTo(a.group);

            public void Mix()
            {
                if (!target) return;
                float current = Read();
                if (current != last) baseline = current;
                float result = baseline;
                layers.Sort(Compare);
                foreach (var layer in layers)
                    result = Mathf.Lerp(result, layer.value, layer.progress * layer.spatial);
                if (field == null) ((AudioSource)target).volume = result;
                else field.SetValue(target, result);
                last = Read();
            }
        }

        static readonly Dictionary<Component, Channel> shared = new Dictionary<Component, Channel>();
        readonly Dictionary<Component, Layer> owned = new Dictionary<Component, Layer>();
        readonly List<Component> stale = new List<Component>();

        internal static bool Supports(Component target)
        {
            if (!(target is Behaviour behaviour) || !behaviour.isActiveAndEnabled ||
                target.GetType().FullName != "UnityEngine.Rendering.Volume") return false;
            var field = target.GetType().GetField("weight");
            return field != null && field.FieldType == typeof(float) && !field.IsStatic && !field.IsInitOnly;
        }

        public void Begin()
        {
            foreach (var l in owned.Values) l.used = false;
        }

        public void Apply(Component target, ulong group, int priority, float value, float spatial,
                          float weight, float seconds, float dt, bool rendering = false)
        {
            if (rendering && target.GetType().FullName != "UnityEngine.Rendering.Volume") return;
            if (!owned.TryGetValue(target, out var layer))
            {
                if (spatial < 0) return;
                if (!shared.TryGetValue(target, out var channel))
                {
                    // Fixed local field only. No wire string is ever interpreted as a member or type.
                    var field = rendering ? target.GetType().GetField("weight") : null;
                    if (rendering && (field == null || field.FieldType != typeof(float) || field.IsStatic)) return;
                    channel = new Channel { target = target, field = field };
                    channel.last = channel.baseline = channel.Read();
                    shared.Add(target, channel);
                }
                layer = new Layer { group = group, priority = priority };
                channel.layers.Add(layer);
                owned.Add(target, layer);
            }
            if (layer.used) return;
            layer.priority = priority;
            layer.group = group;
            layer.value = Mathf.Clamp01(value);
            if (spatial >= 0) layer.spatial = weight * spatial;
            layer.progress = Mathf.MoveTowards(layer.progress, spatial >= 0 ? 1 : 0,
                                               seconds > 0 ? dt / seconds : 1);
            layer.used = spatial >= 0 || layer.progress > 0;
            if (layer.used) shared[target].Mix();
        }

        public void End()
        {
            stale.Clear();
            foreach (var pair in owned)
                if (!pair.Value.used) stale.Add(pair.Key);
            foreach (var target in stale)
            {
                var channel = shared[target];
                channel.layers.Remove(owned[target]);
                owned.Remove(target);
                channel.Mix();
                if (channel.layers.Count == 0) shared.Remove(target);
            }
        }

        public void Clear()
        {
            Begin();
            End();
        }
    }
}
