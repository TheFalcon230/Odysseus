// Stable Phaos shader evaluation contract.
// Renderer materials call only these functions. The current backend's voxel
// clipmap sampling implementation is isolated in this shader module.
layout (binding = 31) uniform sampler3D u_PhaosRadiance[5];
layout (binding = 36) uniform sampler3D u_PhaosDirectionalRadiance[5];


layout(binding = 41) uniform sampler3D u_PhaosRegionalRadiance;
layout(binding = 42) uniform sampler3D u_PhaosRegionalDirectionalRadiance;
layout(binding = 43) uniform sampler3D u_PhaosRegionalBounce;
struct PhaosRegionalBrickEntry { vec4 OriginAndVoxelSize; ivec4 AtlasOriginAndLOD; };
layout(std140, binding = 13) uniform PhaosRegionalBuffer
{
    ivec4 u_PhaosRegionalSettings;
    PhaosRegionalBrickEntry u_PhaosRegionalBricks[128];
};
bool SamplePhaosRegional(vec3 worldPosition, out vec4 radiance, out vec4 directional, out float voxelSize)
{
    radiance = vec4(0.0);
    directional = vec4(0.0);
    voxelSize = 0.0;
    float bestSize = 1e30;
    int count = clamp(u_PhaosRegionalSettings.x, 0, 128);
    int resolution = max(u_PhaosRegionalSettings.y, 1);
    for (int i = 0; i < count; ++i)
    {
        PhaosRegionalBrickEntry brick = u_PhaosRegionalBricks[i];
        float size = brick.OriginAndVoxelSize.w;
        if (size <= 0.0 || size >= bestSize) continue;
        vec3 local = (worldPosition - brick.OriginAndVoxelSize.xyz) / size;
        if (any(lessThan(local, vec3(0.0))) || any(greaterThanEqual(local, vec3(float(resolution))))) continue;
        vec3 clampedLocal = clamp(local, vec3(0.5), vec3(float(resolution) - 0.5));
        vec3 atlasUVW = (vec3(brick.AtlasOriginAndLOD.xyz) + clampedLocal)
            / vec3(textureSize(u_PhaosRegionalRadiance, 0));
        vec4 candidate = texture(u_PhaosRegionalRadiance, atlasUVW);
        if (candidate.a <= 0.0) continue;
        radiance = candidate;
        radiance.rgb += texture(u_PhaosRegionalBounce, atlasUVW).rgb;
        directional = texture(u_PhaosRegionalDirectionalRadiance, atlasUVW);
        voxelSize = size;
        bestSize = size;
    }
    return radiance.a > 0.0;
}

layout(std140, binding = 8) uniform PhaosBuffer
{
	vec4 u_PhaosCascadeCenterAndExtent[5];
	vec4 u_PhaosSettings; // z = resolution
	ivec4 u_PhaosCascadeScrollOffset[5];
};

bool SamplePhaosCascade(vec3 worldPosition, int cascadeIndex, out vec4 voxel, out vec4 directionalVoxel, out float voxelSize)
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
	directionalVoxel = texelFetch(u_PhaosDirectionalRadiance[cascadeIndex], store, 0);
	return true;
}

