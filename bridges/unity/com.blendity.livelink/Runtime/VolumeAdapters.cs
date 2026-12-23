// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    // Installed data is refreshed by the editor. Only the local designer edits bindings.
    [DisallowMultipleComponent, RequireComponent(typeof(BlendityVolumeGroup))]
    public sealed class VolumeAdapters : MonoBehaviour
    {
        [Serializable]
        public sealed class Binding
        {
            public bool enabled;
            public string group, id, purpose, key, fieldsJson;
            public AudioSource audioSource;
            public Component volume;
            [Range(0, 1)] public float value = 1;
            [Tooltip("Local actor for damage, additive scenes and navigation.")]
            public GameObject actor;
        }

        public Binding[] bindings = Array.Empty<Binding>();
        [SerializeField, HideInInspector] string installed;
        [SerializeField, HideInInspector] int priority;
        [SerializeField, HideInInspector] float weight, distance, transition;
        [SerializeField, HideInInspector] uint mask;
        [SerializeField, HideInInspector] bool actors, cameras, listeners;
        [SerializeField, HideInInspector] BlendityVolumeEffect[] profiles = Array.Empty<BlendityVolumeEffect>();

        readonly VolumeChannels channels = new VolumeChannels();
        readonly VolumeDepth depth = new VolumeDepth();
        BlendityVolumeGroup owner;
        ulong number;

        readonly Dictionary<string, Binding> local = new Dictionary<string, Binding>();
        readonly Dictionary<string, BlendityVolumeEffect> received = new Dictionary<string, BlendityVolumeEffect>();

        void IndexProfiles()
        {
            received.Clear();
            foreach (var profile in profiles)
            {
                if (profile == null || string.IsNullOrEmpty(profile.id)) continue;
                if (!received.TryAdd(profile.id, profile)) received[profile.id] = null;
            }
        }

        // Local fields are Inspector-editable during play. Rebuild once per sample.
        void IndexBindings()
        {
            local.Clear();
            foreach (var b in bindings)
            {
                if (b == null || string.IsNullOrEmpty(b.id)) continue;
                if (!local.TryAdd(b.id, b)) local[b.id] = null;
            }
        }

        void OnEnable()
        {
            IndexProfiles();
            owner = GetComponent<BlendityVolumeGroup>();
            ulong.TryParse(installed, out number);
        }

        void OnDisable() => channels.Clear();

        public void Install(string group, int rank, float strength, float metres, float seconds,
                            uint layers, bool bodies, bool views, bool ears, BlendityVolumeEffect[] effects)
        {
            channels.Clear();
            installed = group;
            ulong.TryParse(group, out number);
            priority = rank;
            weight = strength;
            distance = metres;
            transition = seconds;
            mask = layers;
            actors = bodies;
            cameras = views;
            listeners = ears;
            profiles = effects ?? Array.Empty<BlendityVolumeEffect>();
            IndexProfiles();
        }

        bool Active => isActiveAndEnabled && owner && owner.isActiveAndEnabled && owner.Active &&
            number != 0 && installed == owner.GroupId && weight > 0 && weight <= 1;

        bool Eligible(GameObject subject) => subject && subject.activeInHierarchy &&
            (mask & (1u << subject.layer)) != 0;

        public BlendityVolumeStatus Status(Binding binding)
        {
            if (binding == null || !binding.enabled) return BlendityVolumeStatus.Disabled;
            if (installed != binding.group) return BlendityVolumeStatus.Missing;
            IndexBindings();
            return IndexedStatus(binding);
        }

        BlendityVolumeStatus IndexedStatus(Binding binding)
        {
            if (!binding.enabled) return BlendityVolumeStatus.Disabled;
            if (installed != binding.group || string.IsNullOrEmpty(binding.id) ||
                !received.TryGetValue(binding.id, out var p)) return BlendityVolumeStatus.Missing;
            if (p == null || !local.TryGetValue(binding.id, out var match) || match != binding)
                return BlendityVolumeStatus.Invalid;
            if (p.version != 1) return BlendityVolumeStatus.Unsupported;
            if (!p.valid || string.IsNullOrEmpty(p.fieldsJson)) return BlendityVolumeStatus.Invalid;
            if (string.IsNullOrEmpty(p.key) && p.purpose != "water" && p.purpose != "environment" &&
                p.purpose != "post_processing") return BlendityVolumeStatus.Unbound;
            if (p.purpose != binding.purpose || p.key != binding.key || p.fieldsJson != binding.fieldsJson)
                return BlendityVolumeStatus.Unbound;
            return Active ? Target(binding) : BlendityVolumeStatus.Disabled;
        }

        // Mirror vg124/profiles.cpp after generic wire validation. No field is executable.
        public static bool ValidFields(string purpose, Dictionary<string, object> fields)
        {
            if (fields == null || fields.Count > 64) return false;
            if (purpose != "audio" && purpose != "post_processing" && purpose != "environment" &&
                purpose != "water" && purpose != "damage" && purpose != "streaming" &&
                purpose != "navigation") return false;
            foreach (var entry in fields)
            {
                if (!(entry.Value is Dictionary<string, object> field) || field.Count != 2 ||
                    !field.TryGetValue("type", out var tag) || !field.TryGetValue("value", out var value)) return false;
                bool Number(double min, double max) => tag as string == "number" &&
                    value is double n && n >= min && n <= max;
                bool valid = (purpose + "." + entry.Key) switch
                {
                    "post_processing.exposure" => Number(-32, 32),
                    "post_processing.tint_r" or "post_processing.tint_g" or "post_processing.tint_b" or
                    "post_processing.bloom" or "post_processing.vignette" or "audio.gain" or "audio.reverb" or
                    "environment.fog_r" or "environment.fog_g" or "environment.fog_b" => Number(0, 1),
                    "post_processing.contrast" or "post_processing.saturation" => Number(0, 4),
                    "audio.fade_in" or "audio.fade_out" or "streaming.release_delay" => Number(0, 86400),
                    "environment.fog_density" or "environment.light" => Number(0, 1000),
                    "water.surface" => Number(-1e9, 1e9),
                    "damage.rate" => Number(0, 1e6),
                    "damage.interval" => Number(0.001, 86400),
                    "streaming.preload" => Number(0, 1e9),
                    "navigation.cost" => Number(0.001, 1e6),
                    "post_processing.smooth" or "audio.loop" or "water.camera" or "water.body" or
                    "navigation.exclude" => tag as string == "bool" && value is bool,
                    "audio.bus" or "navigation.area" => tag as string == "string" && value is string s &&
                        System.Text.RegularExpressions.Regex.IsMatch(s, @"\A[A-Za-z0-9_.:-]{0,128}\z"),
                    _ => false
                };
                if (!valid) return false;
            }
            return true;
        }

        BlendityVolumeStatus Target(Binding b)
        {
            if (!(b.value >= 0 && b.value <= 1)) return BlendityVolumeStatus.Invalid;
            bool ready;
            switch (b.purpose)
            {
                case "audio":
                    ready = listeners && owner.listener && owner.listener.isActiveAndEnabled &&
                        Eligible(owner.listener.gameObject) && b.audioSource && b.audioSource.isActiveAndEnabled;
                    break;
                case "post_processing":
                case "water":
                case "environment":
                    ready = cameras && owner.view && owner.view.isActiveAndEnabled && Eligible(owner.view.gameObject);
                    if ((b.purpose == "post_processing" || b.volume) && !VolumeChannels.Supports(b.volume))
                        return BlendityVolumeStatus.Unsupported;
                    break;
                case "damage":
                case "streaming":
                case "navigation":
                    ready = actors && Eligible(b.actor);
                    break;
                default:
                    return BlendityVolumeStatus.Unsupported;
            }
            return ready ? BlendityVolumeStatus.Ready : BlendityVolumeStatus.Unbound;
        }

        void LateUpdate()
        {
            channels.Begin();
            IndexBindings();
            float? audio = null, post = null;
            foreach (var b in bindings)
            {
                if (b == null) continue;
                bool render = b.volume && (b.purpose == "post_processing" ||
                    b.purpose == "water" || b.purpose == "environment");
                if ((!render && b.purpose != "audio") || IndexedStatus(b) != BlendityVolumeStatus.Ready) continue;
                if (render) post ??= depth.Measure(owner.view.transform.position, owner.Triggers, distance);
                else audio ??= depth.Measure(owner.listener.transform.position, owner.Triggers, distance);
                float spatial = render ? post.Value : audio.Value;
                // A removed final sensor is cancellation, not a spatial fade.
                if (spatial < 0 && !HasSensor()) continue;
                channels.Apply(render ? b.volume : b.audioSource, number, priority, b.value, spatial,
                    weight, transition, Time.deltaTime, render);
            }
            channels.End();
        }

        bool HasSensor()
        {
            foreach (var c in owner.Triggers)
                if (BlendityVolumeGroup.Live(c)) return true;
            return false;
        }

        // One lease per local additive scene. Poll with the winning streaming request.
        // Retain the lease until Request(false) completes, including during an outstanding load.
        public sealed class AdditiveScene
        {
            static readonly HashSet<int> pending = new HashSet<int>();
            readonly int index;
            Scene owned;
            AsyncOperation loading, unloading;
            bool wanted;

            public AdditiveScene(int localBuildIndex) => index = localBuildIndex;

            public bool Loaded => owned.IsValid() && owned.isLoaded && unloading == null;

            public bool Request(bool inside)
            {
                wanted = inside;
                if (loading != null || unloading != null) return true;
                if (!inside)
                {
                    if (!Loaded) return true;
                    unloading = SceneManager.UnloadSceneAsync(owned);
                    if (unloading == null) return false;
                    unloading.completed += _ => {
                        owned = default;
                        unloading = null;
                        if (wanted) Request(true);
                    };
                    return true;
                }
                if (Loaded) return true;
                if (index < 0 || index >= SceneManager.sceneCountInBuildSettings ||
                    SceneManager.GetSceneByBuildIndex(index).IsValid() || !pending.Add(index)) return false;
                try
                {
                    loading = SceneManager.LoadSceneAsync(index, LoadSceneMode.Additive);
                    if (loading == null) return false;
                }
                finally
                {
                    if (loading == null) pending.Remove(index);
                }
                loading.completed += _ => {
                    loading = null;
                    pending.Remove(index);
                    // Never unload an ambiguous duplicate created by another loader.
                    for (int i = 0; i < SceneManager.sceneCount; ++i)
                    {
                        var scene = SceneManager.GetSceneAt(i);
                        if (scene.buildIndex != index) continue;
                        if (owned.IsValid()) { owned = default; return; }
                        owned = scene;
                    }
                    if (!wanted) Request(false);
                };
                return true;
            }
        }

        // Actor occupancy reflects the most recent physics step, including member cancellation.
        // Projects poll an explicit set of rooms for one camera or actor. No global registry,
        // asset lookup, UnityEvent, or callback during configuration or restoration.
        public static Binding Winner(VolumeAdapters[] rooms, string purpose, GameObject subject, out float strength)
        {
            strength = 0;
            if (!subject || rooms == null) return null;
            bool view = purpose == "environment" || purpose == "water";
            if (!view && purpose != "damage" && purpose != "navigation" && purpose != "streaming") return null;
            VolumeAdapters best = null;
            Binding result = null;
            foreach (var room in rooms)
            {
                if (!room || !room.Active || !room.HasSensor()) continue;
                if (best && (best.priority > room.priority ||
                    (best.priority == room.priority && best.number < room.number))) continue;
                if (view && (!room.owner.view || room.owner.view.gameObject != subject)) continue;
                if (!view && !room.owner.IsOccupied(subject)) continue;
                room.IndexBindings();
                foreach (var b in room.bindings)
                {
                    if (b == null || b.purpose != purpose || (!view && b.actor != subject) ||
                        room.IndexedStatus(b) != BlendityVolumeStatus.Ready) continue;
                    float fraction = view ? room.depth.Measure(subject.transform.position,
                        room.owner.Triggers, room.distance) : 1;
                    if (!(fraction > 0)) continue;
                    strength = fraction * room.weight;
                    best = room;
                    result = b;
                    break;
                }
            }
            return result;
        }
    }
}
