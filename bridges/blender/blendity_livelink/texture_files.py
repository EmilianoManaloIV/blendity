# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage Live Link images before binding a material or drawing a preview."""
import hashlib
import json
from os.path import normcase, normpath
from pathlib import Path
from stat import S_ISREG
from tempfile import TemporaryDirectory


_PROVENANCE = "blendity_image_source_126"


def _image_state(image, abspath):
    packed = image.packed_file
    contents = hashlib.sha256(packed.data).hexdigest() if packed else None
    return json.dumps([image.name_full, normcase(normpath(abspath(image.filepath))),
                       image.colorspace_settings.name, image.alpha_mode, image.source, contents])


def _is_clean_generated(image, abspath):
    marker = image.get(_PROVENANCE)
    return bool(marker and not image.library and not image.override_library and not image.use_fake_user
                and not image.is_dirty and not image.get("blendity_override")
                and marker == _image_state(image, abspath))


def _loaded(images, path, non_color, size=None, pack=False, name=None, key=None, mode="automatic"):
    image = images.load(str(path), check_existing=False)
    try:
        # Reading size forces Blender to decode the file before publishing its ID.
        decoded = tuple(image.size)
        if not all(decoded) or (size is not None and decoded != size):
            raise ValueError("Texture dimensions do not match the source")
        linear = pack and path.suffix == ".exr"
        if linear and not image.is_float:
            raise ValueError("Expected a floating-point EXR texture")
        if mode != "export_only" and non_color:
            image.colorspace_settings.name = "Non-Color"
        elif mode != "export_only" and pack and not linear:
            image.colorspace_settings.name = "sRGB"
        if name is not None:
            image.name = name
        if pack:
            image.pack()
            if image.packed_file is None:
                raise ValueError("Texture could not be packed")
            image["blendity_texture"] = key
            image["blendity_color_space"] = image.colorspace_settings.name
            image["blendity_data_map"] = non_color
        image[_PROVENANCE] = _image_state(image, str)
    except Exception:
        images.remove(image)
        raise
    return image


def packed_png(images, tempdir, msg, attachment, key, mode="automatic"):
    if not attachment.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Incoming texture is not a PNG")
    w, h = msg.get("width"), msg.get("height")
    size = None
    if w is not None or h is not None:
        if any(type(n) is not int or n <= 0 for n in (w, h)):
            raise ValueError("Invalid texture dimensions")
        size = (w, h)
    with TemporaryDirectory(prefix="blendity-texture-", dir=tempdir or None) as folder:
        path = Path(folder) / "texture.png"
        path.write_bytes(attachment)
        return _loaded(images, path, msg.get("non_color", False), size=size, pack=True,
                       name="Blendity %s" % msg.get("name", key), key=key, mode=mode)


def import_mode(msg):
    if "import_mode" in msg and "importMode" in msg:
        raise ValueError("Ambiguous image import mode")
    mode = msg.get("import_mode", msg.get("importMode", "automatic"))
    if mode not in ("automatic", "enforce", "export_only"):
        raise ValueError("Invalid paired image import mode")
    return mode


def packed_texture(images, tempdir, msg, attachment, key):
    mode = import_mode(msg)
    fmt = msg.get("format", "png")
    if fmt == "png":
        return packed_png(images, tempdir, msg, attachment, key, mode)
    if not isinstance(fmt, str) or type(msg.get("non_color")) is not bool:
        raise ValueError("Invalid paired texture role")
    signature = {"jpeg": b"\xff\xd8\xff", "exr": b"\x76\x2f\x31\x01"}.get(fmt)
    size = msg.get("width"), msg.get("height")
    if not signature or not attachment.startswith(signature):
        raise ValueError("Unexpected paired texture encoding")
    if any(type(n) is not int or not 0 < n <= 2048 for n in size):
        raise ValueError("Unsupported paired texture size")
    with TemporaryDirectory(prefix="blendity-texture-", dir=tempdir or None) as folder:
        path = Path(folder) / ("texture." + fmt)
        path.write_bytes(attachment)
        try:
            return _loaded(images, path, msg["non_color"], size=size, pack=True,
                           name="Blendity %s" % msg.get("name", key), key=key, mode=mode)
        except RuntimeError as error:
            raise ValueError("Could not decode paired texture") from error


def preserve_import(old, incoming, mode):
    # The old ID remains untouched. Preserve a manual color-space choice across
    # repeated automatic updates without treating that choice as our last write.
    if old is None or mode == "enforce" or not isinstance(old.get(_PROVENANCE), str):
        return
    if old.get("blendity_texture") != incoming.get("blendity_texture"):
        return
    space = old.colorspace_settings.name
    previous = old.get("blendity_last_space")
    if previous is None and not old.get("blendity_manual_space"):
        previous = old.get("blendity_color_space")
    if previous is None and not old.get("blendity_manual_space"):
        # The 1.2.6 provenance record already stored the original color space.
        try:
            previous = json.loads(old.get(_PROVENANCE))[2]
        except (ValueError, TypeError, IndexError, KeyError):
            previous = None
    if mode == "export_only" or space != previous:
        if previous:
            incoming["blendity_last_space"] = previous
        incoming.colorspace_settings.name = space
        incoming["blendity_manual_space"] = True
        incoming["blendity_color_space"] = incoming.colorspace_settings.name
        incoming[_PROVENANCE] = _image_state(incoming, str)


def available(image, images, color_space, paired_role=None):
    try:
        if image is not None and paired_role is not None and image.get("blendity_data_map") == paired_role:
            color_space = image.get("blendity_color_space") or color_space
        return (image is not None and images.get(image.name) == image
                and image.colorspace_settings.name == color_space)
    except ReferenceError:
        return False


def resolve_external(images, cache, retired, path, non_color):
    try:
        if not path:
            return None
        stat = Path(path).stat()
        if not S_ISREG(stat.st_mode):
            return None
        normalized = normcase(normpath(path))
        key = (normalized, non_color)
        stamp = (stat.st_mtime_ns, stat.st_size, stat.st_ino)
        cached_stamp, color_space, image = cache.get(key, (None, None, None))
        if (stamp == cached_stamp and available(image, images, color_space)
                and normcase(normpath(image.filepath)) == normalized and not image.packed_file):
            return image
        fresh = _loaded(images, path, non_color)
        cache[key] = stamp, fresh.colorspace_settings.name, fresh
        if image is not None:
            retired.append(image)
        return fresh
    except (OSError, RuntimeError, ValueError):
        return None


def retire_unused(images, cache, packed, retired, candidates=(), abspath=str):
    """Retire only unreferenced, unedited images from this bridge's loads or old graph."""
    active = []
    pending = set(retired)
    for image in pending.union(candidates):
        try:
            if image.users:
                if image in pending:
                    active.append(image)
                continue
            # The sender may not replay this texture until its bytes change.
            if packed.get(image.get("blendity_texture")) == image or not _is_clean_generated(image, abspath):
                continue
            path = normcase(normpath(abspath(image.filepath)))
            for key in ((path, False), (path, True)):
                entry = cache.get(key)
                if entry is not None and entry[2] == image:
                    del cache[key]
            images.remove(image)
        except ReferenceError:
            pass  # Undo or manual removal already invalidated this image.
    retired[:] = active
