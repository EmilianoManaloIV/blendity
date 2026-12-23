// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;
using Fields = System.Collections.Generic.Dictionary<string, object>;
using Object = UnityEngine.Object;

namespace Blendity.LiveLink
{
    public static class RenderProfiles
    {
        public static string Profile
        {
            get
            {
                var asset = GraphicsSettings.currentRenderPipeline;
                if (!asset) return "UnityBuiltin";
                switch (asset.GetType().Name)
                {
                    case "UniversalRenderPipelineAsset": return "UnityUrp";
                    case "HDRenderPipelineAsset": return "UnityHdrp";
                    default: return "Unavailable";
                }
            }
        }

        internal static bool CanApply(BlendityLook look)
        {
            if (!look.PreserveLocalLook && Profile != "Unavailable" &&
                look.gameObject.scene == UnityEngine.SceneManagement.SceneManager.GetActiveScene())
                return true;
            look.ProfileStatus = "Skipped. Check Preserve Local Look, active scene and render pipeline.";
            return false;
        }

        // Resolve only the active package. Neither SRP is required by the runtime assembly.
        sealed class Overrides
        {
            readonly ScriptableObject profile;
            readonly string prefix;
            public string skipped = "";

            public Overrides(ScriptableObject profile, bool hd)
            {
                this.profile = profile;
                prefix = "UnityEngine.Rendering." + (hd ? "HighDefinition." : "Universal.");
            }

            public object Component(string name)
            {
                Type type = Type.GetType(prefix + name + ", Unity.RenderPipelines." +
                    (prefix.EndsWith("Universal.", StringComparison.Ordinal) ? "Universal" : "HighDefinition") + ".Runtime");
                if (type == null)
                {
                    skipped += " " + name;
                    return null;
                }
                var add = profile.GetType().GetMethod("Add", new[] { typeof(Type), typeof(bool) });
                return add.Invoke(profile, new object[] { type, false });
            }

            public void Set(object component, string name, object value)
            {
                if (component == null) return;
                var parameter = component.GetType().GetField(name)?.GetValue(component);
                var property = parameter?.GetType().GetProperty("value");
                if (property == null || (property.PropertyType.IsEnum &&
                    !Enum.IsDefined(property.PropertyType, value)))
                {
                    skipped += " " + component.GetType().Name + "." + name;
                    return;
                }
                if (property.PropertyType.IsEnum)
                    value = Enum.Parse(property.PropertyType, (string)value);
                property.SetValue(parameter, value);
                parameter.GetType().GetProperty("overrideState").SetValue(parameter, true);
            }
        }

