// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic CPU fixture. This is not evidence of native pipeline behavior.
namespace UnityEditor
{
    class MenuItem : Attribute { public MenuItem(string text) {} }
    class MenuCommand { public object context = null; }
    static class EditorUtility { public static string SaveFilePanel(params string[] args) => ""; }
}
namespace UnityEngine
{
    public class Object
    {
        public static implicit operator bool(Object o) => o != null;
        public static void DestroyImmediate(Object o) { --Texture2D.live; }
    }
    public enum CameraType { Game }
    public enum ColorSpace { Linear, Gamma }
    public enum CameraClearFlags { Color, Depth, Nothing }
    public enum RenderTextureFormat { ARGB32, ARGBFloat }
    public enum RenderTextureReadWrite { Linear, sRGB }
    public enum TextureFormat { RGBA32, RGBAFloat }
    public record struct Rect(int x,int y,int w,int h);
    public struct Vector2 {}
    public struct Matrix4x4 { public int marker; }
    public class Camera : Object
    {
        public Camera gameObject => this;
        public Camera scene => this;
        public string path = "scratch", name = "probe";
        public CameraType cameraType;
        public CameraClearFlags clearFlags;
        public Rect rect = new Rect(0,0,1,1);
        public bool stereoEnabled, allowDynamicResolution, orthographic, usePhysicalProperties;
        public float nearClipPlane, farClipPlane, fieldOfView, orthographicSize, aspect = 1, focalLength;
        public Vector2 sensorSize, lensShift;
        public Matrix4x4 projectionMatrix, worldToCameraMatrix;
        public RenderTexture targetTexture;
        public Object GetComponent(Type t) => RenderPipeline.fault=="stack" ?
            new Rendering.Universal.UniversalAdditionalCameraData() : null;
        public void Render() {}
    }
    public static class Mathf { public static float Abs(float f) => Math.Abs(f); }
    public record struct Color(float r,float g,float b);
    public enum LogType { Error, Exception, Assert }
    public static class Application {
        public static Action<string,string,LogType> logMessageReceived; public static string unityVersion = "mock"; }
    public static class Time
    {
        public static int frameCount, renderedFrameCount;
        public static double timeAsDouble => frameCount / 2.0;
    }
    public static class QualitySettings
    {
        public static string[] names = {"test"};
        public static int GetQualityLevel() => 0;
        public static ColorSpace activeColorSpace;
    }
    public static class SystemInfo
    {
        public static string graphicsDeviceName = "mock";
        public static GraphicsDeviceType graphicsDeviceType;
        public static int maxTextureSize = 1024;
        public static bool SupportsRenderTextureFormat(RenderTextureFormat f) => true;
        public static bool SupportsTextureFormat(TextureFormat f) => true;
    }
    public class RenderTextureDescriptor
    {
        public int width, height, msaaSamples = 1;
        public string graphicsFormat;
    }
    public class RenderTexture : RenderTextureDescriptor
    {
        public static RenderTexture active;
        public static int live;
        public bool sRGB;
        public static RenderTexture GetTemporary(int w,int h,int d,RenderTextureFormat f,RenderTextureReadWrite r)
        {
            ++live;
            return new RenderTexture {width=w, height=h, sRGB=r==RenderTextureReadWrite.sRGB,
                graphicsFormat=f==RenderTextureFormat.ARGBFloat ? "R32G32B32A32_SFloat" : "RGBA8"};
        }
        public static void ReleaseTemporary(RenderTexture t) { --live; }
    }
    public class Texture2D : Object
    {
        public static int live;
        readonly bool linear;
        public Texture2D(int w,int h,TextureFormat f,bool mip,bool l=false)
        {
            ++live;
            linear = l && f==TextureFormat.RGBAFloat;
        }
        Color sentinel;
        public void SetPixel(int x,int y,Color c) { sentinel=c; }
        public void ReadPixels(Rect rect,int x,int y,bool mip)
        {
            if (linear && RenderPipeline.fault=="error") Application.logMessageReceived?.Invoke("failed","",LogType.Error);
            if (RenderTexture.active.sRGB == linear) throw new Exception("Wrong readback");
        }
        public byte[] EncodeToPNG() => new byte[]{4,5,6};
        public byte[] GetRawTextureData()
        {
            if (RenderPipeline.fault=="short") return new byte[63];
            float first = RenderPipeline.fault=="nan" ? float.NaN : -2;
            if (RenderPipeline.fault=="noop") first = sentinel.r;
            float[] pixels = { first,1,2,99, 3,4,5,99, 6,7,8,99, 9,10,11,99 };
            var bytes = new byte[64];
            Buffer.BlockCopy(pixels,0,bytes,0,64);
            return bytes;
        }
    }
    public static class JsonUtility
    {
        public static string ToJson(object o,bool pretty) => System.Text.Json.JsonSerializer.Serialize(o,
            new System.Text.Json.JsonSerializerOptions { IncludeFields=true });
    }
}
namespace UnityEngine.Rendering
{
    using Universal;
    public enum GraphicsDeviceType { Mock, Null }
    public struct RenderTargetIdentifier {}
    public class CommandBuffer {}
    public class UniversalRenderPipelineAsset : Object { public UniversalRenderer scriptableRenderer = new UniversalRenderer(); }
    public static class GraphicsSettings { public static UniversalRenderPipelineAsset currentRenderPipeline = new UniversalRenderPipelineAsset(); }
    public class VolumeManager
    {
        public static VolumeManager instance {get;} = new VolumeManager();
        public VolumeManager stack => this;
        public object GetComponent(Type t) => Activator.CreateInstance(t);
    }
    public static class CameraCaptureBridge
    {
        static Action<RenderTargetIdentifier, CommandBuffer> action;
        public static object GetCaptureActions(Camera c) => action;
        public static void AddCaptureAction(Camera c, Action<RenderTargetIdentifier, CommandBuffer> a) => action += a;
        public static void RemoveCaptureAction(Camera c, Action<RenderTargetIdentifier, CommandBuffer> a) => action -= a;
        public static void Fire() => action?.Invoke(default,null);
    }
    public static class RenderPipeline
    {
        public static string fault = "";
        public class StandardRequest { public RenderTexture destination; }
        public static bool SupportsRenderRequest(Camera c, StandardRequest r) => true;
        public static void SubmitRenderRequest(Camera c, StandardRequest r)
        {
            bool linear = !r.destination.sRGB;
            Time.frameCount = linear ? 31 : 29;
            Time.renderedFrameCount = Time.frameCount + 2;
            var data = new UniversalCameraData { camera=c, targetTexture=r.destination };
            GraphicsSettings.currentRenderPipeline.scriptableRenderer.frameData.data = data;
            if (linear)
            {
                if (fault=="log") Application.logMessageReceived?.Invoke("submit","",LogType.Assert);
                if (fault=="submit") throw new InvalidOperationException("submit");
                if (fault=="missing") return;
                if (fault=="duplicate") CameraCaptureBridge.Fire();
                if (fault=="other") data.camera = new Camera();
                if (fault=="scale") data.renderScale = 0.5f;
                if (fault=="hdr") data.isHdrEnabled = false;
                if (fault=="msaa") r.destination.msaaSamples = 4;
                if (fault=="format") r.destination.graphicsFormat = "RGBA8";
                if (fault=="post") data.postProcessEnabled = true;
            }
            else if (fault=="display") data.postProcessEnabled = true;
            CameraCaptureBridge.Fire();
        }
    }
}
namespace UnityEngine.Rendering.Universal
{
    public class UniversalAdditionalCameraData : Object
    {
        public string renderType = "Base";
        public Camera[] cameraStack = { new Camera() };
    }
    public class Tonemapping { public object mode => new { value="ACES" }; }
    public class ColorAdjustments { public object postExposure => new { value=2.25f }; }
    public class ScriptableRenderPass
    {
        internal static object GetActiveDebugHandler(UniversalCameraData data) =>
            RenderPipeline.fault == "debug" ? new object() : null;
    }
    public class UniversalRenderer
    {
        public object[] rendererFeatures = Array.Empty<object>();
        public UniversalRenderer frameData => this;
        public UniversalCameraData data;
        public T Get<T>() => (T)(object)data;
    }
    public class UniversalCameraData
    {
        public Camera camera;
        public RenderTexture targetTexture;
        public RenderTextureDescriptor cameraTargetDescriptor => targetTexture;
        public bool resolveFinalTarget = true, isHdrEnabled = true, postProcessEnabled, isHDROutputActive;
        public float renderScale = 1;
        public string antialiasing = "None";
        public Matrix4x4 GetProjectionMatrix(int i) => new Matrix4x4 { marker=Time.frameCount };
        public Matrix4x4 GetViewMatrix(int i) => new Matrix4x4 { marker=55 };
        public Matrix4x4 GetProjectionMatrixNoJitter(int i) => new Matrix4x4 { marker=77 };
    }
}
