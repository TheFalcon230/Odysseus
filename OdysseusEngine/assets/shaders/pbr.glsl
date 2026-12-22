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
layout (binding = 31) uniform sampler3D u_PhaosRadiance[5];

layout(std140, binding = 8) uniform PhaosBuffer
{
	vec4 u_PhaosCascadeCenterAndExtent[5];
	vec4 u_PhaosSettings; // z = resolution
	ivec4 u_PhaosCascadeScrollOffset[5];
};

float DistributionGGX(vec3 N, vec3 H, float roughness);
vec3 SpecularFresnel(float VdotH, vec3 F0);
float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness);
float GeometrySchlickGGX(float NdotV, float roughness);
float CalculateShadowVisibility(vec3 normal, vec3 lightDirection, int cascadeIndex);
float CalculatePointShadowVisibility(vec3 worldPosition, vec3 normal, vec3 lightPosition, int lightIndex);
vec3 KelvinToLinearRBG(int temperature);
vec3 TracePhaosCone(vec3 origin, vec3 direction, float voxelSize);
vec3 SamplePhaosIrradiance(vec3 worldPosition, vec3 normal);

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
		Lo += (kD * albedo.rgb / PI + specular) * albedo.rgb * radiance * NdotL * ao * visibility;
	}

	if (u_PhaosSettings.y > 0.5f)
		Lo += (1.0f - metallic) * SamplePhaosIrradiance(Pos, N) * u_PhaosSettings.x;

	vec3 finalColor = (exp(Lo) - 1.0f) / exp(Lo);
	FragColor = vec4(pow(finalColor, vec3(1.0f / 2.2f)), albedo.a);
	//FragColor = vec4(SamplePhaosIrradiance(Pos, N), 1.0f);

	ID = v_EntityID;
}

float CalculateShadowVisibility(vec3 normal, vec3 lightDirection, int cascadeIndex)
{
    vec4 shadowPosition = u_LightViewProjection[cascadeIndex] * vec4(Pos, 1.0f);
    vec3 projected = shadowPosition.xyz / shadowPosition.w;
    vec3 shadowCoord = projected * 0.5f + 0.5f;
    if (shadowCoord.z <= 0.0f || shadowCoord.z >= 1.0f
        || shadowCoord.x < 0.0f || shadowCoord.x > 1.0f
        || shadowCoord.y < 0.0f || shadowCoord.y > 1.0f)
        return 1.0f;

    vec4 cascadeParameters = u_CascadeParameters[cascadeIndex];
    float worldSpaceBias = max(cascadeParameters.y * 3.0f * (1.0f - dot(normal, lightDirection)), cascadeParameters.y);
    float bias = worldSpaceBias * cascadeParameters.x;
    vec2 texelSize = 1.0f / vec2(textureSize(u_ShadowMap, 0).xy);
    float visibility = 0.0f;
    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
            visibility += texture(u_ShadowMap, vec4(shadowCoord.xy + vec2(x, y) * texelSize, float(cascadeIndex), shadowCoord.z - bias));
    }
    return visibility / 9.0f;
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
    float texelWorldSize = (2.0f * distanceToSurface) / float(textureSize(u_PointShadowMap, 0).x);
    float worldBias = max(0.02f, texelWorldSize * (0.5f + 1.5f * (1.0f - normalFacing)));
    float compareDepth = distanceToSurface / farPlane - worldBias / farPlane;
    return texture(u_PointShadowMap, vec4(lightToSurface, float(lightIndex)), compareDepth);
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

bool SamplePhaosCascade(vec3 worldPosition, int cascadeIndex, out vec4 voxel, out float voxelSize)
{
	ivec3 res = ivec3(max(int(u_PhaosSettings.z + 0.5f), 1));
	vec4 centerExtent = u_PhaosCascadeCenterAndExtent[cascadeIndex];
	voxelSize = (2.0f * centerExtent.w) / float(res.x);
	vec3 volumeMinimum = centerExtent.xyz - vec3(centerExtent.w);
	vec3 uvw = (worldPosition - volumeMinimum) / max(vec3(centerExtent.w * 2.0f), vec3(0.0001f));
	if (any(lessThan(uvw, vec3(0.0f))) || any(greaterThanEqual(uvw, vec3(1.0f))))
		return false;
	ivec3 windowCoord = clamp(ivec3(floor(uvw * vec3(res))), ivec3(0), res - 1);
	ivec3 store = (windowCoord + u_PhaosCascadeScrollOffset[cascadeIndex].xyz) % res;
	voxel = texelFetch(u_PhaosRadiance[cascadeIndex], store, 0);
	return true;
}