        internal static void Apply(BlendityLook look, float exposure, string view, Fields grade,
                                   Fields bloom, Fields vignette, Fields world)
        {
            bool hd = Profile == "UnityHdrp";
            var volume = look.LinkedVolume;
            if (volume && !look.OwnsVolume())
            {
                look.ProfileStatus = "Local profile replacement preserved.";
                return;
            }
            if (Profile == "UnityBuiltin")
            {
                if (volume) volume.enabled = false;
                look.ProfileStatus = "Built-in keeps exposure, tone and filters as metadata. No native post stack.";
                return;
            }
            ScriptableObject next = null;
            try
            {
                var type = LiveLinkApplier.FindType("UnityEngine.Rendering.Volume");
                var shared = type.GetField("sharedProfile");
                next = ScriptableObject.CreateInstance(shared.FieldType);
                var settings = new Overrides(next, hd);
                var color = settings.Component("ColorAdjustments");
                settings.Set(color, "postExposure", hd ? 0f : exposure);
                if (hd)
                {
                    var ev = settings.Component("Exposure");
                    settings.Set(ev, "mode", "Fixed");
                    settings.Set(ev, "fixedExposure", -exposure);
                    if (world != null)
                    {
                        string mode = world.GetString("mode", "gradient");
                        if (mode == "gradient" || mode == "color")
                        {
                            var sky = settings.Component("GradientSky");
                            var environment = settings.Component("VisualEnvironment");
                            if (sky != null && environment != null)
                            {
                                settings.Set(environment, "skyType", 3); // HDRP SkyType.Gradient
                                float strength = (float)world.GetNumber("strength", 1);
                                Color SkyColor(string key, float r, float g, float b)
                                {
                                    var rgb = mode == "color" ? world.GetFloats("color", 0.05f, 0.05f, 0.05f) :
                                        world.GetFloats(key, r, g, b);
                                    return new Color(rgb[0] * strength, rgb[1] * strength, rgb[2] * strength);
                                }
                                settings.Set(sky, "top", SkyColor("sky", 0.45f, 0.52f, 0.62f));
                                settings.Set(sky, "middle", SkyColor("equator", 0.32f, 0.34f, 0.36f));
                                settings.Set(sky, "bottom", SkyColor("ground", 0.16f, 0.15f, 0.14f));
                            }
                        }
                        var fog = world.GetDict("fog");
                        var mist = settings.Component("Fog");
                        bool enabled = fog != null && fog.GetBool("enabled");
                        settings.Set(mist, "enabled", enabled);
                        if (enabled)
                        {
                            float distance = fog.GetString("mode", "linear") == "linear" ?
                                (float)fog.GetNumber("end", 60) :
                                1f / Mathf.Max(0.0001f, (float)fog.GetNumber("density", 0.02));
                            settings.Set(mist, "meanFreePath", Mathf.Max(1f, distance));
                            var c = fog.GetFloats("color", 0.6f, 0.65f, 0.75f);
                            settings.Set(mist, "colorMode", "ConstantColor");
                            settings.Set(mist, "color", new Color(c[0], c[1], c[2]));
                        }
                    }
                }
                if (grade != null)
                {
                    settings.Set(color, "contrast", 100f * (float)grade.GetNumber("Contrast", 0));
                    settings.Set(color, "saturation", 100f * (float)grade.GetNumber("Saturation", 0));
                }
                string tone = view.StartsWith("ACES", StringComparison.Ordinal) ? "ACES" :
                    view == "Standard" ? "None" : "Neutral";
                settings.Set(settings.Component("Tonemapping"), "mode", tone);
                if (bloom != null)
                {
                    var b = settings.Component("Bloom");
                    settings.Set(b, "intensity", (float)bloom.GetNumber("Intensity", 0.6));
                    settings.Set(b, "threshold", (float)bloom.GetNumber("Threshold", 1));
                    settings.Set(b, "scatter", (float)bloom.GetNumber("Scatter", 0.7));
                }
                if (vignette != null)
                {
                    var v = settings.Component("Vignette");
                    settings.Set(v, "intensity", (float)vignette.GetNumber("Intensity", 0.4));
                    settings.Set(v, "smoothness", (float)vignette.GetNumber("Smoothness", 0.5));
                }

                if (!volume)
                    volume = (Behaviour)look.gameObject.AddComponent(type);
                var global = type.GetProperty("isGlobal");
                if (global != null) global.SetValue(volume, true);
                else type.GetField("isGlobal").SetValue(volume, true);
                var old = look.LinkedProfile;
                shared.SetValue(volume, next);
                look.LinkedVolume = volume;
                look.LinkedProfile = next;
                next = null;
                volume.enabled = true;
                look.ProfileStatus = Profile + " preview, tone " + view + " -> " + tone +
                    ". First enabled grading, bloom and vignette only. Check camera post processing, volume mask and local blending." +
                    (settings.skipped == "" ? "" : " Skipped" + settings.skipped);
                // A designer may have reused the preview in another volume.
                if (old)
                {
                    foreach (var other in Resources.FindObjectsOfTypeAll(type))
                        if ((Object)shared.GetValue(other) == old) return;
                    Release(old);
                }
            }
            catch (Exception e)
            {
                look.ProfileStatus = "Volume unavailable. Check installed pipeline. " + e.GetBaseException().Message;
            }
            finally
            {
                Release(next);
            }
        }

        static void Release(ScriptableObject profile)
        {
            if (!profile || EditorUtility.IsPersistent(profile)) return;
            var components = profile.GetType().GetField("components")?.GetValue(profile) as System.Collections.IList;
            if (components != null)
            {
                foreach (Object component in components)
                    if (component && !EditorUtility.IsPersistent(component)) Object.DestroyImmediate(component);
                components.Clear();
            }
            Object.DestroyImmediate(profile);
        }

        [Serializable]
        sealed class Observation
        {
            public string profile, build, hardware, scene, camera, quality, colorSpace, image, output;
            public int width, height;
            public bool orthographic, physical;
            public float near, far, verticalFov, orthoSize, focalLength, aspect;
            public Vector2 sensor, shift;
            public Matrix4x4 projection, worldToCamera;
            public string pending = "Verify revision, clock, seed, exposure, filters, jitter, denoise and output transform before comparison.";
        }

