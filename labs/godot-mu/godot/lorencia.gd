# Lorencia in Godot 4.7, from the files GodotMuExport and mutools write (labs/godot-mu/README.md): the terrain with its
# two tile layers and painted light, the 2870 objects of EncTerrain1.obj, and a Dark Knight who walks the route MuRet's
# client walked in its own video, seen through MU's game camera. What Godot adds: a sun with soft shadows, a sky, fog,
# ambient occlusion, glow and filtered, mipmapped textures.
#
# Run: godot --path labs/godot-mu/godot -- --data <export folder> [--route <route.json>] [--seconds N] [--orbit]
extends Node3D

const MU_TO_METERS := 0.01
const CELL := 1.0 # a MU cell is 100 units: 1 m here
const SIDE := 256
const TILE_SIDE := 256
const TILE_SPAN := 64.0
const MAX_TILES := 16
# MU's game camera (Client/src/game/Camera/GameCamera.cpp): 1000 units back at yaw -45, 850 up, pitch -48.5, FOV 35.
const CAMERA_BACK := 10.0
const CAMERA_UP := 8.5
const CAMERA_YAW := -45.0
const CAMERA_PITCH := -48.5
const CAMERA_FOV := 35.0
const STAND_ACTION := "001 Action 1"
const WALK_ACTION := "013 Action 13"
# Cells a second of the walk, measured on MuRet's video.
const DEFAULT_WALK_SPEED := 3.29
# mutools writes one key every 1/24 s; MU advances an action by its speed in keys every 40 ms step
# (Tables/PlayerActions.cpp, WorldObjects.cpp).
const GLTF_KEYS_PER_SECOND := 24.0
const MU_STEPS_PER_SECOND := 25.0
const STAND_KEYS_PER_STEP := 0.28
const WALK_KEYS_PER_STEP := 0.3
const OBJECT_KEYS_PER_STEP := 0.16

# The grass of the client's grass cells (layer 1 at TileGrass01 or 02 without much of layer 2), near the route.
const GRASS_TILES := [0, 1]
const GRASS_MAX_ALPHA := 80
const GRASS_AREA := Rect2i(100, 95, 80, 110)
const GRASS_PER_CELL := 3
const GRASS_SIZE := Vector2(0.9, 0.5)
# Godot's own fire on MU's torches and fires: a flickering light and flame particles at the top of the model.
const FIRE_MODELS := ["FireLight01", "FireLight02", "Bonfire01", "StreetLight01", "Candle01"]
const FIRE_COLOR := Color(1.0, 0.55, 0.2)
# The epilogue after the route: the camera leaves MU's fixed angle and circles the hero.
const EPILOGUE_SECONDS := 6.0

var data_dir := ""
var route_file := ""
var seconds := 0.0
var orbit := false

var heights := PackedFloat32Array()
var hero: Node3D
var hero_animation: AnimationPlayer
var camera: Camera3D
var walks: Array = []
var next_walk := 0
var path: Array[Vector2] = []
var walk_speed := DEFAULT_WALK_SPEED
var hero_cell := Vector2(133.5, 127.5)
var clock := 0.0
var route_seconds := 0.0
var fires: Array[OmniLight3D] = []


func _ready() -> void:
	_read_arguments()
	if data_dir.is_empty():
		push_error("usage: -- --data <export folder>")
		get_tree().quit(2)
		return
	heights = _read_file(data_dir.path_join("lorencia/heights.f32")).to_float32_array()
	_add_environment()
	_add_terrain()
	_add_grass()
	_add_objects()
	_read_route()
	_add_hero()
	_add_camera()


func _read_arguments() -> void:
	var arguments := OS.get_cmdline_user_args()
	for index in arguments.size():
		var value: String = arguments[index + 1] if index + 1 < arguments.size() else ""
		match arguments[index]:
			"--data":
				data_dir = value
			"--route":
				route_file = value
			"--seconds":
				seconds = value.to_float()
			"--orbit":
				orbit = true


