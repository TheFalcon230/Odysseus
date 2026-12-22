#include "odcpch.h"
#include "Odysseus/Renderer/Phaos.h"

#include "Odysseus/Renderer/PhaosGI.h"
#include "Odysseus/Renderer/PhaosVoxelRepresentation.h"
#include "Odysseus/Renderer/PhaosVoxelRadianceSystem.h"

namespace Odysseus
{
	static PhaosVoxelRepresentation s_SceneRepresentation;
	static PhaosVoxelRadianceSystem s_RadianceSystem;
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
		s_RadianceSystem.UpdateDirectLighting();
	}

	void Phaos::UpdateIndirectLighting(uint32_t bounceCount)
	{
		s_RadianceSystem.UpdateIndirectLighting(bounceCount);
	}

	void Phaos::BindForRendering(float intensity, bool enabled)
	{
		s_RadianceSystem.BindForRendering(intensity, enabled);
	}

	void Phaos::EndFrame()
	{
		s_RadianceSystem.EndFrame();
	}

	void Phaos::DrawDebug()
	{
		PhaosGI::DrawDebug();
	}
}