        [MenuItem("CONTEXT/Camera/Blendity Capture Display PNG")]
        static void Save(MenuCommand command)
        {
            var path = EditorUtility.SaveFilePanel("Capture to a new file", "", "Blendity", "png");
            if (!string.IsNullOrEmpty(path))
                Capture((Camera)command.context, path, 1920, 1080);
        }

        public static void Capture(Camera camera, string path, int width, int height)
        {
            if (!camera || camera.stereoEnabled || camera.rect != new Rect(0, 0, 1, 1) ||
                camera.clearFlags == CameraClearFlags.Depth || camera.clearFlags == CameraClearFlags.Nothing ||
                camera.allowDynamicResolution || Profile == "Unavailable" ||
                SystemInfo.graphicsDeviceType == GraphicsDeviceType.Null)
                throw new InvalidOperationException("Requires a mono full-frame camera clearing color or sky, fixed resolution and supported GPU pipeline.");
            if (width <= 0 || height <= 0 || (long)width * height > 8388608 ||
                Math.Max(width, height) > SystemInfo.maxTextureSize || !Path.IsPathFullyQualified(path) ||
                !string.Equals(Path.GetExtension(path), ".png", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("Use an absolute PNG path and a supported frame size.");
            string sidecar = path + ".json";
            if (File.Exists(path) || File.Exists(sidecar))
                throw new IOException("Choose a new file for the frame and its observations.");

            var active = RenderTexture.active;
            var original = camera.targetTexture;
            var target = RenderTexture.GetTemporary(width, height, 24, RenderTextureFormat.ARGB32, RenderTextureReadWrite.sRGB);
            Texture2D pixels = null;
            try
            {
                camera.targetTexture = target;
                if (Mathf.Abs(camera.aspect - (float)width / height) > 0.0001f)
                    throw new InvalidOperationException("Camera aspect differs from capture size.");
                var info = new Observation
                {
                    profile = Profile, build = Application.unityVersion, hardware = SystemInfo.graphicsDeviceName,
                    scene = camera.gameObject.scene.path, camera = camera.name, image = Path.GetFileName(path),
                    quality = QualitySettings.names[QualitySettings.GetQualityLevel()],
                    colorSpace = QualitySettings.activeColorSpace.ToString(), output = "Display PNG",
                    width = width, height = height, orthographic = camera.orthographic,
                    physical = camera.usePhysicalProperties, near = camera.nearClipPlane, far = camera.farClipPlane,
                    verticalFov = camera.fieldOfView, orthoSize = camera.orthographicSize, aspect = camera.aspect,
                    focalLength = camera.focalLength, sensor = camera.sensorSize, shift = camera.lensShift,
                    projection = camera.projectionMatrix, worldToCamera = camera.worldToCameraMatrix
                };
                if (Profile == "UnityBuiltin")
                    camera.Render();
                else
                {
                    var request = new RenderPipeline.StandardRequest { destination = target };
                    if (!RenderPipeline.SupportsRenderRequest(camera, request))
                        throw new NotSupportedException("The active pipeline cannot capture this camera.");
                    RenderPipeline.SubmitRenderRequest(camera, request);
                }
                RenderTexture.active = target;
                pixels = new Texture2D(width, height, TextureFormat.RGBA32, false);
                pixels.ReadPixels(new Rect(0, 0, width, height), 0, 0, false);
                SavePair(path, pixels.EncodeToPNG(), JsonUtility.ToJson(info, true));
            }
            finally
            {
                RenderTexture.active = active;
                if (camera) camera.targetTexture = original;
                RenderTexture.ReleaseTemporary(target);
                if (pixels) Object.DestroyImmediate(pixels);
            }
        }

        internal static void SavePair(string path, byte[] png, string json)
        {
            if (png == null || png.Length == 0) throw new IOException("PNG encoding failed.");
            string sidecar = path + ".json";
            bool created = false, metadata = false;
            try
            {
                using (var stream = new FileStream(path, FileMode.CreateNew))
                {
                    created = true;
                    stream.Write(png, 0, png.Length);
                }
                using (var stream = new FileStream(sidecar, FileMode.CreateNew))
                {
                    metadata = true;
                    using (var writer = new StreamWriter(stream)) writer.Write(json);
                }
            }
            catch
            {
                if (created) File.Delete(path);
                if (metadata) File.Delete(sidecar);
                throw;
            }
        }
    }
}