func _read_file(path_name: String) -> PackedByteArray:
	var bytes := FileAccess.get_file_as_bytes(path_name)
	if bytes.is_empty():
		push_error("cannot read " + path_name)
	return bytes


# MU is z-up with y going north; Godot is y-up. The same map mutools' glTF export applies: (x, y, z) -> (x, z, -y).
static func mu_to_godot(point: Vector3) -> Vector3:
	return Vector3(point.x, point.z, -point.y) * MU_TO_METERS


func height_at(cell: Vector2) -> float:
	var x := clampf(cell.x, 0.0, SIDE - 1.001)
	var y := clampf(cell.y, 0.0, SIDE - 1.001)
	var x0 := int(x)
	var y0 := int(y)
	var fx := x - x0
	var fy := y - y0
	var h00 := heights[y0 * SIDE + x0]
	var h10 := heights[y0 * SIDE + x0 + 1]
	var h01 := heights[(y0 + 1) * SIDE + x0]
	var h11 := heights[(y0 + 1) * SIDE + x0 + 1]
	return lerpf(lerpf(h00, h10, fx), lerpf(h01, h11, fx), fy) * MU_TO_METERS


func cell_to_godot(cell: Vector2) -> Vector3:
	return Vector3(cell.x * CELL, height_at(cell), -cell.y * CELL)


func _add_environment() -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.28, 0.45, 0.72)
	sky_material.sky_horizon_color = Color(0.75, 0.72, 0.62)
	sky_material.ground_horizon_color = Color(0.55, 0.5, 0.42)
	sky_material.sun_angle_max = 20.0
	var sky := Sky.new()
	sky.sky_material = sky_material
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.ambient_light_energy = 0.65
	environment.tonemap_mode = Environment.TONE_MAPPER_AGX
	environment.tonemap_exposure = 1.25
	environment.ssao_enabled = true
	environment.ssao_radius = 1.5
	environment.ssao_intensity = 2.5
	environment.glow_enabled = true
	environment.glow_intensity = 0.6
	environment.glow_bloom = 0.08
	environment.fog_enabled = true
	environment.fog_light_color = Color(0.7, 0.72, 0.68)
	environment.fog_density = 0.006
	environment.fog_sky_affect = 0.3
	environment.adjustment_enabled = true
	environment.adjustment_saturation = 1.1
	var world := WorldEnvironment.new()
	world.environment = environment
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.light_color = Color(1.0, 0.93, 0.8)
	sun.light_energy = 2.0
	sun.shadow_enabled = true
	sun.shadow_blur = 1.5
	sun.directional_shadow_max_distance = 60.0
	sun.rotation_degrees = Vector3(-42.0, -130.0, 0.0)
	add_child(sun)


func _add_terrain() -> void:
	var layer1 := _read_file(data_dir.path_join("lorencia/layer1.u8"))
	var layer2 := _read_file(data_dir.path_join("lorencia/layer2.u8"))
	var alpha := _read_file(data_dir.path_join("lorencia/alpha.u8"))
	var light := _read_file(data_dir.path_join("lorencia/light.rgb8"))
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var colors := PackedColorArray()
	var uvs := PackedVector2Array()
	var layers := PackedVector2Array()
	var indices := PackedInt32Array()
	var corner_normals := _vertex_normals()
	for y in SIDE - 1:
		for x in SIDE - 1:
			var cell := y * SIDE + x
			var layer := Vector2(layer1[cell], layer2[cell])
			var base := vertices.size()
			for corner in [Vector2i(0, 0), Vector2i(1, 0), Vector2i(1, 1), Vector2i(0, 1)]:
				var cx: int = x + corner.x
				var cy: int = y + corner.y
				var at := cy * SIDE + cx
				vertices.push_back(Vector3(cx * CELL, heights[at] * MU_TO_METERS, -cy * CELL))
				normals.push_back(corner_normals[at])
				colors.push_back(Color8(light[at * 3], light[at * 3 + 1], light[at * 3 + 2], alpha[at]))
				uvs.push_back(Vector2(cx, cy))
				layers.push_back(layer)
			# Clockwise seen from above: Godot's front face.
			indices.append_array([base, base + 2, base + 1, base, base + 3, base + 2])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_COLOR] = colors
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = layers
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.surface_set_material(0, _terrain_material())
	var terrain := MeshInstance3D.new()
	terrain.mesh = mesh
	add_child(terrain)


