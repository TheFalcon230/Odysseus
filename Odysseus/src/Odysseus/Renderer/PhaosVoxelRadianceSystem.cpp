#include "odcpch.h"
#include "Odysseus/Renderer/PhaosVoxelRadianceSystem.h"

#include "Odysseus/Renderer/PhaosGI.h"

namespace Odysseus
{
	void PhaosVoxelRadianceSystem::Init()
	{
		PhaosGI::InitRadianceResources();
	}

	void PhaosVoxelRadianceSystem::Shutdown()
	{
		PhaosGI::ShutdownRadianceResources();
	}

	void PhaosVoxelRadianceSystem::UpdateDirectLighting()
	{
		PhaosGI::InjectDirectLighting();
	}

	void PhaosVoxelRadianceSystem::UpdateIndirectLighting(uint32_t bounceCount)
	{
		PhaosGI::PropagateIndirectLighting(bounceCount);
	}

	void PhaosVoxelRadianceSystem::BindForRendering(float intensity, bool enabled)
	{
		PhaosGI::DrawPhaos(intensity, enabled);
	}

	void PhaosVoxelRadianceSystem::EndFrame()
	{
		PhaosGI::EndFrame();
	}
}
