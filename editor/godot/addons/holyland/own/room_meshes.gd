## What is under a room, as one mesh: mesh instances, CSG shapes and grid maps, in the room's own space, a surface for
## each material. What Godot works out while it draws (tiling, triplanar mapping) is put into the triangles.
@tool
extends RefCounted


## null when there is nothing. collision: the shapes under the child named "Collision", else all the others.
## materials: name -> the material made for it, shared by the rooms that are given the same dictionary.
static func of_room(room: HolylandRoom, collision := false, materials := {}) -> ArrayMesh:
	var by_material := {} # material name -> SurfaceTool
	var named := {}       # material name -> Material
	var part := room.get_node_or_null(NodePath(HolylandRoom.COLLISION))
	if collision:
		if part != null:
			_gather(part, _under(room, part), null, by_material, named)
	else:
		for child in room.get_children():
			if child != part:
				_gather(child, _under(room, child), part, by_material, named)
	if by_material.is_empty():
		return null
	var mesh := ArrayMesh.new()
	for name: String in by_material:
		var tool: SurfaceTool = by_material[name]
		tool.index()
		tool.commit(mesh)
		if not materials.has(name):
			materials[name] = _plain(named[name], name)
		mesh.surface_set_material(mesh.get_surface_count() - 1, materials[name])
	return mesh


## The materials of a map's rooms by the names they are known by in map.json
static func materials_of(rooms: Array) -> Dictionary:
	var out := {}
	for room: HolylandRoom in rooms:
		for node in [room] + room.find_children("*", "VisualInstance3D", true, false):
			for drawn: Array in _meshes(node):
				for surface in (drawn[1] as Mesh).get_surface_count():
					var material := _material_of(node, drawn[1], surface)
					out[name_of(material)] = material
	return out


## A material's own name, else its file's or its picture's
static func name_of(material: Material) -> String:
	if material == null:
		return "None"
	if material.resource_name != "":
		return material.resource_name
	if material.resource_path != "" and not material.resource_path.contains("::"):
		return material.resource_path.get_file().get_basename()
	if material is BaseMaterial3D and material.albedo_texture != null and not material.albedo_texture.resource_path.contains("::"):
		return material.albedo_texture.resource_path.get_file().get_basename()
	return "Unnamed"


static func _under(room: Node3D, child: Node) -> Transform3D:
	return child.transform if child is Node3D else Transform3D.IDENTITY


static func _gather(node: Node, place: Transform3D, leave_out: Node, by_material: Dictionary, named: Dictionary) -> void:
	if node == leave_out or (node is Node3D and not node.visible and not _is_collision(node)):
		return
	for drawn: Array in _meshes(node):
		for surface in (drawn[1] as Mesh).get_surface_count():
			var material := _material_of(node, drawn[1], surface)
			var name := name_of(material)
			if not by_material.has(name):
				by_material[name] = SurfaceTool.new()
				by_material[name].begin(Mesh.PRIMITIVE_TRIANGLES)
				named[name] = material
			_add(by_material[name], drawn[1], surface, place * drawn[0], material)
	if node is CSGShape3D and node.is_root_shape():
		return # (its children are cut into it)
	for child in node.get_children():
		_gather(child, place * (child.transform if child is Node3D else Transform3D.IDENTITY), leave_out, by_material, named)


# (a hidden Collision part is still what is walked on)
static func _is_collision(node: Node) -> bool:
	while node != null and not node is HolylandRoom:
		if node.name == HolylandRoom.COLLISION:
			return true
		node = node.get_parent()
	return false


# [[place, mesh]]
static func _meshes(node: Node) -> Array:
	if node is MeshInstance3D and node.mesh != null:
		return [[Transform3D.IDENTITY, node.mesh]]
	if node is CSGShape3D and node.is_root_shape():
		var mesh: Mesh = node.bake_static_mesh()
		return [[Transform3D.IDENTITY, mesh]] if mesh != null else []
	if node is GridMap:
		var out := []
		var all: Array = node.get_meshes()
		for i in range(0, all.size(), 2):
			out.append([all[i], all[i + 1]])
		return out
	return []


static func _material_of(node: Node, mesh: Mesh, surface: int) -> Material:
	return node.get_active_material(surface) if node is MeshInstance3D else mesh.surface_get_material(surface)


static func _add(to: SurfaceTool, mesh: Mesh, surface: int, place: Transform3D, material: Material) -> void:
	if mesh is ArrayMesh and mesh.surface_get_primitive_type(surface) != Mesh.PRIMITIVE_TRIANGLES:
		return
	var arrays := mesh.surface_get_arrays(surface)
	var points: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL] if arrays[Mesh.ARRAY_NORMAL] != null else PackedVector3Array()
	var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV] if arrays[Mesh.ARRAY_TEX_UV] != null else PackedVector2Array()
	var colors: PackedColorArray = arrays[Mesh.ARRAY_COLOR] if arrays[Mesh.ARRAY_COLOR] != null else PackedColorArray()
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX] if arrays[Mesh.ARRAY_INDEX] != null else PackedInt32Array(range(points.size()))
	if not material is BaseMaterial3D or not material.vertex_color_use_as_albedo:
		colors.clear() # (Godot does not show them either)
	var turn := place.basis.inverse().transposed()
	var order := [0, 1, 2] if place.basis.determinant() >= 0 else [0, 2, 1]
	for first in range(0, indices.size() - 2, 3):
		var corners := order.map(func(corner: int) -> int: return indices[first + corner])
		var flat := (points[corners[2]] - points[corners[0]]).cross(points[corners[1]] - points[corners[0]]).normalized()
		for corner: int in corners:
			to.set_normal((turn * (normals[corner] if not normals.is_empty() else flat)).normalized())
			to.set_uv(_uv(material, points[corner], flat, uvs[corner] if not uvs.is_empty() else Vector2.ZERO, place))
			to.set_color(colors[corner] if not colors.is_empty() else Color.WHITE)
			to.add_vertex(place * points[corner])


# Where a corner is in the texture, as Godot's own shader has it
static func _uv(material: Material, point: Vector3, normal: Vector3, uv: Vector2, place: Transform3D) -> Vector2:
	if not material is BaseMaterial3D:
		return uv
	var scale: Vector3 = material.uv1_scale
	var offset: Vector3 = material.uv1_offset
	if not material.uv1_triplanar:
		return uv * Vector2(scale.x, scale.y) + Vector2(offset.x, offset.y)
	var at := point
	var facing := normal
	if material.uv1_world_triplanar:
		at = place * point
		facing = (place.basis.inverse().transposed() * normal).normalized()
	at = (at * scale + offset) * Vector3(1, -1, 1)
	match facing.abs().max_axis_index():
		Vector3.AXIS_X:
			return Vector2(-at.z, at.y)
		Vector3.AXIS_Y:
			return Vector2(at.x, at.z)
	return Vector2(at.x, at.y)


# What of a material the game can show: its picture, its colour, and whether one sees through it
static func _plain(material: Material, name: String) -> StandardMaterial3D:
	var out := StandardMaterial3D.new()
	out.resource_name = name
	if material is BaseMaterial3D:
		out.albedo_texture = material.albedo_texture
		out.albedo_color = material.albedo_color
		out.cull_mode = material.cull_mode
		out.transparency = material.transparency
		out.vertex_color_use_as_albedo = material.vertex_color_use_as_albedo
	return out
