// The client's grass (TileGrass01.OZT on grass cells) as Godot instances: two crossed quads a tuft, a quarter of the
// strip each (INSTANCE_CUSTOM.x), swaying in the wind at the top.
shader_type spatial;
render_mode cull_disabled;

uniform sampler2D grass : source_color, filter_linear_mipmap, repeat_disable;
uniform float sway = 0.12;
uniform float tint = 0.9;

void vertex() {
	float top = 1.0 - UV.y;
	vec3 origin = MODEL_MATRIX[3].xyz;
	float wave = sin(TIME * 1.7 + origin.x * 0.6 + origin.z * 0.4) + 0.5 * sin(TIME * 3.1 + origin.z * 1.3);
	VERTEX.x += wave * sway * top;
	VERTEX.z += wave * sway * 0.5 * top;
	UV.x = (INSTANCE_CUSTOM.x + UV.x) * 0.25;
	NORMAL = vec3(0.0, 1.0, 0.0);
}

void fragment() {
	vec4 color = texture(grass, UV);
	ALBEDO = color.rgb * tint;
	ALPHA = color.a;
	ALPHA_SCISSOR_THRESHOLD = 0.4;
	ROUGHNESS = 0.9;
	SPECULAR = 0.1;
	BACKLIGHT = vec3(0.25, 0.3, 0.1);
}
