// SPDX-License-Identifier: GPL-2.0-or-later
// Copy into Assets/Editor in a disposable Unity project and call Room127Prefab.Create().
using System;
using System.IO;
using UnityEditor;
using UnityEngine;

public static class Room127Prefab
{
    const string Folder = "Assets/Room127";
    const string Child = Folder + "/Bell.prefab";
    const string Parent = Folder + "/Entry.prefab";

    static GameObject Save(GameObject source, string path)
    {
        var asset = PrefabUtility.SaveAsPrefabAsset(source, path);
        if (!asset) throw new InvalidOperationException("Could not create " + path);
        return asset;
    }

    [MenuItem("Tools/Room 127/Create nested entry")]
    static void CreateFromMenu() => Create();

    public static GameObject Create()
    {
        var directory = Path.Combine(Application.dataPath, "Room127");
        if (Directory.Exists(directory) || File.Exists(directory) || File.Exists(directory + ".meta"))
            throw new IOException("Room 127 needs a fresh scratch project");
        if (string.IsNullOrEmpty(AssetDatabase.CreateFolder("Assets", "Room127")))
            throw new IOException("Cannot reserve " + Folder);

        var entry = new GameObject("Entry");
        var bell = GameObject.CreatePrimitive(PrimitiveType.Cube);
        try
        {
            bell.name = "Bell";
            bell.transform.localScale = new Vector3(0.24f, 0.18f, 0.1f);
            var child = Save(bell, Child);
            PrefabUtility.InstantiatePrefab(child, entry.transform);
            var asset = Save(entry, Parent);
            var instance = (GameObject)PrefabUtility.InstantiatePrefab(asset);
            var nested = instance.transform.Find("Bell");
            if (!nested || PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(nested.gameObject) != Child)
            {
                UnityEngine.Object.DestroyImmediate(instance);
                throw new InvalidOperationException("Lost nested Bell binding");
            }
            instance.transform.position = new Vector3(0, 2.6f, -3.25f);
            return instance;
        }
        finally
        {
            UnityEngine.Object.DestroyImmediate(bell);
            UnityEngine.Object.DestroyImmediate(entry);
        }
    }
}
