# SPDX-License-Identifier: GPL-2.0-or-later
extends RefCounted
## As in vg124/blend.cpp, measure to exposed faces of the world AABB union.
## Physical eligibility is always determined by Area3D, never by these bounds.

static func bounds(sensor: CollisionShape3D) -> AABB:
	var shape := sensor.shape
	if shape is ConvexPolygonShape3D:
		var points: PackedVector3Array = shape.points
		if points.is_empty():
			return AABB()
		var box := AABB(sensor.to_global(points[0]), Vector3.ZERO)
		for point in points:
			box = box.expand(sensor.to_global(point))
		return box
	var size: Vector3
	if shape is BoxShape3D:
		size = shape.size
	elif shape is SphereShape3D:
		size = Vector3.ONE * shape.radius * 2
	elif shape is CapsuleShape3D or shape is CylinderShape3D:
		size = Vector3(shape.radius * 2, shape.height, shape.radius * 2)
	else:
		return AABB()
	return sensor.global_transform * AABB(-size * 0.5, size)


static func _subtract(face: Rect2, cover: Rect2, out: Array) -> void:
	if not face.intersects(cover):
		out.append(face)
		return
	var cut := face.intersection(cover)
	if cut.position.x > face.position.x:
		out.append(Rect2(face.position, Vector2(cut.position.x - face.position.x, face.size.y)))
	if cut.end.x < face.end.x:
		out.append(Rect2(cut.end.x, face.position.y, face.end.x - cut.end.x, face.size.y))
	if cut.position.y > face.position.y:
		out.append(Rect2(cut.position.x, face.position.y, cut.size.x, cut.position.y - face.position.y))
	if cut.end.y < face.end.y:
		out.append(Rect2(cut.position.x, cut.end.y, cut.size.x, face.end.y - cut.end.y))


static func _surface(box: AABB, u: int, v: int) -> Rect2:
	return Rect2(box.position[u], box.position[v], box.size[u], box.size[v])


static func weight(point: Vector3, sensors: Array, distance: float) -> float:
	var boxes := []
	var inside := false
	for sensor in sensors:
		if (not is_instance_valid(sensor) or not sensor.is_inside_tree() or sensor.disabled
				or not sensor.get_parent() is Area3D or not sensor.get_parent().monitoring):
			continue
		var box := bounds(sensor)
		if box.has_volume() and box.grow(distance).has_point(point):
			boxes.append(box)
			inside = inside or box.has_point(point)
	if not inside:
		return 0
	var best := distance * distance
	for box: AABB in boxes:
		for axis in 3:
			var u := (axis + 1) % 3
			var v := (axis + 2) % 3
			var uv := Vector2(point[u], point[v])
			for upper in [true, false]:
				var plane := box.end[axis] if upper else box.position[axis]
				var normal := plane - point[axis]
				if normal * normal >= best:
					continue
				var pieces := [_surface(box, u, v)]
				for other: AABB in boxes:
					if upper and not (other.position[axis] <= plane and plane < other.end[axis]):
						continue
					if not upper and not (other.position[axis] < plane and plane <= other.end[axis]):
						continue
					var remaining := []
					for piece in pieces:
						_subtract(piece, _surface(other, u, v), remaining)
					pieces = remaining
					if pieces.is_empty():
						break
				for piece: Rect2 in pieces:
					var nearest := uv.clamp(piece.position, piece.end)
					best = minf(best, normal * normal + uv.distance_squared_to(nearest))
	return sqrt(best) / distance
