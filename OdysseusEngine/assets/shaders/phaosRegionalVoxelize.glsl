#type compute
#version 450 core

layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer Vertices { float b_Vertices[]; };
layout(std430, binding = 1) readonly buffer Indices { uint b_Indices[]; };

layout(std140, binding = 14) uniform PhaosRegionalVoxelizeData
{
    mat4 u_Model;
    vec4 u_Albedo;
    vec4 u_BrickOriginVoxelSize; // xyz = world origin, w = voxel size
    ivec4 u_AtlasOrigin;         // xyz = physical atlas slot origin
    uvec4 u_TriangleCount;
    ivec4 u_MaterialFlags;       // x = has albedo texture
};

layout(r32ui, binding = 0) uniform uimage3D u_RegionalAlbedo;
layout(r32ui, binding = 1) uniform uimage3D u_RegionalNormals;
layout(binding = 3) uniform sampler2D u_AlbedoTexture;

const uint VERTEX_STRIDE = 24u;

vec3 ToBrickSpace(uint vertexIndex)
{
    uint o = vertexIndex * VERTEX_STRIDE;
    vec3 local = vec3(b_Vertices[o], b_Vertices[o + 1], b_Vertices[o + 2]);
    vec3 world = (u_Model * vec4(local, 1.0)).xyz;
    return (world - u_BrickOriginVoxelSize.xyz) / u_BrickOriginVoxelSize.w;
}

void main()
{
    uint tri = gl_GlobalInvocationID.x;
    if (tri >= u_TriangleCount.x)
        return;

    uint i0 = b_Indices[tri * 3u + 0u];
    uint i1 = b_Indices[tri * 3u + 1u];
    uint i2 = b_Indices[tri * 3u + 2u];
    vec3 p0 = ToBrickSpace(i0);
    vec3 p1 = ToBrickSpace(i1);
    vec3 p2 = ToBrickSpace(i2);

    vec3 n = cross(p1 - p0, p2 - p0);
    float nLength = length(n);
    if (nLength < 1e-8)
        return;
    n /= nLength;

    const ivec3 resolution = ivec3(32);
    ivec3 bmin = max(ivec3(floor(min(p0, min(p1, p2)))), ivec3(0));
    ivec3 bmax = min(ivec3(floor(max(p0, max(p1, p2)))), resolution - 1);
    if (any(greaterThan(bmin, bmax)))
        return;

    uint o0 = i0 * VERTEX_STRIDE;
    uint o1 = i1 * VERTEX_STRIDE;
    uint o2 = i2 * VERTEX_STRIDE;
    vec2 uv0 = vec2(b_Vertices[o0 + 7u], b_Vertices[o0 + 8u]);
    vec2 uv1 = vec2(b_Vertices[o1 + 7u], b_Vertices[o1 + 8u]);
    vec2 uv2 = vec2(b_Vertices[o2 + 7u], b_Vertices[o2 + 8u]);
    vec4 c0 = vec4(b_Vertices[o0 + 3u], b_Vertices[o0 + 4u], b_Vertices[o0 + 5u], b_Vertices[o0 + 6u]);
    vec4 c1 = vec4(b_Vertices[o1 + 3u], b_Vertices[o1 + 4u], b_Vertices[o1 + 5u], b_Vertices[o1 + 6u]);
    vec4 c2 = vec4(b_Vertices[o2 + 3u], b_Vertices[o2 + 4u], b_Vertices[o2 + 5u], b_Vertices[o2 + 6u]);
    float t0 = b_Vertices[o0 + 10u];
    float t1 = b_Vertices[o1 + 10u];
    float t2 = b_Vertices[o2 + 10u];

    vec3 e0 = p1 - p0;
    vec3 e1 = p2 - p0;
    float d00 = dot(e0, e0);
    float d01 = dot(e0, e1);
    float d11 = dot(e1, e1);
    float denominator = d00 * d11 - d01 * d01;
    if (abs(denominator) < 1e-10)
        return;

    float planeD = dot(n, p0);
    float radius = 0.5 * (abs(n.x) + abs(n.y) + abs(n.z));
    for (int z = bmin.z; z <= bmax.z; ++z)
    for (int y = bmin.y; y <= bmax.y; ++y)
    for (int x = bmin.x; x <= bmax.x; ++x)
    {
        vec3 center = vec3(x, y, z) + 0.5;
        float signedDistance = dot(n, center) - planeD;
        if (abs(signedDistance) > radius)
            continue;
        vec3 projected = center - n * signedDistance;
        vec3 relative = projected - p0;
        float d20 = dot(relative, e0);
        float d21 = dot(relative, e1);
        float v = (d11 * d20 - d01 * d21) / denominator;
        float w = (d00 * d21 - d01 * d20) / denominator;
        float u = 1.0 - v - w;
        if (u < -0.001 || v < -0.001 || w < -0.001)
            continue;

        vec2 uv = uv0 * u + uv1 * v + uv2 * w;
        float tiling = t0 * u + t1 * v + t2 * w;
        vec4 vertexColor = c0 * u + c1 * v + c2 * w;
        vec4 texel = u_MaterialFlags.x != 0 ? textureLod(u_AlbedoTexture, uv * tiling, 0.0) : vec4(1.0);
        uint packedAlbedo = packUnorm4x8(clamp(texel * vertexColor * u_Albedo, 0.0, 1.0));
        ivec3 atlasCoord = u_AtlasOrigin.xyz + ivec3(x, y, z);
        imageAtomicMax(u_RegionalAlbedo, atlasCoord, packedAlbedo);
        imageAtomicMax(u_RegionalNormals, atlasCoord, packSnorm4x8(vec4(n, 1.0)));
    }
}
