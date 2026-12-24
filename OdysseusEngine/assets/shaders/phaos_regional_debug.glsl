#type vertex
#version 450 core

layout(location = 0) in vec3 a_Position;

layout(std140, binding = 0) uniform CameraBuffer
{
    mat4 u_ViewProjection;
    mat4 u_View;
    vec4 u_CameraPosition;
};

struct PhaosBrickEntry
{
    vec4 OriginAndVoxelSize;
    ivec4 AtlasOriginAndLOD;
};

layout(std140, binding = 13) uniform PhaosRegionalBrickBuffer
{
    ivec4 u_Settings;
    PhaosBrickEntry u_Bricks[128];
};

layout(binding = 0) uniform usampler3D u_RegionalAlbedo;

layout(std140, binding = 17) uniform PhaosRegionalDebugBuffer
{
    ivec4 u_DebugSettings; // x = maximum visible regional LOD
};

layout(location = 0) out vec4 v_Color;

const uint BRICK_RESOLUTION = 32u;
const uint VOXELS_PER_BRICK = BRICK_RESOLUTION * BRICK_RESOLUTION * BRICK_RESOLUTION;

void main()
{
    uint instance = uint(gl_InstanceIndex);
    uint slot = instance / VOXELS_PER_BRICK;
    uint voxelIndex = instance % VOXELS_PER_BRICK;

    if (slot >= uint(u_Settings.x))
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        v_Color = vec4(0.0);
        return;
    }

    PhaosBrickEntry brick = u_Bricks[slot];
    float voxelSize = brick.OriginAndVoxelSize.w;
    if (voxelSize <= 0.0 || brick.AtlasOriginAndLOD.w > u_DebugSettings.x)
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        v_Color = vec4(0.0);
        return;
    }

    uvec3 localVoxel = uvec3(
        voxelIndex % BRICK_RESOLUTION,
        (voxelIndex / BRICK_RESOLUTION) % BRICK_RESOLUTION,
        voxelIndex / (BRICK_RESOLUTION * BRICK_RESOLUTION));

    ivec3 atlasVoxel = brick.AtlasOriginAndLOD.xyz + ivec3(localVoxel);
    uint packedAlbedo = texelFetch(u_RegionalAlbedo, atlasVoxel, 0).r;
    if (packedAlbedo == 0u)
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        v_Color = vec4(0.0);
        return;
    }

    vec3 voxelCenter = brick.OriginAndVoxelSize.xyz + (vec3(localVoxel) + 0.5) * voxelSize;
    vec3 worldPosition = voxelCenter + a_Position * voxelSize * 0.95;

    vec3 face = abs(a_Position);
    vec3 normal = face.x > face.y && face.x > face.z ? vec3(sign(a_Position.x), 0.0, 0.0)
               : face.y > face.z ? vec3(0.0, sign(a_Position.y), 0.0)
                                 : vec3(0.0, 0.0, sign(a_Position.z));
    float shade = 0.6 + 0.4 * max(dot(normal, normalize(vec3(0.4, 0.8, 0.3))), 0.0);

    v_Color = vec4(unpackUnorm4x8(packedAlbedo).rgb * shade, 1.0);
    gl_Position = u_ViewProjection * vec4(worldPosition, 1.0);
}

#type fragment
#version 450 core

layout(location = 0) in vec4 v_Color;
layout(location = 0) out vec4 o_Color;
layout(location = 1) out int o_ID;

void main()
{
    o_Color = v_Color;
    o_ID = -1;
}
