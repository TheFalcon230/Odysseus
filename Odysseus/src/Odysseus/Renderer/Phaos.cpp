#include "odcpch.h"
#include "Odysseus/Renderer/Phaos.h"

#include "Odysseus/Renderer/PhaosGI.h"
#include "Odysseus/Renderer/PhaosVoxelRepresentation.h"

namespace Odysseus
{
	static PhaosVoxelRepresentation s_SceneRepresentation;
	void Phaos::Init()
	{
		s_SceneRepresentation.Init();
	}

	void Phaos::Shutdown()
	{
		s_SceneRepresentation.Shutdown();
	}

	void Phaos::BeginFrame(const glm::vec3& cameraPosition)
	{
		s_SceneRepresentation.BeginFrame(cameraPosition);
	}

	void Phaos::SubmitMesh(const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		s_SceneRepresentation.SubmitMesh(transform, mesh);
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
		s_SceneRepresentation.EndFrame();
	}

	void Phaos::DrawDebug()
	{
		PhaosGI::DrawDebug();
	}
}
