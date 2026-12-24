// Basic Texture Shader
#type vertex
#version 450 core


layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;
layout(location = 4) in float a_TilingFactor;
layout(location = 5) in vec3 a_Normal;
layout(location = 6) in float a_Roughness;
layout(location = 7) in float a_Metallic;
layout(location = 8) in float a_AO;
layout(location = 9) in int a_EntityID;
layout(location = 10) in vec3 a_Tangent;
layout(location = 11) in vec3 a_Bitangent;

layout(std140, binding = 2) uniform ModelBuffer
{
	mat4 u_Model;
};

layout(std140, binding = 0) uniform CameraBuffer
{
	mat4 u_ViewProjection;
	mat4 u_View;
	vec4 u_CameraPosition;
};

struct VertexOutput
{
	vec4 Color;
	vec3 Normal;
	vec3 Tangent;
	vec3 Bitangent;
	vec2 TexCoord;
	float TilingFactor;
};

struct Material
{
	float Roughness;
	float Metallic;
	float AO;
};

layout (location = 0) out vec3 Pos;
layout (location = 8) out float v_CameraDepth;
layout (location = 4) out flat float v_TexIndex;
layout (location = 5) out flat int v_EntityID;
layout (location = 6) out vec3 v_CameraPosition;
layout (location = 10) out VertexOutput Output;
layout (location = 19) out Material MaterialOutput;

void main()
{
	Output.Color = a_Color;
	Output.TexCoord = a_TexCoord;
	v_TexIndex = a_TexIndex;
	Output.TilingFactor = a_TilingFactor;
	v_EntityID = a_EntityID;
	mat3 normalMatrix = mat3(transpose(inverse(u_Model)));
	Output.Normal = normalize(normalMatrix * a_Normal);
	Output.Tangent = mat3(u_Model) * a_Tangent;
	Output.Bitangent = mat3(u_Model) * a_Bitangent;
	MaterialOutput.Roughness = a_Roughness;
	MaterialOutput.AO = a_AO;
	MaterialOutput.Metallic = a_Metallic;

	v_CameraPosition = u_CameraPosition.xyz;

	vec4 worldPosition = u_Model * vec4(a_Position, 1.0f);
	Pos = worldPosition.xyz;
	v_CameraDepth = -(u_View * worldPosition).z;
	gl_Position = u_ViewProjection * worldPosition;
}

#type fragment
#version 450 core

#include "phaos_interface.glsl"

layout(location = 0) out vec4 FragColor;
layout(location = 1) out int ID;


struct VertexOutput
{
	vec4 Color;
	vec3 Normal;
	vec3 Tangent;
	vec3 Bitangent;
	vec2 TexCoord;
	float TilingFactor;
};

struct Material
{
	float Roughness;
	float Metallic;
	float AO;
};

layout (location = 0) in vec3 Pos;
layout (location = 8) in float v_CameraDepth;
layout (location = 4) in flat float v_TexIndex;
layout (location = 5) in flat int v_EntityID;
layout (location = 6) in vec3 v_CameraPosition;
layout (location = 10) in VertexOutput Output;
layout (location = 19) in Material MaterialOutput;

const int MAX_LIGHTS = 16;
const float PI = 3.14159265359;

layout(std140, binding = 1) uniform LightBuffer
{
	vec4 u_PointPositions[MAX_LIGHTS];
	vec4 u_PointColors[MAX_LIGHTS];
	ivec4 u_PointTemperatureAndMode[MAX_LIGHTS];
	vec4 u_DirectionalDirections[MAX_LIGHTS];
	vec4 u_DirectionalColors[MAX_LIGHTS];
	ivec4 u_DirectionalTemperatureAndMode[MAX_LIGHTS];
	ivec4 u_LightCounts;
};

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

layout(std140, binding = 3) uniform ShadowDataBuffer
{
	mat4 u_LightViewProjection[4];
	ivec4 u_ShadowSettings;
	vec4 u_ShadowParameters;
	vec4 u_PointPositionAndRange;
	vec4 u_CascadeSplits;
	vec4 u_CascadeParameters[4];
};

layout (binding = 0) uniform sampler2D u_Texture;
layout (binding = 1) uniform sampler2D u_NormalMap;
layout (binding = 2) uniform sampler2D u_ORM;
layout (binding = 3) uniform sampler2DArrayShadow u_ShadowMap;
layout (binding = 4) uniform samplerCubeArrayShadow u_PointShadowMap;


float DistributionGGX(vec3 N, vec3 H, float roughness);
vec3 SpecularFresnel(float VdotH, vec3 F0);
float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness);
float GeometrySchlickGGX(float NdotV, float roughness);
float CalculateShadowVisibility(vec3 normal, vec3 lightDirection, int cascadeIndex);
float CalculatePointShadowVisibility(vec3 worldPosition, vec3 normal, vec3 lightPosition, int lightIndex);
vec3 KelvinToLinearRBG(int temperature);

