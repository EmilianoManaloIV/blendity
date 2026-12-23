// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public sealed class VolumeGroupTests
    {
        GameObject root;
        BlendityVolumeGroup group;
        BoxCollider left, right;
        BlendityVolumeBinding binding;
        BlendityVolumeEffect effect;

        GameObject Child(string name)
        {
            var obj = new GameObject(name);
            obj.transform.SetParent(root.transform);
            return obj;
        }

        BoxCollider Box(float x)
        {
            var c = Child("member").AddComponent<BoxCollider>();
            c.isTrigger = true;
            c.center = new Vector3(x, 2, 2);
            c.size = Vector3.one * 4;
            return c;
        }

        void Configure(BlendityVolumeGroup g, string id = "100", int priority = 0, float seconds = 0)
        {
            g.Configure(id, true, priority, 1, 1, seconds, uint.MaxValue, true, true, true,
                        new Collider[] { left, right }, new[] { effect });
            g.AdvanceContacts();
            g.AdvanceContacts();
        }

        [SetUp]
        public void Create()
        {
            root = new GameObject("1043");
            group = Child("group").AddComponent<BlendityVolumeGroup>();
            left = Box(2);
            right = Box(6);
            binding = new BlendityVolumeBinding { key = "lobby" };
            effect = new BlendityVolumeEffect { id = "42", version = 1, purpose = "trigger", key = binding.key };
            group.bindings = new[] { binding };
            Configure(group);
        }

        [TearDown]
        public void Destroy() => UnityEngine.Object.DestroyImmediate(root);

        [Test]
        public void LobbySeamCompoundActorAndDisabledMember()
        {
            var a = left.GetComponent<BlendityVolumeRelay>();
            var b = right.GetComponent<BlendityVolumeRelay>();
            var body = Child("200").AddComponent<Rigidbody>();
            var first = body.gameObject.AddComponent<SphereCollider>();
            var second = Child("child").AddComponent<BoxCollider>();
            second.transform.SetParent(body.transform);
            var other = Child("201").AddComponent<BoxCollider>();
            var trace = new List<string>();
            binding.enter.AddListener(o => trace.Add("+" + o.name));
            binding.exit.AddListener(o => trace.Add("-" + o.name));
            binding.cancel.AddListener(o => trace.Add("!" + o.name));

            // tests/fixtures/vg124/lobby.json, event frames 1 and 7.
            group.AdvanceContacts();
            a.OnTriggerEnter(first);
            a.OnTriggerEnter(first);
            a.OnTriggerEnter(second);
            group.AdvanceContacts();
            a.OnTriggerExit(second);
            group.AdvanceContacts();
            group.AdvanceContacts();
            a.OnTriggerExit(first);
            b.OnTriggerEnter(first);
            group.AdvanceContacts();
            group.AdvanceContacts();
            group.AdvanceContacts();
            CollectionAssert.AreEqual(new[] { "+200" }, trace);
            b.OnTriggerExit(first);
            group.AdvanceContacts();
            CollectionAssert.AreEqual(new[] { "+200", "-200" }, trace);

            a.OnTriggerEnter(first);
            group.AdvanceContacts();
            b.OnTriggerEnter(other);
            group.AdvanceContacts();
            left.enabled = false;
            group.AdvanceContacts();
            group.enabled = false;
            CollectionAssert.AreEqual(new[] { "+200", "-200", "+200", "+201", "!200", "!201" }, trace);
        }

        [Test]
        public void DisabledGroupRechecksSleepingContactsAcrossSameFrameChanges()
        {
            var relay = left.GetComponent<BlendityVolumeRelay>();
            var actor = Child("moving").AddComponent<BoxCollider>();
            var still = Child("sleeping").AddComponent<BoxCollider>();
            var peer = Child("peer").AddComponent<BlendityVolumeGroup>();
            Configure(peer, "101");
            still.transform.position = left.center;
            int enters = 0;
            binding.enter.AddListener(o => { if (o == actor.gameObject) ++enters; });
            relay.OnTriggerEnter(still);
            foreach (var disabled in new[] { left, actor })
            {
                actor.transform.position = left.center;
                Physics.SyncTransforms();
                relay.OnTriggerEnter(actor);
                group.AdvanceContacts();
                peer.AdvanceContacts();
                group.enabled = false;
                disabled.enabled = false;
                actor.transform.position = Vector3.one * 50;
                disabled.enabled = true;
                Physics.SyncTransforms();
                group.enabled = true;
                group.AdvanceContacts();
                peer.AdvanceContacts();
                Assert.IsFalse(group.IsOccupied(actor.gameObject));
                Assert.IsTrue(peer.IsOccupied(still.gameObject));
            }
            Assert.AreEqual(2, enters);
        }

        [Test]
        public void TriggerPolicyFiltersLocalHandlersWithoutChangingOccupancy()
        {
            var actor = Child("visitor").AddComponent<BoxCollider>();
            var relay = left.GetComponent<BlendityVolumeRelay>();
            Assert.AreEqual(BlendityVolumeStatus.Unbound, group.GetBindingStatus("42"));
            var trace = new List<string>();
            binding.enter.AddListener(_ => trace.Add("enter"));
            binding.stay.AddListener(_ => trace.Add("stay"));
            binding.exit.AddListener(_ => trace.Add("exit"));
            Assert.AreEqual(BlendityVolumeStatus.Ready, group.GetBindingStatus("42"));
            effect.enter = effect.exit = false;
            relay.OnTriggerEnter(actor);
            group.AdvanceContacts();
            group.AdvanceContacts();
            Assert.IsTrue(group.IsOccupied(actor.gameObject));
            Assert.IsEmpty(trace);
            effect.stay = effect.oncePerVisit = true;
            group.AdvanceContacts();
            group.AdvanceContacts();
            relay.OnTriggerExit(actor);
            group.AdvanceContacts();
            CollectionAssert.AreEqual(new[] { "stay" }, trace);

            effect.enter = effect.exit = true;
            effect.oncePerVisit = false;
            effect.cooldown = 10;
            actor = Child("another visitor").AddComponent<BoxCollider>();
            relay.OnTriggerEnter(actor);
            group.AdvanceContacts();
            group.AdvanceContacts();
            relay.OnTriggerExit(actor);
            group.AdvanceContacts();
            CollectionAssert.AreEqual(new[] { "stay", "enter" }, trace);
            effect.valid = false;
            Assert.AreEqual(BlendityVolumeStatus.Invalid, group.GetBindingStatus("42"));
            effect.valid = true;
            effect.key = "";
            Assert.AreEqual(BlendityVolumeStatus.Unbound, group.GetBindingStatus("42"));
        }

        [Test]
        public void CheckpointAndRetirementCleanupFireOnce()
        {
            effect.purpose = binding.purpose = "checkpoint";
            effect.oncePerSession = true;
            int enters = 0;
            var cancels = new List<GameObject>();
            binding.enter.AddListener(_ => ++enters);
            binding.cancel.AddListener(o => { cancels.Add(o); group.Retire(); });
            var relay = left.GetComponent<BlendityVolumeRelay>();
            var actor = Child("visitor").AddComponent<BoxCollider>();
            relay.OnTriggerEnter(actor);
            group.AdvanceContacts();
            relay.OnTriggerExit(actor);
            group.AdvanceContacts();
            var second = Child("second visitor").AddComponent<BoxCollider>();
            relay.OnTriggerEnter(actor);
            relay.OnTriggerEnter(second);
            group.AdvanceContacts();
            group.Retire();
            Assert.AreEqual(2, enters);
            Assert.AreEqual(2, cancels.Count);
            Assert.IsTrue(cancels.Contains(actor.gameObject));
            Assert.IsTrue(cancels.Contains(second.gameObject));
            Assert.IsFalse(group.Active);
        }

        [Test]
        public void RefreshKeepsLocalHooksWithoutReplayingEnter()
        {
            int calls = 0;
            var hook = binding.enter;
            hook.AddListener(_ => ++calls);
            var relay = left.GetComponent<BlendityVolumeRelay>();
            var actor = Child("200").AddComponent<BoxCollider>();
            relay.OnTriggerEnter(actor);
            group.AdvanceContacts();
            group.persisted = true;
            group.Retire();
            Assert.IsFalse(group.Active);
            Configure(group);
            Assert.AreSame(hook, group.bindings[0].enter);
            Assert.IsTrue(group.persisted);
            Assert.AreEqual(1, calls);
            Assert.AreEqual(1, left.GetComponents<BlendityVolumeRelay>().Length);
            relay.OnTriggerExit(actor);
            group.AdvanceContacts();
            effect.version = 2;
            relay.OnTriggerEnter(actor);
            group.AdvanceContacts();
            Assert.AreEqual(1, calls);
        }

        [Test]
        public void ListenerMatchesLobbyWeightsAndRestoresSharedAudio()
        {
            var source = Child("music").AddComponent<AudioSource>();
            source.volume = .25f;
            binding.purpose = effect.purpose = "audio";
            binding.audioSource = source;
            var listener = group.listener = Child("ears").AddComponent<AudioListener>();
            Physics.SyncTransforms();
            float[] path = { -1, .5f, 2, 3.75f, 4, 4.25f, 7.5f, 9 };
            float[] weights = { 0, .5f, 1, 1, 1, 1, .5f, 0 };
            for (int i = 0; i < path.Length; ++i)
            {
                listener.transform.position = new Vector3(path[i], 2, 2);
                group.Sample(.1f);
                Assert.AreEqual(Mathf.Lerp(.25f, 1, weights[i]), source.volume, .0001f);
            }

            var high = Child("override").AddComponent<BlendityVolumeGroup>();
            high.listener = listener;
            high.bindings = new[] { new BlendityVolumeBinding {
                purpose = "audio", key = binding.key, audioSource = source, value = 0 } };
            Configure(high, "101", 1, 1);
            listener.transform.position = new Vector3(4, 2, 2);
            high.Sample(.5f);
            group.Sample(.5f);
            Assert.AreEqual(.5f, source.volume, .0001f);
            high.Sample(.5f);
            Assert.AreEqual(0, source.volume, .0001f);
            high.Retire();
            Assert.AreEqual(1, source.volume, .0001f);
            group.Retire();
            Assert.AreEqual(.25f, source.volume, .0001f);
        }

        [Test]
        public void OptionalRenderingWeightRestoresOnCameraLoss()
        {
            var type = Type.GetType("UnityEngine.Rendering.Volume, Unity.RenderPipelines.Core.Runtime");
            if (type == null) Assert.Ignore("Rendering Volume not installed");
            var target = Child("profile").AddComponent(type);
            var field = type.GetField("weight");
            field.SetValue(target, .25f);
            binding.purpose = effect.purpose = "post_processing";
            binding.volume = target;
            group.view = Child("eye").AddComponent<Camera>();
            group.view.transform.position = new Vector3(4, 2, 2);
            Physics.SyncTransforms();
            group.Sample(.1f);
            Assert.AreEqual(1f, field.GetValue(target));
            group.view.enabled = false;
            group.Sample(.1f);
            Assert.AreEqual(.25f, field.GetValue(target));
        }
    }
}
