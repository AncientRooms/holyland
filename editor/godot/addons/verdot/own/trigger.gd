## A place that starts actions when the player walks into it: the box around this node
@tool
class_name HolylandTrigger
extends Node3D

@export var size := Vector3(3, 3, 3):
	set(to):
		size = to.abs()
		_draw_box()
@export var when_entered: Array[HolylandAction] = []
## Once in a game, not each time the player comes in
@export var only_once := true

var _box: MeshInstance3D


func _enter_tree() -> void:
	_draw_box()


func _draw_box() -> void:
	if not is_inside_tree():
		return
	if _box == null:
		var material := StandardMaterial3D.new()
		material.albedo_color = Color(0.3, 0.9, 0.9, 0.2)
		material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		material.cull_mode = BaseMaterial3D.CULL_DISABLED
		_box = MeshInstance3D.new()
		_box.mesh = BoxMesh.new()
		_box.material_override = material
		add_child(_box, false, INTERNAL_MODE_BACK)
	(_box.mesh as BoxMesh).size = size
