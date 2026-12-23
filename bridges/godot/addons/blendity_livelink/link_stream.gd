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
	if j.get("t") == "colliderSet" and (nl - _pos > 1048576 or not _valid_envelope(line, j)):
		# No trustworthy owner. Invalidate the stream without authorizing a deletion.
		j = {"t":"colliderSet"}
	if j.get("t") == "vg1":
		if nl - _pos > 1048576 or j.has("bin") or not _valid_envelope(line, j, true):
			# No trustworthy group. Drop partial sets without touching committed ones.
			j = {"t":"vg1"}
		# JSON keys are strings. This local key cannot come from the wire.
		j[0] = nl - _pos
	var n := int(j.get("bin", 0))
	if _buf.size() < nl + 1 + n:
		return null
	var att := _buf.slice(nl + 1, nl + 1 + n) if n > 0 else PackedByteArray()
	_pos = nl + 1 + n
	return [j, att]


# JSON.parse_string collapses duplicate keys. AC2 only allows objects at
# the top level and in parts. Count key separators outside quoted strings.
static func _key_count(value, level := 0) -> int:
	if level > 10:
		return -1048576
	var total := 0
	if value is Dictionary:
		total = value.size()
		for k in value:
			total += _key_count(value[k], level + 1)
	elif value is Array:
		for item in value:
			total += _key_count(item, level + 1)
	return total


static func _valid_envelope(line: String, j: Dictionary, vg := false) -> bool:
	var expected := _key_count(j) if vg else j.size()
	if j.get("parts") is Array:
		for part in j.parts:
			if part is Dictionary:
				expected += part.size()
	var depth := 0
	var start := 0
	var end := 0
	var owner_seen := false
	var quoted := false
	var escaped := false
	for i in line.length():
		var c := line[i]
		if escaped:
			escaped = false
		elif quoted and c == "\\":
			escaped = true
		elif c == '"':
			quoted = not quoted
			if quoted:
				start = i
			else:
				end = i + 1
		elif not quoted:
			if c == "{" or c == "[":
				depth += 1
			elif c == "}" or c == "]":
				depth -= 1
			elif c == ":":
				expected -= 1
				if not vg and depth == 1 and JSON.parse_string(line.substr(start, end - start)) == "id":
					if owner_seen or not _owner_token(line, i + 1, j.get("id")):
						return false
					owner_seen = true
	return (vg or owner_seen) and expected == 0


# JSON numbers become floats. A fractional token can round to a real owner,
# so compare its original spelling with the exact positive integer.
static func _owner_token(line: String, pos: int, id) -> bool:
	if not (id is int or id is float) or not (id >= 1 and id <= 9007199254740991):
		return false
	while pos < line.length() and line[pos] in " \t\r":
		pos += 1
	var digits := str(int(id))
	if line.substr(pos, digits.length()) != digits:
		return false
	pos += digits.length()
	while pos < line.length() and line[pos] in " \t\r":
		pos += 1
	return pos < line.length() and line[pos] in ",}"
