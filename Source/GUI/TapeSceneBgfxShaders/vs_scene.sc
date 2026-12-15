$input a_position, a_normal
$output vNormal, vLocal, vDetail

#include <bgfx_shader.sh>

uniform mat4 u_viewProjection;
// u_model is already declared by bgfx_shader.sh as a bone matrix array;
// redeclaring it here is a hard D3DCompile error (X3003).
uniform mat4 u_normalMatrix; // mat4 slot; only the upper 3x3 is meaningful
uniform vec4 u_baseColour;
uniform vec4 u_highlightColour;
uniform vec4 u_parameters; // xyz = per-material parameters[0..2]; w = material selector
uniform vec4 u_globals;    // x = timeSeconds, y = drive, z = glow, w = textureWeights[2]
uniform vec4 u_lightDirection; // xyz = light dir, w = textureWeights[1]

void main()
{
	vec3 p = a_position.xyz;

	vLocal = a_position.xy;
	vDetail = length(a_position.xy);

	uint material = uint(u_parameters.w + 0.5);

	if (material == 1u) {
		// tapePack: radius interpolates between parameters.x and parameters.y along the ribbon's
		// Z position, so the tape expands/contracts with the ribbon parameter.
		float radius = mix(u_parameters.x, u_parameters.y, a_position.z);
		p = vec3(a_position.xy * radius, a_position.w);
		vDetail = a_position.z;
	} else if (material == 2u) {
		// ribbon: travel along the ribbon parameter W, with a small flutter-driven ripple on the
		// surface. parameters.x holds uFlutter (amplitude) in the Metal/contract sense.
		float t = a_position.w;
		float envelope = t * (1.0 - t) * 4.0;
		p.z += sin(t * 11.0 - u_globals.x * 6.0) * u_parameters.x * 0.030 * envelope;
		p.y += sin(t * 7.0 + u_globals.x * 4.0) * u_parameters.x * 0.026 * envelope;
		vDetail = t * 40.0;
	}

	vNormal = normalize(mul(u_normalMatrix, vec4(a_normal, 0.0)).xyz);
	// u_model from bgfx_shader.sh is a bone matrix array; element 0 is this draw's model matrix.
	gl_Position = mul(u_viewProjection, mul(u_model[0], vec4(p, 1.0)));
}
