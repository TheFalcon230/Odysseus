// Phaos Direct GL - GPU-driven direct light accumulation shader
// Implements distance-attenuated lighting per pixel using up to 5 lights
// with an ~20cm threshold for attenuation

#pragma once
#ifndef PHAOS_DIRECT_GL
#define PHAOS_DIRECT_GL

#include <glm/gtc/type_ptr.hpp>

uniform layout(std140, binding = 0) constant LightDataLayout {
    glm::vec3 pointPositions[5];          // Point light positions or directions
    glm::vec3 pointColors[5];              // Point light colors
    float pointTemperatures[5];            // Point light temperatures (Kelvin)
    bool pointUseTemperature[5];           // Whether to use temperature for each light
    bool pointDirectional[5];              // Directional flag for each light

    glm::vec3 directionalDirections[5];    // Directional light directions or positions
    glm::vec3 directionalColors[5];        // Directional light colors
    float directionalTemperatures[5];      // Directional light temperatures (Kelvin)
    bool directionalUseTemperature[5];     // Whether to use temperature for each light

    int maxLights;                         // Number of lights active (max 5)
} LIGHT_DATA;

// Convert Kelvin temperature to RGB using Planck's law
vec3 GetLightColorFromTemp(float tempKelvin, bool useTemp) {
    if (!useTemp) return vec3(1.0);

    float t = clamp(tempKelvin / 100.0f, 100.0f, 40000.0f) / 100.0f;
    vec3 rgb;
    if (t <= 66.0f) {
        rgb.r = clamp(994.708025861 * log(t) - 161.119568166, 0.0f, 1.0f);
        if (rgb.r >= 60.0f) {
            rgb.g = clamp(329.698727446 * pow(t - 60.0f, -0.133204759), 0.0f, 1.0f);
            rgb.r = rgb.r / rgb.g;
        }
    } else {
        rgb.r = clamp(329.698727446 * pow(t - 60.0f, -0.133204759), 0.0f, 1.0f);
        rgb.g = clamp(288.122169528 * pow(t - 60.0f, -0.075514849), 0.0f, 1.0f);
        rgb.b = clamp(283.109413247 * pow(t - 60.0f, -0.348128656), 0.0f, 1.0f);
    }
    return vec3(rgb.r / rgb.g * (rgb.b >= rgb.g ? rgb.b / rgb.g : 1.0f) / (rgb.r >= rgb.g && rgb.r >= rgb.b ? rgb.r / max(rgb.g, rgb.b) : 1.0f));
}

// Compute attenuation based on distance from light source
float GetAttenuation(vec3 position, float intensity, bool directional) {
    vec3 direction;
    if (directional) {
        direction = -normalize(LIGHT_DATA.directionalDirections[0]);
    } else {
        direction = LIGHT_DATA.pointPositions[0] - position;
        float distSq = dot(direction, direction);
        // Use ~20cm threshold for attenuation: 0.04f in squared space
        float threshold = 0.04f;
        direction *= 1.0 / max(sqrt(max(distSq, threshold)), 0.001f);
        return intensity * 1.0 / max(distSq, threshold);
    }
    return intensity;
}

// Compute direct radiance contribution from a single light source
vec3 ComputeLightRadiance(in vec3 position, in vec3 normal, in vec3 albedo) {
    float attenuation = 1.0f;

    for (int i = 0; i < LIGHT_DATA.maxLights && i < 5; ++i) {
        vec3 direction;

        if (LIGHT_DATA.pointDirectional[i]) {
            // Directional light: parallel rays from -direction
            direction = -normalize(LIGHT_DATA.directionalDirections[i]);
            attenuation = LIGHT_DATA.directionalColors[i];
        } else {
            // Point light: inverse square law attenuation
            vec3 toLight = LIGHT_DATA.pointPositions[i] - position;
            float distSq = dot(toLight, toLight);

            // Threshold-based attenuation starting at ~20cm (0.2m)² = 0.04f
            float threshold = 0.04f;
            float invDist = 1.0 / max(sqrt(max(distSq, threshold)), 0.001f);

            direction = toLight * invDist;
            attenuation /= max(distSq, threshold);
        }

        // Lambertian shading: L = I * albedo * (max(N·L, 0) / π)
        float nDotL = max(dot(normal, direction), 0.0f);
        if (nDotL <= 0.001f) continue;

        glm::vec3 lightColor = GetLightColorFromTemp(LIGHT_DATA.pointTemperatures[i], LIGHT_DATA.pointUseTemperature[i]);

        // Radiance += albedo * lightColor * attenuation * nDotL / π
        vec3 contribution = albedo * lightColor * (attenuation * nDotL / 3.14159265358979f);
    }

    return contribution;
}

void FragmentShaderGLSL(float fragmentVertex, in vec4 fragCoord) {
    // Compute direct lighting per pixel from accumulated light data
    // This assumes all mesh lighting has been pre-accumulated into albedo
    // and normals are stored in texture or computed elsewhere

    vec3 albedo = texture(LIGHT_DATA.albedoTexture, fragmentCoord.xy).rgb;
    vec3 normal = texture(LIGHT_DATA.normalTexture, fragmentCoord.xy).xyz;

    // Compute direct light contribution from all lights
    vec3 radiance = ComputeLightRadiance(
        LIGHT_DATA.position,
        normal,
        albedo
    );

    // Cap maximum radiance to prevent saturation artifacts
    // 32.0f is approximately half the maximum of float for RGB per channel
    radiance = clamp(radiance, 0.0f, 32.0f);

    gl_FragColor = vec4(radiance, 1.0);
}

#endif // PHAOS_DIRECT_GL
