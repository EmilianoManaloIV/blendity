// SPDX-License-Identifier: GPL-2.0-or-later
// CPU doubles for the Unity services and existing VG1 group. No scene or physics simulation.
using System;
using System.Reflection;
using UnityEngine;
using UnityEngine.SceneManagement;
using Binding = Blendity.LiveLink.VolumeAdapters.Binding;

namespace UnityEngine
{
    public class SerializeField : Attribute {}
    public class HideInInspector : Attribute {}
    public class RequireComponent : Attribute { public RequireComponent(Type t) {} }
    public class DisallowMultipleComponent : Attribute {}
    public class RangeAttribute : Attribute { public RangeAttribute(float min, float max) {} }
    public class Tooltip : Attribute { public Tooltip(string text) {} }
    public struct Vector3 { public float depth; }
    public class Transform { public Vector3 position; }
    public class Object { public static implicit operator bool(Object o) => o != null; }
    public class GameObject : Object
    {
        public int layer;
        public bool activeInHierarchy = true;
        public Transform transform = new Transform();
    }
    public class Component : Object
    {
        public GameObject gameObject = new GameObject();
        public Transform transform => gameObject.transform;
        public Component sibling;
        public T GetComponent<T>() where T : Component => sibling as T;
    }
    public class Behaviour : Component { public bool isActiveAndEnabled = true; }
    public class MonoBehaviour : Behaviour {}
    public class AudioSource : Behaviour { public float volume; }
    public class Camera : Behaviour {}
    public class AudioListener : Behaviour {}
    public class Collider : Behaviour {}
    namespace Rendering { public class Volume : Behaviour { public float weight; } }
    public static class Time { public const float deltaTime = .25f; }
    public static class Mathf
    {
        public static float Clamp01(float x) => Math.Clamp(x, 0f, 1f);
        public static float Lerp(float a, float b, float t) => a + (b-a)*Clamp01(t);
        public static float MoveTowards(float a, float b, float step) => a + Math.Clamp(b-a, -step, step);
    }
    public class AsyncOperation
    {
        public event Action<AsyncOperation> completed;
        public void Finish() => completed(this);
    }
    namespace SceneManagement
    {
        public enum LoadSceneMode { Additive }
        public struct Scene
        {
            public bool isLoaded;
            public int buildIndex;
            public bool IsValid() => isLoaded;
        }
        public static class SceneManager
        {
            public static Scene current;
            public static int sceneCountInBuildSettings => 2;
            public static int sceneCount => current.isLoaded ? 1 : 0;
            public static Scene GetSceneAt(int i) => current;
            public static Scene GetSceneByBuildIndex(int i) => current.buildIndex == i ? current : default;
            public static AsyncOperation load, unload;
            public static AsyncOperation LoadSceneAsync(int i, LoadSceneMode mode) => load = new AsyncOperation();
            public static AsyncOperation UnloadSceneAsync(Scene s) => unload = new AsyncOperation();
        }
    }
}

namespace Blendity.LiveLink
{
    public enum BlendityVolumeStatus { Missing, Invalid, Unsupported, Disabled, Unbound, Ready }
    public class BlendityVolumeEffect
    {
        public string id, purpose, key, fieldsJson;
        public int version;
        public bool valid = true;
    }
    public class BlendityVolumeGroup : MonoBehaviour
    {
        public string GroupId;
        public bool Active = true;
        public Collider[] Triggers = { new Collider() };
        public AudioListener listener = new AudioListener();
        public Camera view = new Camera();
        public GameObject occupant;
        public bool IsOccupied(GameObject actor) => occupant == actor;
        public static bool Live(Collider c) => c && c.isActiveAndEnabled;
    }
    public class VolumeDepth
    {
        public float Measure(Vector3 p, Collider[] triggers, float distance) =>
            BlendityVolumeGroup.Live(triggers[0]) ? p.depth : -1;
    }

