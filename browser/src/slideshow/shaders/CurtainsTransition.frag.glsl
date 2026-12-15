#version 300 es
precision highp float;

#define M_PI 3.1415926535897932384626433832795

uniform sampler2D slideTexture;

in vec2 v_texturePosition;
in float v_material;
in float v_compression;
flat in float v_side;

out vec4 outColor;

// The number of folds on a curtain, the same as in the vertex shader.
const float folds = 8.0;

void main() {
	vec4 fragment = texture(slideTexture, v_texturePosition);
	float light = 1.0;
	if (v_side != 0.0) {
		// Where the curtain shows less of the slide than its material, the fabric is turned away
		// from the viewer, by the angle whose cosine is that ratio. The fabric turns one way, then
		// the other way within a fold.
		float unevenness = min(v_compression, 1.0 - v_compression);
		float phase = 2.0 * M_PI * folds * v_material;
		float facing = clamp(v_compression + unevenness * cos(2.0 * phase), 0.0, 1.0);
		float turned = sqrt(1.0 - facing * facing) * (sin(phase) >= 0.0 ? 1.0 : -1.0);
		// The two curtains are mirrored, so are their normals.
		vec3 normal = vec3(v_side * turned, 0.0, facing);

		// Light from the viewer, a little from the left. The light is relative to that of a flat
		// slide, so the curtain has exactly the colors of the slide while it is not gathered yet.
		const float ambient = 0.6;
		vec3 lightVector = normalize(vec3(-0.3, 0.0, 1.0));
		light = ambient + (1.0 - ambient) * max(dot(lightVector, normal), 0.0) / lightVector.z;
	}
	outColor = vec4(min(fragment.rgb * light, 1.0), 1.0);
}
