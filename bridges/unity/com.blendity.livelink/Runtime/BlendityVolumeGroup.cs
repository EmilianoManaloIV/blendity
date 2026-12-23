// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using UnityEngine;
using UnityEngine.Events;

[assembly: InternalsVisibleTo("Blendity.LiveLink.RuntimeTests")]

namespace Blendity.LiveLink
{
    [Serializable]
    public sealed class BlendityVolumeEffect
    {
        public string id, purpose, key, fieldsJson;
        public int version;
        public bool enter = true, exit = true, stay, oncePerVisit, oncePerSession, valid = true;
        public float cooldown;
    }

    public enum BlendityVolumeStatus { Missing, Invalid, Unsupported, Disabled, Unbound, Ready }

    [Serializable]
    public sealed class BlendityActorEvent : UnityEvent<GameObject>
    {
        [NonSerialized] HashSet<UnityAction<GameObject>> listeners;
        internal bool Bound
        {
            get
            {
                if (listeners != null)
                    foreach (var action in listeners)
                        if (!(action.Target is UnityEngine.Object target) || target) return true;
                for (int i = 0; i < GetPersistentEventCount(); ++i)
                    if (GetPersistentTarget(i) && !string.IsNullOrEmpty(GetPersistentMethodName(i))) return true;
                return false;
            }
        }

        public new void AddListener(UnityAction<GameObject> action)
        {
            base.AddListener(action);
            (listeners ??= new HashSet<UnityAction<GameObject>>()).Add(action);
        }

        public new void RemoveListener(UnityAction<GameObject> action)
        {
            base.RemoveListener(action);
            listeners?.Remove(action);
        }

        public new void RemoveAllListeners()
        {
            base.RemoveAllListeners();
            listeners?.Clear();
        }
    }

    [Serializable]
    public sealed class BlendityVolumeBinding
    {
        public string purpose = "trigger", key;
        [Tooltip("For runtime registration, use BlendityActorEvent.AddListener and RemoveListener directly so policies and binding status can track handlers.")]
        public BlendityActorEvent enter = new BlendityActorEvent(), stay = new BlendityActorEvent(),
                                  exit = new BlendityActorEvent(), cancel = new BlendityActorEvent();
        public AudioSource audioSource;
        [Tooltip("Assign a local rendering Volume with its own profile.")]
        public Component volume;
        [Range(0, 1)] public float value = 1;
    }

    [DisallowMultipleComponent]
    public sealed class BlendityVolumeGroup : MonoBehaviour
    {
        [HideInInspector] public bool persisted;
        [SerializeField, HideInInspector] string groupId;
        [SerializeField, HideInInspector] bool active, actors, cameras, listeners;
        [SerializeField, HideInInspector] uint mask;
        [SerializeField, HideInInspector] int priority;
        [SerializeField, HideInInspector] float weight, distance, transition;
        [SerializeField, HideInInspector] Collider[] triggers = Array.Empty<Collider>();
        [SerializeField, HideInInspector] BlendityVolumeEffect[] effects = Array.Empty<BlendityVolumeEffect>();

        public string GroupId => groupId;
        public bool Active => active;
        public Collider[] Triggers => triggers;
        public BlendityVolumeBinding[] bindings = Array.Empty<BlendityVolumeBinding>();
        public AudioListener listener;
        public Camera view;

        readonly Dictionary<Collider, BlendityVolumeRelay> relays = new Dictionary<Collider, BlendityVolumeRelay>();
        readonly VolumeChannels channels = new VolumeChannels();
        readonly VolumeDepth depth = new VolumeDepth();
        ulong number;
        int generation, restoring;
        bool dispatching;

        public void Configure(string id, bool enabled, int priority, float weight, float distance,
                              float transition, uint mask, bool actors, bool cameras, bool listeners,
                              Collider[] triggers, BlendityVolumeEffect[] effects)
        {
            int expected = generation + 1;
            Retire();
            if (generation != expected) return;
            if (!ulong.TryParse(id, out number) || number == 0 || number.ToString() != id) return;
            groupId = id;
            this.priority = priority;
            this.weight = Mathf.Clamp01(weight);
            this.distance = Mathf.Max(0, distance);
            this.transition = Mathf.Max(0, transition);
            this.mask = mask;
            this.actors = actors;
            this.cameras = cameras;
            this.listeners = listeners;
            this.effects = effects ?? Array.Empty<BlendityVolumeEffect>();
            this.triggers = triggers ?? Array.Empty<Collider>();
            active = enabled && Finite(weight) && Finite(distance) && Finite(transition);
            Connect();
            // FixedUpdate runs before simulation. Allow the refreshed pairs to arrive.
            restoring = Application.isPlaying ? 2 : 0;
        }

        static bool Finite(float v) => !float.IsInfinity(v) && !float.IsNaN(v);

