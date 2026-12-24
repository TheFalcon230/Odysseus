#pragma once
#include "Odysseus/Renderer/Texture3D.h"
#include "Odysseus/Renderer/PhaosRegionalWorld.h"
#include "Odysseus/Renderer/Shader.h"
#include "Odysseus/Renderer/UniformBuffer.h"
#include "Odysseus/Scene/Components.h"

namespace Odysseus
{
	class ODYSSEUS_API PhaosGI
	{
	public:
		static constexpr uint32_t LevelCount = 5;
		static uint32_t Resolution;
		static constexpr float BaseVoxelSize = 2.0f; // 20 cm, doubled at each level

		static void Init(); // Compatibility: initializes both resource groups.
		static void Shutdown();
		static void InitSceneResources();
		static void ShutdownSceneResources();
		static void InitRadianceResources();
		static void ShutdownRadianceResources();

		static void BeginFrame(const glm::vec3& cameraPosition); // update clipmap windows and begin scene submission
		static void SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh);
		static void FinalizeScene(); // rebuild only when scene content or clipmap windows change
		static void InjectDirectLighting();
		static void PropagateIndirectLighting(uint32_t bounceCount = 2);
		static void DrawPhaos(float intensity, bool enabled);
		static bool RegisterRegionalBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize, uint32_t lod);
		static void VoxelizeRegionalBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize, const glm::mat4& transform, MeshRendererComponent& mesh);
		static bool ClearRegionalBrick(uint32_t slot);
		static void InjectRegionalBrickLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize);
		static void PropagateRegionalBrickLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize);
		static void EndFrame(); // barrier

		static void SetResolution(uint32_t resolution);
		static uint32_t GetResolution();

		// Debugging
		static void SetDebugLevel(int level);
		static int GetDebugLevel();
		static void SetRegionalDebug(bool enabled);
		static bool IsRegionalDebugEnabled();
		static void SetRegionalDebugLOD(int lod);
		static int GetRegionalDebugLOD();
		static void DrawDebug();

		static void EnableDebug(bool enable);
		static bool IsDebugEnabled();
		static PhaosRegionalStats GetRegionalStats();
	};
}