func _vertex_normals() -> PackedVector3Array:
	var normals := PackedVector3Array()
	normals.resize(SIDE * SIDE)
	for y in SIDE:
		for x in SIDE:
			var left := heights[y * SIDE + maxi(x - 1, 0)]
			var right := heights[y * SIDE + mini(x + 1, SIDE - 1)]
			var down := heights[maxi(y - 1, 0) * SIDE + x]
			var up := heights[mini(y + 1, SIDE - 1) * SIDE + x]
			var dx := (right - left) * MU_TO_METERS / (2.0 * CELL)
			var dy := (up - down) * MU_TO_METERS / (2.0 * CELL)
			normals[y * SIDE + x] = Vector3(-dx, 1.0, dy).normalized()
	return normals


func _terrain_material() -> ShaderMaterial:
	var index: Array = JSON.parse_string(FileAccess.get_file_as_string(data_dir.path_join("lorencia/lorencia.json")))["tiles"]
	# A layer per tile index, so the shader picks by index; a tile World1 lacks stays grey, as unused.
	var count := 0
	for tile in index:
		count = maxi(count, int(tile["index"]) + 1)
	var images: Array[Image] = []
	for slot in count:
		var blank := Image.create(TILE_SIDE, TILE_SIDE, false, Image.FORMAT_RGBA8)
		blank.fill(Color.GRAY)
		blank.generate_mipmaps()
		images.push_back(blank)
	var spans := PackedFloat32Array()
	spans.resize(MAX_TILES)
	for tile in index:
		var image := Image.create_from_data(int(tile["width"]), int(tile["height"]), false, Image.FORMAT_RGBA8,
				_read_file(data_dir.path_join("lorencia/" + tile["file"])))
		# The client advances 64 texels a cell (TileSpan); every layer of the array is TILE_SIDE wide.
		spans[int(tile["index"])] = TILE_SPAN / float(tile["width"])
		image.resize(TILE_SIDE, TILE_SIDE, Image.INTERPOLATE_LANCZOS)
		image.generate_mipmaps()
		images[int(tile["index"])] = image
	var array := Texture2DArray.new()
	array.create_from_images(images)
	var material := ShaderMaterial.new()
	material.shader = load("res://terrain.gdshader")
	material.set_shader_parameter("tiles", array)
	material.set_shader_parameter("tile_count", images.size())
	material.set_shader_parameter("tile_span", spans)
	return material


func _add_grass() -> void:
	var world: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(data_dir.path_join("lorencia/lorencia.json")))
	var info = world.get("grass")
	if info == null:
		return
	var image := Image.create_from_data(int(info["width"]), int(info["height"]), false, Image.FORMAT_RGBA8,
			_read_file(data_dir.path_join("lorencia/" + info["file"])))
	image.generate_mipmaps()
	var material := ShaderMaterial.new()
	material.shader = load("res://grass.gdshader")
	material.set_shader_parameter("grass", ImageTexture.create_from_image(image))
	var layer1 := _read_file(data_dir.path_join("lorencia/layer1.u8"))
	var layer2 := _read_file(data_dir.path_join("lorencia/layer2.u8"))
	var alpha := _read_file(data_dir.path_join("lorencia/alpha.u8"))
	var spots: Array[Transform3D] = []
	var random := RandomNumberGenerator.new()
	random.seed = 102
	for y in range(GRASS_AREA.position.y, GRASS_AREA.end.y):
		for x in range(GRASS_AREA.position.x, GRASS_AREA.end.x):
			var cell := y * SIDE + x
			if not layer1[cell] in GRASS_TILES or (layer2[cell] != 255 and alpha[cell] > GRASS_MAX_ALPHA):
				continue
			for tuft in GRASS_PER_CELL:
				var at := Vector2(x + random.randf(), y + random.randf())
				var turn := Basis(Vector3.UP, random.randf() * TAU).scaled(Vector3.ONE * random.randf_range(0.7, 1.3))
				spots.push_back(Transform3D(turn, cell_to_godot(at)))
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.use_custom_data = true
	multimesh.mesh = _tuft_mesh(material)
	multimesh.instance_count = spots.size()
	for index in spots.size():
		multimesh.set_instance_transform(index, spots[index])
		multimesh.set_instance_custom_data(index, Color(float(random.randi_range(0, 3)), 0.0, 0.0, 0.0))
	var instance := MultiMeshInstance3D.new()
	instance.multimesh = multimesh
	add_child(instance)