        void Connect()
        {
            relays.Clear();
            if (!active || !ulong.TryParse(groupId, out number) || number == 0) return;
            foreach (var c in triggers)
            {
                if (!c || !c.isTrigger || relays.ContainsKey(c)) continue;
                var relay = c.GetComponent<BlendityVolumeRelay>();
                if (!relay) relay = c.gameObject.AddComponent<BlendityVolumeRelay>();
                relay.Revalidate(c);
                relays.Add(c, relay);
            }
        }

        void OnEnable() => Connect();
        void OnDisable() => CancelVisits();

        void CancelVisits()
        {
            // A cleanup listener may retire or reconfigure this group. Finish the old
            // snapshot independently, without consulting or clearing the new one.
            var leaving = new List<GameObject>(dispatching ? current : previous);
            var cleanup = new List<BlendityActorEvent>();
            if (leaving.Count > 0)
                foreach (var b in bindings)
                    if (Match(b) != null && ActionPurpose(b.purpose) && b.cancel != null)
                        cleanup.Add(b.cancel);
            ResetRuntime();
            foreach (var hook in cleanup)
                foreach (var actor in leaving)
                    hook.Invoke(actor);
        }

        void ResetRuntime()
        {
            ++generation;
            dispatching = false;
            previous.Clear();
            current.Clear();
            supports.Clear();
            restored.Clear();
            foreach (var state in policies.Values) state.visited = false;
            relays.Clear();
            channels.Clear();
        }

        public void Retire()
        {
            int expected = generation + 1;
            active = false;
            CancelVisits();
            if (generation != expected) return;
            triggers = Array.Empty<Collider>();
            effects = Array.Empty<BlendityVolumeEffect>();
        }

        bool Eligible(GameObject actor) => actor && actor.activeInHierarchy && (mask & (1u << actor.layer)) != 0;

        internal static bool Live(Collider c) => c && c.enabled && c.isTrigger && c.gameObject.activeInHierarchy;

        static bool Valid(BlendityVolumeEffect e) => e.valid && Finite(e.cooldown) &&
            e.cooldown >= 0 && e.cooldown <= 86400;

        BlendityVolumeEffect Match(BlendityVolumeBinding binding)
        {
            if (binding == null || string.IsNullOrEmpty(binding.key)) return null;
            foreach (var e in effects)
                if (e != null && e.version == 1 && Valid(e) && e.key == binding.key && e.purpose == binding.purpose)
                    return e;
            return null;
        }

        public BlendityVolumeStatus GetBindingStatus(string effectId)
        {
            foreach (var e in effects)
            {
                if (e == null || e.id != effectId) continue;
                if (e.version != 1 || !(ActionPurpose(e.purpose) || e.purpose == "audio" ||
                    e.purpose == "post_processing")) return BlendityVolumeStatus.Unsupported;
                if (!Valid(e)) return BlendityVolumeStatus.Invalid;
                if (!active || !isActiveAndEnabled) return BlendityVolumeStatus.Disabled;
                foreach (var b in bindings)
                {
                    if (Match(b) != e) continue;
                    if (e.purpose == "audio" && listeners && listener && b.audioSource)
                        return BlendityVolumeStatus.Ready;
                    if (e.purpose == "post_processing" && cameras && view && b.volume &&
                        b.volume.GetType().FullName == "UnityEngine.Rendering.Volume")
                        return BlendityVolumeStatus.Ready;
                    if (actors && ActionPurpose(e.purpose) && (b.enter?.Bound == true ||
                        b.stay?.Bound == true || b.exit?.Bound == true || b.cancel?.Bound == true))
                        return BlendityVolumeStatus.Ready;
                }
                return BlendityVolumeStatus.Unbound;
            }
            return BlendityVolumeStatus.Missing;
        }

        // Raw occupancy is independent of local handlers, rate limits and trigger flags.
        public bool IsOccupied(GameObject actor) => previous.Contains(actor);

        sealed class Policy
        {
            public bool visited, fired;
            public float last;
        }

        readonly Dictionary<(BlendityVolumeBinding, GameObject), Policy> policies =
            new Dictionary<(BlendityVolumeBinding, GameObject), Policy>();
        readonly List<(BlendityVolumeBinding, GameObject)> expired =
            new List<(BlendityVolumeBinding, GameObject)>();

        void PrunePolicies()
        {
            foreach (var pair in policies)
            {
                var (binding, actor) = pair.Key;
                var e = Match(binding);
                if (!actor || e == null || Array.IndexOf(bindings, binding) < 0 ||
                    (!pair.Value.visited && !e.oncePerSession && Time.fixedTime - pair.Value.last >= e.cooldown))
                    expired.Add(pair.Key);
            }
            foreach (var key in expired) policies.Remove(key);
            expired.Clear();
        }

        readonly HashSet<GameObject> restored = new HashSet<GameObject>();

