$input aPosition, aNormal
$output vNormal, vLocal, vDetail

#include <bgfx_shader.sh>

uniform mat4 u_viewProjection;
uniform mat4 u_model;
uniform mat4 u_normalMatrix; // mat4 slot; only the upper 3x3 is meaningful
uniform vec4 u_baseColour;
uniform vec4 u_highlightColour;
uniform vec4 u_parameters; // xyz = per-material parameters[0..2]; w = material selector
uniform vec4 u_globals;    // x = timeSeconds, y = drive, z = glow, w = textureWeights[2]
uniform vec4 u_lightDirection; // xyz = light dir, w = textureWeights[1]

void main()
{
	vec3 p = aPosition.xyz;

	vLocal = aPosition.xy;
	vDetail = length(aPosition.xy);

	uint material = uint(u_parameters.w + 0.5);

	if (material == 1u) {
		// tapePack: radius interpolates between parameters.x and parameters.y along the ribbon's
		// Z position, so the tape expands/contracts with the ribbon parameter.
		float radius = mix(u_parameters.x, u_parameters.y, aPosition.z);
		p = vec3(aPosition.xy * radius, aPosition.w);
		vDetail = aPosition.z;
	} else if (material == 2u) {
		// ribbon: travel along the ribbon parameter W, with a small flutter-driven ripple on the
		// surface. parameters.x holds uFlutter (amplitude) in the Metal/contract sense.
		float t = aPosition.w;
		float envelope = t * (1.0 - t) * 4.0;
		p.z += sin(t * 11.0 - u_globals.x * 6.0) * u_parameters.x * 0.030 * envelope;
		p.y += sin(t * 7.0 + u_globals.x * 4.0) * u_parameters.x * 0.026 * envelope;
		vDetail = t * 40.0;
	}

	vNormal = normalize(mul(u_normalMatrix, vec4(aNormal, 0.0)).xyz);
	gl_Position = mul(u_viewProjection, mul(u_model, vec4(p, 1.0)));
}