static func _tuft_mesh(material: Material) -> ArrayMesh:
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	var half := GRASS_SIZE.x * 0.5
	for turn in [0.0, PI * 0.5]:
		var side := Vector3(half, 0.0, 0.0).rotated(Vector3.UP, turn)
		var up := Vector3(0.0, GRASS_SIZE.y, 0.0)
		vertices.append_array([-side, side, side + up, -side, side + up, -side + up])
		uvs.append_array([Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 1), Vector2(1, 0), Vector2(0, 0)])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.surface_set_material(0, material)
	return mesh


func _add_fire(model: Node3D) -> void:
	var bounds := _bounds_of(model)
	var top := Vector3(bounds.get_center().x, bounds.end.y, bounds.get_center().z)
	var light := OmniLight3D.new()
	light.light_color = FIRE_COLOR
	light.light_energy = 2.5
	light.omni_range = 7.0
	light.shadow_enabled = true
	light.position = top + Vector3(0.0, 0.25, 0.0)
	add_child(light)
	fires.push_back(light)
	var flames := GPUParticles3D.new()
	flames.amount = 48
	flames.lifetime = 0.7
	flames.position = top
	var process := ParticleProcessMaterial.new()
	process.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	process.emission_sphere_radius = 0.08
	process.direction = Vector3.UP
	process.spread = 12.0
	process.initial_velocity_min = 0.6
	process.initial_velocity_max = 1.1
	process.gravity = Vector3(0.0, 0.6, 0.0)
	process.scale_min = 0.25
	process.scale_max = 0.45
	var fade := Curve.new()
	fade.add_point(Vector2(0.0, 0.6))
	fade.add_point(Vector2(0.3, 1.0))
	fade.add_point(Vector2(1.0, 0.0))
	var scale_curve := CurveTexture.new()
	scale_curve.curve = fade
	process.scale_curve = scale_curve
	var ramp := Gradient.new()
	ramp.set_color(0, Color(1.0, 0.85, 0.45, 1.0))
	ramp.set_color(1, Color(0.9, 0.2, 0.05, 0.0))
	var colors := GradientTexture1D.new()
	colors.gradient = ramp
	process.color_ramp = colors
	flames.process_material = process
	var quad := QuadMesh.new()
	quad.size = Vector2(0.5, 0.5)
	var flame := StandardMaterial3D.new()
	flame.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	flame.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	flame.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	flame.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	flame.vertex_color_use_as_albedo = true
	flame.albedo_texture = _soft_dot()
	flame.emission_enabled = true
	flame.emission = FIRE_COLOR
	flame.emission_energy_multiplier = 2.0
	quad.material = flame
	flames.draw_pass_1 = quad
	add_child(flames)


static func _soft_dot() -> Texture2D:
	var dot := Gradient.new()
	dot.set_color(0, Color(1, 1, 1, 1))
	dot.set_color(1, Color(1, 1, 1, 0))
	var texture := GradientTexture2D.new()
	texture.gradient = dot
	texture.fill = GradientTexture2D.FILL_RADIAL
	texture.fill_from = Vector2(0.5, 0.5)
	texture.fill_to = Vector2(0.5, 0.0)
	texture.width = 64
	texture.height = 64
	return texture


