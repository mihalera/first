$input vNormal, vLocal, vDetail

#include <bgfx_shader.sh>

uniform vec4 u_baseColour;
uniform vec4 u_highlightColour;
uniform vec4 u_parameters; // xyz = per-material parameters[0..2]; w = material selector
uniform vec4 u_globals;    // x = timeSeconds, y = drive, z = glow, w = textureWeights[2]
uniform vec4 u_lightDirection; // xyz = light dir, w = textureWeights[1]

// Simple GL-style procedural noise helpers, mirroring the Metal helpers exactly.
float hash2(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float valueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash2(i), hash2(i + vec2(1.0, 0.0)), u.x),
	           mix(hash2(i + vec2(0.0, 1.0)), hash2(i + vec2(1.0, 1.0)), u.x), u.y);
}

void main()
{
	uint material = uint(u_parameters.w + 0.5);
	vec3 n = normalize(vNormal);
	vec3 l = normalize(u_lightDirection.xyz);
	vec3 eye = vec3(0.0, 0.0, 1.0);
	vec3 h = normalize(l + eye);
	float diffuse = max(dot(n, l), 0.0);
	float specular = pow(max(dot(n, h), 0.0), 38.0);
	float rim = pow(1.0 - max(dot(n, eye), 0.0), 3.0);

	vec3 colour = u_baseColour.rgb * (0.20 + 0.90 * diffuse);
	colour += u_highlightColour.rgb * specular * 0.70;
	colour += u_highlightColour.rgb * rim * (0.10 + 0.50 * u_globals.z);

	// Tape-like texture for the grouped tape/pack materials (material 0..2 in bgfx indexing
	// matches the Metal grouping this shader was derived from).
	if (material <= 2u) {
		vec3 tapeTextureWeights = vec3(u_globals.w, u_lightDirection.w, u_parameters.z);
		float grain = (hash2(vLocal * 7.5) - 0.5) * tapeTextureWeights.x;
		float shimmer = (hash2(vLocal * 40.0 + vec2(0.0, u_globals.x * 6.0)) - 0.5)
		              * tapeTextureWeights.y;
		float wear = (1.0 - valueNoise(vLocal * 4.0)) * tapeTextureWeights.z;
		colour += grain + shimmer - wear;
		colour = mix(colour, u_highlightColour.rgb, 0.20 * u_globals.y)
		         * (1.0 + 0.30 * u_globals.y);
		float band = 0.88 + 0.12 * smoothstep(0.18, 0.50, abs(fract(vDetail) - 0.5));
		gl_FragColor = vec4(clamp(colour * band, 0.0, 1.0), 1.0);
		return;
	}

	vec2 face = vLocal;
	float grain = (hash2(face * 7.5) - 0.5) * u_globals.w;
	float shimmer = (hash2(face * 40.0 + vec2(0.0, u_globals.x * 6.0)) - 0.5)
	              * u_lightDirection.w;
	float wear = (1.0 - valueNoise(face * 4.0)) * u_parameters.z;

	if (material == 3u) {
		// controlPanel: base texture plus a panel-half-extent vignette.
		colour += grain + shimmer - wear;
		float brush = 0.965 + 0.035 * abs(fract(vLocal.y * 46.0) - 0.5) * 2.0;
		vec2 panelHalf = max(abs(u_parameters.xy), vec2_splat(0.0001));
		vec2 panelUv = face / panelHalf;
		colour *= 1.0 - 0.28 * smoothstep(0.35, 1.15, length(panelUv));
		gl_FragColor = vec4(clamp(colour * brush, 0.0, 1.0), 1.0);
		return;
	}

	if (material == 4u) {
		// knob: arc-based highlight around the disc, scaled by parameters.x (uArcAngle) and
		// modulated by the frame glow.
		colour += grain + shimmer - wear;
		float r = length(vLocal);
		float angle = atan2(vLocal.y, vLocal.x);
		float t = clamp((angle - u_parameters.x) / 0.30, 0.0, 1.0);
		float arc = smoothstep(0.70, 0.80, r) * (1.0 - smoothstep(0.90, 0.99, r));
		colour += u_highlightColour.rgb * arc * (1.0 - t) * (0.35 + 0.65 * u_globals.z);
		gl_FragColor = vec4(clamp(colour, 0.0, 1.0), 1.0);
		return;
	}

	if (material == 5u) {
		// key: panel-style texture plus a simple key-down darkening on parameters.y (uKeyDown).
		colour += grain + shimmer - wear;
		colour *= 1.0 - 0.35 * u_parameters.y;
		gl_FragColor = vec4(clamp(colour, 0.0, 1.0), 1.0);
		return;
	}

	// fallback solid-ish glow used for the one remaining material path in the Metal shader.
	gl_FragColor = vec4(u_highlightColour.rgb * u_parameters.x, 1.0);
}
