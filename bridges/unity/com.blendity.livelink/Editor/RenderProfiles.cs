// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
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
            Validate(camera, path, width, height);
            var png = Render(camera, path, width, height, false, null, out var info);
            SavePair(path, png, JsonUtility.ToJson(info, true));
        }

        static void Validate(Camera camera, string path, int width, int height)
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
        }

        static Observation Observe(Camera camera, string path, int width, int height)
        {
            return new Observation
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
        }

        static byte[] Render(Camera camera, string path, int width, int height, bool linear,
                             Pass pass, out Observation info)
        {
            var active = RenderTexture.active;
            var original = camera.targetTexture;
            var target = RenderTexture.GetTemporary(width, height, 24,
                linear ? RenderTextureFormat.ARGBFloat : RenderTextureFormat.ARGB32,
                linear ? RenderTextureReadWrite.Linear : RenderTextureReadWrite.sRGB);
            Texture2D pixels = null;
            try
            {
                camera.targetTexture = target;
                if (Mathf.Abs(camera.aspect - (float)width / height) > 0.0001f)
                    throw new InvalidOperationException("Camera aspect differs from capture size.");
                info = Observe(camera, path, width, height);
                if (pass != null)
                    SubmitObserved(camera, target, path, linear, pass);
                else if (Profile == "UnityBuiltin")
                    camera.Render();
                else
                    Submit(camera, target);
                RenderTexture.active = target;
                pixels = linear ? new Texture2D(width, height, TextureFormat.RGBAFloat, false, true) :
                    new Texture2D(width, height, TextureFormat.RGBA32, false);
                // A failed ReadPixels can log and leave the CPU buffer untouched.
                if (linear) pixels.SetPixel(0, 0, new Color(float.NaN, 0, 0));
                pixels.ReadPixels(new Rect(0, 0, width, height), 0, 0, false);
                return linear ? Pack(pixels.GetRawTextureData(), width, height) : pixels.EncodeToPNG();
            }
            finally
            {
                RenderTexture.active = active;
                if (camera) camera.targetTexture = original;
                RenderTexture.ReleaseTemporary(target);
                if (pixels) Object.DestroyImmediate(pixels);
            }
        }

        static void Submit(Camera camera, RenderTexture target)
        {
            var request = new RenderPipeline.StandardRequest { destination = target };
            if (!RenderPipeline.SupportsRenderRequest(camera, request))
                throw new NotSupportedException("The active pipeline cannot capture this camera.");
            RenderPipeline.SubmitRenderRequest(camera, request);
        }

        [Serializable]
        sealed class Pass
        {
            [NonSerialized] public FrozenRoute route;
            public Observation camera;
            public int frame, renderedFrame, msaa;
            public double timeSeconds;
            public bool postProcessing, hdr;
            public string antialiasing, passFormat, volumeStack;
            public float renderScale, volumePostExposure;
            public Matrix4x4 nonJitteredProjection;
        }

        [Serializable]
        sealed class Receipt
        {
            public int schema = 1;
            public string image, sha256, displaySha256, displayMetadataSha256, targetFormat;
            public string stage = "URP post disabled", encoding = "RGB32F_LE", origin = "top-left";
            public string colorSpace = "Linear Rec709";
            public bool locked = false;
            public Pass display = new Pass(), linear = new Pass();
        }

        // URP 17 exposes the evaluated camera data during CapturePass. Keep this
        // optional package out of the assembly references and reject API drift.
        const BindingFlags Members = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

        static object Read(object instance, string name)
        {
            var type = instance.GetType();
            return type.GetField(name, Members)?.GetValue(instance) ??
                type.GetProperty(name, Members)?.GetValue(instance) ??
                throw new NotSupportedException("Missing render observation " + name);
        }

        static Type Universal(string name)
        {
            return Type.GetType("UnityEngine.Rendering.Universal." + name +
                ", Unity.RenderPipelines.Universal.Runtime", true);
        }

        static object VolumeValue(object stack, string component, string parameter)
        {
            var volume = stack.GetType().GetMethod("GetComponent", new[] { typeof(Type) })
                .Invoke(stack, new object[] { Universal(component) });
            return Read(Read(volume, parameter), "value");
        }

        static void ObservePass(Camera camera, RenderTexture target, string path, bool linear, Pass pass)
        {
            var additional = camera.GetComponent(Universal("UniversalAdditionalCameraData"));
            if (additional && (Read(additional, "renderType").ToString() != "Base" ||
                ((System.Collections.IList)Read(additional, "cameraStack")).Count != 0))
                throw new NotSupportedException("Camera stacks cannot be verified.");
            var renderer = Read(additional ? (object)additional : GraphicsSettings.currentRenderPipeline,
                                "scriptableRenderer");
            if (renderer.GetType() != Universal("UniversalRenderer"))
                throw new NotSupportedException("Requires the standard URP renderer.");
            foreach (var feature in (System.Collections.IEnumerable)Read(renderer, "rendererFeatures"))
                if ((bool)Read(feature, "isActive"))
                    throw new NotSupportedException("Custom renderer passes cannot be verified.");

            var context = Read(renderer, "frameData");
            var data = context.GetType().GetMethod("Get", Type.EmptyTypes)
                .MakeGenericMethod(Universal("UniversalCameraData")).Invoke(context, null);
            // URP debug overrides can still alter the final blit with post disabled.
            var debug = Universal("ScriptableRenderPass").GetMethod("GetActiveDebugHandler",
                BindingFlags.Static | BindingFlags.NonPublic);
            if (debug == null || debug.Invoke(null, new[] { data }) != null)
                throw new NotSupportedException("Requires a verified camera without URP debug overrides.");
            var desc = (RenderTextureDescriptor)Read(data, "cameraTargetDescriptor");
            pass.frame = Time.frameCount;
            pass.renderedFrame = Time.renderedFrameCount;
            pass.timeSeconds = Time.timeAsDouble;
            pass.hdr = (bool)Read(data, "isHdrEnabled");
            pass.postProcessing = (bool)Read(data, "postProcessEnabled");
            pass.antialiasing = Read(data, "antialiasing").ToString();
            pass.renderScale = (float)Read(data, "renderScale");
            pass.msaa = desc.msaaSamples;
            pass.passFormat = desc.graphicsFormat.ToString();
            if ((Camera)Read(data, "camera") != camera || (RenderTexture)Read(data, "targetTexture") != target ||
                camera.targetTexture != target || !(bool)Read(data, "resolveFinalTarget") ||
                (bool)Read(data, "isHDROutputActive") || desc.width != target.width || desc.height != target.height ||
                desc.graphicsFormat != target.graphicsFormat || target.sRGB == linear ||
                Profile != "UnityUrp" || QualitySettings.activeColorSpace != ColorSpace.Linear)
                throw new NotSupportedException("Unverified URP camera or output target.");
            CheckRoute(linear, pass.passFormat, pass.hdr, pass.postProcessing, pass.renderScale, pass.msaa);

            Matrix4x4 Matrix(string method) => (Matrix4x4)data.GetType().GetMethod(method, Members)
                .Invoke(data, new object[] { 0 });
            pass.camera = Observe(camera, path, target.width, target.height);
            if (linear) pass.camera.output = "Scene Linear";
            pass.camera.projection = Matrix("GetProjectionMatrix");
            pass.camera.worldToCamera = Matrix("GetViewMatrix");
            pass.nonJitteredProjection = Matrix("GetProjectionMatrixNoJitter");
            if (pass.route != null && (pass.antialiasing != "None" || camera.allowMSAA ||
                camera.allowDynamicResolution || camera.stereoEnabled || desc.useDynamicScale ||
                !(bool)Read(data, "isDefaultViewport") || (bool)Read(data, "isDitheringEnabled") ||
                (bool)Read(data, "isStopNaNEnabled")))
                throw new NotSupportedException("Requires a fixed, centered, unfiltered mono pass.");
            if (pass.route != null)
            {
                pass.route.Observe(GraphicsSettings.currentRenderPipeline, renderer, Read(data, "renderer"));
                var baseline = camera.nonJitteredProjectionMatrix;
                for (int i = 0; i < 16; ++i)
                    FrozenRoute.CheckElement(pass.camera.projection[i], pass.nonJitteredProjection[i],
                                             baseline[i], pass.camera.worldToCamera[i]);
            }
            // The blended volume settings are bypassed. They are not applied EV or a filter order.
            var manager = Type.GetType("UnityEngine.Rendering.VolumeManager, Unity.RenderPipelines.Core.Runtime", true)
                .GetProperty("instance", BindingFlags.Static | BindingFlags.Public | BindingFlags.FlattenHierarchy);
            var stack = Read(manager.GetValue(null), "stack");
            pass.volumeStack = VolumeValue(stack, "Tonemapping", "mode").ToString();
            pass.volumePostExposure = (float)VolumeValue(stack, "ColorAdjustments", "postExposure");
        }

        static void SubmitObserved(Camera camera, RenderTexture target, string path, bool linear, Pass pass)
        {
            int count = 0;
            Exception failure = null;
            Action<RenderTargetIdentifier, CommandBuffer> observe = (source, commands) =>
            {
                ++count;
                try { ObservePass(camera, target, path, linear, pass); }
                catch (Exception e) { failure = e.GetBaseException(); }
            };
            var bridge = Type.GetType("UnityEngine.Rendering.CameraCaptureBridge, Unity.RenderPipelines.Core.Runtime");
            if (bridge == null || Type.GetType("UnityEngine.Rendering.Universal.UniversalCameraData, Unity.RenderPipelines.Universal.Runtime") == null)
                throw new NotSupportedException("Requires URP capture actions and UniversalCameraData.");
            var args = new object[] { camera, observe };
            var remove = bridge.GetMethod("RemoveCaptureAction") ?? throw new NotSupportedException("No capture hook.");
            if (bridge.GetMethod("GetCaptureActions").Invoke(null, new object[] { camera }) != null)
                throw new NotSupportedException("Camera already has capture actions.");
            bridge.GetMethod("AddCaptureAction").Invoke(null, args);
            try { Submit(camera, target); }
            finally { remove.Invoke(null, args); }
            if (failure != null || count != 1)
                throw new NotSupportedException("Expected one verified URP capture pass. " + failure?.Message, failure);
        }

        static byte[] ObservedRender(Camera camera, string path, int width, int height, bool linear, Pass pass)
        {
            // Unity can log an error without throwing, including during CPU readback.
            Exception failure = null;
            void CheckLog(string message, string trace, LogType type)
            {
                if (type == LogType.Error || type == LogType.Exception || type == LogType.Assert)
                    failure = new InvalidOperationException(message);
            }
            Application.logMessageReceived += CheckLog;
            try
            {
                var bytes = Render(camera, path, width, height, linear, pass, out _);
                if (failure != null) throw failure;
                return bytes;
            }
            finally { Application.logMessageReceived -= CheckLog; }
        }

        static void CheckRoute(bool linear, string format, bool hdr, bool post, float scale, int samples)
        {
            if (!hdr || post || scale != 1 || samples != 1 || (linear && format != "R32G32B32A32_SFloat"))
                throw new NotSupportedException("Requires HDR, post off, native scale, no MSAA and float linear output.");
        }

        static byte[] Pack(byte[] rgba, int width, int height)
        {
            if (!BitConverter.IsLittleEndian || width <= 0 || height <= 0 ||
                (long)width * height > 8388608 || rgba.Length != width * height * 16)
                throw new InvalidDataException("Invalid RGBA float readback.");
            var rgb = new byte[width * height * 12];
            int offset = 0;
            for (int y = height - 1; y >= 0; --y)
                for (int x = 0; x < width; ++x)
                {
                    int source = (y * width + x) * 16;
                    for (int c = 0; c < 12; c += 4)
                        if (!float.IsFinite(BitConverter.ToSingle(rgba, source + c)))
                            throw new InvalidDataException("Nonfinite scene-linear channel.");
                    Buffer.BlockCopy(rgba, source, rgb, offset, 12);
                    offset += 12;
                }
            return rgb;
        }

        static string Digest(byte[] bytes)
        {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-", "").ToLowerInvariant();
        }

        public static void CaptureLinear(Camera camera, string path, int width, int height)
        {
            Validate(camera, path, width, height);
            if (Profile != "UnityUrp" || camera.cameraType != CameraType.Game ||
                QualitySettings.activeColorSpace != ColorSpace.Linear ||
                !SystemInfo.SupportsRenderTextureFormat(RenderTextureFormat.ARGBFloat) ||
                !SystemInfo.SupportsTextureFormat(TextureFormat.RGBAFloat))
                throw new NotSupportedException("Requires a Linear URP game camera and float readback.");
            string raw = Path.ChangeExtension(path, "linear.rgb");
            string metadata = Path.ChangeExtension(path, "linear.json");
            if (File.Exists(raw) || File.Exists(metadata)) throw new IOException("Choose new linear paths.");
            var receipt = new Receipt { image = Path.GetFileName(raw) };
            var png = ObservedRender(camera, path, width, height, false, receipt.display);
            var rgb = ObservedRender(camera, raw, width, height, true, receipt.linear);
            var display = Encoding.UTF8.GetBytes(JsonUtility.ToJson(receipt.display.camera, true));
            receipt.targetFormat = receipt.linear.passFormat;
            receipt.sha256 = Digest(rgb);
            receipt.displaySha256 = Digest(png);
            receipt.displayMetadataSha256 = Digest(display);
            SaveBundle(new[] { path, path + ".json", raw, metadata },
                       new[] { png, display, rgb, Encoding.UTF8.GetBytes(JsonUtility.ToJson(receipt, true)) });
        }

        [Serializable]
        sealed class FrozenReceipt
        {
            public int schema = 2;
            public string capture_id, image, sha256, displaySha256, displayMetadataSha256, targetFormat;
            public string encoding = "RGB32F_LE", origin = "top-left", colorSpace = "Linear Rec709";
            public Pass linear;
            public FrozenDisplay controls;
        }

        // One preflight per shot, outside the receiver freeze. Never use a
        // previous camera's observations or reuse them after a failed attempt.
        static Camera calibratedCamera;
        static RenderPipelineAsset calibratedPipeline;
        static FrozenRoute calibratedRoute;
        static FrozenDisplay calibration;

        static void RequireFrozenCamera(Camera camera)
        {
            if (!camera || camera.cameraType != CameraType.Game || camera.stereoEnabled ||
                camera.rect != new Rect(0, 0, 1, 1) || !camera.allowHDR || camera.allowMSAA ||
                camera.allowDynamicResolution || Profile != "UnityUrp" ||
                QualitySettings.activeColorSpace != ColorSpace.Linear ||
                !SystemInfo.SupportsRenderTextureFormat(RenderTextureFormat.ARGBFloat) ||
                !SystemInfo.SupportsTextureFormat(TextureFormat.RGBAFloat))
                throw new NotSupportedException("Requires a fixed Linear URP HDR game camera.");
        }

        public static void CalibrateFrozen(Camera camera)
        {
            calibration = null;
            RequireFrozenCamera(camera);
            var pipeline = GraphicsSettings.currentRenderPipeline;
            var route = new FrozenRoute(pipeline);
            var clear = camera.clearFlags;
            var background = camera.backgroundColor;
            int mask = camera.cullingMask;
            var samples = new float[12];
            try
            {
                camera.cullingMask = 0;
                camera.clearFlags = CameraClearFlags.SolidColor;
                for (int i = 0; i < samples.Length; i += 3)
                {
                    // URP converts the camera's sRGB background to the active space.
                    camera.backgroundColor = new Color(FrozenDisplay.Input(i), FrozenDisplay.Input(i + 1),
                                                       FrozenDisplay.Input(i + 2), 1).gamma;
                    var rgb = ObservedRender(camera, "clear.rgb", 32, 18, true, new Pass { route = route });
                    for (int c = 0; c < 3; ++c)
                    {
                        samples[i + c] = BitConverter.ToSingle(rgb, 4 * c);
                        for (int j = 12 + 4 * c; j < rgb.Length; j += 12)
                            if (BitConverter.ToSingle(rgb, j) != samples[i + c])
                                throw new InvalidDataException("Nonuniform URP calibration patch.");
                    }
                }
            }
            finally
            {
                if (camera)
                {
                    camera.backgroundColor = background;
                    camera.clearFlags = clear;
                    camera.cullingMask = mask;
                }
            }
            calibratedCamera = camera;
            calibratedPipeline = pipeline;
            calibratedRoute = route;
            calibration = FrozenDisplay.Calibrate(samples);
        }

        static byte[] EncodeVerified(byte[] bytes, int width, int height)
        {
            var texture = new Texture2D(width, height, TextureFormat.RGB24, false, true);
            try
            {
                texture.LoadRawTextureData(bytes);
                byte[] png = texture.EncodeToPNG();
                if (png == null || png.Length == 0 || !texture.LoadImage(png) ||
                    texture.width != width || texture.height != height)
                    throw new InvalidDataException("Invalid frozen PNG.");
                var pixels = texture.GetPixels32();
                for (int i = 0; i < width * height; ++i)
                    if (pixels[i].r != bytes[3 * i] || pixels[i].g != bytes[3 * i + 1] ||
                        pixels[i].b != bytes[3 * i + 2])
                        throw new InvalidDataException("Frozen PNG changed display bytes.");
                return png;
            }
            finally { Object.DestroyImmediate(texture); }
        }

        // Diagnostic caller owns the trusted scratch directory, transaction,
        // clocks, evaluated scene and freeze through acknowledgement.
        public static void CaptureFrozen(Camera camera, string path, string captureId)
        {
            const int width = 1920, height = 1080;
            var controls = calibration;
            calibration = null;
            Validate(camera, path, width, height);
            RequireFrozenCamera(camera);
            if (controls == null || camera != calibratedCamera || !calibratedPipeline ||
                GraphicsSettings.currentRenderPipeline != calibratedPipeline ||
                captureId == null || captureId.Length != 32 ||
                !System.Text.RegularExpressions.Regex.IsMatch(captureId, "^[0-9a-f]{32}$"))
                throw new InvalidOperationException("Missing matching URP calibration or capture ID.");

            string raw = Path.ChangeExtension(path, "linear.rgb");
            string metadata = Path.ChangeExtension(path, "linear.json");
            if (File.Exists(raw) || File.Exists(metadata)) throw new IOException("Choose new linear paths.");
            var pass = new Pass { route = calibratedRoute };
            var rgb = ObservedRender(camera, raw, width, height, true, pass);
            if (GraphicsSettings.currentRenderPipeline != calibratedPipeline)
                throw new InvalidOperationException("URP changed during capture.");
            var png = EncodeVerified(controls.BottomUp(rgb, width, height), width, height);
            var display = JsonUtility.FromJson<Observation>(JsonUtility.ToJson(pass.camera));
            display.image = Path.GetFileName(path);
            display.output = "Derived Standard-sRGB";
            var sidecar = Encoding.UTF8.GetBytes(JsonUtility.ToJson(display, true));
            var receipt = new FrozenReceipt {
                capture_id = captureId, image = Path.GetFileName(raw), linear = pass, controls = controls,
                sha256 = Digest(rgb), displaySha256 = Digest(png), displayMetadataSha256 = Digest(sidecar),
                targetFormat = pass.passFormat
            };
            SaveBundle(new[] { path, path + ".json", raw, metadata },
                       new[] { png, sidecar, rgb, Encoding.UTF8.GetBytes(JsonUtility.ToJson(receipt, true)) });
        }

        static void SaveBundle(string[] paths, byte[][] contents)
        {
            int created = 0;
            try
            {
                foreach (var bytes in contents)
                {
                    if (bytes == null || bytes.Length == 0) throw new IOException("Empty capture.");
                    using (var stream = new FileStream(paths[created], FileMode.CreateNew))
                    {
                        ++created;
                        stream.Write(bytes, 0, bytes.Length);
                    }
                }
            }
            catch
            {
                while (created > 0) File.Delete(paths[--created]);
                throw;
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