void main()
{
	vec2 UV = Output.TexCoord * Output.TilingFactor;
	vec4 albedo = texture(u_Texture, UV) * Output.Color;
	vec3 orm = texture(u_ORM, UV).rgb;
	float ao = mix(1.0f, orm.r, MaterialOutput.AO);
	float roughness = clamp(orm.g * MaterialOutput.Roughness, 0.1f, 1.0f);
	float metallic = clamp(orm.b * MaterialOutput.Metallic, 0.0f, 1.0f);

	vec3 N = normalize(Output.Normal);
	if (!gl_FrontFacing)
		N = -N;
	vec3 geometricNormal = N;

	if (dot(Output.Tangent, Output.Tangent) > 0.000001f && dot(Output.Bitangent, Output.Bitangent) > 0.000001f)
	{
		vec3 tangentNormal = normalize(texture(u_NormalMap, UV).rgb * 2.0f - 1.0f);
		mat3 TBN = mat3(normalize(Output.Tangent), normalize(Output.Bitangent), N);
		N = normalize(TBN * tangentNormal);
	}

	vec3 V = normalize(v_CameraPosition - Pos);
	vec3 F0 = mix(vec3(0.04f), albedo.rgb, metallic);
	vec3 Lo = vec3(0.0f);

	for (int i = 0; i < u_LightCounts.x; ++i)
	{
		vec3 toLight = u_PointPositions[i].xyz - Pos;
		float distanceSquared = max(dot(toLight, toLight), 0.01f);
		vec3 L = toLight * inversesqrt(distanceSquared);
		float NdotL = max(dot(N, L), 0.0f);
		if (NdotL <= 0.0f)
			continue;

		vec3 H = normalize(V + L);
		float NdotV = max(dot(N, V), 0.0f);
		vec3 F = SpecularFresnel(max(dot(H, V), 0.0f), F0);
		float NDF = DistributionGGX(N, H, roughness);
		float G = GeometrySmith(N, V, L, roughness);
		vec3 specular = (NDF * G * F) / max(4.0f * NdotV * NdotL, 0.0001f);
		vec3 kD = (vec3(1.0f) - F) * (1.0f - metallic);
		vec3 currentLightColor = u_PointTemperatureAndMode[i].y != 0
			? KelvinToLinearRBG(u_PointTemperatureAndMode[i].x) : u_PointColors[i].rgb;
		vec3 radiance = currentLightColor * u_PointPositions[i].w / distanceSquared;
		float visibility = u_ShadowSettings.w != 0
			? CalculatePointShadowVisibility(Pos, geometricNormal, u_PointPositions[i].xyz, i) : 1.0f;
		Lo += (kD * albedo.rgb / PI + specular) * radiance * NdotL * ao * visibility;
	}

	for (int i = 0; i < u_LightCounts.y; ++i)
	{
		vec3 L = normalize(-u_DirectionalDirections[i].xyz);
		float NdotL = max(dot(N, L), 0.0f);
		if (NdotL <= 0.0f)
			continue;

		vec3 H = normalize(V + L);
		float NdotV = max(dot(N, V), 0.0f);
		vec3 F = SpecularFresnel(max(dot(H, V), 0.0f), F0);
		float NDF = DistributionGGX(N, H, roughness);
		float G = GeometrySmith(N, V, L, roughness);
		vec3 specular = (NDF * G * F) / max(4.0f * NdotV * NdotL, 0.0001f);
		vec3 kD = (vec3(1.0f) - F) * (1.0f - metallic);
		vec3 currentLightColor = u_DirectionalTemperatureAndMode[i].y != 0
			? KelvinToLinearRBG(u_DirectionalTemperatureAndMode[i].x) : u_DirectionalColors[i].rgb;
		vec3 radiance = currentLightColor * u_DirectionalDirections[i].w;
		int cascadeIndex = 0;
		while (cascadeIndex < 3 && v_CameraDepth > u_CascadeSplits[cascadeIndex])
			++cascadeIndex;
		float visibility = (u_ShadowSettings.x != 0 && i == u_ShadowSettings.y)
			? CalculateShadowVisibility(geometricNormal, L, cascadeIndex) : 1.0f;
		// Diffuse is albedo-modulated; the specular BRDF is not.
		Lo += (kD * albedo.rgb / PI + specular) * radiance * NdotL * ao * visibility;
	}

	vec3 skyIrradiance;
	if (N.y >= 0.0f)
		skyIrradiance = mix(u_SkyHorizonColor.rgb, u_SkyZenithColor.rgb, smoothstep(0.0f, 1.0f, N.y));
	else
		skyIrradiance = mix(u_SkyHorizonColor.rgb, u_SkyGroundColor.rgb, smoothstep(0.0f, 1.0f, -N.y));
	Lo += albedo.rgb * skyIrradiance * (u_SkyParameters.x / PI) * (1.0f - metallic) * ao;

	if (IsPhaosEnabled())
		Lo += (1.0f - metallic) * EvaluatePhaosIrradiance(Pos, N) * GetPhaosIntensity();

	// Stable equivalent of (exp(Lo) - 1) / exp(Lo), avoiding HDR overflow.
	vec3 mappedColor = vec3(1.0f) - exp(-max(Lo, vec3(0.0f)));
	vec3 finalColor = clamp(mappedColor, vec3(0.0f), vec3(1.0f));
	FragColor = vec4(pow(finalColor, vec3(1.0f / 2.2f)), albedo.a);

	ID = v_EntityID;
}