vec3 TracePhaosCone(vec3 origin, vec3 direction, float baseVoxelSize)
{
	vec3 radiance = vec3(0.0f);
	float transmittance = 1.0f;
	float distanceAlongCone = baseVoxelSize * 2.0f;
	for (int step = 0; step < 22 && transmittance > 0.05f; ++step)
	{
		vec3 worldPosition = origin + direction * distanceAlongCone;
		float coneRadius = max(distanceAlongCone * 0.25f, baseVoxelSize);
		float cascadeLod = clamp(log2(max(coneRadius / baseVoxelSize, 1.0f)), 0.0f, 4.0f);
		int fineCascade = int(floor(cascadeLod));
		int coarseCascade = min(fineCascade + 1, 4);
		float cascadeBlend = fract(cascadeLod);

		vec4 fineVoxel = vec4(0.0f);
		vec4 coarseVoxel = vec4(0.0f);
		vec4 fineDirectional = vec4(0.0f);
		vec4 coarseDirectional = vec4(0.0f);
		float fineVoxelSize = baseVoxelSize * exp2(float(fineCascade));
		float coarseVoxelSize = baseVoxelSize * exp2(float(coarseCascade));
		bool hasFine = SamplePhaosCascade(worldPosition, fineCascade, fineVoxel, fineDirectional, fineVoxelSize);
		bool hasCoarse = coarseCascade == fineCascade
			? hasFine
			: SamplePhaosCascade(worldPosition, coarseCascade, coarseVoxel, coarseDirectional, coarseVoxelSize);

        vec4 regionalVoxel = vec4(0.0);
        vec4 regionalDirectional = vec4(0.0);
        float regionalVoxelSize = 0.0;
        bool hasRegional = false;
        if (coneRadius >= 8.0f || (!hasFine && !hasCoarse))
            hasRegional = SamplePhaosRegional(worldPosition, regionalVoxel, regionalDirectional, regionalVoxelSize);
        if (!hasFine && !hasCoarse)
        {
            bool found = false;
            for (int cascade = coarseCascade + 1; cascade < 5; ++cascade)
            {
                if (SamplePhaosCascade(worldPosition, cascade, fineVoxel, fineDirectional, fineVoxelSize))
                {
                    found = true;
                    break;
                }
            }
            if (found)
            {
                coarseVoxel = fineVoxel;
                coarseDirectional = fineDirectional;
                coarseVoxelSize = fineVoxelSize;
                hasFine = true;
                hasCoarse = true;
                cascadeBlend = 0.0f;
            }
            else if (hasRegional)
            {
                fineVoxel = regionalVoxel;
                coarseVoxel = regionalVoxel;
                fineDirectional = regionalDirectional;
                coarseDirectional = regionalDirectional;
                fineVoxelSize = regionalVoxelSize;
                coarseVoxelSize = regionalVoxelSize;
                hasFine = true;
                hasCoarse = true;
                cascadeBlend = 0.0f;
            }
            else
                break;
        }

		vec4 voxel = hasFine && hasCoarse ? mix(fineVoxel, coarseVoxel, cascadeBlend)
			: (hasFine ? fineVoxel : coarseVoxel);
		vec4 directionalVoxel = hasFine && hasCoarse ? mix(fineDirectional, coarseDirectional, cascadeBlend)
			: (hasFine ? fineDirectional : coarseDirectional);
		float voxelSize = hasFine && hasCoarse ? mix(fineVoxelSize, coarseVoxelSize, cascadeBlend)
			: (hasFine ? fineVoxelSize : coarseVoxelSize);
        if (hasRegional && regionalVoxelSize > 0.0)
        {
            float regionalBlend = smoothstep(0.5, 2.0, coneRadius / regionalVoxelSize);
            voxel = mix(voxel, regionalVoxel, regionalBlend);
            directionalVoxel = mix(directionalVoxel, regionalDirectional, regionalBlend);
            voxelSize = mix(voxelSize, regionalVoxelSize, regionalBlend);
        }
		if (voxel.a > 0.0f)
		{
			float previousTransmittance = transmittance;
			float lodWeight = clamp(voxelSize / max(coneRadius, voxelSize), 0.15f, 1.0f);
			float opacity = clamp(voxel.a * 0.5f * lodWeight, 0.0f, 0.95f);
			transmittance *= 1.0f - opacity;
			float directionalAlignment = directionalVoxel.a > 0.0001f
				? max(dot(normalize(directionalVoxel.rgb), -direction), 0.0f) : 1.0f;
			float directionalWeight = mix(0.5f, 1.0f, directionalAlignment);
			radiance += (previousTransmittance - transmittance) * voxel.rgb * lodWeight * directionalWeight;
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


bool IsPhaosEnabled()
{
	return u_PhaosSettings.y > 0.5f;
}

float GetPhaosIntensity()
{
	return u_PhaosSettings.x;
}

vec3 EvaluatePhaosIrradiance(vec3 worldPosition, vec3 normal)
{
	return SamplePhaosIrradiance(worldPosition, normal);
}
