#version 450

layout (binding = 1) uniform samplerCube samplerCubemap;

layout (location = 0) in vec3 inUVW;

layout (location = 0) out vec4 outFragColor;

void main()
{
	outFragColor = texture(samplerCubemap, inUVW);
}