#type vertex
#version 450 core

layout(location = 0) in vec3 a_Position; // cube in [-0.5, 0.5]

layout(std140, binding = 0) uniform CameraBuffer
{
	mat4 u_ViewProjection;
	mat4 u_View;
	vec4 u_CameraPosition;
};

layout(std140, binding = 8) uniform PhaosDebugBuffer
{
	ivec4 u_WindowMin;
	ivec4 u_ScrollOffset;
	ivec4 u_Resolution;
	vec4  u_VoxelSize;
	vec4  u_LevelColor;
};

layout(binding = 0) uniform usampler3D u_Volume;

layout(location = 0) out vec4 v_Color;

void main()
{
	ivec3 res = u_Resolution.xyz;
	int id = gl_InstanceIndex; // Vulkan-GLSL semantic: your shaders go through the Vulkan target first
	ivec3 store = ivec3(id % res.x, (id / res.x) % res.y, id / (res.x * res.y));

	uint texel = texelFetch(u_Volume, store, 0).r;
	if (texel == 0u)
	{
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // outside the clip volume -> culled
		v_Color = vec4(0.0);
		return;
	}

	// Toroidal texel -> absolute voxel -> world center
	ivec3 windowCoord = (store - u_ScrollOffset.xyz + res) % res;
	vec3 center = (vec3(u_WindowMin.xyz + windowCoord) + 0.5) * u_VoxelSize.x;
	vec3 world = center + a_Position * u_VoxelSize.x * 0.95;

	// Cheap face shading so the cubes read as volumes
	vec3 a = abs(a_Position);
	vec3 n = a.x > a.y && a.x > a.z ? vec3(sign(a_Position.x), 0, 0)
	       : a.y > a.z              ? vec3(0, sign(a_Position.y), 0)
	                                : vec3(0, 0, sign(a_Position.z));
	float shade = 0.6 + 0.4 * max(dot(n, normalize(vec3(0.4, 0.8, 0.3))), 0.0);

	vec3 albedo = mix(unpackUnorm4x8(texel).rgb, u_LevelColor.rgb, 0.25);
	v_Color = vec4(albedo * shade, 1.0);
	gl_Position = u_ViewProjection * vec4(world, 1.0);
}

#type fragment
#version 450 core

layout(location = 0) in vec4 v_Color;
layout(location = 0) out vec4 o_Color;
layout(location = 1) out int o_ID;

void main()
{
	o_Color = v_Color;
	o_ID = -1; // debug cubes are not pickable
}