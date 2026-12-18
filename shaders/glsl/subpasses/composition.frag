#version 450

layout (binding = 0) uniform sampler2D inputPosition;
layout (binding = 1) uniform sampler2D inputNormal;
layout (binding = 2) uniform sampler2D inputAlbedo;

layout ( location = 0 ) in vec2 inUV;

layout (location = 0 ) out vec4 outColor;

struct Light
{
	vec4 position;
	vec3 color;
	float radius;
};

layout (std140, binding = 3) buffer LightsBuffer
{
	Light lights[];
};

void main()
{
	// read g buffer values 
	ivec2 texelCoord = ivec2(gl_FragCoord.xy);
	vec3 fragPos = texelFetch(inputPosition, texelCoord, 0).rgb;
	vec3 normal = texelFetch(inputNormal, texelCoord, 0).rgb;
	vec3 albedo = texelFetch(inputAlbedo, texelCoord, 0).rgb;

	#define ambient 0.05

	// ambient 
	vec3 fragColor = albedo.rgb * ambient;

	for(int i = 0; i < lights.length(); ++i)
	{
		vec3 light = lights[i].position.xyz - fragPos;
		float dist = length(light);

		light = normalize(light);
		float attenuation = lights[i].radius / (pow(dist, 3.0) + 1.0);

		vec3 Normal = normalize(normal);
		float NormalDotLight = max(0.0, dot(Normal,light));
		vec3 diffuse = lights[i].color * albedo.rgb * NormalDotLight * attenuation;

		fragColor += diffuse;
	}

	outColor = vec4(fragColor, 1.0);
}