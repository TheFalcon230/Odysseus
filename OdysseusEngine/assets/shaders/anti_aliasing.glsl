#type vertex
#version 450 core
layout(location = 0) in vec2 a_Position;
layout(location = 0) out vec2 v_TexCoord;
void main()
{
    v_TexCoord = a_Position * 0.5f + 0.5f;
    gl_Position = vec4(a_Position, 0.0f, 1.0f);
}

#type fragment
#version 450 core
layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_SceneColor;
layout(binding = 1) uniform sampler2D u_SceneDepth;
layout(binding = 2) uniform sampler2D u_HistoryColor;

layout(std140, binding = 7) uniform AntiAliasingData
{
    // x = mode (1 = FXAA, 2 = TAA), y = history valid, zw = texel size.
    vec4 u_AASettings;
    mat4 u_InverseViewProjection;
    mat4 u_PreviousViewProjection;
};

#define u_Mode int(u_AASettings.x)
#define u_HistoryValid int(u_AASettings.y)
#define u_TexelSize u_AASettings.zw

vec3 SampleColor(vec2 uv) { return texture(u_SceneColor, clamp(uv, vec2(0.0), vec2(1.0))).rgb; }

vec3 ApplyFXAA(vec2 uv)
{
    vec3 rgbM = SampleColor(uv);
    vec3 rgbNW = SampleColor(uv + vec2(-1.0, -1.0) * u_TexelSize);
    vec3 rgbNE = SampleColor(uv + vec2( 1.0, -1.0) * u_TexelSize);
    vec3 rgbSW = SampleColor(uv + vec2(-1.0,  1.0) * u_TexelSize);
    vec3 rgbSE = SampleColor(uv + vec2( 1.0,  1.0) * u_TexelSize);
    const vec3 luma = vec3(0.299, 0.587, 0.114);
    float lumaM = dot(rgbM, luma);
    float lumaMin = min(lumaM, min(min(dot(rgbNW,luma), dot(rgbNE,luma)), min(dot(rgbSW,luma), dot(rgbSE,luma))));
    float lumaMax = max(lumaM, max(max(dot(rgbNW,luma), dot(rgbNE,luma)), max(dot(rgbSW,luma), dot(rgbSE,luma))));
    vec2 direction;
    direction.x = -((dot(rgbNW,luma) + dot(rgbNE,luma)) - (dot(rgbSW,luma) + dot(rgbSE,luma)));
    direction.y =  ((dot(rgbNW,luma) + dot(rgbSW,luma)) - (dot(rgbNE,luma) + dot(rgbSE,luma)));
    float reduce = max((dot(rgbNW,luma)+dot(rgbNE,luma)+dot(rgbSW,luma)+dot(rgbSE,luma)) * (0.25 * 0.125), 1.0/128.0);
    float rcpDirMin = 1.0 / (min(abs(direction.x),abs(direction.y)) + reduce);
    direction = clamp(direction * rcpDirMin, vec2(-8.0), vec2(8.0)) * u_TexelSize;
    vec3 rgbA = 0.5 * (SampleColor(uv + direction * (1.0/3.0 - 0.5)) + SampleColor(uv + direction * (2.0/3.0 - 0.5)));
    vec3 rgbB = rgbA * 0.5 + 0.25 * (SampleColor(uv + direction * -0.5) + SampleColor(uv + direction * 0.5));
    float lumaB = dot(rgbB, luma);
    return (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
}

vec3 ApplyTAA(vec2 uv)
{
    vec3 current = SampleColor(uv);
    if (u_HistoryValid == 0)
        return current;

    float depth = texture(u_SceneDepth, uv).r;
    if (depth >= 0.999999)
        return current;

    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 world = u_InverseViewProjection * clip;
    if (abs(world.w) < 1e-6)
        return current;
    world /= world.w;
    vec4 previousClip = u_PreviousViewProjection * world;
    if (previousClip.w <= 1e-6)
        return current;
    vec2 previousUV = previousClip.xy / previousClip.w * 0.5 + 0.5;
    if (any(lessThan(previousUV, vec2(0.0))) || any(greaterThan(previousUV, vec2(1.0))))
        return current;

    vec3 neighborhoodMin = current;
    vec3 neighborhoodMax = current;
    for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
    {
        vec3 sampleColor = SampleColor(uv + vec2(x,y) * u_TexelSize);
        neighborhoodMin = min(neighborhoodMin, sampleColor);
        neighborhoodMax = max(neighborhoodMax, sampleColor);
    }
    vec3 history = texture(u_HistoryColor, previousUV).rgb;
    history = clamp(history, neighborhoodMin, neighborhoodMax);
    return mix(current, history, 0.9);
}

void main()
{
    vec3 color = u_Mode == 1 ? ApplyFXAA(v_TexCoord) : ApplyTAA(v_TexCoord);
    FragColor = vec4(color, texture(u_SceneColor, v_TexCoord).a);
}
