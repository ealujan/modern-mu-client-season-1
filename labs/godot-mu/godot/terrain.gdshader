// MU's terrain (Client/src/game/Terrain/TerrainCells.cpp) on Godot's lights: per cell, layer 1's tile and layer 2's
// over it with the corners' alpha, times the painted light of TerrainLight.OZJ. UV is the cell, UV2 the two layers.
shader_type spatial;
render_mode cull_back;

const int NO_TILE = 255;
const int WATER_TILE = 5;

uniform sampler2DArray tiles : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform int tile_count = 0;
uniform float tile_span[16]; // MAX_TILES in lorencia.gd
// The painted light darkens where MU's artists shaded; Godot's sun does the rest.
uniform float painted_floor = 0.35;
uniform float painted_weight = 0.8;
uniform float water_period = 20.0;

varying vec3 world_position;

void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

// Small moving ripples on the water, in world space.
vec3 water_normal(vec3 position, float time) {
	float dx = 0.06 * cos(position.x * 2.3 + time * 1.6) + 0.04 * cos((position.x + position.z) * 3.7 - time * 2.1);
	float dz = 0.06 * cos(position.z * 2.9 - time * 1.3) + 0.04 * cos((position.x - position.z) * 4.1 + time * 1.9);
	return normalize(vec3(-dx, 1.0, -dz));
}

vec3 tile(int index, vec2 cell) {
	vec2 uv = cell * tile_span[index];
	if (index == WATER_TILE) {
		uv.x += fract(TIME / water_period);
	}
	return texture(tiles, vec3(uv, float(index))).rgb;
}

void fragment() {
	int first = int(UV2.x + 0.5);
	int second = int(UV2.y + 0.5);
	vec3 color = tile(min(first, tile_count - 1), UV);
	if (second != NO_TILE && second < tile_count) {
		color = mix(color, tile(second, UV), COLOR.a);
	}
	ALBEDO = color * (painted_floor + painted_weight * COLOR.rgb);
	ROUGHNESS = 0.85;
	SPECULAR = 0.25;
	if (first == WATER_TILE) {
		ROUGHNESS = 0.08;
		SPECULAR = 0.7;
		NORMAL = normalize((VIEW_MATRIX * vec4(water_normal(world_position, TIME), 0.0)).xyz);
	}
}