        void Fire(BlendityVolumeBinding b, BlendityVolumeEffect e, GameObject actor, BlendityActorEvent hook)
        {
            if (hook == null || !hook.Bound) return;
            bool trigger = e.purpose == "trigger";
            bool once = trigger && e.oncePerVisit;
            bool session = e.purpose == "checkpoint" && e.oncePerSession;
            if (restored.Contains(actor) && (hook != b.stay || once || session)) return;
            if (trigger && ((hook == b.enter && !e.enter) || (hook == b.stay && !e.stay) ||
                            (hook == b.exit && !e.exit))) return;
            if (once || session || (trigger && e.cooldown > 0))
            {
                if (!policies.TryGetValue((b, actor), out var state))
                    policies.Add((b, actor), state = new Policy());
                if ((once && state.visited) || (state.fired && (session || Time.fixedTime - state.last < e.cooldown)))
                    return;
                state.last = Time.fixedTime;
                state.fired = state.visited = true;
            }
            hook.Invoke(actor);
        }
        // Record supporting pairs, including those for sleeping bodies (no Stay callback).
        struct Support
        {
            public Collider trigger, other;
            public GameObject actor;
        }

        readonly List<Support> supports = new List<Support>();
        readonly HashSet<GameObject> cancelled = new HashSet<GameObject>();
        HashSet<GameObject> previous = new HashSet<GameObject>(), current = new HashSet<GameObject>();

        void FixedUpdate() => AdvanceContacts();

        internal void AdvanceContacts()
        {
            if (!active || !actors || !isActiveAndEnabled || dispatching) return;
            PrunePolicies();
            cancelled.Clear();
            foreach (var s in supports)
                if (!Live(s.trigger) || !relays[s.trigger] || !relays[s.trigger].isActiveAndEnabled ||
                    !s.other || !s.other.enabled || !s.other.gameObject.activeInHierarchy || !Eligible(s.actor))
                    cancelled.Add(s.actor);
            supports.Clear();
            current.Clear();
            foreach (var pair in relays)
            {
                var relay = pair.Value;
                if (!relay) continue;
                if (!Live(pair.Key) || !relay.isActiveAndEnabled)
                {
                    relay.Contacts.Clear();
                    continue;
                }
                relay.Prune();
                foreach (var other in relay.Contacts)
                {
                    var actor = other.attachedRigidbody ? other.attachedRigidbody.gameObject : other.gameObject;
                    if (!Eligible(actor)) continue;
                    current.Add(actor);
                    supports.Add(new Support { trigger = pair.Key, other = other, actor = actor });
                }
            }

            int revision = generation;
            if (restoring > 0)
            {
                restored.Clear();
                restored.UnionWith(current);
                --restoring;
            }
            else
            {
                dispatching = true;
                try { Dispatch(revision); }
                finally { dispatching = false; }
                if (revision != generation) return;
            }
            restored.IntersectWith(current);
            (current, previous) = (previous, current);
        }

        void Dispatch(int revision)
        {
            foreach (var b in bindings)
            {
                var e = Match(b);
                if (e == null || !ActionPurpose(b.purpose)) continue;
                foreach (var actor in current)
                {
                    Fire(b, e, actor, previous.Contains(actor) ? b.stay : b.enter);
                    if (revision != generation) return;
                }
                foreach (var actor in previous)
                {
                    if (current.Contains(actor)) continue;
                    if (cancelled.Contains(actor)) b.cancel?.Invoke(actor);
                    else Fire(b, e, actor, b.exit);
                    if (policies.TryGetValue((b, actor), out var state)) state.visited = false;
                    if (revision != generation) return;
                }
            }
        }

        static bool ActionPurpose(string purpose)
        {
            switch (purpose)
            {
                case "trigger": case "water": case "damage": case "healing": case "interaction":
                case "checkpoint": case "streaming": case "navigation": case "occlusion": case "custom":
                    return true;
                default: return false;
            }
        }

        void LateUpdate() => Sample(Time.deltaTime);

        internal void Sample(float dt)
        {
            if (!active || !isActiveAndEnabled) return;
            channels.Begin();
            float? audioDepth = null, viewDepth = null;
            foreach (var b in bindings)
            {
                if (Match(b) == null || !Finite(b.value)) continue;
                if (b.purpose == "audio" && b.audioSource && listeners && listener &&
                    listener.isActiveAndEnabled && Eligible(listener.gameObject))
                {
                    audioDepth ??= depth.Measure(listener.transform.position, triggers, distance);
                    channels.Apply(b.audioSource, number, priority, b.value, audioDepth.Value, weight, transition, dt);
                }
                if (b.purpose == "post_processing" && b.volume && cameras && view &&
                    view.isActiveAndEnabled && Eligible(view.gameObject))
                {
                    viewDepth ??= depth.Measure(view.transform.position, triggers, distance);
                    channels.Apply(b.volume, number, priority, b.value, viewDepth.Value, weight, transition, dt, true);
                }
            }
            channels.End();
        }
    }
}
