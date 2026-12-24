#type vertex
#version 450 core

// Full-screen triangle-quad vertex shader. a_Position is [-1, 1] on each axis.
layout(location = 0) in vec2 a_Position;
layout(location = 0) out vec2 v_TexCoord;

// Reject candidate radiance samples that lie on a depth silhouette. A single
// low-resolution GI sample can otherwise mix a bright surface through a thin opening.

void main()
{
	v_TexCoord = a_Position * 0.5f + 0.5f;
	gl_Position = vec4(a_Position, 0.0f, 1.0f);
}

#type fragment
#version 450 core

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 FragColor;

// Scene buffers used to reconstruct surface positions and sample indirect radiance.
layout(binding = 0) uniform sampler2D u_SceneColor;
layout(binding = 1) uniform sampler2D u_SceneDepth;
layout(binding = 2) uniform sampler2D u_GIInput;
layout(binding = 7) uniform sampler2D u_SecondBounceInput;
layout(binding = 8) uniform sampler2D u_HistoryInput;

// Settings mapping:
// u_SSGISettings.x = debug view, y = ray count, z = step count, w = minimum ray length.
// u_SSGIParameters.x = maximum ray length, y = ray length scale, z = base thickness,
// w = pixel-based thickness scale.
// u_SSGISurfaceParameters.x = ray-origin normal bias, y = thickness growth with distance,
// z = pass index, w = filter step size.
layout(std140, binding = 6) uniform SSGIData
{
	mat4 u_ViewProjection;
	mat4 u_InverseViewProjection;
	mat4 u_PreviousViewProjection;
	vec4 u_CameraPositionAndIntensity;
	vec4 u_SSGISettings;
	vec4 u_SSGIParameters;
	vec4 u_SSGISurfaceParameters;
	vec4 u_BounceParameters;
};

// Convert a depth-buffer UV and depth value back into a world-space position.
vec3 ReconstructWorldPosition(vec2 uv, float depth)
{
	vec4 clipPosition = vec4(uv * 2.0f - 1.0f, depth * 2.0f - 1.0f, 1.0f);
	vec4 worldPosition = u_InverseViewProjection * clipPosition;
	return worldPosition.xyz / worldPosition.w;
}

// Build a tangent-space direction around the surface normal; height favors grazing or normal rays.
vec3 BuildHemisphereDirection(vec3 normal, float angle, float height)
{
	vec3 tangent = normalize(cross(normal, abs(normal.y) < 0.99f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f)));
	vec3 bitangent = cross(normal, tangent);
	float radius = sqrt(max(1.0f - height * height, 0.0f));
	return normalize(tangent * cos(angle) * radius + bitangent * sin(angle) * radius + normal * height);
}

// Interleaved-gradient noise gives neighbouring trace pixels decorrelated,
 // high-frequency rotations without a noise texture or extra texture fetch.
float InterleavedGradientNoise(vec2 pixel)
{
	return fract(52.9829189f * fract(dot(pixel, vec2(0.06711056f, 0.00583715f))));
}

float SampleSequence(vec2 pixel, float sampleIndex)
{
	float spatialPhase = InterleavedGradientNoise(pixel);
	return fract(spatialPhase + sampleIndex * 0.61803398875f);
}

vec3 ClampRadiance(vec3 radiance)
{
	float luminance = dot(radiance, vec3(0.2126f, 0.7152f, 0.0722f));
	return luminance > 8.0f ? radiance * (8.0f / luminance) : radiance;
}

// Reconstruct the surface normal at a sampled screen-space position.
vec3 ReconstructNormal(vec2 uv)
{
	vec2 texel = 1.0f / vec2(textureSize(u_SceneDepth, 0));
	float depth = texture(u_SceneDepth, uv).r;
	float depthRight = texture(u_SceneDepth, uv + vec2(texel.x, 0.0f)).r;
	float depthUp = texture(u_SceneDepth, uv + vec2(0.0f, texel.y)).r;
	if (depth >= 0.999999f || depthRight >= 0.999999f || depthUp >= 0.999999f)
		return vec3(0.0f);

	vec3 position = ReconstructWorldPosition(uv, depth);
	vec3 positionRight = ReconstructWorldPosition(uv + vec2(texel.x, 0.0f), depthRight);
	vec3 positionUp = ReconstructWorldPosition(uv + vec2(0.0f, texel.y), depthUp);
	vec3 normal = cross(positionRight - position, positionUp - position);
	float normalLengthSquared = dot(normal, normal);
	return normalLengthSquared > 0.00000001f ? normalize(normal) : vec3(0.0f);
}

