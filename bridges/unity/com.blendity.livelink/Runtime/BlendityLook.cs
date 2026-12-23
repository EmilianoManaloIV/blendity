// SPDX-License-Identifier: GPL-2.0-or-later
// Round 376: Blendity's look as Live Link last sent it - the render's exposure and view transform, and the render
// camera's filter stack - on the "Blendity Look" object. In a URP project the bridge also drives a global Volume from
// it; in the built-in pipeline (no post-processing stack of its own) it is kept here for your own effects to read.
// Live Link's world takes over the scene's RenderSettings; the scene's own are kept here first, and the component's
// Restore Scene Lighting (its menu) puts them back (review 376).
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink
{
    [DisallowMultipleComponent]
    public sealed class BlendityLook : MonoBehaviour
    {
        [Tooltip("The render's exposure in stops (Blendity's Render > Exposure).")]
        public float Exposure;
        [Tooltip("Blendity's view transform: Standard, Filmic, ACES, AgX or an OpenColorIO view's name.")]
        public string ViewTransform = "Standard";
        [Tooltip("The render camera's filter stack as Live Link sent it (JSON): Bloom, Vignette, Color Grading and the rest.")]
        [TextArea(3, 12)]
        public string Filters = "[]";

        [Tooltip("Skip future lighting and volume updates. Use Restore Scene Lighting to remove applied overrides.")]
        public bool PreserveLocalLook;
        [TextArea] public string ProfileStatus, WorldStatus;
        [HideInInspector] public Behaviour LinkedVolume;
        [HideInInspector] public ScriptableObject LinkedProfile;
        [HideInInspector] public bool HasReflection;
        [HideInInspector] public float ReflectionIntensity;

        [Header("The scene's own lighting, before Live Link's world")]
        public bool HasSceneLighting;
        public AmbientMode AmbientMode;
        public Color AmbientSky, AmbientEquator, AmbientGround, AmbientLight;
        public float AmbientIntensity;
        public Material Skybox;
        public bool Fog;
        public FogMode FogMode;
        public float FogStart, FogEnd, FogDensity;
        public Color FogColor;

        /* The scene's RenderSettings, once: before Live Link's world first changes them. */
        public void RememberSceneLighting()
        {
            if (HasSceneLighting)
                return;
            HasSceneLighting = true;
            HasReflection = true;
            ReflectionIntensity = RenderSettings.reflectionIntensity;
            AmbientMode = RenderSettings.ambientMode;
            AmbientSky = RenderSettings.ambientSkyColor;
            AmbientEquator = RenderSettings.ambientEquatorColor;
            AmbientGround = RenderSettings.ambientGroundColor;
            AmbientLight = RenderSettings.ambientLight;
            AmbientIntensity = RenderSettings.ambientIntensity;
            Skybox = RenderSettings.skybox;
            Fog = RenderSettings.fog;
            FogMode = RenderSettings.fogMode;
            FogStart = RenderSettings.fogStartDistance;
            FogEnd = RenderSettings.fogEndDistance;
            FogDensity = RenderSettings.fogDensity;
            FogColor = RenderSettings.fogColor;
        }

        public bool OwnsVolume()
        {
            if (!LinkedVolume || LinkedVolume.gameObject != gameObject || !LinkedProfile)
                return false;
            var instance = LinkedVolume.GetType().GetMethod("HasInstantiatedProfile", System.Type.EmptyTypes);
            if (instance != null && (bool)instance.Invoke(LinkedVolume, null))
                return false;
            var field = LinkedVolume.GetType().GetField("sharedProfile");
            return field != null && (Object)field.GetValue(LinkedVolume) == LinkedProfile;
        }

        [ContextMenu("Restore Scene Lighting")]
        public void RestoreSceneLighting()
        {
            if (gameObject.scene != UnityEngine.SceneManagement.SceneManager.GetActiveScene())
            {
                Debug.LogWarning("Activate the linked scene before restoring lighting.", this);
                return;
            }
            PreserveLocalLook = true;
            if (OwnsVolume())
                LinkedVolume.enabled = false;
            ProfileStatus = WorldStatus = "Local look preserved. Clear Preserve Local Look and resync to resume.";
            if (!HasSceneLighting)
                return;
            RenderSettings.ambientMode = AmbientMode;
            RenderSettings.ambientSkyColor = AmbientSky;
            RenderSettings.ambientEquatorColor = AmbientEquator;
            RenderSettings.ambientGroundColor = AmbientGround;
            RenderSettings.ambientLight = AmbientLight;
            RenderSettings.ambientIntensity = AmbientIntensity;
            RenderSettings.skybox = Skybox;
            RenderSettings.fog = Fog;
            RenderSettings.fogMode = FogMode;
            RenderSettings.fogStartDistance = FogStart;
            RenderSettings.fogEndDistance = FogEnd;
            RenderSettings.fogDensity = FogDensity;
            RenderSettings.fogColor = FogColor;
            if (HasReflection)
                RenderSettings.reflectionIntensity = ReflectionIntensity;
            HasReflection = false;
            HasSceneLighting = false;
        }
    }
}
