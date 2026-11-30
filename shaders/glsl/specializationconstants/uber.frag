#version 450

layout (binding = 1) uniform sampler2D samplerColorMap;
layout (binding = 2) uniform sampler2D samplerDiscard;

layout (location = 0) in vec3 inNormal;
layout (location = 1) in vec3 inColor;
layout (location = 2) in vec2 inUV;
layout (location = 3) in vec3 inViewVec;
layout (location = 4) in vec3 inLightVec;

layout (location = 0) out vec4 outFragColor;


layout (constant_id = 0) const int LIGHT_MODEL = 0;
layout (constant_id = 1) const float PARAM_TOON_DESATURATION = 0.0;

void main()
{
	switch(LIGHT_MODEL)
	{
		// phong
		case 0: 
		{
			vec3 ambient = inColor * vec3(0.25);
			vec3 Normal = normalize(inNormal);
			vec3 Light = normalize(inLightVec);
			vec3 View = normalize(inViewVec);
			vec3 Reflection = reflect(-Light, Normal);
			vec3 diffuse = max(dot(Normal, Light), 0.0) * inColor;
			vec3 specular = pow(max(dot(Reflection, View), 0.0), 32.0) * vec3(0.75);
			outFragColor = vec4(ambient + diffuse * 1.75 + specular, 1.0);
			break;
		}
		// toon
		case 1:
		{
			vec3 Normal = normalize(inNormal);
			vec3 Light = normalize(inLightVec);
			
			float intensity = dot(Normal, Light);

			vec3 color;

			if(intensity > 0.98)
			{
				color = inColor * 1.5;
			}
			else if(intensity > 0.9)
			{
				color = inColor * 1.0;
			}
			else if(intensity > 0.5)
			{
				color = inColor * 0.6;
			}
			else if(intensity > 0.25)
			{
				color = inColor * 0.4;
			}
			else
			{
				color = inColor * 0.2;
			}

			color = vec3(mix(color, vec3(dot(vec3(0.2126,0.7152,0.0722), color)), PARAM_TOON_DESATURATION));
			outFragColor.rgb = color;
			break;
		}
		// textured
		case 2:
		{
			vec4 color = texture(samplerColorMap, inUV).rraa;

			vec3 ambient = color.rgb * vec3(0.25) * inColor;
			vec3 Normal = normalize(inNormal);
			vec3 Light = normalize(inLightVec);
			vec3 View = normalize(inViewVec);
			vec3 Reflection = reflect(-Light, Normal);
			vec3 diffuse = max(dot(Normal, Light), 0.0) * color.rgb;
			float specular = pow(max(dot(Reflection, View), 0.0), 32.0) * color.a;
			outFragColor = vec4(ambient + diffuse + vec3(specular), 1.0);
			break;
		}

	}
}