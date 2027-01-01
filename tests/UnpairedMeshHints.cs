// SPDX-License-Identifier: GPL-2.0-or-later
// Stage in Tests/Editor only in a disposable Unity replay package.
using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [Test]
        public void UnpairedSourceHintsCannotLinkOrDetachLocalMeshes()
        {
            var receiver = new LiveLinkApplier();
            MakeObject(receiver, 81, "First");
            MakeObject(receiver, 82, "Second");
            var first = receiver.Objects[81].GetComponent<MeshFilter>();
            var second = receiver.Objects[82].GetComponent<MeshFilter>();
            void Hint(int id, string mode, bool chart)
            {
                var data = TwoSubmeshes(chart);
                Apply(receiver, "{\"t\":\"mesh\",\"id\":" + id +
                    ",\"meshSource\":\"mesh_81\",\"instanceMode\":\"" + mode +
                    "\",\"bin\":" + data.Length + "}", data);
            }
            Hint(81, "follow", false);
            Hint(82, "follow", false);
            string a = MeshGuid(first.sharedMesh);
            string b = MeshGuid(second.sharedMesh);
            try
            {
                Assert.AreNotEqual(a, b);
                Hint(82, "unlinked", true);
                Assert.IsEmpty(first.sharedMesh.uv2);
                Assert.IsNotEmpty(second.sharedMesh.uv2);
                Assert.IsFalse(second.GetComponent<BlendityLink>().MeshFrozen);
                ApplyMesh(receiver, 82);
                Assert.IsEmpty(second.sharedMesh.uv2);
                Assert.AreEqual(a, MeshGuid(first.sharedMesh));
                Assert.AreEqual(b, MeshGuid(second.sharedMesh));
            }
            finally
            {
                AssetDatabase.DeleteAsset(AssetDatabase.GUIDToAssetPath(a));
                if (b != a) AssetDatabase.DeleteAsset(AssetDatabase.GUIDToAssetPath(b));
            }
        }
    }
}