vec3 TracePhaosCone(vec3 origin, vec3 direction, float baseVoxelSize)
{
	vec3 radiance = vec3(0.0f);
	float transmittance = 1.0f;
	float distanceAlongCone = baseVoxelSize * 2.0f;
	for (int step = 0; step < 12 && transmittance > 0.05f; ++step)
	{
		vec3 worldPosition = origin + direction * distanceAlongCone;
		float coneRadius = max(distanceAlongCone * 0.25f, baseVoxelSize);
		float cascadeLod = clamp(log2(max(coneRadius / baseVoxelSize, 1.0f)), 0.0f, 4.0f);
		int fineCascade = int(floor(cascadeLod));
		int coarseCascade = min(fineCascade + 1, 4);
		float cascadeBlend = fract(cascadeLod);

		vec4 fineVoxel = vec4(0.0f);
		vec4 coarseVoxel = vec4(0.0f);
		float fineVoxelSize = baseVoxelSize * exp2(float(fineCascade));
		float coarseVoxelSize = baseVoxelSize * exp2(float(coarseCascade));
		bool hasFine = SamplePhaosCascade(worldPosition, fineCascade, fineVoxel, fineVoxelSize);
		bool hasCoarse = coarseCascade == fineCascade
			? hasFine
			: SamplePhaosCascade(worldPosition, coarseCascade, coarseVoxel, coarseVoxelSize);

		if (!hasFine && !hasCoarse)
		{
			bool found = false;
			for (int cascade = coarseCascade + 1; cascade < 5; ++cascade)
			{
				if (SamplePhaosCascade(worldPosition, cascade, fineVoxel, fineVoxelSize))
				{
					found = true;
					break;
				}
			}
			if (!found)
				break;
			coarseVoxel = fineVoxel;
			coarseVoxelSize = fineVoxelSize;
			hasFine = true;
			hasCoarse = true;
			cascadeBlend = 0.0f;
		}

		vec4 voxel = hasFine && hasCoarse ? mix(fineVoxel, coarseVoxel, cascadeBlend)
			: (hasFine ? fineVoxel : coarseVoxel);
		float voxelSize = hasFine && hasCoarse ? mix(fineVoxelSize, coarseVoxelSize, cascadeBlend)
			: (hasFine ? fineVoxelSize : coarseVoxelSize);
		if (voxel.a > 0.0f)
		{
			float previousTransmittance = transmittance;
			float lodWeight = clamp(voxelSize / max(coneRadius, voxelSize), 0.15f, 1.0f);
			float opacity = clamp(voxel.a * 0.5f * lodWeight, 0.0f, 0.95f);
			transmittance *= 1.0f - opacity;
			radiance += (previousTransmittance - transmittance) * voxel.rgb * lodWeight;
		}
		distanceAlongCone += max(voxelSize * 1.5f, distanceAlongCone * 0.65f);
	}
	return radiance;
}
vec3 SamplePhaosIrradiance(vec3 worldPosition, vec3 normal)
{
	float voxelSize = (2.0f * u_PhaosCascadeCenterAndExtent[0].w) / u_PhaosSettings.z;
	vec3 tangent = normalize(abs(normal.y) < 0.99f ? cross(normal, vec3(0.0f, 1.0f, 0.0f)) : cross(normal, vec3(1.0f, 0.0f, 0.0f)));
	vec3 bitangent = normalize(cross(normal, tangent));
	vec3 origin = worldPosition + normal * (voxelSize * 2.0f);
	vec3 irradiance = vec3(0.0f);
	irradiance += TracePhaosCone(origin, normalize(normal + tangent * 0.6f + bitangent * 0.6f), voxelSize);
	irradiance += TracePhaosCone(origin, normalize(normal - tangent * 0.6f + bitangent * 0.6f), voxelSize);
	irradiance += TracePhaosCone(origin, normalize(normal + tangent * 0.6f - bitangent * 0.6f), voxelSize);
	irradiance += TracePhaosCone(origin, normalize(normal - tangent * 0.6f - bitangent * 0.6f), voxelSize);
	return irradiance * 0.25f;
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