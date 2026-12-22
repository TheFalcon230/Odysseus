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
};

layout(r32ui, binding = 0) uniform uimage3D u_Voxels;
layout(r32ui, binding = 1) uniform uimage3D u_Normals; // RGBA8 packed, A = occupancy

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
    uint  packed = packUnorm4x8(vec4(u_Albedo.rgb, 1.0));

    for (int z = bmin.z; z <= bmax.z; ++z)
    for (int y = bmin.y; y <= bmax.y; ++y)
    for (int x = bmin.x; x <= bmax.x; ++x)
    {
        vec3 center = vec3(x, y, z) + 0.5;
        if (abs(dot(n, center) - planeD) > radius)
            continue;

        ivec3 store = WrapStore(ivec3(x, y, z), u_ScrollOffset.xyz, res);
        imageAtomicMax(u_Voxels, store, packed);
        imageAtomicMax(u_Normals, store, packSnorm4x8(vec4(n, 1.0)));
    }
}