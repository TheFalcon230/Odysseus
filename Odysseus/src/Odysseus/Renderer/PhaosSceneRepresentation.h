#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include "Odysseus/Core/Core.h"

namespace Odysseus
{
	struct MeshRendererComponent;

	// Owns the spatial representation of scene data used by Phaos.
	// Implementations may use voxels, SDFs, sparse bricks, or other encodings.
	class ODYSSEUS_API PhaosSceneRepresentation
	{
	public:
		virtual ~PhaosSceneRepresentation() = default;

		virtual void Init() = 0;
		virtual void Shutdown() = 0;

		virtual void BeginFrame(const glm::vec3& cameraPosition) = 0;
		virtual void SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh) = 0;
		virtual void FinalizeScene() = 0;
	};
}
