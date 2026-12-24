#pragma once
#include "Odysseus/Renderer/Texture.h"
#include "Odysseus/Renderer/Sprite.h"

#include "Odysseus/Renderer/Camera.h"
#include "Odysseus/Renderer/EditorCamera.h"
#include <Odysseus/Scene/Components.h>

#include "Odysseus/Renderer/UniformBuffer.h"

#include "Odysseus/Renderer/PhaosGI.h"

namespace Odysseus
{
	class Framebuffer;

	class ODYSSEUS_API Renderer2D
	{
	public:
		enum class RenderPass
		{
			Shadow,
			Geometry,
			Lighting,
			Transparent,
			PostProcessing
		};

		static void Init();
		static void Shutdown();

		static void BeginScene(const Camera& camera, glm::mat4 transform);
		static void BeginScene(const OrthographicCamera& camera);
		static void BeginScene(const EditorCamera& camera);
		static void EndScene();
		static void BeginRenderPass(RenderPass pass);
		static void EndRenderPass(RenderPass pass);
		static void Flush();

		static void DrawSprite(const glm::mat4& transform, SpriteRendererComponent& src, int entityID);
		static void DrawSprite(const glm::mat4& transform, const Ref<Texture2D>& texture, int entityID = -1);
		static bool PrepareMesh(MeshRendererComponent& src, int entityID);
		static void DrawMesh(const glm::mat4& transform, MeshRendererComponent& src, int entityID);
		static void DrawSkyAtmosphere(const glm::vec3& sunDirection);
		static constexpr uint32_t MaxPointLights = 16;
		static constexpr uint32_t DirectionalShadowCascadeCount = 4;
		static bool SetDirectionalShadowResolution(uint32_t resolution);
		static uint32_t GetDirectionalShadowResolution();
		static void BeginShadowPass(const glm::mat4& lightViewProjection, int directionalLightIndex, float lightDepthRange, uint32_t shadowMapResolution, float worldUnitPerTexel, int cascadeIndex, float cascadeFarDistance);
		static void BeginPointShadowFace(const glm::mat4& lightViewProjection, const glm::vec3& lightPosition, float farPlane, int pointLightIndex, uint32_t faceIndex, uint32_t shadowMapResolution);
		static void DrawSpriteShadow(const glm::mat4& transform);
		static void DrawMeshShadow(const glm::mat4& transform, MeshRendererComponent& src, int entityID);
		static void EndShadowPass();

		struct SSGISettings
		{
			float Intensity = 4.0f;
			int RayCount = 12;
			int StepCount = 16;
			float MinRayLength = 4.0f;
			float MaxRayLength = 40.0f;
			float RayLengthScale = 64.0f;
			float BaseThickness = 0.25f;
			float PixelThicknessScale = 3.0f;
			float RayOriginBias = 0.035f;
			float ThicknessDistanceScale = 0.15f;
			float SecondBounceEnergy = 0.35f;
			int TraceResolutionDivider = 8;
		};

		static void ApplyAntiAliasing(Framebuffer& sceneFramebuffer, const glm::mat4& viewProjection, int mode);
		static void ApplySSGI(Framebuffer& sceneFramebuffer, const glm::mat4& viewProjection, const glm::vec3& cameraPosition, bool debugView, const SSGISettings& settings);

		static void DrawPointLight(const glm::vec3& position, const glm::vec3& color, float intensity, bool useTemperature, int temperature, int entityID = -1);
		static void DrawDirectionalLight(const glm::vec3& direction, const glm::vec3& color, float intensity, bool useTemperature, int temperature, int entityID = -1);

		//Stats
		struct Statistics
		{
			uint32_t DrawCalls = 0;
			uint32_t QuadCount = 0;

			uint32_t GetTotalVertexCount() { return QuadCount * 4; }
			uint32_t GetTotalTrisCount() { return QuadCount * 6; }
		};

		static Statistics GetStats();
		static void ResetStats();
		
	private:
		static void NextBatch();
		static void StartBatch();
	};
}