float SampleDirectionalCascadeShadow(int cascadeIndex, vec3 normal, vec3 lightDirection)
{
    vec4 shadowPosition = u_LightViewProjection[cascadeIndex] * vec4(Pos, 1.0f);
    vec3 projected = shadowPosition.xyz / max(abs(shadowPosition.w), 0.000001f) * sign(shadowPosition.w);
    vec3 shadowCoord = projected * 0.5f + 0.5f;
    if (shadowCoord.z <= 0.0f || shadowCoord.z >= 1.0f
        || shadowCoord.x <= 0.0f || shadowCoord.x >= 1.0f
        || shadowCoord.y <= 0.0f || shadowCoord.y >= 1.0f)
        return 1.0f;

    const vec2 poissonDisk[16] = vec2[](
        vec2(-0.94201624f, -0.39906216f), vec2(0.94558609f, -0.76890725f),
        vec2(-0.09418410f, -0.92938870f), vec2(0.34495938f, 0.29387760f),
        vec2(-0.91588581f, 0.45771432f), vec2(-0.81544232f, -0.87912464f),
        vec2(-0.38277543f, 0.27676845f), vec2(0.97484398f, 0.75648379f),
        vec2(0.44323325f, -0.97511554f), vec2(0.53742981f, -0.47373420f),
        vec2(-0.26496911f, -0.41893023f), vec2(0.79197514f, 0.19090188f),
        vec2(-0.24188840f, 0.99706507f), vec2(-0.81409955f, 0.91437590f),
        vec2(0.19984126f, 0.78641367f), vec2(0.50733113f, 0.55020022f)
    );

    vec4 cascadeParameters = u_CascadeParameters[cascadeIndex];
    float normalLight = clamp(dot(normal, lightDirection), 0.0f, 1.0f);
    float worldBias = cascadeParameters.y * mix(3.5f, 1.25f, normalLight);
    float depthBias = worldBias * cascadeParameters.x;
    vec2 texelSize = 1.0f / vec2(textureSize(u_ShadowMap, 0).xy);
    float rotation = fract(sin(dot(Pos.xz, vec2(12.9898f, 78.233f))) * 43758.5453f) * 6.2831853f;
    mat2 rotationMatrix = mat2(cos(rotation), -sin(rotation), sin(rotation), cos(rotation));

    float visibility = 0.0f;
    for (int sampleIndex = 0; sampleIndex < 16; ++sampleIndex)
    {
        vec2 offset = rotationMatrix * poissonDisk[sampleIndex] * 2.0f;
        visibility += texture(u_ShadowMap, vec4(shadowCoord.xy + offset * texelSize,
            float(cascadeIndex), shadowCoord.z - depthBias));
    }
    return visibility * (1.0f / 16.0f);
}

float CalculateShadowVisibility(vec3 normal, vec3 lightDirection, int cascadeIndex)
{
    float visibility = SampleDirectionalCascadeShadow(cascadeIndex, normal, lightDirection);

    // Blend over a narrow overlap shared by adjacent cascades to hide split seams.
    if (cascadeIndex > 0)
    {
        float split = u_CascadeSplits[cascadeIndex - 1];
        float previousSplit = cascadeIndex > 1 ? u_CascadeSplits[cascadeIndex - 2] : 0.1f;
        float currentSplit = u_CascadeSplits[cascadeIndex];
        float blendWidth = 0.05f * min(split - previousSplit, currentSplit - split);
        if (v_CameraDepth < split + blendWidth)
        {
            float blend = smoothstep(split - blendWidth, split + blendWidth, v_CameraDepth);
            float previousVisibility = SampleDirectionalCascadeShadow(cascadeIndex - 1, normal, lightDirection);
            visibility = mix(previousVisibility, visibility, blend);
            return visibility;
        }
    }

    if (cascadeIndex < 3)
    {
        float split = u_CascadeSplits[cascadeIndex];
        float previousSplit = cascadeIndex > 0 ? u_CascadeSplits[cascadeIndex - 1] : 0.1f;
        float nextSplit = cascadeIndex < 2 ? u_CascadeSplits[cascadeIndex + 1] : split + (split - previousSplit);
        float blendWidth = 0.05f * min(split - previousSplit, nextSplit - split);
        if (v_CameraDepth > split - blendWidth)
        {
            float blend = smoothstep(split - blendWidth, split + blendWidth, v_CameraDepth);
            float nextVisibility = SampleDirectionalCascadeShadow(cascadeIndex + 1, normal, lightDirection);
            visibility = mix(visibility, nextVisibility, blend);
        }
    }
    return visibility;
}

