#type compute
#version 450 core

layout(local_size_x = 64) in;

layout(std430, binding = 0) readonly buffer Vertices { float b_Vertices[]; };
layout(std430, binding = 1) readonly buffer Indices  { uint  b_Indices[];  };

layout(std140, binding = 7) uniform PhaosVoxelizeData
{
    mat4  u_Model;
    vec4  u_Albedo;
    ivec4 u_WindowMin;
    ivec4 u_ScrollOffset;
    ivec4 u_Resolution;
    vec4  u_VoxelSize;
    uvec4 u_TriangleCount;
    ivec4 u_MaterialFlags;
};

layout(r32ui, binding = 0) uniform uimage3D u_Voxels;
layout(r32ui, binding = 1) uniform uimage3D u_Normals;
layout(binding = 3) uniform sampler2D u_AlbedoTexture;

const uint VERTEX_STRIDE = 24u;

vec3 ToWindowSpace(uint vertexIndex)
{
    uint o = vertexIndex * VERTEX_STRIDE;
    vec3 local = vec3(b_Vertices[o], b_Vertices[o + 1], b_Vertices[o + 2]);
    vec3 world = (u_Model * vec4(local, 1.0)).xyz;
    return world / u_VoxelSize.x - vec3(u_WindowMin.xyz);
}

ivec3 WrapStore(ivec3 coord, ivec3 scroll, ivec3 res)
{
    ivec3 s = (coord + scroll) % res;
    return (s + res) % res;
}

bool AxisSeparatesTriangleFromBox(vec3 axis, vec3 v0, vec3 v1, vec3 v2)
{
    float axisLengthSquared = dot(axis, axis);
    if (axisLengthSquared < 1e-12)
        return false;

    float p0 = dot(v0, axis);
    float p1 = dot(v1, axis);
    float p2 = dot(v2, axis);
    float radius = 0.5 * (abs(axis.x) + abs(axis.y) + abs(axis.z));
    return min(p0, min(p1, p2)) > radius || max(p0, max(p1, p2)) < -radius;
}

// Full triangle/AABB SAT: 3 box axes, triangle normal and 9 edge cross axes.
bool IntersectsVoxelBox(vec3 p0, vec3 p1, vec3 p2, ivec3 voxel)
{
    vec3 center = vec3(voxel) + 0.5;
    vec3 v0 = p0 - center;
    vec3 v1 = p1 - center;
    vec3 v2 = p2 - center;

    vec3 triMin = min(v0, min(v1, v2));
    vec3 triMax = max(v0, max(v1, v2));
    if (any(greaterThan(triMin, vec3(0.5))) || any(lessThan(triMax, vec3(-0.5))))
        return false;

    vec3 e0 = v1 - v0;
    vec3 e1 = v2 - v1;
    vec3 e2 = v0 - v2;
    if (AxisSeparatesTriangleFromBox(cross(e0, vec3(1,0,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e0, vec3(0,1,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e0, vec3(0,0,1)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e1, vec3(1,0,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e1, vec3(0,1,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e1, vec3(0,0,1)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e2, vec3(1,0,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e2, vec3(0,1,0)), v0, v1, v2)
        || AxisSeparatesTriangleFromBox(cross(e2, vec3(0,0,1)), v0, v1, v2))
        return false;

    vec3 normal = cross(e0, e1);
    float planeDistance = dot(normal, v0);
    float planeRadius = 0.5 * (abs(normal.x) + abs(normal.y) + abs(normal.z));
    return abs(planeDistance) <= planeRadius;
}

void main()
{
    uint tri = gl_GlobalInvocationID.x;
    if (tri >= u_TriangleCount.x)
        return;

    vec3 p0 = ToWindowSpace(b_Indices[tri * 3u + 0u]);
    vec3 p1 = ToWindowSpace(b_Indices[tri * 3u + 1u]);
    vec3 p2 = ToWindowSpace(b_Indices[tri * 3u + 2u]);

    vec3 faceNormal = cross(p1 - p0, p2 - p0);
    float normalLength = length(faceNormal);
    if (normalLength < 1e-8)
        return;
    vec3 n = faceNormal / normalLength;

    ivec3 res = u_Resolution.xyz;
    ivec3 bmin = max(ivec3(floor(min(p0, min(p1, p2)) - vec3(1e-5))), ivec3(0));
    ivec3 bmax = min(ivec3(floor(max(p0, max(p1, p2)) + vec3(1e-5))), res - 1);
    if (any(greaterThan(bmin, bmax)))
        return;

    uint i0 = b_Indices[tri * 3u + 0u];
    uint i1 = b_Indices[tri * 3u + 1u];
    uint i2 = b_Indices[tri * 3u + 2u];
    uint o0 = i0 * VERTEX_STRIDE;
    uint o1 = i1 * VERTEX_STRIDE;
    uint o2 = i2 * VERTEX_STRIDE;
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

    float planeD = dot(n, p0);
    for (int z = bmin.z; z <= bmax.z; ++z)
    for (int y = bmin.y; y <= bmax.y; ++y)
    for (int x = bmin.x; x <= bmax.x; ++x)
    {
        ivec3 voxel = ivec3(x, y, z);
        if (!IntersectsVoxelBox(p0, p1, p2, voxel))
            continue;

        // SAT decides coverage. Project the voxel centre onto the triangle plane
        // only to obtain stable interpolated material attributes for that voxel.
        vec3 center = vec3(voxel) + 0.5;
        vec3 projected = center - n * (dot(n, center) - planeD);
        vec3 relative = projected - p0;
        float d20 = dot(relative, edge0);
        float d21 = dot(relative, edge1);
        float baryV = (d11 * d20 - d01 * d21) / baryDenom;
        float baryW = (d00 * d21 - d01 * d20) / baryDenom;
        vec3 bary = max(vec3(1.0 - baryV - baryW, baryV, baryW), vec3(0.0));
        float barySum = bary.x + bary.y + bary.z;
        if (barySum <= 1e-8)
            bary = vec3(1.0, 0.0, 0.0);
        else
            bary /= barySum;

        vec2 uv = uv0 * bary.x + uv1 * bary.y + uv2 * bary.z;
        float tiling = tiling0 * bary.x + tiling1 * bary.y + tiling2 * bary.z;
        vec4 vertexColor = color0 * bary.x + color1 * bary.y + color2 * bary.z;
        vec4 texel = u_MaterialFlags.x != 0 ? textureLod(u_AlbedoTexture, uv * tiling, 0.0) : vec4(1.0);
        uint packed = packUnorm4x8(clamp(texel * vertexColor * u_Albedo, 0.0, 1.0));

        ivec3 store = WrapStore(voxel, u_ScrollOffset.xyz, res);
        imageAtomicMax(u_Voxels, store, packed);
        imageAtomicMax(u_Normals, store, packSnorm4x8(vec4(n, 1.0)));
    }
}
