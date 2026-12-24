#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(binding = 0) uniform sampler3D u_SourceRadiance;
layout(binding = 1) uniform sampler3D u_SourceDirectional;
layout(rgba16f, binding = 0) writeonly uniform image3D u_DestinationRadiance;
layout(rgba16f, binding = 1) writeonly uniform image3D u_DestinationDirectional;

layout(std140, binding = 16) uniform PhaosRadianceMipData
{
    ivec4 u_Settings; // source resolution, destination resolution, source mip
};

void main()
{
    ivec3 destinationCoord = ivec3(gl_GlobalInvocationID.xyz);
    ivec3 destinationSize = imageSize(u_DestinationRadiance);
    if (any(greaterThanEqual(destinationCoord, destinationSize)))
        return;

    ivec3 sourceBase = destinationCoord * 2;
    vec3 radianceSum = vec3(0.0);
    vec3 directionalSum = vec3(0.0);
    float radianceWeight = 0.0;
    float directionalWeight = 0.0;
    float radianceAlpha = 0.0;
    float directionalAlpha = 0.0;

    for (int z = 0; z < 2; ++z)
    for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 2; ++x)
    {
        ivec3 sourceCoord = sourceBase + ivec3(x, y, z);
        vec4 radiance = texelFetch(u_SourceRadiance, sourceCoord, u_Settings.z);
        vec4 directional = texelFetch(u_SourceDirectional, sourceCoord, u_Settings.z);
        float rw = max(radiance.a, 0.0);
        float dw = max(directional.a, 0.0);
        radianceSum += radiance.rgb * rw;
        directionalSum += directional.rgb * dw;
        radianceWeight += rw;
        directionalWeight += dw;
        radianceAlpha += rw;
        directionalAlpha += dw;
    }

    vec3 filteredRadiance = radianceWeight > 1e-6 ? radianceSum / radianceWeight : vec3(0.0);
    vec3 filteredDirectional = directionalWeight > 1e-6 ? directionalSum / directionalWeight : vec3(0.0);
    imageStore(u_DestinationRadiance, destinationCoord, vec4(filteredRadiance, radianceAlpha / 8.0));
    imageStore(u_DestinationDirectional, destinationCoord, vec4(filteredDirectional, directionalAlpha / 8.0));
}
