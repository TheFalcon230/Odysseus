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
bool SamplePhaosRegional(vec3 worldPosition, float coneRadius,
    out vec4 radiance, out vec4 directional, out float voxelSize)
{
    radiance = vec4(0.0);
    directional = vec4(0.0);
    voxelSize = 0.0;
    float bestSize = 1e30;
    float bestMipError = 1e30;
    int count = clamp(u_PhaosRegionalSettings.x, 0, 128);
    int resolution = max(u_PhaosRegionalSettings.y, 1);
    for (int i = 0; i < count; ++i)
    {
        PhaosRegionalBrickEntry brick = u_PhaosRegionalBricks[i];
        float size = brick.OriginAndVoxelSize.w;
        if (size <= 0.0) continue;
        vec3 local = (worldPosition - brick.OriginAndVoxelSize.xyz) / size;
        if (any(lessThan(local, vec3(0.0))) || any(greaterThanEqual(local, vec3(float(resolution))))) continue;

        float maxMip = float(textureQueryLevels(u_PhaosRegionalRadiance) - 1);
        float requestedMip = log2(max(coneRadius / size, 1.0));
        float mip = clamp(requestedMip, 0.0, maxMip);
        float mipError = abs(requestedMip - mip);
        if (mipError > bestMipError + 1e-4
            || (abs(mipError - bestMipError) <= 1e-4 && size >= bestSize))
            continue;
        float footprint = exp2(mip);
        vec3 safeLocal = clamp(local, vec3(0.5 * footprint),
            vec3(float(resolution) - 0.5 * footprint));
        vec3 atlasUVW = (vec3(brick.AtlasOriginAndLOD.xyz) + safeLocal)
            / vec3(textureSize(u_PhaosRegionalRadiance, 0));
        vec4 candidate = textureLod(u_PhaosRegionalRadiance, atlasUVW, mip);
        if (candidate.a <= 0.0) continue;
        radiance = candidate;
        radiance.rgb += textureLod(u_PhaosRegionalBounce, atlasUVW, mip).rgb;
        directional = textureLod(u_PhaosRegionalDirectionalRadiance, atlasUVW, mip);
        voxelSize = size;
        bestSize = size;
        bestMipError = mipError;
    }
    return radiance.a > 0.0;
}

layout(std140, binding = 8) uniform PhaosBuffer
{
	vec4 u_PhaosCascadeCenterAndExtent[5];
	vec4 u_PhaosSettings; // z = resolution
	ivec4 u_PhaosCascadeScrollOffset[5];
};

bool SamplePhaosCascade(vec3 worldPosition, int cascadeIndex, float mipLevel,
    out vec4 voxel, out vec4 directionalVoxel, out float voxelSize)
{
    ivec3 res = ivec3(max(int(u_PhaosSettings.z + 0.5f), 1));
    vec4 centerExtent = u_PhaosCascadeCenterAndExtent[cascadeIndex];
    voxelSize = (2.0f * centerExtent.w) / float(res.x);
    vec3 volumeMinimum = centerExtent.xyz - vec3(centerExtent.w);
    vec3 uvw = (worldPosition - volumeMinimum) / max(vec3(centerExtent.w * 2.0f), vec3(0.0001f));
    if (any(lessThan(uvw, vec3(0.0f))) || any(greaterThanEqual(uvw, vec3(1.0f))))
        return false;

    vec3 sampleUVW = fract(uvw + vec3(u_PhaosCascadeScrollOffset[cascadeIndex].xyz) / vec3(res));
    float maxMip = float(textureQueryLevels(u_PhaosRadiance[cascadeIndex]) - 1);
    voxel = textureLod(u_PhaosRadiance[cascadeIndex], sampleUVW, clamp(mipLevel, 0.0, maxMip));
    float directionalMaxMip = float(textureQueryLevels(u_PhaosDirectionalRadiance[cascadeIndex]) - 1);
    directionalVoxel = textureLod(u_PhaosDirectionalRadiance[cascadeIndex], sampleUVW, clamp(mipLevel, 0.0, directionalMaxMip));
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

        vec4 voxel = vec4(0.0f);
        vec4 directionalVoxel = vec4(0.0f);
        float voxelSize = baseVoxelSize;
        bool hasVoxel = false;

        // Use the mip hierarchy first, then advance to coarser clipmaps when
        // the cone footprint exceeds the finest cascade's available mip range.
        float maxClipmapMip = float(textureQueryLevels(u_PhaosRadiance[0]) - 1);
        float desiredMip = log2(max(coneRadius / baseVoxelSize, 1.0f));
        int preferredCascade = clamp(int(ceil(max(desiredMip - maxClipmapMip, 0.0f))), 0, 4);
        for (int cascade = preferredCascade; cascade < 5; ++cascade)
        {
            float cascadeVoxelSize = baseVoxelSize * exp2(float(cascade));
            float mip = log2(max(coneRadius / cascadeVoxelSize, 1.0f));
            vec4 candidate = vec4(0.0f);
            vec4 candidateDirectional = vec4(0.0f);
            float candidateVoxelSize = cascadeVoxelSize;
            if (SamplePhaosCascade(worldPosition, cascade, mip,
                candidate, candidateDirectional, candidateVoxelSize) && candidate.a > 0.0f)
            {
                voxel = candidate;
                directionalVoxel = candidateDirectional;
                voxelSize = candidateVoxelSize;
                hasVoxel = true;

                // Cross-fade to the next clipmap over the final mip interval,
                // avoiding a hard resolution step when the cone outgrows this level.
                if (cascade < 4 && mip > maxClipmapMip - 1.0f)
                {
                    vec4 coarseVoxel = vec4(0.0f);
                    vec4 coarseDirectional = vec4(0.0f);
                    float coarseVoxelSize = cascadeVoxelSize * 2.0f;
                    if (SamplePhaosCascade(worldPosition, cascade + 1, mip - 1.0f,
                        coarseVoxel, coarseDirectional, coarseVoxelSize) && coarseVoxel.a > 0.0f)
                    {
                        float transition = smoothstep(maxClipmapMip - 1.0f, maxClipmapMip, mip);
                        voxel = mix(voxel, coarseVoxel, transition);
                        directionalVoxel = mix(directionalVoxel, coarseDirectional, transition);
                        voxelSize = mix(voxelSize, coarseVoxelSize, transition);
                    }
                }
                break;
            }
        }

        vec4 regionalVoxel = vec4(0.0f);
        vec4 regionalDirectional = vec4(0.0f);
        float regionalVoxelSize = 0.0f;
        bool hasRegional = false;
        if (coneRadius >= 8.0f || !hasVoxel)
            hasRegional = SamplePhaosRegional(worldPosition, coneRadius,
                regionalVoxel, regionalDirectional, regionalVoxelSize);

        if (!hasVoxel && hasRegional)
        {
            voxel = regionalVoxel;
            directionalVoxel = regionalDirectional;
            voxelSize = regionalVoxelSize;
            hasVoxel = true;
        }
        else if (!hasVoxel)
            break;

        if (hasRegional && regionalVoxelSize > 0.0f)
        {
            float regionalBlend = smoothstep(0.5f, 2.0f, coneRadius / regionalVoxelSize);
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
