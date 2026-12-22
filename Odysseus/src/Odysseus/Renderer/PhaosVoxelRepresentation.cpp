#include "odcpch.h"
#include "Odysseus/Renderer/PhaosVoxelRepresentation.h"

#include "Odysseus/Renderer/PhaosGI.h"

namespace Odysseus
{
	void PhaosVoxelRepresentation::Init()
	{
		PhaosGI::InitSceneResources();
	}

	void PhaosVoxelRepresentation::Shutdown()
	{
		PhaosGI::ShutdownSceneResources();
	}

	void PhaosVoxelRepresentation::BeginFrame(const glm::vec3& cameraPosition)
	{
		PhaosGI::BeginFrame(cameraPosition);
	}

	void PhaosVoxelRepresentation::SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		PhaosGI::SubmitMesh(objectId, transform, mesh);
	}

	void PhaosVoxelRepresentation::FinalizeScene()
	{
		PhaosGI::FinalizeScene();
	}

}