    public static class Fixture
    {
        const BindingFlags Internal = BindingFlags.NonPublic | BindingFlags.Instance;
        static void Call(VolumeAdapters room, string method = "LateUpdate") =>
            typeof(VolumeAdapters).GetMethod(method, Internal).Invoke(room, null);
        static void Check(bool ok, string message)
        {
            if (!ok) throw new Exception(message);
        }
        static void Equal(float actual, float expected, string message) =>
            Check(Math.Abs(actual - expected) < 1e-5f, $"{message}: expected {expected}, got {actual}");
        static BlendityVolumeGroup Owner(VolumeAdapters r) => (BlendityVolumeGroup)r.sibling;
        static BlendityVolumeEffect Profile(string purpose = "audio") => new BlendityVolumeEffect {
            id="42", purpose=purpose, key="local", version=1, fieldsJson="{\"gain\":1}"
        };
        static VolumeAdapters Room(string group, AudioSource source, float value, string purpose="audio")
        {
            var owner = new BlendityVolumeGroup { GroupId=group };
            owner.listener.transform.position.depth = owner.view.transform.position.depth = 1;
            var r = new VolumeAdapters { sibling=owner };
            Call(r, "OnEnable");
            var b = new Binding { enabled=true, group=group, id="42", purpose=purpose,
                key="local", fieldsJson="{\"gain\":1}", audioSource=source, value=value };
            r.bindings = new[] { b };
            Install(r, Profile(purpose));
            return r;
        }
        static void Install(VolumeAdapters r, BlendityVolumeEffect p, int rank=1, float seconds=0) =>
            r.Install(Owner(r).GroupId, rank, 1, 0, seconds, 1, true, true, true, new[] { p });

        static void OnlyExactLocalApprovalCanChangeAudio()
        {
            var source = new AudioSource { volume=.2f };
            var room = Room("2", source, .9f);
            var b = room.bindings[0];
            void Inert(string why)
            {
                Check(room.Status(b) != BlendityVolumeStatus.Ready, why);
                Call(room);
                Equal(source.volume, .2f, why);
            }
            b.enabled=false; Inert("disabled"); b.enabled=true;
            b.group="3"; Inert("different room"); b.group="2";
            b.id="43"; Inert("different effect"); b.id="42";
            b.key="Local"; Inert("case change"); b.key="local";
            b.purpose="water"; Inert("different purpose"); b.purpose="audio";
            b.fieldsJson="{\"gain\":\"1\"}"; Inert("different type"); b.fieldsJson=Profile().fieldsJson;
            b.audioSource=null; Inert("missing source"); b.audioSource=source;
            b.value=float.NaN; Inert("NaN"); b.value=.9f;
            room.bindings=new[]{b,b}; Inert("duplicate approvals"); room.bindings=new[]{b};
            var p=Profile();
            p.key=b.key=""; Install(room,p); Inert("blank audio key"); p.key=b.key="local";
            p.version=2; Install(room,p); Inert("future version");
            p.version=1; p.valid=false; Install(room,p); Inert("invalid profile");
            b.purpose="custom"; Install(room,Profile("custom")); Inert("unknown purpose");
            room.bindings=Array.Empty<Binding>(); Call(room);
            Equal(source.volume,.2f,"unconfigured");
        }

        static void OverlappingRoomsRestoreLatestLocalEdit()
        {
            var source = new AudioSource { volume=.2f };
            var small=Room("2",source,.6f);
            var large=Room("10",source,.9f);
            Call(small); Call(large);
            Equal(source.volume,.6f,"numeric tie break");
            Install(large,Profile(),2);
            Call(large); Call(small);
            Equal(source.volume,.9f,"higher priority");
            source.volume=.4f;
            Owner(large).Triggers[0].isActiveAndEnabled=false;
            Call(large);
            Equal(source.volume,.6f,"disabled sensor exposes remaining room");
            Owner(small).listener.transform.position.depth=-1;
            Call(small);
            Equal(source.volume,.4f,"exit restores edited volume");
        }

