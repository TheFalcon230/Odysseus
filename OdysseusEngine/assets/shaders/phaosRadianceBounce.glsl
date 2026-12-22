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
layout(binding = 3) uniform sampler3D u_SourceDirectionalRadiance;
layout(rgba16f, binding = 0) writeonly uniform image3D u_DestinationRadiance;
layout(rgba16f, binding = 1) writeonly uniform image3D u_DestinationDirectionalRadiance;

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
        imageStore(u_DestinationDirectionalRadiance, store, vec4(0.0));
        return;
    }

    vec3 normal = normalize(unpackSnorm4x8(texelFetch(u_NormalVoxels, store, 0).r).xyz);
    const ivec3 directions[6] = ivec3[6](
        ivec3( 1, 0, 0), ivec3(-1, 0, 0),
        ivec3( 0, 1, 0), ivec3( 0,-1, 0),
        ivec3( 0, 0, 1), ivec3( 0, 0,-1)
    );

    vec3 incoming = vec3(0.0);
    vec3 incomingDirectional = vec3(0.0);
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
        float transfer = receiverCosine * emitterCosine;
        incoming += source.rgb * transfer;
        incomingDirectional += texelFetch(u_SourceDirectionalRadiance, neighborStore, 0).rgb * transfer;
    }

    // Diffuse Lambertian bounce. The conservative scale keeps repeated
    // iterations stable while allowing colour bleeding to spread.
    vec4 previousRadiance = texelFetch(u_SourceRadiance, store, 0);
    vec3 bouncedRadiance = min(albedo.rgb * incoming * (0.25 / 3.14159265359), vec3(16.0));
    vec3 previousDirectional = texelFetch(u_SourceDirectionalRadiance, store, 0).rgb;
    vec3 bouncedDirectional = clamp(albedo.rgb * incomingDirectional * (0.25 / 3.14159265359), vec3(-16.0), vec3(16.0));
    imageStore(u_DestinationRadiance, store, vec4(min(previousRadiance.rgb + bouncedRadiance, vec3(64.0)), 1.0));
    imageStore(u_DestinationDirectionalRadiance, store,
        vec4(clamp(previousDirectional + bouncedDirectional, vec3(-64.0), vec3(64.0)), length(previousDirectional + bouncedDirectional)));
}
