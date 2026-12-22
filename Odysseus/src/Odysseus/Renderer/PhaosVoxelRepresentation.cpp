#include "odcpch.h"
#include "Odysseus/Renderer/PhaosVoxelRepresentation.h"

#include "Odysseus/Renderer/PhaosGI.h"

namespace Odysseus
{
	void PhaosVoxelRepresentation::Init()
	{
		PhaosGI::Init();
	}

	void PhaosVoxelRepresentation::Shutdown()
	{
		PhaosGI::Shutdown();
	}

	void PhaosVoxelRepresentation::BeginFrame(const glm::vec3& cameraPosition)
	{
		PhaosGI::BeginFrame(cameraPosition);
	}

	void PhaosVoxelRepresentation::SubmitMesh(const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		PhaosGI::VoxelizeMesh(transform, mesh);
	}

	void PhaosVoxelRepresentation::EndFrame()
	{
		PhaosGI::EndFrame();
	}
}
