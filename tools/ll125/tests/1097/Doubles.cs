// SPDX-License-Identifier: GPL-2.0-or-later
// CPU doubles only. No Unity object lifecycle, asset database, or prefab simulation.
using System;
using System.Collections.Generic;
using System.Text.Json;
using UnityEngine;
using UnityEditor;

namespace UnityEngine
{
    public class Object
    {
        public bool Persistent;
        public static implicit operator bool(Object value) => value != null;
    }

    public class Component : Object
    {
        public GameObject gameObject;
        public Transform transform => gameObject.transform;
        public T GetComponent<T>() where T : Component => gameObject.GetComponent<T>();
    }

    public sealed class GameObject : Object
    {
        readonly Dictionary<Type, Component> parts = new Dictionary<Type, Component>();
        public readonly Transform transform;
        public GameObject() { transform = AddComponent<Transform>(); }

        public T AddComponent<T>() where T : Component, new()
        {
            var instance = new T { gameObject = this };
            parts.Add(typeof(T), instance);
            return instance;
        }

        public T GetComponent<T>() where T : Component =>
            parts.TryGetValue(typeof(T), out var c) ? (T)c : null;
    }

    public struct Vector3
    {
        public float x, y, z;
        public Vector3(float x, float y, float z) { this.x=x; this.y=y; this.z=z; }
    }

    public struct Quaternion { public float x,y,z,w; }
    public struct Color { public float r,g,b,a; }
    public class Transform : Component
    {
        public Transform parent;
        public Vector3 localPosition, localScale = new Vector3(1,1,1);
        public Quaternion localRotation = new Quaternion { w=1 };
        public bool IsChildOf(Transform ancestor) => this == ancestor || (parent && parent.IsChildOf(ancestor));
    }

    public class Light : Component { public float intensity=1, range=10; }
    public class Camera : Component
    {
        public bool orthographic;
        public float fieldOfView=60, nearClipPlane=0.1f, farClipPlane=100;
    }

    public class Renderer : Component { public Material sharedMaterial = new Material(); }
    public class Material : Object
    {
        public Color value = new Color { a=1 };
        public bool HasProperty(string key) => key == "_Color";
        public Color GetColor(string key) => value;
    }

    public class BoxCollider : Component
    {
        public Vector3 center, size = new Vector3(1,1,1);
        public bool isTrigger;
    }

    public class MeshFilter : Component { public Mesh sharedMesh = new Mesh(); }
    public enum MeshTopology { Triangles, Lines }
    public class Mesh : Object
    {
        public bool isReadable=true;
        public int vertexCount => vertices.Length;
        public int subMeshCount=1;
        public int[] triangles = {0,1,2};
        public Vector3[] vertices = {new Vector3(),new Vector3(1,0,0),new Vector3(0,1,0)};
        public MeshTopology GetTopology(int submesh) => MeshTopology.Triangles;
        public uint GetIndexCount(int submesh) => (uint)triangles.Length;
    }

    public static class JsonUtility
    {
        static readonly JsonSerializerOptions fields = new JsonSerializerOptions { IncludeFields=true };
        public static string ToJson(object value) => JsonSerializer.Serialize(value, fields);
        public static T FromJson<T>(string json) => JsonSerializer.Deserialize<T>(json, fields);
    }

    public static class Debug { public static void Log(object value) => Console.WriteLine(value); }
    public static class GUILayout
    {
        public static string Click;
        public static bool Button(string label) => Click == label;
        public static bool Toggle(bool state, string label) => state;
    }
}

namespace UnityEditor
{
    public static class SessionState
    {
        static readonly Dictionary<string,string> data = new Dictionary<string,string>();
        public static string GetString(string key, string fallback) => data.GetValueOrDefault(key, fallback);
        public static void SetString(string key, string value) => data[key]=value;
        public static void EraseString(string key) => data.Remove(key);
    }
    public static class Selection { public static GameObject[] gameObjects; }
    public static class EditorGUILayout { public static void LabelField(string label) {} }
    public static class EditorApplication
    {
        public static double timeSinceStartup;
        public static bool isPlayingOrWillChangePlaymode;
    }
    public class MenuItem : Attribute { public MenuItem(string label) {} }
    public static class EditorUtility { public static bool IsPersistent(UnityEngine.Object obj) => obj.Persistent; }
}

namespace Blendity.LiveLink
{
    public sealed class BlendityLink : Component { public long Id; }
    public static class LiveLinkClient
    {
        public static readonly List<string> Sent = new List<string>();
        public static bool SendExtension(LiveLinkApplier owner, string line)
        {
            if (!owner.Bound || System.Text.Encoding.UTF8.GetByteCount(line)>4095)
                throw new Exception("Invalid transport");
            Sent.Add(line);
            return true;
        }
    }
    public sealed partial class LiveLinkApplier
    {
        public bool Bound=true, Playing;
        public string Scene="house", Peer="unity1", Session="s1";
        readonly Transform root = new GameObject().transform;
        public readonly Dictionary<long, GameObject> Objects = new Dictionary<long, GameObject>();
        partial void Offer1097(Dictionary<string,int> features);
        partial void Receive1097(LiveLinkMessage m, ref bool handled);
        partial void Inspect1097();
        partial void Close1097();

        public GameObject Link(long id)
        {
            var go = new GameObject();
            go.AddComponent<BlendityLink>().Id=id;
            go.transform.parent=root;
            Objects.Add(id,go);
            return go;
        }

        public void Input(string line)
        {
            bool handled=false;
            Receive1097(new LiveLinkMessage { Json=(Dictionary<string,object>)MiniJson.Parse(line) }, ref handled);
        }

        public void Press(string label="Send selected edits")
        {
            GUILayout.Click=label;
            Inspect1097();
            GUILayout.Click=null;
        }
    }
}
