# SPDX-License-Identifier: GPL-2.0-or-later
extends RefCounted

const IMAGE_EXTENSIONS := ["bmp", "dds", "exr", "hdr", "jpeg", "jpg", "png", "tga", "webp"]
const DEVICE_NAMES := [
	"aux", "con", "nul", "prn", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
	"lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
]


# Accept only explicitly project-local names with existing, unlinked parents.
# The final name may be absent for a new native bake destination.
static func safe_file(path: Variant, extensions: Array) -> bool:
	if not path is String or not path.begins_with("res://") or path.length() > 1024:
		return false
	if path.simplify_path() != path or not path.get_extension().to_lower() in extensions:
		return false
	var parts: PackedStringArray = path.substr(6).split("/")
	var directory := DirAccess.open("res://")
	if directory == null or parts[0].to_lower() == ".godot":
		return false
	for i in parts.size():
		var part := parts[i]
		if part.is_empty() or part.length() > 255 or part.strip_edges() != part or part.ends_with("."):
			return false
		if part.get_slice(".", 0).to_lower() in DEVICE_NAMES:
			return false
		for j in part.length():
			if part.unicode_at(j) < 32 or part[j] in "\\:<>\"|?*":
				return false
		if directory.is_link(part):
			return false
		if i < parts.size() - 1 and directory.change_dir(part) != OK:
			return false
	return not directory.dir_exists(parts[-1])


static func load_image(path: Variant) -> Image:
	if not safe_file(path, IMAGE_EXTENSIONS) or not FileAccess.file_exists(path):
		return null
	return Image.load_from_file(path)
