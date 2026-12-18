#version 450

layout(binding = 1) uniform sampler2D samplerPositionDepth;
layout(binding = 2) uniform sampler2D samplerTexture;

layout (location = 0) in vec3 inColor;
layout (location = 1) in vec2 inUV;

layout (location = 0) out vec4 outColor;

layout (constant_id = 0) const float NEAR_PLANE = 0.1;
layout (constant_id = 1) const float FAR_PLANE = 256.0;

float linearDepth(float depth)
{
	float z = depth * 2.0 - 1.0;
	return (2.0 * NEAR_PLANE * FAR_PLANE) / (FAR_PLANE + NEAR_PLANE - z * (FAR_PLANE - NEAR_PLANE));
}

void main()
{
	// sample depth from deferred depth buffer and discard if obscured
	float depth = texelFetch(samplerPositionDepth, ivec2(gl_FragCoord.xy), 0).a;

	// save the sampled texture color before discarding
	// this is to avoid implicit derivatives in non uniform control flow

	vec4 sampledColor = texture(samplerTexture, inUV);
	if((depth != 0.0) && (linearDepth(gl_FragCoord.z) > depth))
	{
		discard;
	}
	outColor = sampledColor; 
}
