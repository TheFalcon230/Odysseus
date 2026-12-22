#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(std140, binding = 12) uniform PhaosRegionalBrickData
{
    ivec4 u_AtlasOrigin;
    vec4 u_BrickOriginSize;
    ivec4 u_BrickSettings;
};

layout(binding = 0) uniform usampler3D u_RegionalAlbedo;
layout(binding = 1) uniform usampler3D u_RegionalNormals;
layout(binding = 2) uniform sampler3D u_RegionalDirectRadiance;
layout(rgba16f, binding = 0) writeonly uniform image3D u_RegionalBounceRadiance;

ivec3 AtlasCoord(ivec3 localCoord)
{
    return u_AtlasOrigin.xyz + localCoord;
}

void main()
{
    ivec3 localCoord = ivec3(gl_GlobalInvocationID.xyz);
    int resolution = u_BrickSettings.x;
    if (any(greaterThanEqual(localCoord, ivec3(resolution))))
        return;

    ivec3 atlasCoord = AtlasCoord(localCoord);
    vec4 albedo = unpackUnorm4x8(texelFetch(u_RegionalAlbedo, atlasCoord, 0).r);
    if (albedo.a <= 0.0)
    {
        imageStore(u_RegionalBounceRadiance, atlasCoord, vec4(0.0));
        return;
    }

    vec3 normal = normalize(unpackSnorm4x8(texelFetch(u_RegionalNormals, atlasCoord, 0).r).xyz);
    const ivec3 directions[6] = ivec3[6](
        ivec3( 1, 0, 0), ivec3(-1, 0, 0),
        ivec3( 0, 1, 0), ivec3( 0,-1, 0),
        ivec3( 0, 0, 1), ivec3( 0, 0,-1)
    );

    vec3 incoming = vec3(0.0);
    for (int i = 0; i < 6; ++i)
    {
        ivec3 neighbour = localCoord + directions[i];
        if (any(lessThan(neighbour, ivec3(0))) || any(greaterThanEqual(neighbour, ivec3(resolution))))
            continue;
        ivec3 neighbourAtlas = AtlasCoord(neighbour);
        vec4 source = texelFetch(u_RegionalDirectRadiance, neighbourAtlas, 0);
        if (source.a <= 0.0)
            continue;
        vec4 sourceAlbedo = unpackUnorm4x8(texelFetch(u_RegionalAlbedo, neighbourAtlas, 0).r);
        if (sourceAlbedo.a <= 0.0)
            continue;
        vec3 sourceNormal = normalize(unpackSnorm4x8(texelFetch(u_RegionalNormals, neighbourAtlas, 0).r).xyz);
        vec3 direction = normalize(vec3(directions[i]));
        float receiverCosine = max(dot(normal, direction), 0.0);
        float emitterCosine = max(dot(sourceNormal, -direction), 0.0);
        incoming += source.rgb * receiverCosine * emitterCosine;
    }

    // One bounded diffuse bounce. Brick-edge neighbours are deliberately
    // excluded; cross-brick halo exchange is a later streaming refinement.
    vec3 indirect = min(albedo.rgb * incoming * (0.25 / 3.14159265359), vec3(16.0));
    imageStore(u_RegionalBounceRadiance, atlasCoord, vec4(indirect, 1.0));
}