static func _bounds_of(root: Node3D) -> AABB:
	var bounds := AABB()
	var first := true
	for mesh in root.find_children("*", "MeshInstance3D", true, false):
		var instance := mesh as MeshInstance3D
		var box := instance.global_transform * instance.get_aabb()
		bounds = box if first else bounds.merge(box)
		first = false
	return bounds


func _add_objects() -> void:
	var world: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(data_dir.path_join("lorencia/lorencia.json")))
	var templates := {}
	var objects := Node3D.new()
	objects.name = "Objects"
	add_child(objects)
	for object in world["objects"]:
		var model: String = object["model"]
		if not templates.has(model):
			templates[model] = _load_glb(data_dir.path_join("models/" + model.get_file().get_basename() + ".glb"))
		var template: Node3D = templates[model]
		if template == null:
			continue
		var instance: Node3D = template.duplicate()
		var angle: Array = object["angle"]
		var at: Array = object["position"]
		instance.basis = _mu_basis(angle).scaled(Vector3.ONE * float(object["scale"]) * MU_TO_METERS)
		instance.position = mu_to_godot(Vector3(at[0], at[1], at[2]))
		objects.add_child(instance)
		_play_first_animation(instance)
		if model.get_file().get_basename() in FIRE_MODELS:
			_add_fire(instance)


# MU's AngleMatrix: z (yaw), then y, then x, in degrees, carried to Godot's axes.
static func _mu_basis(angle: Array) -> Basis:
	var yaw := Basis(Vector3.UP, deg_to_rad(float(angle[2])))
	var pitch := Basis(Vector3(0.0, 0.0, -1.0), deg_to_rad(float(angle[1])))
	var roll := Basis(Vector3.RIGHT, deg_to_rad(float(angle[0])))
	return yaw * pitch * roll


func _load_glb(path_name: String) -> Node3D:
	var document := GLTFDocument.new()
	var state := GLTFState.new()
	if document.append_from_file(path_name, state) != OK:
		push_warning("cannot load " + path_name)
		return null
	return document.generate_scene(state) as Node3D


func _mu_speed(keys_per_step: float) -> float:
	return keys_per_step * MU_STEPS_PER_SECOND / GLTF_KEYS_PER_SECOND


func _play_first_animation(node: Node) -> void:
	var player := node.find_child("AnimationPlayer", true, false) as AnimationPlayer
	if player == null or player.get_animation_list().is_empty():
		return
	var first := player.get_animation_list()[0]
	player.get_animation(first).loop_mode = Animation.LOOP_LINEAR
	player.play(first, -1, _mu_speed(OBJECT_KEYS_PER_STEP))


func _read_route() -> void:
	if route_file.is_empty():
		return
	var route: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(route_file))
	var start: Array = route["start"]
	hero_cell = Vector2(float(start[0]) + 0.5, float(start[1]) + 0.5)
	walks = route["walks"]
	walk_speed = float(route.get("cells_per_second", DEFAULT_WALK_SPEED))
	route_seconds = float(route.get("seconds", 0.0))
	if seconds <= 0.0 and route_seconds > 0.0:
		seconds = route_seconds + (EPILOGUE_SECONDS if orbit else 0.0)


func _add_hero() -> void:
	hero = _load_glb(data_dir.path_join("models/DarkKnight.glb"))
	hero.scale = Vector3.ONE * MU_TO_METERS
	add_child(hero)
	hero_animation = hero.find_child("AnimationPlayer", true, false) as AnimationPlayer
	for action in [STAND_ACTION, WALK_ACTION]:
		hero_animation.get_animation(action).loop_mode = Animation.LOOP_LINEAR
	_hold_root(hero_animation.get_animation(WALK_ACTION), hero.find_children("*", "Skeleton3D", true, false)[0] as Skeleton3D)
	hero_animation.play(STAND_ACTION, -1, _mu_speed(STAND_KEYS_PER_STEP))
	hero.position = cell_to_godot(hero_cell)


