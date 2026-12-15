#version 300 es
precision highp float;

#define M_PI 3.1415926535897932384626433832795

// x: the material coordinate across a curtain, from its outer edge (0) to the center line of the
// slide (1). y: from the top (0) to the bottom (1) of the slide. z: which part of the slide this is:
// -1 for the left curtain, 1 for the right curtain, 0 for the entering slide, which stays flat.
in vec3 a_vertex;

// How much of its half of the slide a curtain covers at the middle of its height, and how much more
// it covers at its bottom than at its top. The covered part can be below 0: the curtain is then
// pulled out of the slide, past its outer edge.
uniform float u_width;
uniform float u_hem;

out vec2 v_texturePosition;
// The material coordinate and how much the curtain is gathered there, for the shading of the folds.
out float v_material;
out float v_compression;
flat out float v_side;

// The number of folds on a curtain.
const float folds = 8.0;
// A curtain is gathered to this fraction of its width at most. If it covers less of the slide, the
// rest of it is pulled out of the slide.
const float minCompression = 0.45;

void main(void) {
	float material = a_vertex.x;
	float v = a_vertex.y;
	float side = a_vertex.z;
	v_material = material;
	v_side = side;
	if (side == 0.0) {
		v_texturePosition = vec2(material, v);
		v_compression = 1.0;
		gl_Position = vec4(2.0 * material - 1.0, 1.0 - 2.0 * v, 0.0, 1.0);
		return;
	}

	// The hem swings, so the curtain covers a different part of the slide at its bottom than at
	// its top. Each row of the curtain is only gathered horizontally, rows stay at their place.
	float width = min(u_width + u_hem * (v - 0.5), 1.0);
	// A smooth maximum of the width and the minimal compression, so there is no kink in the curtain
	// at the row where it starts to leave the slide.
	const float softness = 0.1;
	float compression = min(0.5 * (width + minCompression
		+ sqrt((width - minCompression) * (width - minCompression) + softness * softness)), 1.0);
	// The folds gather the material unevenly: faces turned to the viewer show more of the slide,
	// steep faces less. On average a row is still gathered by the compression.
	float unevenness = min(compression, 1.0 - compression);
	float x = compression * material
		+ unevenness * sin(4.0 * folds * M_PI * material) / (4.0 * folds * M_PI)
		- (compression - width);

	v_compression = compression;
	v_texturePosition = vec2(side < 0.0 ? 0.5 * material : 1.0 - 0.5 * material, v);
	// x is the distance from the outer edge of the slide, in units of half slide width.
	gl_Position = vec4(side * (1.0 - x), 1.0 - 2.0 * v, 0.0, 1.0);
}