float CalculatePointShadowVisibility(vec3 worldPosition, vec3 normal, vec3 lightPosition, int lightIndex)
{
    vec3 fromLight = worldPosition - lightPosition;
    float distanceToSurface = length(fromLight);
    float farPlane = max(u_PointPositionAndRange.w, 0.001f);
    if (distanceToSurface >= farPlane)
        return 1.0f;

    vec3 lightToSurface = fromLight / max(distanceToSurface, 0.0001f);
    float normalFacing = max(dot(normal, -lightToSurface), 0.0f);
    float faceResolution = float(textureSize(u_PointShadowMap, 0).x);
    float texelWorldSize = (2.0f * distanceToSurface) / faceResolution;
    float worldBias = max(0.02f, texelWorldSize * (0.5f + 1.5f * (1.0f - normalFacing)));
    float compareDepth = distanceToSurface / farPlane - worldBias / farPlane;

    // Filter in angular space. Cube-array hardware performs face selection for
    // every tap, so samples remain continuous when the kernel crosses a face seam.
    vec3 referenceUp = abs(lightToSurface.y) < 0.95f
        ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
    vec3 tangent = normalize(cross(referenceUp, lightToSurface));
    vec3 bitangent = normalize(cross(lightToSurface, tangent));
    float angularRadius = 1.75f / faceResolution;

    const vec2 poissonDisk[12] = vec2[](
        vec2(-0.326f, -0.406f), vec2(-0.840f, -0.074f),
        vec2(-0.696f, 0.457f), vec2(-0.203f, 0.621f),
        vec2(0.962f, -0.195f), vec2(0.473f, -0.480f),
        vec2(0.519f, 0.767f), vec2(0.185f, -0.893f),
        vec2(0.507f, 0.064f), vec2(0.896f, 0.412f),
        vec2(-0.322f, 0.920f), vec2(-0.792f, -0.598f)
    );

    float visibility = 0.0f;
    for (int sampleIndex = 0; sampleIndex < 12; ++sampleIndex)
    {
        vec2 offset = poissonDisk[sampleIndex] * angularRadius;
        vec3 sampleDirection = normalize(lightToSurface + tangent * offset.x + bitangent * offset.y);
        visibility += texture(u_PointShadowMap, vec4(sampleDirection, float(lightIndex)), compareDepth);
    }
    return visibility * (1.0f / 12.0f);
}

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness*roughness;
    float a2 = a*a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH*NdotH;

    float nom   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / denom;
}

vec3 SpecularFresnel(float VdotH, vec3 F0)
{
	float exponent = (-5.55473f * VdotH - 6.98316f ) * VdotH;
	return F0 + (1.0f - F0) * pow(2.0f, exponent);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;

    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / denom;
}
// ----------------------------------------------------------------------------
float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}

vec3 KelvinToLinearRBG(int temperature)
{
	  // Clamp temperature to valid approximation range
	float temp = clamp(float(temperature), 1000.0, 40000.0) / 100.0;
	vec3 color;

    // Red
    if (temp <= 66.0) {
        color.r = 255.0;
    } else {
        color.r = temp - 60.0;
        color.r = 329.698727446 * pow(color.r, -0.1332047592);
        color.r = clamp(color.r, 0.0, 255.0);
    }

    // Green
    if (temp <= 66.0) {
        color.g = temp;
        color.g = 99.4708025861 * log(color.g) - 161.1195681661;
        color.g = clamp(color.g, 0.0, 255.0);
    } else {
        color.g = temp - 60.0;
        color.g = 288.1221695283 * pow(color.g, -0.0755148492);
        color.g = clamp(color.g, 0.0, 255.0);
    }

    // Blue
    if (temp >= 66.0) {
        color.b = 255.0;
    } else if (temp <= 19.0) {
        color.b = 0.0;
    } else {
        color.b = temp - 10.0;
        color.b = 138.5177312231 * log(color.b) - 305.0447927307;
        color.b = clamp(color.b, 0.0, 255.0);
    }

    // Normalize from [0, 255] to [0.0, 1.0] (sRGB)
    color /= 255.0;

    // Convert from sRGB to Linear RGB for PBR lighting
    return pow(color, vec3(2.2));
}