bool ReconstructSurface(vec2 uv, out vec3 position, out vec3 normal, out float pixelWorldSize)
{
	vec2 texel = 1.0f / vec2(textureSize(u_SceneDepth, 0));
	vec2 rightOffset = uv.x + texel.x < 1.0f ? vec2(texel.x, 0.0f) : vec2(-texel.x, 0.0f);
	vec2 upOffset = uv.y + texel.y < 1.0f ? vec2(0.0f, texel.y) : vec2(0.0f, -texel.y);
	float depth = texture(u_SceneDepth, uv).r;
	float depthRight = texture(u_SceneDepth, uv + rightOffset).r;
	float depthUp = texture(u_SceneDepth, uv + upOffset).r;
	if (depth >= 0.999999f || depthRight >= 0.999999f || depthUp >= 0.999999f)
		return false;

	position = ReconstructWorldPosition(uv, depth);
	vec3 positionRight = ReconstructWorldPosition(uv + rightOffset, depthRight);
	vec3 positionUp = ReconstructWorldPosition(uv + upOffset, depthUp);
	vec3 crossProduct = cross(positionRight - position, positionUp - position);
	float normalLengthSquared = dot(crossProduct, crossProduct);
	if (normalLengthSquared < 0.00000001f)
		return false;

	pixelWorldSize = max(max(length(positionRight - position), length(positionUp - position)), 0.0001f);
	normal = crossProduct * inversesqrt(normalLengthSquared);
	if (dot(normal, u_CameraPositionAndIntensity.xyz - position) < 0.0f)
		normal = -normal;
	return true;
}

bool IsDepthDiscontinuityAtUV(vec2 uv, vec3 centerPosition, float pixelWorldSize, float thickness)
{
	vec2 texel = 1.0f / vec2(textureSize(u_SceneDepth, 0));
	const vec2 offsets[4] = vec2[4](
		vec2(texel.x, 0.0f), vec2(-texel.x, 0.0f),
		vec2(0.0f, texel.y), vec2(0.0f, -texel.y));
	float edgeThreshold = max(pixelWorldSize * 3.0f, thickness * 4.0f);
	for (int i = 0; i < 4; ++i)
	{
		vec2 neighborUV = uv + offsets[i];
		if (any(lessThan(neighborUV, vec2(0.0f))) || any(greaterThan(neighborUV, vec2(1.0f))))
			return true;
		float neighborDepth = texture(u_SceneDepth, neighborUV).r;
		if (neighborDepth >= 0.999999f)
			return true;
		vec3 neighborPosition = ReconstructWorldPosition(neighborUV, neighborDepth);
		if (length(neighborPosition - centerPosition) > edgeThreshold)
			return true;
	}
	return false;
}

