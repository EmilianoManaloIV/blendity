// SPDX-License-Identifier: GPL-2.0-or-later
// Round 376: Blendity's world, look and the render camera's filters (docs/LIVELINK.md: world, render, filters).
// - The world: RenderSettings - the Gradient as Trilight ambient, the Sky as the procedural skybox, an HDRI (a PNG or
//   JPG) as the panoramic one, a plain colour as flat ambient; its strength scaling the ambient; the distance fog as
//   Unity's linear fog. Live Link's colours are linear, Unity's RenderSettings colours gamma: converted.
// - The look and the filters: a "Blendity Look" object keeps them (BlendityLook) along with the scene's own lighting
//   as it was before (its Restore Scene Lighting puts it back); in a URP or HDRP project a global Volume on it carries the
//   exposure, tone mapping, Bloom, Vignette and Color Grading (shown by cameras with Post Processing on).
using System.Collections.Generic;
using System.IO;
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        public const string LookName = "Blendity Look";
        float exposureStops, gradeStops;
        string viewTransform = "Standard";
        List<object> effects = new List<object>();
        string skyKey = "";       // (the skybox's mode and HDRI: made again only when they change - review 376)
        Material skyMaterial;

        static Color Col(float[] c, float strength = 1f) { return (new Color(c[0], c[1], c[2]) * strength).gamma; }

        // Unity stores both Flat and Trilight ambient values in gamma space. The
        // environment extension has no fog field and must not reset legacy fog.
        struct AmbientState
        {
            public AmbientMode Mode;
            public Color Sky, Equator, Ground;
            public float Strength, Reflection;
            public Material Skybox;

            public static AmbientState Read() => new AmbientState {
                Mode = RenderSettings.ambientMode, Sky = RenderSettings.ambientSkyColor,
                Equator = RenderSettings.ambientEquatorColor, Ground = RenderSettings.ambientGroundColor,
                Strength = RenderSettings.ambientIntensity, Reflection = RenderSettings.reflectionIntensity,
                Skybox = RenderSettings.skybox
            };

            public void Write()
            {
                RenderSettings.ambientMode = Mode;
                RenderSettings.ambientSkyColor = Sky;
                RenderSettings.ambientEquatorColor = Equator;
                RenderSettings.ambientGroundColor = Ground;
                RenderSettings.ambientIntensity = Strength;
                RenderSettings.reflectionIntensity = Reflection;
                RenderSettings.skybox = Skybox;
            }

            public bool Matches(AmbientState other) => Mode == other.Mode && Skybox == other.Skybox &&
                Sky == other.Sky && Equator == other.Equator && Ground == other.Ground &&
                Mathf.Approximately(Strength, other.Strength) && Mathf.Approximately(Reflection, other.Reflection);
        }

        AmbientState? linkedAmbient;
        ulong environmentRevision;

        static Color EnvironmentColor(Dictionary<string, object> body, string key, float strength)
        {
            var values = body.GetList(key);
            if (values.Count != 3) throw new System.FormatException(key);
            var rgb = new float[3];
            for (int i = 0; i < 3; ++i)
            {
                rgb[i] = Photometry.Element(values, i);
                if (rgb[i] < 0 || rgb[i] > 10000) throw new System.FormatException(key);
            }
            // Strength is radiometric and must not scale the color's alpha.
            return new Color(rgb[0] * strength, rgb[1] * strength, rgb[2] * strength).gamma;
        }

        bool ApplyEnvironment(LiveLinkMessage message)
        {
            var frame = message.Json;
            var body = frame.GetDict("body");
            if (frame.GetString("owner") != "0" || frame.ContainsKey("bin") || message.Bin?.Length > 0 ||
                !Positive(frame.GetString("revision")) || !ulong.TryParse(frame.GetString("revision"), out var revision) ||
                revision <= environmentRevision || !root || root.gameObject.scene != UnityEngine.SceneManagement.SceneManager.GetActiveScene() ||
                (Pipeline != "builtin" && Pipeline != "urp") || CurrentPipeline() != Pipeline)
                return false;

            var before = AmbientState.Read();
            if (linkedAmbient.HasValue && !linkedAmbient.Value.Matches(before))
            {
                LightingNotice = "Kept local environment changes. Resync to follow Blendity.";
                return false;
            }
            var next = before;
            try
            {
                int mode = Photometry.Code(body, "mode", 3);
                if ((mode != 0 && mode != 3) || body.GetString("hdri_asset") != "0")
                {
                    LightingNotice = "Unsupported sky or HDRI environment. Keeping the existing world.";
                    return false;
                }
                next.Strength = Photometry.Number(body, "strength", 0, 1000000);
                next.Reflection = Photometry.Number(body, "reflection_intensity", 0, 8);
                next.Mode = mode == 0 ? AmbientMode.Trilight : AmbientMode.Flat;
                // Flat and gradient frames describe ambient light only. Keep the scene sky.
                next.Sky = EnvironmentColor(body, mode == 0 ? "sky" : "color", next.Strength);
                if (mode == 0)
                {
                    next.Equator = EnvironmentColor(body, "equator", next.Strength);
                    next.Ground = EnvironmentColor(body, "ground", next.Strength);
                }
            }
            catch (System.FormatException e)
            {
                LightingNotice = "Rejected environment field " + e.Message;
                return false;
            }

            var look = Look();
            if (!RenderProfiles.CanApply(look)) return false;
            look.RememberSceneLighting();
            next.Write();
            var actual = AmbientState.Read();
            if (!next.Matches(actual))
            {
                before.Write();
                LightingNotice = "Unity could not retain the requested environment settings.";
                return false;
            }
            linkedAmbient = actual;
            environmentRevision = revision;
            look.WorldStatus = "Linked ambient and reflection settings. Fog follows the world message.";
            MeshSceneChanged(look.gameObject);
            return true;
        }

        void OnWorld(Dictionary<string, object> j)
        {
            var look = Look();
            if (!RenderProfiles.CanApply(look))
                return;
            if (RenderProfiles.Profile == "UnityHdrp")
            {
                string kind = j.GetString("mode", "gradient");
                look.WorldStatus = (kind == "gradient" || kind == "color" ? "HDRP gradient sky preview." :
                    "Unsupported HDRP sky. Local sky retained.") + " Fog uses approximate attenuation.";
                hdrWorld = j;

                ApplyVolume(look);
                return;
            }
            look.RememberSceneLighting();
            if (linkedAmbient.HasValue && !linkedAmbient.Value.Matches(AmbientState.Read()))
                look.WorldStatus = "Keeping locally edited ambient lighting.";
            else
                ApplyLegacyAmbient(look, j);
            var fog = j.GetDict("fog");
            RenderSettings.fog = fog != null && fog.GetBool("enabled");
            if (fog == null)
                return;
            var fogMode = fog.GetString("mode", "linear");  // (round 401: Blendity's three modes are Unity's)
            RenderSettings.fogMode = fogMode == "exponential" ? FogMode.Exponential : fogMode == "exponential_squared" ? FogMode.ExponentialSquared : FogMode.Linear;
            RenderSettings.fogDensity = (float)fog.GetNumber("density", 0.02);
            RenderSettings.fogStartDistance = (float)fog.GetNumber("start", 10);
            RenderSettings.fogEndDistance = (float)fog.GetNumber("end", 60);
            RenderSettings.fogColor = Col(fog.GetFloats("color", 0.6f, 0.65f, 0.75f));
        }

        void ApplyLegacyAmbient(BlendityLook look, Dictionary<string, object> j)
        {
            look.WorldStatus = "RenderSettings ambient and fog preview. Local shadow quality retained.";
            string mode = j.GetString("mode", "gradient");
            float strength = (float)j.GetNumber("strength", 1);
            RenderSettings.ambientIntensity = strength;  // (the skybox's; Trilight and Flat take it in their colours)
            // Removing our procedural sky must not erase the original scene material.
            bool ambientOnly = mode == "gradient" || mode == "color";
            if (ambientOnly && skyMaterial && RenderSettings.skybox == skyMaterial)
                RenderSettings.skybox = look.Skybox;
            var sky = SkyboxFor(mode, j);
            if (!sky && !ambientOnly)
                look.WorldStatus = "Sky unavailable. Use a supported PNG or JPEG panorama.";
            else if (sky)
                RenderSettings.skybox = sky;
            if (mode == "gradient")
            {
                RenderSettings.ambientMode = AmbientMode.Trilight;
                RenderSettings.ambientSkyColor = Col(j.GetFloats("sky", 0.45f, 0.52f, 0.62f), strength);
                RenderSettings.ambientEquatorColor = Col(j.GetFloats("equator", 0.32f, 0.34f, 0.36f), strength);
                RenderSettings.ambientGroundColor = Col(j.GetFloats("ground", 0.16f, 0.15f, 0.14f), strength);
            }
            else if (mode == "color")
            {
                RenderSettings.ambientMode = AmbientMode.Flat;
                RenderSettings.ambientLight = Col(j.GetFloats("color", 0.05f, 0.05f, 0.05f), strength);
            }
            else
                RenderSettings.ambientMode = AmbientMode.Skybox;
            RenderSettings.reflectionIntensity = (float)j.GetNumber("reflection_intensity", 1);  // (round 401)
            linkedAmbient = AmbientState.Read();
        }

        Material SkyboxFor(string mode, Dictionary<string, object> j)
        {
            string path = j.GetString("hdri", "");
            string key = mode + "|" + (mode == "hdri" ? path : "");
            if (key != skyKey)
            {
                if (skyMaterial != null)
                    Object.DestroyImmediate(skyMaterial);
                skyMaterial = MakeSkybox(mode, path);
                skyKey = key;
            }
            if (skyMaterial == null)
                return null;
            if (mode == "sky")
                skyMaterial.SetFloat("_AtmosphereThickness", Mathf.Clamp((float)j.GetNumber("turbidity", 3) / 3f, 0f, 5f));
            if (mode == "hdri")
                skyMaterial.SetFloat("_Rotation", (float)j.GetNumber("rotation", 0));
            return skyMaterial;
        }

        static Material MakeSkybox(string mode, string path)
        {
            if (mode == "sky")
            {
                var shader = Shader.Find("Skybox/Procedural");
                return shader != null ? new Material(shader) : null;
            }
            var pano = Shader.Find("Skybox/Panoramic");
            if (mode != "hdri" || pano == null || path == "" || !File.Exists(path))
                return null;
            var tex = new Texture2D(2, 2);
            if (!tex.LoadImage(File.ReadAllBytes(path)))  // (PNG or JPG; an .hdr or .exr isn't read here)
            {
                Object.DestroyImmediate(tex);
                return null;
            }
            var sky = new Material(pano);
            sky.SetTexture("_MainTex", tex);
            return sky;
        }

        BlendityLook Look()
        {
            var t = root.Find(LookName);
            var go = t != null ? t.gameObject : new GameObject(LookName);
            go.transform.SetParent(root, false);
            var look = go.GetComponent<BlendityLook>();
            return look ? look : go.AddComponent<BlendityLook>();
        }

        void OnRender(Dictionary<string, object> j)
        {
            exposureStops = (float)j.GetNumber("exposure", 0);
            viewTransform = j.GetString("view_transform", "Standard");
            var look = Look();
            look.Exposure = exposureStops;
            look.ViewTransform = viewTransform;
            ApplyVolume(look);
        }

        /* The render camera's stack (Live Link sends only that one; an empty one when it has none or is gone). */
        void OnFilters(Dictionary<string, object> j)
        {
            effects = j.GetList("effects") ?? new List<object>();
            var look = Look();
            look.Filters = Value(effects);
            var grade = Effect("Color Grading");
            gradeStops = grade != null ? (float)grade.GetNumber("Exposure", 0) : 0f;
            ApplyVolume(look);
        }

        Dictionary<string, object> Effect(string type)
        {
            foreach (var o in effects)
            {
                var e = o as Dictionary<string, object>;
                if (e == null || e.GetString("type", "") != type || !e.GetBool("enabled", true))
                    continue;
                return e.GetDict("fields") ?? new Dictionary<string, object>();
            }
            return null;
        }

        Dictionary<string, object> hdrWorld;


        void ApplyVolume(BlendityLook look)
        {
            if (RenderProfiles.CanApply(look))
                RenderProfiles.Apply(look, exposureStops + gradeStops, viewTransform,
                    Effect("Color Grading"), Effect("Bloom"), Effect("Vignette"), hdrWorld);
        }
    }
}
