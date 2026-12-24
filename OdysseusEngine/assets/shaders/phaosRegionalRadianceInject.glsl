#type compute
#version 450 core

// Per-brick direct radiance injection into the regional atlas.
// One workgroup covers 4^3 voxels; dispatch 8 x 8 x 8 groups per brick.
layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

const int MAX_LIGHTS = 16;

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

layout(std140, binding = 12) uniform PhaosRegionalBrickData
{
    ivec4 u_AtlasOrigin;      // atlas texel origin for this slot
    vec4 u_BrickOriginSize;   // xyz = world-space origin, w = voxel size
    ivec4 u_BrickSettings;    // x = brick resolution
};

layout(binding = 0) uniform usampler3D u_RegionalAlbedo;
layout(binding = 1) uniform usampler3D u_RegionalNormals;
layout(rgba16f, binding = 0) writeonly uniform image3D u_RegionalRadiance;
layout(rgba16f, binding = 1) writeonly uniform image3D u_RegionalDirectional;

vec3 TemperatureToLinear(int kelvin)
{
    float t = clamp(float(kelvin), 1000.0, 40000.0) / 100.0;
    float r = t <= 66.0 ? 1.0 : clamp(1.292936 * pow(t - 60.0, -0.13320476), 0.0, 1.0);
    float g = t <= 66.0 ? clamp(0.3900816 * log(max(t, 1.0)) - 0.6318414, 0.0, 1.0)
                        : clamp(1.129891 * pow(t - 60.0, -0.07551485), 0.0, 1.0);
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : clamp(0.5432068 * log(t - 10.0) - 1.196254, 0.0, 1.0));
    return vec3(r, g, b);
}

vec3 PointColor(int i)
{
    return u_PointTemperatureAndMode[i].y != 0
        ? TemperatureToLinear(u_PointTemperatureAndMode[i].x) : u_PointColors[i].rgb;
}

vec3 DirectionalColor(int i)
{
    return u_DirectionalTemperatureAndMode[i].y != 0
        ? TemperatureToLinear(u_DirectionalTemperatureAndMode[i].x) : u_DirectionalColors[i].rgb;
}

ivec3 AtlasCoord(ivec3 localCoord)
{
    return u_AtlasOrigin.xyz + localCoord;
}

bool IsOccluded(ivec3 localOrigin, vec3 rayDirection, float maxDistance, int resolution)
{
    float voxelSize = u_BrickOriginSize.w;
    // Keep regional visibility consistent with clipmap injection. Sparse
    // multi-voxel steps caused quantized occlusion bands on flat surfaces.
    const int MAX_OCCLUSION_STEPS = 48;
    float stepLength = min(voxelSize * 0.75, maxDistance / float(MAX_OCCLUSION_STEPS));
    stepLength = max(stepLength, voxelSize * 0.25);
    for (int stepIndex = 1; stepIndex <= MAX_OCCLUSION_STEPS; ++stepIndex)
    {
        float distanceAlongRay = float(stepIndex) * stepLength;
        if (distanceAlongRay >= maxDistance - voxelSize)
            break;
        ivec3 sampleCoord = localOrigin + ivec3(round(rayDirection * distanceAlongRay / voxelSize));
        if (any(lessThan(sampleCoord, ivec3(0))) || any(greaterThanEqual(sampleCoord, ivec3(resolution))))
            break;
        if (texelFetch(u_RegionalAlbedo, AtlasCoord(sampleCoord), 0).r != 0u)
            return true;
    }
    return false;
}

void main()
{
    ivec3 localCoord = ivec3(gl_GlobalInvocationID.xyz);
    int resolution = u_BrickSettings.x;
    if (any(greaterThanEqual(localCoord, ivec3(resolution))))
        return;

    ivec3 atlasCoord = AtlasCoord(localCoord);
    uint packedAlbedo = texelFetch(u_RegionalAlbedo, atlasCoord, 0).r;
    vec4 albedo = unpackUnorm4x8(packedAlbedo);
    if (albedo.a <= 0.0)
    {
        imageStore(u_RegionalRadiance, atlasCoord, vec4(0.0));
        imageStore(u_RegionalDirectional, atlasCoord, vec4(0.0));
        return;
    }

    vec3 normal = normalize(unpackSnorm4x8(texelFetch(u_RegionalNormals, atlasCoord, 0).r).xyz);
    float voxelSize = u_BrickOriginSize.w;
    vec3 worldPosition = u_BrickOriginSize.xyz + (vec3(localCoord) + 0.5) * voxelSize;
    vec3 radiance = vec3(0.0);

    for (int i = 0; i < min(u_LightCounts.x, MAX_LIGHTS); ++i)
    {
        vec3 toLight = u_PointPositions[i].xyz - worldPosition;
        float distanceSquared = max(dot(toLight, toLight), 0.01);
        float lightDistance = sqrt(distanceSquared);
        vec3 lightDirection = toLight * inversesqrt(distanceSquared);
        float nDotL = max(dot(normal, lightDirection), 0.0);
        if (nDotL > 0.0 && !IsOccluded(localCoord, lightDirection, lightDistance, resolution))
            radiance += PointColor(i) * u_PointPositions[i].w * nDotL / distanceSquared;
    }

    for (int i = 0; i < min(u_LightCounts.y, MAX_LIGHTS); ++i)
    {
        vec3 lightDirection = normalize(-u_DirectionalDirections[i].xyz);
        float nDotL = max(dot(normal, lightDirection), 0.0);
        float shadowDistance = float(resolution) * voxelSize * 0.5;
        if (nDotL > 0.0 && !IsOccluded(localCoord, lightDirection, shadowDistance, resolution))
            radiance += DirectionalColor(i) * u_DirectionalDirections[i].w * nDotL;
    }

    radiance *= albedo.rgb / 3.14159265359;
    imageStore(u_RegionalRadiance, atlasCoord, vec4(radiance, 1.0));
    imageStore(u_RegionalDirectional, atlasCoord, vec4(radiance * normal, length(radiance)));
}
