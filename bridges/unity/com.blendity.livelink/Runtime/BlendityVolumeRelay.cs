// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using UnityEngine;

namespace Blendity.LiveLink
{
    // Each generated object has one trigger, possibly shared by several groups.
    [DisallowMultipleComponent]
    public sealed class BlendityVolumeRelay : MonoBehaviour
    {
        internal readonly HashSet<Collider> Contacts = new HashSet<Collider>();

        internal void OnTriggerEnter(Collider other)
        {
            if (isActiveAndEnabled) Contacts.Add(other);
        }

        internal void OnTriggerStay(Collider other) => OnTriggerEnter(other);
        internal void OnTriggerExit(Collider other) => Contacts.Remove(other);
        void OnDisable() => Contacts.Clear();

        // Unity can omit Exit when either collider is disabled. Also prune when no group is ticking.
        void FixedUpdate()
        {
            if (Contacts.Count == 0) return;
            if (!BlendityVolumeGroup.Live(GetComponent<Collider>())) Contacts.Clear();
            else Prune();
        }

        internal void Revalidate(Collider trigger)
        {
            if (Contacts.Count == 0) return;
            if (!BlendityVolumeGroup.Live(trigger)) { Contacts.Clear(); return; }
            Contacts.RemoveWhere(other => Invalid(other) || !Physics.ComputePenetration(
                trigger, trigger.transform.position, trigger.transform.rotation,
                other, other.transform.position, other.transform.rotation, out _, out _));
        }

        static bool Invalid(Collider c) => !c || !c.enabled || !c.gameObject.activeInHierarchy;
        internal void Prune() => Contacts.RemoveWhere(Invalid);
    }
}
