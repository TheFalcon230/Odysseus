#type compute
#version 450 core

layout(local_size_x = 64) in;

layout(std430, binding = 0) readonly buffer Vertices { float b_Vertices[]; };
layout(std430, binding = 1) readonly buffer Indices  { uint  b_Indices[];  };

layout(std140, binding = 7) uniform PhaosVoxelizeData
{
    mat4  u_Model;
    vec4  u_Albedo;
    ivec4 u_WindowMin;     // absolute voxel coords of the window's min corner
    ivec4 u_ScrollOffset;  // toroidal offset, each component in [0, res)
    ivec4 u_Resolution;    // xyz = grid size (e.g. 64)
    vec4  u_VoxelSize;     // x = voxel size in world units (0.2 for level 0)
    uvec4 u_TriangleCount; // x = triangle count
    ivec4 u_MaterialFlags; // x = has albedo texture
};

layout(r32ui, binding = 0) uniform uimage3D u_Voxels;
layout(r32ui, binding = 1) uniform uimage3D u_Normals; // RGBA8 packed, A = occupancy
layout(binding = 3) uniform sampler2D u_AlbedoTexture;

const uint VERTEX_STRIDE = 24u; // floats per MeshVertex (96 bytes); position at offset 0

vec3 ToWindowSpace(uint vertexIndex)
{
    uint o = vertexIndex * VERTEX_STRIDE;
    vec3 local = vec3(b_Vertices[o], b_Vertices[o + 1], b_Vertices[o + 2]);
    vec3 world = (u_Model * vec4(local, 1.0)).xyz;
    return world / u_VoxelSize.x - vec3(u_WindowMin.xyz); // 1 unit = 1 voxel
}

ivec3 WrapStore(ivec3 coord, ivec3 scroll, ivec3 res)
{
    ivec3 s = (coord + scroll) % res;
    return (s + res) % res;
}

void main()
{
    uint tri = gl_GlobalInvocationID.x;
    if (tri >= u_TriangleCount.x)
        return;

    vec3 p0 = ToWindowSpace(b_Indices[tri * 3u + 0u]);
    vec3 p1 = ToWindowSpace(b_Indices[tri * 3u + 1u]);
    vec3 p2 = ToWindowSpace(b_Indices[tri * 3u + 2u]);

    vec3 n = cross(p1 - p0, p2 - p0);
    float len = length(n);
    if (len < 1e-8)
        return;
    n /= len;

    ivec3 res  = u_Resolution.xyz;
    ivec3 bmin = max(ivec3(floor(min(p0, min(p1, p2)))), ivec3(0));
    ivec3 bmax = min(ivec3(floor(max(p0, max(p1, p2)))), res - 1);
    if (any(greaterThan(bmin, bmax)))
        return; // fully outside this level's window

    float planeD = dot(n, p0);
    float radius = 0.5 * (abs(n.x) + abs(n.y) + abs(n.z)); // half-voxel projected on n

    // Fetch the same vertex attributes used by the PBR material path.
    uint o0 = b_Indices[tri * 3u + 0u] * VERTEX_STRIDE;
    uint o1 = b_Indices[tri * 3u + 1u] * VERTEX_STRIDE;
    uint o2 = b_Indices[tri * 3u + 2u] * VERTEX_STRIDE;
    vec2 uv0 = vec2(b_Vertices[o0 + 7u], b_Vertices[o0 + 8u]);
    vec2 uv1 = vec2(b_Vertices[o1 + 7u], b_Vertices[o1 + 8u]);
    vec2 uv2 = vec2(b_Vertices[o2 + 7u], b_Vertices[o2 + 8u]);
    vec4 color0 = vec4(b_Vertices[o0 + 3u], b_Vertices[o0 + 4u], b_Vertices[o0 + 5u], b_Vertices[o0 + 6u]);
    vec4 color1 = vec4(b_Vertices[o1 + 3u], b_Vertices[o1 + 4u], b_Vertices[o1 + 5u], b_Vertices[o1 + 6u]);
    vec4 color2 = vec4(b_Vertices[o2 + 3u], b_Vertices[o2 + 4u], b_Vertices[o2 + 5u], b_Vertices[o2 + 6u]);
    float tiling0 = b_Vertices[o0 + 10u];
    float tiling1 = b_Vertices[o1 + 10u];
    float tiling2 = b_Vertices[o2 + 10u];

    vec3 edge0 = p1 - p0;
    vec3 edge1 = p2 - p0;
    float d00 = dot(edge0, edge0);
    float d01 = dot(edge0, edge1);
    float d11 = dot(edge1, edge1);
    float baryDenom = d00 * d11 - d01 * d01;
    if (abs(baryDenom) < 1e-10)
        return;

    for (int z = bmin.z; z <= bmax.z; ++z)
    for (int y = bmin.y; y <= bmax.y; ++y)
    for (int x = bmin.x; x <= bmax.x; ++x)
    {
        vec3 center = vec3(x, y, z) + 0.5;
        float signedDistance = dot(n, center) - planeD;
        if (abs(signedDistance) > radius)
            continue;

        // Project the voxel centre onto the triangle plane, then calculate
        // barycentric coordinates so texture UVs follow the actual surface.
        vec3 projected = center - n * signedDistance;
        vec3 relative = projected - p0;
        float d20 = dot(relative, edge0);
        float d21 = dot(relative, edge1);
        float baryV = (d11 * d20 - d01 * d21) / baryDenom;
        float baryW = (d00 * d21 - d01 * d20) / baryDenom;
        float baryU = 1.0 - baryV - baryW;
        if (baryU < -0.001 || baryV < -0.001 || baryW < -0.001)
            continue;

        vec2 uv = (uv0 * baryU + uv1 * baryV + uv2 * baryW);
        float tiling = tiling0 * baryU + tiling1 * baryV + tiling2 * baryW;
        vec4 vertexColor = color0 * baryU + color1 * baryV + color2 * baryW;
        vec4 texel = u_MaterialFlags.x != 0 ? textureLod(u_AlbedoTexture, uv * tiling, 0.0) : vec4(1.0);
        uint packed = packUnorm4x8(clamp(texel * vertexColor * u_Albedo, 0.0, 1.0));

        ivec3 store = WrapStore(ivec3(x, y, z), u_ScrollOffset.xyz, res);
        imageAtomicMax(u_Voxels, store, packed);
        imageAtomicMax(u_Normals, store, packSnorm4x8(vec4(n, 1.0)));
    }
}