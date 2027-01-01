// SPDX-License-Identifier: GPL-2.0-or-later
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [Test]
        public void AmbientChangesKeepTheArtistsSkybox()
        {
            var a = Session();
            var original = RenderSettings.skybox;
            var sky = new Material(Shader.Find("Skybox/Procedural"));
            try
            {
                RenderSettings.skybox = sky;
                Apply(a, "{\"t\":\"world\",\"mode\":\"gradient\"}");
                Assert.AreEqual(sky, RenderSettings.skybox);
                Apply(a, "{\"t\":\"world\",\"mode\":\"color\"}");
                Assert.AreEqual(sky, RenderSettings.skybox);
                Apply(a, ("{'t':'ll125_lights','feature':'lights','v':1,'version':1,'scene':'room','session':'s','peer':'" +
                    a.Peer + "','owner':'0','revision':'1','body':{'type':'environment','mode':3," +
                    "'hdri_asset':'0','reflection_intensity':0.4,'strength':0.5,'color':[0,1,0]}}").Replace('\'','"'));
                Assert.AreEqual(.4f, RenderSettings.reflectionIntensity, .001f);
                Assert.AreEqual(sky, RenderSettings.skybox);
                Apply(a, "{\"t\":\"world\",\"mode\":\"sky\"}");
                Assert.IsNotNull(RenderSettings.skybox);
                Assert.AreNotEqual(sky, RenderSettings.skybox);
                Apply(a, "{\"t\":\"world\",\"mode\":\"gradient\"}");
                Assert.AreEqual(sky, RenderSettings.skybox);
            }
            finally
            {
                RenderSettings.skybox = original;
                Object.DestroyImmediate(sky);
            }
        }
    }
}
