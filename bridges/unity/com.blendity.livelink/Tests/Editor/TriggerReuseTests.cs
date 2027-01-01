// SPDX-License-Identifier: GPL-2.0-or-later
using System.Linq;
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [TestCase(false)]
        [TestCase(true)]
        public void TriggerReplayKeepsGameplayOnTheSameBoxAcrossReloadAndResize(bool reopen)
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Teapot");
            string trigger = Jamb.Replace("false", "true");
            string first = SetHeader + "1" + SetBody + trigger + "]}";
            Apply(a, first);
            var owner = a.Objects[868];
            var box = owner.GetComponentsInChildren<BoxCollider>().Single();
            var holder = box.gameObject;
            holder.name = "Teapot light";
            var native = holder.AddComponent<AudioSource>();
            native.playOnAwake = false;
            var userBox = holder.AddComponent<BoxCollider>();
            userBox.size = Vector3.one * 7;
            var unrelated = new GameObject("Blendity Collider 1", typeof(BoxCollider));
            unrelated.transform.SetParent(owner.GetComponent<BlendityLink>().ColliderRoot, false);
            if (reopen)
            {
                SaveAndReopen();
                a = new LiveLinkApplier();
                Apply(a, "{\"t\":\"sync\"}");
                MakeObject(a, 868, "Teapot");
                owner = a.Objects[868];
                native = owner.GetComponentsInChildren<AudioSource>().Single();
                holder = native.gameObject;
                box = (BoxCollider)holder.GetComponent<BlendityPart>().GeneratedCollider;
                userBox = holder.GetComponents<BoxCollider>().Single(c => c != box);
                unrelated = owner.GetComponentsInChildren<BoxCollider>().Single(c =>
                    c.gameObject != holder).gameObject;
            }
            else first = SetHeader + "2" + SetBody + trigger + "]}";

            Apply(a, first);
            if (reopen) Apply(a, "{\"t\":\"sync_end\"}");
            Assert.AreSame(holder, owner.GetComponentsInChildren<BlendityPart>().Single().gameObject);
            Assert.AreSame(box, owner.GetComponentsInChildren<BoxCollider>().Single(c => c.isTrigger));
            Assert.AreSame(native, box.GetComponent<AudioSource>());
            Assert.AreEqual("Teapot light", box.name);
            Assert.AreEqual(3, owner.GetComponentsInChildren<BoxCollider>().Length);

            string resized = trigger.Replace("0.5,2,0.25", "1.5,2,0.25").Replace("-0.75", "-2");
            Apply(a, SetHeader + "3" + SetBody + resized + "]}");
            Assert.AreSame(box, holder.GetComponent<BlendityPart>().GeneratedCollider);
            Assert.AreEqual(new Vector3(1.5f, 2, 0.25f), box.size);
            Assert.AreEqual(new Vector3(2, 1, 0), holder.transform.localPosition);
            Assert.AreSame(native, box.GetComponent<AudioSource>());
            Assert.AreEqual(Vector3.one * 7, userBox.size);
            Apply(a, SetHeader + "4\",\"op\":\"remove\"}");
            Assert.IsFalse(box);
            Assert.IsTrue(native && userBox && unrelated);
            Assert.IsFalse(holder.GetComponent<BlendityPart>());
            CollectionAssert.AreEquivalent(new[] { userBox, unrelated.GetComponent<BoxCollider>() },
                owner.GetComponentsInChildren<BoxCollider>(true));
        }

        [TestCase(false)]
        [TestCase(true)]
        public void TriggerWithLocalPhysicsBodyDoesNotRetireTheMixedSetOnReplay(bool articulation)
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Teapot");
            var owner = a.Objects[868];
            string trigger = Jamb.Replace("\"1\"", "\"2\"").Replace("false", "true");
            string parts = SetBody + Jamb + "," + trigger + "]}";
            Apply(a, SetHeader + "1" + parts);
            var old = owner.GetComponentsInChildren<BoxCollider>().Single(b => b.isTrigger);
            var holder = old.gameObject;
            Component body;
            if (articulation)
            {
                body = holder.AddComponent<ArticulationBody>();
                Assert.AreSame(body, old.attachedArticulationBody);
            }
            else
            {
                body = holder.AddComponent<Rigidbody>();
                Assert.AreSame(body, old.attachedRigidbody);
            }

            Apply(a, SetHeader + "2" + parts);
            Assert.IsTrue(body && holder);
            Assert.IsFalse(old);
            Assert.IsFalse(holder.GetComponent<BlendityPart>());
            var boxes = owner.GetComponentsInChildren<BoxCollider>(true);
            Assert.AreEqual(2, boxes.Length);
            Assert.AreEqual(1, boxes.Count(b => b.isTrigger));
            Assert.IsTrue(boxes.All(b => b.enabled && !b.attachedRigidbody && !b.attachedArticulationBody));
        }

        [Test]
        public void TriggerReplayNeverAdoptsAnUnmarkedLookalikeOrMissingGeneratedReference()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Sensor");
            var owner = a.Objects[868];
            var trigger = Jamb.Replace("false", "true");
            Apply(a, SetHeader + "1" + SetBody + trigger + "]}");
            var old = owner.GetComponentsInChildren<BoxCollider>().Single();
            var manual = old.gameObject.AddComponent<AudioSource>();
            Object.DestroyImmediate(old);
            var native = manual.gameObject.AddComponent<BoxCollider>();
            native.isTrigger = true;
            native.size = Vector3.one * 4;
            Apply(a, SetHeader + "2" + SetBody + trigger + "]}");
            var fresh = owner.GetComponentsInChildren<BlendityPart>().Single().GeneratedCollider;
            Assert.AreNotSame(native, fresh);
            Assert.IsTrue(native && manual && fresh);
            Assert.AreEqual(Vector3.one * 4, native.size);
            Assert.AreEqual(2, owner.GetComponentsInChildren<BoxCollider>().Length);
            Apply(a, "{\"t\":\"object\",\"id\":868,\"kind\":\"mesh\",\"hasCollider\":false}");
            Assert.IsFalse(fresh);
            Assert.AreSame(native, owner.GetComponentsInChildren<BoxCollider>().Single());
        }
    }
}
