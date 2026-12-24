#type compute
#version 450 core

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(binding = 0) uniform sampler3D u_SourceRadiance;
layout(rgba16f, binding = 0) writeonly uniform image3D u_DestinationRadiance;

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
    vec3 weightedRadiance = vec3(0.0);
    float alphaWeight = 0.0;
    float alphaSum = 0.0;

    for (int z = 0; z < 2; ++z)
    for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 2; ++x)
    {
        vec4 sampleValue = texelFetch(u_SourceRadiance, sourceBase + ivec3(x, y, z), u_Settings.z);
        float weight = max(sampleValue.a, 0.0);
        weightedRadiance += sampleValue.rgb * weight;
        alphaWeight += weight;
        alphaSum += weight;
    }

    vec3 filteredRadiance = alphaWeight > 1e-6 ? weightedRadiance / alphaWeight : vec3(0.0);
    float filteredAlpha = alphaSum / 8.0;
    imageStore(u_DestinationRadiance, destinationCoord, vec4(filteredRadiance, filteredAlpha));
}
