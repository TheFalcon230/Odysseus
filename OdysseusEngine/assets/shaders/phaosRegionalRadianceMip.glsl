#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(binding = 0) uniform sampler3D u_SourceRadiance;
layout(binding = 1) uniform sampler3D u_SourceBounce;
layout(binding = 2) uniform sampler3D u_SourceDirectional;
layout(rgba16f, binding = 0) writeonly uniform image3D u_DestinationRadiance;
layout(rgba16f, binding = 1) writeonly uniform image3D u_DestinationBounce;
layout(rgba16f, binding = 2) writeonly uniform image3D u_DestinationDirectional;

layout(std140, binding = 15) uniform PhaosRegionalRadianceMipData
{
    ivec4 u_SourceOrigin;
    ivec4 u_DestinationOrigin;
    ivec4 u_Settings; // source resolution, destination resolution, source mip
};

void main()
{
    ivec3 local = ivec3(gl_GlobalInvocationID.xyz);
    int destinationResolution = u_Settings.y;
    if (any(greaterThanEqual(local, ivec3(destinationResolution))))
        return;

    ivec3 sourceBase = u_SourceOrigin.xyz + local * 2;
    vec3 radianceSum = vec3(0.0);
    vec3 bounceSum = vec3(0.0);
    vec3 directionalSum = vec3(0.0);
    float radianceWeight = 0.0;
    float bounceWeight = 0.0;
    float directionalWeight = 0.0;
    float radianceAlpha = 0.0;
    float bounceAlpha = 0.0;
    float directionalAlpha = 0.0;

    for (int z = 0; z < 2; ++z)
    for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 2; ++x)
    {
        ivec3 sourceCoord = sourceBase + ivec3(x, y, z);
        vec4 radiance = texelFetch(u_SourceRadiance, sourceCoord, u_Settings.z);
        vec4 bounce = texelFetch(u_SourceBounce, sourceCoord, u_Settings.z);
        vec4 directional = texelFetch(u_SourceDirectional, sourceCoord, u_Settings.z);

        float rw = max(radiance.a, 0.0);
        float bw = max(bounce.a, 0.0);
        float dw = max(directional.a, 0.0);
        radianceSum += radiance.rgb * rw;
        bounceSum += bounce.rgb * bw;
        directionalSum += directional.rgb * dw;
        radianceWeight += rw;
        bounceWeight += bw;
        directionalWeight += dw;
        radianceAlpha += rw;
        bounceAlpha += bw;
        directionalAlpha += dw;
    }

    vec3 filteredRadiance = radianceWeight > 1e-6 ? radianceSum / radianceWeight : vec3(0.0);
    vec3 filteredBounce = bounceWeight > 1e-6 ? bounceSum / bounceWeight : vec3(0.0);
    vec3 filteredDirectional = directionalWeight > 1e-6 ? directionalSum / directionalWeight : vec3(0.0);
    imageStore(u_DestinationRadiance, u_DestinationOrigin.xyz + local, vec4(filteredRadiance, radianceAlpha / 8.0));
    imageStore(u_DestinationBounce, u_DestinationOrigin.xyz + local, vec4(filteredBounce, bounceAlpha / 8.0));
    imageStore(u_DestinationDirectional, u_DestinationOrigin.xyz + local, vec4(filteredDirectional, directionalAlpha / 8.0));
}
