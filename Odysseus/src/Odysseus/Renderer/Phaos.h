#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include "Odysseus/Core/Core.h"
#include "Odysseus/Renderer/PhaosRegionalWorld.h"

namespace Odysseus
{
	struct MeshRendererComponent;

	// Renderer-facing Phaos API. Concrete GI representations remain internal.
	class ODYSSEUS_API Phaos
	{
	public:
		static void Init();
		static void Shutdown();

		static void BeginFrame(const glm::vec3& cameraPosition);
		static void SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh);
		static void FinalizeScene();
		static void UpdateDirectLighting();
		static void UpdateIndirectLighting(uint32_t bounceCount = 2);
		static void BindForRendering(float intensity, bool enabled);
		static void EndFrame();

		// Debug controls are exposed through the core so scene code does not
		// need to include a concrete representation implementation.
		static void DrawDebug();

		static void SetPhaosEnabled(bool enabled);
		static bool IsPhaosEnabled();

		static void SetDebugEnabled(bool enabled);
		static bool IsDebugEnabled();
		static void SetDebugLevel(int level);
		static int GetDebugLevel();
		static void SetRegionalDebug(bool enabled);
		static bool IsRegionalDebugEnabled();
		static void SetRegionalDebugLOD(int lod);
		static int GetRegionalDebugLOD();
		static uint32_t GetLevelCount();
		static void SetResolution(uint32_t resolution);
		static uint32_t GetResolution();
		static PhaosRegionalStats GetRegionalStats();
	};
}