void main()
{
	vec4 sceneColor = texture(u_SceneColor, v_TexCoord);
	int ssgiPass = int(u_SSGISurfaceParameters.z + 0.5f);
	int filterStep = max(int(u_SSGISurfaceParameters.w + 0.5f), 1);
	if (ssgiPass == 4)
	{
		vec3 currentGI = texture(u_GIInput, v_TexCoord).rgb;
		float currentDepth = texture(u_SceneDepth, v_TexCoord).r;
		if (u_SSGISurfaceParameters.w < 0.5f || currentDepth >= 0.999999f)
		{
			FragColor = vec4(currentGI, currentDepth);
			return;
		}

		vec3 worldPosition = ReconstructWorldPosition(v_TexCoord, currentDepth);
		vec4 previousClip = u_PreviousViewProjection * vec4(worldPosition, 1.0f);
		if (previousClip.w <= 0.0f)
		{
			FragColor = vec4(currentGI, currentDepth);
			return;
		}
		vec3 previousNDC = previousClip.xyz / previousClip.w;
		vec2 previousUV = previousNDC.xy * 0.5f + 0.5f;
		float expectedPreviousDepth = previousNDC.z * 0.5f + 0.5f;
		if (any(lessThan(previousUV, vec2(0.0f))) || any(greaterThan(previousUV, vec2(1.0f)))
			|| expectedPreviousDepth < 0.0f || expectedPreviousDepth > 1.0f)
		{
			FragColor = vec4(currentGI, currentDepth);
			return;
		}

		vec4 history = texture(u_HistoryInput, previousUV);
		float depthThreshold = max(0.0015f, currentDepth * 0.012f);
		if (abs(history.a - expectedPreviousDepth) > depthThreshold)
		{
			FragColor = vec4(currentGI, currentDepth);
			return;
		}

		// Clamp reprojected history to the current 3x3 neighborhood to suppress ghosting.
		vec2 giTexel = 1.0f / vec2(textureSize(u_GIInput, 0));
		vec3 neighborhoodMin = currentGI;
		vec3 neighborhoodMax = currentGI;
		for (int y = -1; y <= 1; ++y)
			for (int x = -1; x <= 1; ++x)
			{
				vec3 sampleGI = texture(u_GIInput, v_TexCoord + vec2(x, y) * giTexel).rgb;
				neighborhoodMin = min(neighborhoodMin, sampleGI);
				neighborhoodMax = max(neighborhoodMax, sampleGI);
			}
		vec3 clampedHistory = clamp(history.rgb, neighborhoodMin, neighborhoodMax);
		float relativeChange = length(currentGI - clampedHistory) / max(length(currentGI), 0.05f);
		float historyWeight = mix(0.88f, 0.20f, smoothstep(0.08f, 0.60f, relativeChange));
		FragColor = vec4(mix(currentGI, clampedHistory, historyWeight), currentDepth);
		return;
	}

	if (ssgiPass == 2)
	{
		if (u_SSGISettings.x > 0.5f)
		{
			FragColor = vec4(texture(u_GIInput, v_TexCoord).rgb, sceneColor.a);
			return;
		}

		vec3 centerPosition, centerNormal;
		float centerPixelWorldSize;
		vec3 gi = vec3(0.0f);
		float totalWeight = 0.0f;
		if (ReconstructSurface(v_TexCoord, centerPosition, centerNormal, centerPixelWorldSize))
		{
			vec2 giTexel = 1.0f / vec2(textureSize(u_GIInput, 0));
			for (int y = -1; y <= 1; ++y)
				for (int x = -1; x <= 1; ++x)
				{
					vec2 sampleUV = clamp(v_TexCoord + vec2(x, y) * giTexel, vec2(0.0f), vec2(1.0f));
					vec3 samplePosition, sampleNormal;
					float samplePixelWorldSize;
					if (!ReconstructSurface(sampleUV, samplePosition, sampleNormal, samplePixelWorldSize))
						continue;
					float depthWeight = exp(-abs(dot(samplePosition - centerPosition, centerNormal)) / max(centerPixelWorldSize * 4.0f, 0.001f));
					float normalWeight = pow(max(dot(centerNormal, sampleNormal), 0.0f), 20.0f);
					float spatialWeight = (x == 0 ? 2.0f : 1.0f) * (y == 0 ? 2.0f : 1.0f);
					float weight = depthWeight * normalWeight * spatialWeight;
					gi += texture(u_GIInput, sampleUV).rgb * weight;
					totalWeight += weight;
				}
		}
		if (totalWeight <= 0.0001f)
		{
			ivec2 giSize = textureSize(u_GIInput, 0);
			ivec2 giPixel = clamp(ivec2(v_TexCoord * vec2(giSize)), ivec2(0), giSize - 1);
			gi = texelFetch(u_GIInput, giPixel, 0).rgb;
		}
		else
			gi /= totalWeight;

		vec3 secondBounce = texture(u_SecondBounceInput, v_TexCoord).rgb;
		vec3 composed = pow(max(sceneColor.rgb, vec3(0.0f)), vec3(2.2f));
		composed += (gi + secondBounce * u_BounceParameters.x) * u_CameraPositionAndIntensity.w;
		FragColor = vec4(pow(clamp(composed, 0.0f, 1.0f), vec3(1.0f / 2.2f)), sceneColor.a);
		return;
	}

	if (ssgiPass == 1)
	{
		vec3 centerPosition, centerNormal;
		float centerPixelWorldSize;
		if (!ReconstructSurface(v_TexCoord, centerPosition, centerNormal, centerPixelWorldSize))
			{
				FragColor = texture(u_GIInput, v_TexCoord);
				return;
			}

		ivec2 textureDimensions = textureSize(u_GIInput, 0);
		vec2 texel = 1.0f / vec2(textureDimensions);
		vec3 filteredGI = vec3(0.0f);
		float totalWeight = 0.0f;
		const float kernel[5] = float[5](1.0f, 4.0f, 6.0f, 4.0f, 1.0f);
		for (int y = -2; y <= 2; ++y)
		{
			for (int x = -2; x <= 2; ++x)
			{
				vec2 sampleUV = v_TexCoord + vec2(x, y) * texel * float(filterStep);
				if (any(lessThan(sampleUV, vec2(0.0f))) || any(greaterThan(sampleUV, vec2(1.0f))))
					continue;

				vec3 samplePosition, sampleNormal;
				float samplePixelWorldSize;
				if (!ReconstructSurface(sampleUV, samplePosition, sampleNormal, samplePixelWorldSize))
					continue;

				float spatialWeight = kernel[x + 2] * kernel[y + 2];
				float depthScale = max(centerPixelWorldSize * float(filterStep) * 1.25f, 0.0001f);
				float depthWeight = exp(-abs(dot(samplePosition - centerPosition, centerNormal)) / depthScale);
				float normalWeight = pow(max(dot(centerNormal, sampleNormal), 0.0f), 24.0f);
				float weight = spatialWeight * depthWeight * normalWeight;
				filteredGI += texture(u_GIInput, sampleUV).rgb * weight;
				totalWeight += weight;
			}
		}

		vec3 centerGI = texture(u_GIInput, v_TexCoord).rgb;
		FragColor = vec4(totalWeight > 0.0f ? filteredGI / totalWeight : centerGI, 1.0f);
		return;
	}

	float depth = texture(u_SceneDepth, v_TexCoord).r;
	if (depth >= 0.999999f)
	{
		FragColor = u_SSGISettings.x > 0.5f ? vec4(0.0f, 0.0f, 0.0f, 1.0f) : vec4(0.0f);
		return;
	}

	vec3 worldPosition, normal;
	float pixelWorldSize;
	if (!ReconstructSurface(v_TexCoord, worldPosition, normal, pixelWorldSize))
	{
		FragColor = u_SSGISettings.x > 0.5f ? vec4(0.0f, 0.0f, 0.0f, 1.0f) : vec4(0.0f);
		return;
	}

	float rotation = InterleavedGradientNoise(gl_FragCoord.xy) * 6.2831853f;
	vec3 indirectRadiance = vec3(0.0f);
	float hitCount = 0.0f;
	int rayCount = clamp(int(u_SSGISettings.y + 0.5f), 1, 32);
	int stepCount = clamp(int(u_SSGISettings.z + 0.5f), 1, 64);
	float minRayLength = max(u_SSGISettings.w, 0.001f);
	float maxRayLength = max(u_SSGIParameters.x, minRayLength);
	float rayLength = clamp(max(minRayLength, pixelWorldSize * u_SSGIParameters.y), minRayLength, maxRayLength);
	float thickness = max(u_SSGIParameters.z, pixelWorldSize * u_SSGIParameters.w);

	for (int ray = 0; ray < rayCount; ++ray)
	{
		float rayJitter = SampleSequence(gl_FragCoord.xy, float(ray) + 1.0f);
		float angle = rotation + 6.2831853f * (float(ray) + rayJitter) / float(rayCount);
		float heightSample = SampleSequence(gl_FragCoord.xy + vec2(19.19f, 7.17f), float(ray) + 1.0f);
		float height = sqrt(max(1.0f - heightSample, 0.0001f));
		vec3 direction = BuildHemisphereDirection(normal, angle, height);
		for (int step = 1; step <= stepCount; ++step)
		{
			float distanceAlongRay = rayLength * float(step) / float(stepCount);
			vec3 rayPosition = worldPosition + normal * u_SSGISurfaceParameters.x + direction * distanceAlongRay;
			vec4 clipPosition = u_ViewProjection * vec4(rayPosition, 1.0f);
			if (clipPosition.w <= 0.0f)
				continue;

			vec3 projected = clipPosition.xyz / clipPosition.w;
			if (projected.z < -1.0f || projected.z > 1.0f)
				continue;
			vec2 sampleUV = projected.xy * 0.5f + 0.5f;
			if (any(lessThan(sampleUV, vec2(0.0f))) || any(greaterThan(sampleUV, vec2(1.0f))))
				continue;

			// Snap hit tests to one depth/color texel. Linear filtering here can
			// blend foreground and background across a thin opening.
			ivec2 sceneSize = textureSize(u_SceneDepth, 0);
			ivec2 scenePixel = clamp(ivec2(sampleUV * vec2(sceneSize)), ivec2(0), sceneSize - 1);
			sampleUV = (vec2(scenePixel) + 0.5f) / vec2(sceneSize);
			float sampleDepth = texelFetch(u_SceneDepth, scenePixel, 0).r;
			if (sampleDepth >= 0.999999f)
				continue;

			vec3 surfacePosition = ReconstructWorldPosition(sampleUV, sampleDepth);
			vec3 sampleViewDirection = normalize(u_CameraPositionAndIntensity.xyz - rayPosition);
			float depthSeparation = dot(surfacePosition - rayPosition, sampleViewDirection);
			float hitThickness = min(
				thickness + distanceAlongRay * u_SSGISurfaceParameters.y,
				max(thickness * 3.0f, pixelWorldSize * 2.0f));
			if (depthSeparation > 0.0f && depthSeparation < hitThickness
				&& dot(surfacePosition - worldPosition, direction) > 0.0f)
			{
				vec3 hitPosition, hitNormal;
				float hitPixelWorldSize;
				if (!ReconstructSurface(sampleUV, hitPosition, hitNormal, hitPixelWorldSize))
					continue;
				if (IsDepthDiscontinuityAtUV(sampleUV, hitPosition, hitPixelWorldSize, hitThickness))
					continue;
				// Validate the intersection against the candidate surface plane as well
				// as camera depth; this rejects samples that merely cross a silhouette.
				float planeDistance = abs(dot(rayPosition - hitPosition, hitNormal));
				if (planeDistance > hitThickness * 1.5f)
					continue;

				vec3 receiverToHit = surfacePosition - worldPosition;
				float hitDistanceSquared = max(dot(receiverToHit, receiverToHit), 0.0001f);
				vec3 receiverToHitDirection = receiverToHit * inversesqrt(hitDistanceSquared);
				float receiverCosine = max(dot(normal, receiverToHitDirection), 0.0f);
				float hitCosine = max(dot(hitNormal, -receiverToHitDirection), 0.0f);
				ivec2 radiancePixel = clamp(ivec2(sampleUV * vec2(textureSize(u_SceneColor, 0))),
					ivec2(0), textureSize(u_SceneColor, 0) - 1);
				vec3 radiance = ssgiPass == 3
					? texelFetch(u_GIInput, clamp(ivec2(sampleUV * vec2(textureSize(u_GIInput, 0))),
						ivec2(0), textureSize(u_GIInput, 0) - 1), 0).rgb
					: pow(max(texelFetch(u_SceneColor, radiancePixel, 0).rgb, vec3(0.0f)), vec3(2.2f));
				radiance = ClampRadiance(radiance);
				float distanceAttenuation = 1.0f / max(sqrt(hitDistanceSquared), 1.0f);
				float rangeFade = 1.0f - distanceAlongRay / rayLength;
				vec3 rayContribution = radiance * receiverCosine * hitCosine * distanceAttenuation * rangeFade;
				indirectRadiance += ClampRadiance(rayContribution);
				hitCount += 1.0f;
				break;
			}
		}
	}

	// Debug mode is routed through the same upsampler but bypasses temporal
	// accumulation and denoising, exposing the actual raw radiance estimate.
	FragColor = vec4(hitCount > 0.0f ? ClampRadiance(indirectRadiance / hitCount) : vec3(0.0f), 1.0f);
}