# The walk action has lock_positions: MU keeps the root bone's ground position at key 0 (Pose.h), so the step
# moves the legs, not the body. The glTF keeps the stride's 2.4 m of root motion, which would carry the body ahead.
func _hold_root(animation: Animation, skeleton: Skeleton3D) -> void:
	var root_name := skeleton.get_bone_name(skeleton.get_parentless_bones()[0])
	for track in animation.get_track_count():
		if animation.track_get_type(track) != Animation.TYPE_POSITION_3D:
			continue
		if not str(animation.track_get_path(track)).ends_with(":" + root_name):
			continue
		var held: Vector3 = animation.track_get_key_value(track, 0)
		for key in animation.track_get_key_count(track):
			var place: Vector3 = animation.track_get_key_value(track, key)
			animation.track_set_key_value(track, key, Vector3(held.x, place.y, held.z))


func _add_camera() -> void:
	camera = Camera3D.new()
	camera.fov = CAMERA_FOV
	camera.near = 0.2
	camera.far = 300.0
	add_child(camera)
	_place_camera(0.0)


func _place_camera(_delta: float) -> void:
	var target := hero.position
	# Back along yaw -45 in MU's frame is +x and -y; here +x and +z.
	var back := Vector3(1.0, 0.0, 1.0).normalized() * CAMERA_BACK
	camera.position = target + back + Vector3(0.0, CAMERA_UP, 0.0)
	camera.rotation_degrees = Vector3(-(90.0 + CAMERA_PITCH), -CAMERA_YAW, 0.0)
	if not orbit or route_seconds <= 0.0 or clock < route_seconds:
		return
	# The epilogue: from MU's camera down to eye height, circling the hero.
	var share := smoothstep(0.0, 1.0, (clock - route_seconds) / EPILOGUE_SECONDS)
	var low := (back * 0.55 + Vector3(0.0, 1.6, 0.0)).rotated(Vector3.UP, deg_to_rad(-70.0 * share))
	var mu_position := camera.position
	camera.position = mu_position.lerp(target + low, share)
	var mu_basis := camera.global_transform.basis
	var look := Transform3D(Basis(), camera.position).looking_at(target + Vector3(0.0, 1.2, 0.0), Vector3.UP)
	camera.global_transform.basis = mu_basis.slerp(look.basis, share)


func _process(delta: float) -> void:
	clock += delta
	for index in fires.size():
		fires[index].light_energy = 2.2 + 0.5 * sin(clock * 13.0 + index) + 0.3 * sin(clock * 29.0 + index * 2.0)
	_start_due_walks()
	_walk(delta)
	_place_camera(delta)
	if seconds > 0.0 and clock >= seconds:
		get_tree().quit()


func _start_due_walks() -> void:
	while next_walk < walks.size() and float(walks[next_walk]["t"]) <= clock:
		path.clear()
		for cell in walks[next_walk]["cells"]:
			path.push_back(Vector2(float(cell[0]) + 0.5, float(cell[1]) + 0.5))
		if not path.is_empty():
			path.remove_at(0)
		# The replay can run ahead of the client: skip the cells already behind the hero, not walk back to them.
		while path.size() > 1 and (path[0] - hero_cell).dot(path[1] - path[0]) <= 0.0:
			path.remove_at(0)
		next_walk += 1


func _walk(delta: float) -> void:
	if path.is_empty():
		if hero_animation.current_animation != STAND_ACTION:
			hero_animation.play(STAND_ACTION, 0.2, _mu_speed(STAND_KEYS_PER_STEP))
		return
	if hero_animation.current_animation != WALK_ACTION:
		hero_animation.play(WALK_ACTION, 0.15, _mu_speed(WALK_KEYS_PER_STEP))
	var budget := walk_speed * delta
	while budget > 0.0 and not path.is_empty():
		var to := path[0] - hero_cell
		var distance := to.length()
		if distance <= budget:
			hero_cell = path[0]
			path.remove_at(0)
			budget -= distance
		else:
			hero_cell += to / distance * budget
			budget = 0.0
		if distance > 0.001:
			var direction := Vector3(to.x, 0.0, -to.y)
			hero.rotation.y = lerp_angle(hero.rotation.y, atan2(direction.x, direction.z), 0.35)
	hero.position = cell_to_godot(hero_cell)
