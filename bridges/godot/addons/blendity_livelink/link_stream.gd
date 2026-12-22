# SPDX-License-Identifier: GPL-2.0-or-later
# Live Link's framing (docs/LIVELINK.md): a line of JSON, and when it ends in "bin": N, N bytes after its newline.
extends RefCounted

var _buf := PackedByteArray()
var _pos := 0


func feed(data: PackedByteArray) -> void:
	if _pos > 0 and _pos >= _buf.size() / 2:  # (what was read goes, now and then: no copy per message)
		_buf = _buf.slice(_pos)
		_pos = 0
	_buf.append_array(data)


func pending_bytes() -> int:
	return _buf.size() - _pos


## The next whole message as [Dictionary, PackedByteArray], or null until more bytes come.
func next_message():
	var nl := _buf.find(10, _pos)
	if nl < 0:
		return null
	var line := _buf.slice(_pos, nl).get_string_from_utf8()
	var j = JSON.parse_string(line)
	if typeof(j) != TYPE_DICTIONARY:
		_pos = nl + 1  # (a line that isn't an object: skipped, as unknown messages are)
		return [{}, PackedByteArray()]
	if j.get("t") == "colliderSet" and (nl - _pos > 1048576 or not _unique_keys(line, j)):
		# No trustworthy owner. Invalidate the stream without authorizing a deletion.
		j = {"t":"colliderSet"}
	var n := int(j.get("bin", 0))
	if _buf.size() < nl + 1 + n:
		return null
	var att := _buf.slice(nl + 1, nl + 1 + n) if n > 0 else PackedByteArray()
	_pos = nl + 1 + n
	return [j, att]


# JSON.parse_string collapses duplicate keys. AC2 only allows objects at
# the top level and in parts. Count key separators outside quoted strings.
static func _unique_keys(line: String, j: Dictionary) -> bool:
	var expected := j.size()
	if j.get("parts") is Array:
		for part in j.parts:
			if part is Dictionary:
				expected += part.size()
	var quoted := false
	var escaped := false
	for c in line:
		if escaped:
			escaped = false
		elif quoted and c == "\\":
			escaped = true
		elif c == '"':
			quoted = not quoted
		elif not quoted and c == ":":
			expected -= 1
	return expected == 0
