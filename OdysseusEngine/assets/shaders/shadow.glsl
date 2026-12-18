#type vertex
#version 450 core

layout(location = 0) in vec3 a_Position;
layout(location = 0) out vec3 v_WorldPosition;
layout(location = 1) flat out vec4 v_PointPositionAndRange;
layout(location = 2) flat out float v_IsPointShadow;

layout(std140, binding = 4) uniform ShadowCameraBuffer
{
    mat4 u_LightViewProjection;
};

layout(std140, binding = 5) uniform ShadowModelBuffer
{
    mat4 u_Model;
};

layout(std140, binding = 3) uniform ShadowDataBuffer
{
    mat4 u_ShadowLightViewProjection[4];
    ivec4 u_ShadowSettings;
    vec4 u_ShadowParameters;
    vec4 u_PointPositionAndRange;
    vec4 u_CascadeSplits;
    vec4 u_CascadeParameters[4];
};

void main()
{
    vec4 worldPosition = u_Model * vec4(a_Position, 1.0);
    v_WorldPosition = worldPosition.xyz;
    v_PointPositionAndRange = u_PointPositionAndRange;
    v_IsPointShadow = u_ShadowParameters.z;
    gl_Position = u_LightViewProjection * worldPosition;
}

#type fragment
#version 450 core

layout(location = 0) in vec3 v_WorldPosition;
layout(location = 1) flat in vec4 v_PointPositionAndRange;
layout(location = 2) flat in float v_IsPointShadow;

void main()
{
    if (v_IsPointShadow > 0.5)
    {
        float dist = length(v_WorldPosition - v_PointPositionAndRange.xyz);
        gl_FragDepth = clamp(dist / v_PointPositionAndRange.w, 0.0, 1.0);
    }
    else
    {
        gl_FragDepth = gl_FragCoord.z;
    }
}
