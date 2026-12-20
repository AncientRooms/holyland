## The game's space and Godot's. The game: centimetres, y down. Godot: metres, y up. A half turn about x between them,
## which turns the game's order of rotations (z, x, then y) into Godot's own.
@tool
extends RefCounted

const METRES := 0.01
const AXES := Vector3(1, -1, -1)
const TURNS := Vector3(1, -1, -1)
const SMALLEST_SCALE := 0.001 # (Godot has no use for a scale of 0, which some things have)


static func vector(values: Array) -> Vector3:
	return Vector3(values[0], values[1], values[2])


static func position_to_godot(values: Array) -> Vector3:
	return vector(values) * AXES * METRES


static func position_to_game(position: Vector3) -> Array:
	return _rounded([position.x / METRES, -position.y / METRES, -position.z / METRES], 0.01)


static func rotation_to_godot(values: Array) -> Vector3:
	return vector(values) * TURNS


static func rotation_to_game(rotation: Vector3) -> Array:
	return _rounded([rotation.x, -rotation.y, -rotation.z], 0.00001)


static func scale_to_godot(values: Array) -> Vector3:
	var scale := vector(values)
	for axis in 3:
		if absf(scale[axis]) < SMALLEST_SCALE:
			scale[axis] = SMALLEST_SCALE
	return scale


static func scale_to_game(scale: Vector3) -> Array:
	return _rounded([scale.x, scale.y, scale.z], 0.0001)


## The player's heading looking along a Godot rotation about y
static func heading_to_game(turn: float) -> float:
	return snappedf(-turn, 0.00001)


# whole numbers without ".0", and no digits a float made up
static func _rounded(values: Array, step: float) -> Array:
	return values.map(func(value: float) -> float: return snappedf(value, step) + 0.0)