        static void ReconnectAndTwoOfflineReopens()
        {
            var target=new UnityEngine.Rendering.Volume { weight=.25f };
            var room=Room("2",null,.75f,"post_processing");
            room.bindings[0].volume=target;
            Equal(target.weight,.25f,"install is quiet");
            Call(room);
            Equal(target.weight,.75f,"configured render weight");
            Install(room,Profile("post_processing"));
            Equal(target.weight,.25f,"reconnect releases previous contribution");
            for(int i=0;i<2;i++)
            {
                Call(room,"OnDisable");
                // Copy Unity-serialized fields only. This checks cold lifecycle, not Unity serialization.
                var next=new VolumeAdapters { sibling=room.sibling, bindings=room.bindings };
                foreach(var field in typeof(VolumeAdapters).GetFields(Internal))
                    if(field.IsDefined(typeof(SerializeField))) field.SetValue(next,field.GetValue(room));
                room=next;
                Call(room,"OnEnable");
                Equal(target.weight,.25f,"reopen is quiet");
                Call(room);
                Equal(target.weight,.75f,"offline mapping still works");
            }
            Call(room,"OnDisable");
            Equal(target.weight,.25f,"disable restores render weight");
        }
        static void OnlyLocalSubjectsReceiveRequests()
        {
            foreach(var purpose in new[]{"damage","navigation","streaming","water","environment"})
            {
                var room=Room("3",null,1,purpose);
                var actor=new GameObject();
                var b=room.bindings[0];
                b.actor=actor;
                var rooms=new[]{ room };
                bool view=purpose=="water" || purpose=="environment";
                var subject=view ? Owner(room).view.gameObject : actor;
                Check(VolumeAdapters.Winner(rooms,purpose,new GameObject(),out _)==null,"foreign subject");
                if(!view) Check(VolumeAdapters.Winner(rooms,purpose,actor,out _)==null,"outside actor");
                Owner(room).occupant=actor;
                Check(VolumeAdapters.Winner(rooms,purpose,subject,out var amount)==b,purpose);
                Equal(amount,1,purpose);
                subject.layer=2;
                Check(VolumeAdapters.Winner(rooms,purpose,subject,out _)==null,"excluded layer");
            }
        }

        static void LeavingDuringLoadReleasesOnlyOwnedScene()
        {
            var lease=new VolumeAdapters.AdditiveScene(1);
            Check(lease.Request(true),"load");
            Check(!new VolumeAdapters.AdditiveScene(1).Request(true),"duplicate load");
            lease.Request(false);
            SceneManager.current=new Scene{buildIndex=1,isLoaded=true};
            SceneManager.load.Finish();
            Check(SceneManager.unload!=null,"late completion should unload");
            SceneManager.current=default;
            SceneManager.unload.Finish();
            Check(!lease.Loaded,"released");
            SceneManager.current=new Scene{buildIndex=1,isLoaded=true};
            Check(!lease.Request(true),"cannot take over existing scene");
        }

        public static void Run()
        {
            var interval = new System.Collections.Generic.Dictionary<string,object> {
                ["type"]="bool", ["value"]=true };
            var fields = new System.Collections.Generic.Dictionary<string,object> { ["interval"]=interval };
            Check(!VolumeAdapters.ValidFields("damage",fields),"boolean interval");
            interval["type"]="number"; interval["value"]=-1d;
            Check(!VolumeAdapters.ValidFields("damage",fields),"negative interval");
            interval["value"]=0.001d;
            Check(VolumeAdapters.ValidFields("damage",fields),"minimum interval");
            Check(!VolumeAdapters.ValidFields("audio",fields),"wrong schema");
            OnlyExactLocalApprovalCanChangeAudio();
            OverlappingRoomsRestoreLatestLocalEdit();
            ReconnectAndTwoOfflineReopens();
            OnlyLocalSubjectsReceiveRequests();
            LeavingDuringLoadReleasesOnlyOwnedScene();
            Console.WriteLine("PASS 1098 CPU adapter checks");
        }
    }
}
