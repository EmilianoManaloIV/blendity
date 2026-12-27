// SPDX-License-Identifier: GPL-2.0-or-later
using System.Globalization;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        string materialBase, materialReport, renderedMaterials;

        // Observe renderer and GLB mapping independently of the sender sidecar.
        string MaterialReport(string originalState)
        {
            string report = "unity-renderers-v1 " + mansion.CaptureId + " " + originalState + "\n";
            foreach (long id in new long[] { 10, 11 })
            {
                var go = Objects[id];
                var link = go.GetComponent<BlendityLink>();
                var renderer = go.GetComponent<MeshRenderer>();
                var mesh = go.GetComponent<MeshFilter>().sharedMesh;
                var source = meshes[id];
                var assigned = renderer.sharedMaterials;
                ExpectShot(link.Id == id && mesh == appliedMeshes[id] && mesh.subMeshCount == 1 &&
                    mesh.GetTopology(0) == MeshTopology.Triangles && source.Slots.Count == 1 &&
                    source.Submeshes.Count == 1 && mesh.GetIndexCount(0) == source.Submeshes[0].Length &&
                    source.Slots[0] == 0 && slots[id].Length == 1 && assigned.Length == 1,
                    "material slot mismatch");
                int slot = source.Slots[0], key = slots[id][slot];
                var material = assigned[0];
                ExpectShot(material && explicit1093.Contains(key) && translated1093[key] == material &&
                    owned1093.TryGetValue(material, out var shader) && shader && material.shader == shader &&
                    shader.name == "Universal Render Pipeline/Lit" && link.LinkedMaterials.Length == 1 &&
                    link.LinkedMaterials[0] == material && link.LinkedShaders.Length == 1 &&
                    link.LinkedShaders[0] == shader && !renderer.HasPropertyBlock() &&
                    materialStamps.TryGetValue(material, out var stamp) && stamp.Matches(material) &&
                    materialRevisions[(id, key)] > 0, "local material override");
                // A property edit on the original material can retain the same object and shader.
                var input = Read1093(materialMsgs[key]);
                ExpectShot(material.GetColor("_BaseColor") == input.Base.gamma &&
                    material.GetFloat("_Metallic") == input.Metallic &&
                    material.GetFloat("_Smoothness") == 1 - input.Roughness &&
                    material.GetTextureScale("_BaseMap") == input.Scale &&
                    material.GetTextureOffset("_BaseMap") == input.Offset, "local Lit property override");
                ExpectShot(input.Alpha == "OPAQUE" && !input.DoubleSided && !input.Toon &&
                    material.GetFloat("_WorkflowMode") == 1 && material.GetFloat("_Cull") == 2 &&
                    material.GetFloat("_Surface") == 0 && material.GetFloat("_AlphaClip") == 0 &&
                    material.GetFloat("_Cutoff") == input.Cutoff && material.GetFloat("_SrcBlend") == 1 &&
                    material.GetFloat("_DstBlend") == 0 && material.GetFloat("_ZWrite") == 1 &&
                    material.GetTag("RenderType", false) == "Opaque" && material.renderQueue == material.shader.renderQueue &&
                    material.shaderKeywords.Length == 0, "local render-state override");
                using (var serialized = new SerializedObject(material))
                    ExpectShot(serialized.FindProperty("m_CustomRenderQueue")?.intValue == -1, "custom render queue");
                string digest = Fingerprint(EditorJsonUtility.ToJson(material));
                report += string.Format(CultureInfo.InvariantCulture, "{0} {1} {2} {3} linked-lit {4}\n",
                    link.Id, slot, key, mesh.GetIndexCount(0) / 3, digest);
            }
            return report;
        }

        string ObserveMaterials(string originalState)
        {
            materialBase = originalState;
            materialReport = MaterialReport(originalState);
            renderedMaterials = null;
            return Fingerprint(materialReport);
        }

        // Unity may log callback exceptions instead of propagating them. Require
        // a complete observation before publishing anything for this shot.
        void CheckRenderMaterials() => renderedMaterials = MaterialReport(materialBase);

        void SaveMaterials(string folder)
        {
            ExpectShot(renderedMaterials != null && renderedMaterials == materialReport &&
                MaterialReport(materialBase) == materialReport, "material changed during capture");
            string path = Path.Combine(folder, "receiver-materials.txt");
            using (var output = new FileStream(path + ".pending", FileMode.CreateNew))
            using (var writer = new StreamWriter(output, new UTF8Encoding(false)))
                writer.Write(renderedMaterials);
            File.Move(path + ".pending", path);
        }
    }
}
