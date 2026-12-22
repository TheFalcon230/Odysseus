#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(std140, binding = 11) uniform PhaosTemporalData
{
    ivec4 u_WindowMin;
    ivec4 u_ScrollOffset;
    ivec4 u_Resolution;
    vec4 u_VoxelSize;
    vec4 u_TemporalSettings; // x = history valid, y = history weight
};

layout(binding = 0) uniform usampler3D u_AlbedoVoxels;
layout(binding = 1) uniform usampler3D u_NormalVoxels;
layout(binding = 2) uniform sampler3D u_CurrentRadiance;
layout(rgba16f, binding = 0) coherent uniform image3D u_RadianceHistory;

ivec3 WrapCoord(ivec3 coord)
{
    ivec3 res = u_Resolution.xyz;
    ivec3 wrapped = (coord + u_ScrollOffset.xyz) % res;
    return (wrapped + res) % res;
}

void main()
{
    ivec3 coord = ivec3(gl_GlobalInvocationID.xyz);
    ivec3 res = u_Resolution.xyz;
    if (any(greaterThanEqual(coord, res)))
        return;

    ivec3 store = WrapCoord(coord);
    vec4 occupancy = unpackUnorm4x8(texelFetch(u_AlbedoVoxels, store, 0).r);
    if (occupancy.a <= 0.0)
    {
        imageStore(u_RadianceHistory, store, vec4(0.0));
        return;
    }

    vec3 centerNormal = normalize(unpackSnorm4x8(texelFetch(u_NormalVoxels, store, 0).r).xyz);
    vec3 centerRadiance = texelFetch(u_CurrentRadiance, store, 0).rgb;

    // Edge-aware six-neighbour reconstruction. Similar-facing surfaces are
    // filtered together while opposing surfaces retain their local contrast.
    const ivec3 offsets[6] = ivec3[6](
        ivec3( 1, 0, 0), ivec3(-1, 0, 0),
        ivec3( 0, 1, 0), ivec3( 0,-1, 0),
        ivec3( 0, 0, 1), ivec3( 0, 0,-1)
    );
    vec3 neighbourSum = vec3(0.0);
    float neighbourWeight = 0.0;
    for (int i = 0; i < 6; ++i)
    {
        ivec3 neighbour = coord + offsets[i];
        if (any(lessThan(neighbour, ivec3(0))) || any(greaterThanEqual(neighbour, res)))
            continue;
        ivec3 neighbourStore = WrapCoord(neighbour);
        vec4 neighbourOccupancy = unpackUnorm4x8(texelFetch(u_AlbedoVoxels, neighbourStore, 0).r);
        if (neighbourOccupancy.a <= 0.0)
            continue;
        vec3 neighbourNormal = normalize(unpackSnorm4x8(texelFetch(u_NormalVoxels, neighbourStore, 0).r).xyz);
        float normalWeight = pow(max(dot(centerNormal, neighbourNormal), 0.0), 8.0);
        float weight = 0.05 + normalWeight;
        neighbourSum += texelFetch(u_CurrentRadiance, neighbourStore, 0).rgb * weight;
        neighbourWeight += weight;
    }

    vec3 filteredRadiance = centerRadiance;
    if (neighbourWeight > 0.0)
        filteredRadiance = mix(centerRadiance, neighbourSum / neighbourWeight, 0.25);

    vec3 result = filteredRadiance;
    if (u_TemporalSettings.x > 0.5)
    {
        vec3 history = imageLoad(u_RadianceHistory, store).rgb;
        float historyWeight = clamp(u_TemporalSettings.y, 0.0, 0.95);
        // React quickly to dynamic-light changes instead of retaining stale
        // lighting trails. Stable regions keep a stronger temporal history.
        float relativeChange = length(filteredRadiance - history)
            / max(max(length(filteredRadiance), length(history)), 0.01);
        float responsiveness = smoothstep(0.08, 0.65, relativeChange);
        historyWeight *= 1.0 - responsiveness;
        result = mix(filteredRadiance, history, historyWeight);
    }
    imageStore(u_RadianceHistory, store, vec4(result, 1.0));
}
