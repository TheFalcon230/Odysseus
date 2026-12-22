#pragma once

#include "Odysseus/Renderer/PhaosSceneRepresentation.h"

namespace Odysseus
{
	// Transitional adapter around the existing voxel clipmap implementation.
	// It keeps voxel-specific calls behind the scene-representation contract.
	class ODYSSEUS_API PhaosVoxelRepresentation final : public PhaosSceneRepresentation
	{
	public:
		void Init() override;
		void Shutdown() override;

		void BeginFrame(const glm::vec3& cameraPosition) override;
		void SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh) override;
		void FinalizeScene() override;
	};
}
