#type vertex
#version 450 core

layout(location = 0) in vec2 a_Position;
layout(location = 0) out vec2 v_UV;

void main()
{
	v_UV = a_Position * 0.5f + 0.5f;
	gl_Position = vec4(a_Position, 0.999999f, 1.0f);
}

#type fragment
#version 450 core

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out int ID;

layout(std140, binding = 20) uniform SkyAtmosphereBuffer
{
	mat4 u_SkyInverseViewProjection;
	vec4 u_SkyCameraPosition;
	vec4 u_SkyZenithColor;
	vec4 u_SkyHorizonColor;
	vec4 u_SkyGroundColor;
	vec4 u_SkySunDirectionAndIntensity;
	vec4 u_SkyParameters;
};

void main()
{
	vec2 ndc = v_UV * 2.0f - 1.0f;
	vec4 farPoint = u_SkyInverseViewProjection * vec4(ndc, 1.0f, 1.0f);
	vec3 worldPoint = farPoint.xyz / max(abs(farPoint.w), 0.000001f) * sign(farPoint.w);
	vec3 viewDirection = normalize(worldPoint - u_SkyCameraPosition.xyz);
	vec3 sunDirection = normalize(u_SkySunDirectionAndIntensity.xyz);

	float elevation = viewDirection.y;
	float horizonBlend = smoothstep(-0.12f, 0.72f, elevation);
	vec3 skyColor = mix(u_SkyHorizonColor.rgb, u_SkyZenithColor.rgb, horizonBlend);
	if (elevation < 0.0f)
		skyColor = mix(u_SkyGroundColor.rgb, u_SkyHorizonColor.rgb, smoothstep(-0.18f, 0.0f, elevation));

	float sunAlignment = max(dot(viewDirection, sunDirection), 0.0f);
	float sunDisk = smoothstep(u_SkyParameters.y, 1.0f, sunAlignment) * u_SkyParameters.z;
	float sunGlow = pow(sunAlignment, 12.0f) * 0.12f;
	vec3 radiance = skyColor + u_SkySunDirectionAndIntensity.w * sunDisk + sunGlow * vec3(1.0f, 0.72f, 0.42f);
	vec3 mapped = vec3(1.0f) - exp(-max(radiance, vec3(0.0f)));
	FragColor = vec4(pow(mapped, vec3(1.0f / 2.2f)), 1.0f);
	ID = -1;
}
