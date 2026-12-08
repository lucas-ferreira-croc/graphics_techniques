#version 450

layout (binding = 1) uniform samplerCube samplerColor;

layout (binding = 0) uniform UBO
{
	mat4 projection;
	mat4 model;
	mat4 inverseModel;
	float lodBias;
} ubo;

layout (location = 0) in vec3 inPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inViewVec;
layout (location = 3) in vec3 inLightVec;

layout (location = 0) out vec4 outFragColor;

void main()
{
	vec3 cameraIncident = normalize(inPos);


	vec3 cameraReflection = reflect(cameraIncident, normalize(inNormal));

	cameraReflection = vec3(ubo.inverseModel * vec4(cameraReflection, 0.0));

	// convert cubemap coordinates into vulkan coordinate space
	cameraReflection.xy *= -1.0;

	vec4 color = texture(samplerColor, cameraReflection, ubo.lodBias);

	vec3 Normal = normalize(inNormal);
	vec3 Light = normalize(inLightVec);
	vec3 View = normalize(inViewVec);
	vec3 Reflection = reflect(-Light, Normal);

	vec3 ambient = vec3(0.5) * color.rgb;
	vec3 diffuse = max(dot(Normal, Light), 0.0) * vec3(1.0);
	vec3 specular = pow(max(dot(Reflection, View), 0.0), 16.0) * vec3(0.5);

	outFragColor = vec4(ambient + diffuse * color.rgb + specular, 1.0);
}