"""Execute in the applied Blender scene. Only temporary evaluated meshes are touched."""
import json
import os

import bpy


def scalar(mat, key):
    if not mat or not mat.node_tree:
        return None
    outputs = [n for n in mat.node_tree.nodes if n.type == "OUTPUT_MATERIAL" and n.is_active_output]
    if not outputs or not outputs[0].inputs["Surface"].links:
        return None
    node = outputs[0].inputs["Surface"].links[0].from_node
    if node.type != "BSDF_PRINCIPLED":
        return None
    socket = node.inputs[key]
    if not socket.is_linked:
        return socket.default_value
    link = socket.links[0]
    component = 3 if link.from_socket.name == "Alpha" else None
    if link.from_node.type == "SEPARATE_COLOR" and link.from_node.inputs[0].links:
        if link.from_node.mode != "RGB":
            return None
        component = list(link.from_node.outputs).index(link.from_socket)
        link = link.from_node.inputs[0].links[0]
        if link.from_socket.name != "Color":
            return None
    image = getattr(link.from_node, "image", None)
    if (image and link.from_node.type == "TEX_IMAGE" and component is not None
            and image.colorspace_settings.name == "Non-Color"):
        return image.pixels[component]
    return None


def capture(obj, graph):
    evaluated = obj.evaluated_get(graph)
    mesh = evaluated.to_mesh()
    try:
        mats = [s.material for s in obj.material_slots]
        data = dict(mesh=str(obj.data.as_pointer()), path=obj.name_full,
                    materials=[m.name if m else "" for m in mats],
                    world=[v for row in list(evaluated.matrix_world)[:3] for v in row],
                    slots=[], p=[], n=[], t=[], uv0=[], uv2=[])
        if obj.name == "b" and len(mats) >= 2:
            roughness = scalar(mats[1], "Roughness")
            if roughness is not None:
                data["localRoughness"] = roughness
            data["paint"] = {}
            for key, socket in (("roughness", "Roughness"), ("metallic", "Metallic"), ("opacity", "Alpha")):
                value = scalar(mats[0], socket)
                if value is not None:
                    data["paint"][key] = value
        uv = mesh.uv_layers.get("UVMap")
        chart = mesh.uv_layers.get("Blendity UV2")
        mesh.calc_loop_triangles()
        if uv:
            mesh.calc_tangents(uvmap=uv.name)
        for tri in mesh.loop_triangles:
            data["slots"].append(tri.material_index)
            for index in tri.loops:
                loop = mesh.loops[index]
                data["p"].extend(mesh.vertices[loop.vertex_index].co)
                data["n"].extend(mesh.corner_normals[index].vector)
                if uv:
                    data["uv0"].extend(uv.data[index].uv)
                    data["t"].extend([*loop.tangent, loop.bitangent_sign])
                if chart:
                    data["uv2"].extend(chart.data[index].uv)
        if obj.name == "skin":
            data["p"] = [x for v in mesh.vertices for x in v.co]
            rig = obj.find_armature()
            names = ("joint_0", "joint_1") if rig and rig.get("blendity_skin") else ("root", "tip")
            if all(name in obj.vertex_groups for name in names):
                ids = [obj.vertex_groups[name].index for name in names]
                data["weights"] = [sum(g.weight for g in v.groups if g.group == i)
                                   for v in obj.data.vertices for i in ids]
            if rig and names[1] in rig.pose.bones:
                bone = rig.evaluated_get(graph).pose.bones[names[1]]
                data["tip"] = list((bone.matrix @ bone.bone.matrix_local.inverted()).translation)
        if obj.name == "lod" and mesh.name.split(".")[0] in ("LOD0", "LOD1"):
            data["level"] = int(mesh.name[3])
        return data
    finally:
        evaluated.to_mesh_clear()


def run(path):
    graph = bpy.context.evaluated_depsgraph_get()
    objects = bpy.context.scene.objects
    result = {"engine": "Blender"}
    for name in ("a", "b", "modifier", "lod", "skin"):
        if name in objects:
            result[name] = capture(objects[name], graph)
    with open(path, "x", encoding="utf-8") as file:
        json.dump(result, file, allow_nan=False)


if __name__ == "__main__":
    run(os.environ["LL1138_OUT"])
