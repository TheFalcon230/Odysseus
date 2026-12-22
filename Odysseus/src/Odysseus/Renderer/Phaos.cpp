#include "odcpch.h"
#include "Odysseus/Renderer/Phaos.h"

#include "Odysseus/Renderer/PhaosGI.h"

namespace Odysseus
{
	void Phaos::Init()
	{
		PhaosGI::Init();
	}

	void Phaos::Shutdown()
	{
		PhaosGI::Shutdown();
	}

	void Phaos::BeginFrame(const glm::vec3& cameraPosition)
	{
		PhaosGI::BeginFrame(cameraPosition);
	}

	void Phaos::SubmitMesh(const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		PhaosGI::VoxelizeMesh(transform, mesh);
	}

	void Phaos::UpdateDirectLighting()
	{
		PhaosGI::InjectDirectLighting();
	}

	void Phaos::UpdateIndirectLighting(uint32_t bounceCount)
	{
		PhaosGI::PropagateIndirectLighting(bounceCount);
	}

	void Phaos::BindForRendering(float intensity, bool enabled)
	{
		PhaosGI::DrawPhaos(intensity, enabled);
	}

	void Phaos::EndFrame()
	{
		PhaosGI::EndFrame();
	}

	void Phaos::DrawDebug()
	{
		PhaosGI::DrawDebug();
	}
}
