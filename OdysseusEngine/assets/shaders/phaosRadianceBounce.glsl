#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(std140, binding = 11) uniform PhaosBounceData
{
    ivec4 u_WindowMin;
    ivec4 u_ScrollOffset;
    ivec4 u_Resolution;
    vec4 u_VoxelSize;
};

layout(binding = 0) uniform usampler3D u_AlbedoVoxels;
layout(binding = 1) uniform usampler3D u_NormalVoxels;
layout(binding = 2) uniform sampler3D u_SourceRadiance;
layout(rgba16f, binding = 0) writeonly uniform image3D u_DestinationRadiance;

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
    vec4 albedo = unpackUnorm4x8(texelFetch(u_AlbedoVoxels, store, 0).r);
    if (albedo.a <= 0.0)
    {
        imageStore(u_DestinationRadiance, store, vec4(0.0));
        return;
    }

    vec3 normal = normalize(unpackSnorm4x8(texelFetch(u_NormalVoxels, store, 0).r).xyz);
    const ivec3 directions[6] = ivec3[6](
        ivec3( 1, 0, 0), ivec3(-1, 0, 0),
        ivec3( 0, 1, 0), ivec3( 0,-1, 0),
        ivec3( 0, 0, 1), ivec3( 0, 0,-1)
    );

    vec3 incoming = vec3(0.0);
    for (int i = 0; i < 6; ++i)
    {
        ivec3 neighborCoord = coord + directions[i];
        if (any(lessThan(neighborCoord, ivec3(0))) || any(greaterThanEqual(neighborCoord, res)))
            continue;

        ivec3 neighborStore = WrapCoord(neighborCoord);
        vec4 source = texelFetch(u_SourceRadiance, neighborStore, 0);
        if (source.a <= 0.0)
            continue;

        vec3 sourceNormal = normalize(unpackSnorm4x8(texelFetch(u_NormalVoxels, neighborStore, 0).r).xyz);
        vec3 towardSource = normalize(vec3(directions[i]));
        float receiverCosine = max(dot(normal, towardSource), 0.0);
        float emitterCosine = max(dot(sourceNormal, -towardSource), 0.0);
        incoming += source.rgb * receiverCosine * emitterCosine;
    }

    // Diffuse Lambertian bounce. The conservative scale keeps repeated
    // iterations stable while allowing colour bleeding to spread.
    vec4 previousRadiance = texelFetch(u_SourceRadiance, store, 0);
    vec3 bouncedRadiance = albedo.rgb * incoming * (0.35 / 3.14159265359);
    imageStore(u_DestinationRadiance, store, vec4(previousRadiance.rgb + bouncedRadiance, 1.0));
}
