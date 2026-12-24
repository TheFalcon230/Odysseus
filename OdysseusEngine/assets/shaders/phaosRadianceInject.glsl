#type compute
#version 450 core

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

layout(std140, binding = 10) uniform PhaosRadianceInjectData
{
    ivec4 u_WindowMin;
    ivec4 u_ScrollOffset;
    ivec4 u_Resolution;
    vec4 u_VoxelSize;
};

layout(binding = 0) uniform usampler3D u_AlbedoVoxels;
layout(binding = 1) uniform usampler3D u_NormalVoxels;
layout(rgba16f, binding = 0) writeonly uniform image3D u_RadianceVoxels;
layout(rgba16f, binding = 1) writeonly uniform image3D u_DirectionalVoxels;

ivec3 WrapCoord(ivec3 coord)
{
    ivec3 res = u_Resolution.xyz;
    ivec3 wrapped = (coord + u_ScrollOffset.xyz) % res;
    return (wrapped + res) % res;
}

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

bool IsOccluded(vec3 surfacePosition, vec3 rayDirection, float maxDistance, ivec3 res)
{
    // Traverse the occupancy field at sub-voxel intervals. The previous
    // 12-sample scheme could jump over thin voxel occluders and create
    // regularly spaced light leaks/banding on large receiving surfaces.
    const int MAX_OCCLUSION_STEPS = 96;
    float stepLength = min(u_VoxelSize.x * 0.75, maxDistance / float(MAX_OCCLUSION_STEPS));
    stepLength = max(stepLength, u_VoxelSize.x * 0.25);
    for (int stepIndex = 1; stepIndex <= MAX_OCCLUSION_STEPS; ++stepIndex)
    {
        float distanceAlongRay = float(stepIndex) * stepLength;
        if (distanceAlongRay >= maxDistance - u_VoxelSize.x)
            break;
        vec3 samplePosition = surfacePosition + rayDirection * distanceAlongRay;
        ivec3 absoluteVoxel = ivec3(floor(samplePosition / u_VoxelSize.x));
        ivec3 localVoxel = absoluteVoxel - u_WindowMin.xyz;
        if (any(lessThan(localVoxel, ivec3(0))) || any(greaterThanEqual(localVoxel, res)))
            break;
        if (texelFetch(u_AlbedoVoxels, WrapCoord(localVoxel), 0).r != 0u)
            return true;
    }
    return false;
}

void main()
{
    ivec3 coord = ivec3(gl_GlobalInvocationID.xyz);
    ivec3 res = u_Resolution.xyz;
    if (any(greaterThanEqual(coord, res)))
        return;

    ivec3 wrapped = WrapCoord(coord);
    uint packedAlbedo = texelFetch(u_AlbedoVoxels, wrapped, 0).r;
    vec4 albedoOccupancy = unpackUnorm4x8(packedAlbedo);
    if (albedoOccupancy.a <= 0.0)
    {
        imageStore(u_RadianceVoxels, wrapped, vec4(0.0));
        imageStore(u_DirectionalVoxels, wrapped, vec4(0.0));
        return;
    }

    uint packedNormal = texelFetch(u_NormalVoxels, wrapped, 0).r;
    vec3 normal = normalize(unpackSnorm4x8(packedNormal).xyz);
    vec3 worldPosition = (vec3(u_WindowMin.xyz + coord) + 0.5) * u_VoxelSize.x;
    vec3 radiance = vec3(0.0);
    vec3 surfacePosition = worldPosition + normal * (u_VoxelSize.x * 1.5);

    for (int i = 0; i < min(u_LightCounts.x, MAX_LIGHTS); ++i)
    {
        vec3 toLight = u_PointPositions[i].xyz - worldPosition;
        float distanceSquared = max(dot(toLight, toLight), 0.01);
        vec3 lightDirection = toLight * inversesqrt(distanceSquared);
        float nDotL = max(dot(normal, lightDirection), 0.0);
        float lightDistance = sqrt(distanceSquared);
        if (nDotL > 0.0 && !IsOccluded(surfacePosition, lightDirection, lightDistance, res))
            radiance += PointColor(i) * u_PointPositions[i].w * nDotL / distanceSquared;
    }

    for (int i = 0; i < min(u_LightCounts.y, MAX_LIGHTS); ++i)
    {
        vec3 lightDirection = normalize(-u_DirectionalDirections[i].xyz);
        float nDotL = max(dot(normal, lightDirection), 0.0);
        float shadowDistance = float(res.x) * u_VoxelSize.x * 0.5;
        if (nDotL > 0.0 && !IsOccluded(surfacePosition, lightDirection, shadowDistance, res))
            radiance += DirectionalColor(i) * u_DirectionalDirections[i].w * nDotL;
    }

    // Store diffuse outgoing radiance. Albedo remains in its own volume and is
    // applied by the later cone-tracing/integration stage.
    radiance *= albedoOccupancy.rgb / 3.14159265359;
    imageStore(u_RadianceVoxels, wrapped, vec4(radiance, 1.0));
    // First-order directional moment: outgoing energy weighted by the
    // occupied surface normal. Consumers can use it to orient radiance.
    imageStore(u_DirectionalVoxels, wrapped, vec4(radiance * normal, length(radiance)));
}
