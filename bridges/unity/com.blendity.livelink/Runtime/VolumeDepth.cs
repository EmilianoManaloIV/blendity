// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using UnityEngine;

namespace Blendity.LiveLink
{
    internal sealed class VolumeDepth
    {
        readonly List<Bounds> boxes = new List<Bounds>();
        List<Rect> pieces = new List<Rect>(), next = new List<Rect>();

        // Match vg124/blend.cpp. Remove all covered regions before testing the nearest face.
        void Subtract(Rect r, Rect cover)
        {
            float l = Mathf.Max(r.xMin, cover.xMin), h = Mathf.Min(r.xMax, cover.xMax);
            float b = Mathf.Max(r.yMin, cover.yMin), t = Mathf.Min(r.yMax, cover.yMax);
            if (l >= h || b >= t) { next.Add(r); return; }
            if (r.xMin < l) next.Add(Rect.MinMaxRect(r.xMin, r.yMin, l, r.yMax));
            if (h < r.xMax) next.Add(Rect.MinMaxRect(h, r.yMin, r.xMax, r.yMax));
            if (r.yMin < b) next.Add(Rect.MinMaxRect(l, r.yMin, h, b));
            if (t < r.yMax) next.Add(Rect.MinMaxRect(l, t, h, r.yMax));
        }

        static Rect Project(Bounds box, int u, int v) =>
            Rect.MinMaxRect(box.min[u], box.min[v], box.max[u], box.max[v]);

        void Face(Vector3 p, Bounds box, int axis, bool upper, ref float best)
        {
            int u = (axis + 1) % 3, v = (axis + 2) % 3;
            float plane = upper ? box.max[axis] : box.min[axis];
            float normal = plane - p[axis];
            if (normal * normal >= best) return;
            pieces.Clear();
            pieces.Add(Project(box, u, v));
            foreach (var other in boxes)
            {
                if (upper ? !(other.min[axis] <= plane && plane < other.max[axis])
                          : !(other.min[axis] < plane && plane <= other.max[axis])) continue;
                next.Clear();
                var cover = Project(other, u, v);
                foreach (var piece in pieces) Subtract(piece, cover);
                (pieces, next) = (next, pieces);
                if (pieces.Count == 0) return;
            }
            foreach (var piece in pieces)
            {
                float x = p[u] - Mathf.Clamp(p[u], piece.xMin, piece.xMax);
                float y = p[v] - Mathf.Clamp(p[v], piece.yMin, piece.yMax);
                best = Mathf.Min(best, normal * normal + x * x + y * y);
            }
        }

        static float Minimum(Vector3 v) => Mathf.Min(v.x, Mathf.Min(v.y, v.z));
        static Vector3 Abs(Vector3 v) => new Vector3(Mathf.Abs(v.x), Mathf.Abs(v.y), Mathf.Abs(v.z));

        static float Primitive(Vector3 p, Collider c)
        {
            var tr = c.transform;
            var scale = Abs(tr.lossyScale);
            if (c is BoxCollider box)
                return Minimum(Vector3.Scale(box.size * .5f - Abs(tr.InverseTransformPoint(p) - box.center), scale));
            if (c is SphereCollider sphere)
                return sphere.radius * Mathf.Max(scale.x, Mathf.Max(scale.y, scale.z))
                    - Vector3.Distance(p, tr.TransformPoint(sphere.center));
            if (c is CapsuleCollider capsule)
            {
                int a = capsule.direction;
                float radius = capsule.radius * Mathf.Max(scale[(a + 1) % 3], scale[(a + 2) % 3]);
                float half = Mathf.Max(0, capsule.height * scale[a] * .5f - radius);
                var d = Quaternion.Inverse(tr.rotation) * (p - tr.TransformPoint(capsule.center));
                d[a] -= Mathf.Clamp(d[a], -half, half);
                return radius - d.magnitude;
            }
            // Unity exposes containment but no signed interior distance for convex meshes.
            return c is MeshCollider mesh && mesh.convex && mesh.sharedMesh && c.ClosestPoint(p) == p
                ? float.PositiveInfinity : -1;
        }

        // Negative means outside, otherwise normalized spatial weight.
        public float Measure(Vector3 p, Collider[] triggers, float distance)
        {
            boxes.Clear();
            float depth = -1;
            bool inside = false;
            foreach (var c in triggers)
            {
                if (!BlendityVolumeGroup.Live(c)) continue;
                var bounds = c.bounds;
                if (bounds.SqrDistance(p) > distance * distance) continue;
                if (c is BoxCollider && c.transform.rotation == Quaternion.identity)
                {
                    boxes.Add(bounds);
                    inside |= bounds.Contains(p);
                }
                else if (bounds.Contains(p)) depth = Mathf.Max(depth, Primitive(p, c));
                if (depth >= distance || (distance <= 0 && inside)) return 1;
            }
            if (inside)
            {
                float best = distance * distance;
                foreach (var box in boxes)
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        Face(p, box, axis, true, ref best);
                        Face(p, box, axis, false, ref best);
                    }
                depth = Mathf.Max(depth, Mathf.Sqrt(best));
            }
            return depth < 0 ? -1 : Mathf.Clamp01(depth / distance);
        }
    }
}
