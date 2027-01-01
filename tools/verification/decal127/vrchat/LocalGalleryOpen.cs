// SPDX-License-Identifier: GPL-2.0-or-later
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine.SceneManagement;

static class LocalGalleryOpen {
    [InitializeOnLoadMethod]
    static void OfferGallery() {
        if (UnityEngine.Application.isBatchMode || !File.Exists("open-gallery.once")) return;
        EditorApplication.delayCall += () => {
            var current = SceneManager.GetActiveScene();
            if (current.isDirty || current.path != "" || !File.Exists(".blendity-smoke-project")) return;
            File.Delete("open-gallery.once");
            EditorSceneManager.OpenScene("Assets/DecalGallery.unity");
            EditorApplication.ExecuteMenuItem("VRChat SDK/Show Control Panel");
        };
    }
}
