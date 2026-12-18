#version 450

layout ( location = 0) in vec3 inNormal;
layout ( location = 1) in vec3 inColor;
layout ( location = 2) in vec3 inWorldPos;

layout ( location = 0) out vec4 outPosition;
layout ( location = 1) out vec4 outNormal;
layout ( location = 2) out vec4 outAlbedo;

layout (constant_id = 0) const float NEAR_PLANE = 0.1;
layout (constant_id = 1) const float FAR_PLANE = 256.0;


float linearDepth(float depth)
{
	float z = depth * 2.0 - 1.0;
	return (2.0 * NEAR_PLANE * FAR_PLANE) / (FAR_PLANE + NEAR_PLANE - z * (FAR_PLANE - NEAR_PLANE));
}

void main()
{
	outPosition = vec4(inWorldPos, 1.0);

	vec3 Normal = normalize(inNormal);
	Normal.y = -Normal.y;
	outNormal = vec4(Normal, 1.0);

	outAlbedo.rgb = inColor;

	// store linearized depth in alpha component
	outPosition.a = linearDepth(gl_FragCoord.z);

	// write color attachment to avoid undefined behaviours (validation error
}