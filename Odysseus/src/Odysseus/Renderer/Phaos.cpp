#include "odcpch.h"
#include "Odysseus/Renderer/Phaos.h"

#include "Odysseus/Renderer/PhaosGI.h"
#include "Odysseus/Renderer/PhaosVoxelRepresentation.h"
#include "Odysseus/Renderer/PhaosVoxelRadianceSystem.h"
#include "Odysseus/Renderer/PhaosResourceManager.h"

namespace Odysseus
{
	static bool s_bIsPhaosEnabled = false;
	static PhaosVoxelRepresentation s_SceneRepresentation;
	static PhaosVoxelRadianceSystem s_RadianceSystem;
	static PhaosResourceManager s_ResourceManager;
	void Phaos::Init()
	{
		s_ResourceManager.Initialize(s_SceneRepresentation, s_RadianceSystem);
	}

	void Phaos::Shutdown()
	{
		s_ResourceManager.Shutdown(s_SceneRepresentation, s_RadianceSystem);
	}

	void Phaos::BeginFrame(const glm::vec3& cameraPosition)
	{
		s_SceneRepresentation.BeginFrame(cameraPosition);
	}

	void Phaos::SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		s_SceneRepresentation.SubmitMesh(objectId, transform, mesh);
	}

	void Phaos::FinalizeScene()
	{
		s_SceneRepresentation.FinalizeScene();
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

	void Phaos::SetPhaosEnabled(bool enabled)
	{
		s_bIsPhaosEnabled = enabled;
	}

	bool Phaos::IsPhaosEnabled()
	{
		return s_bIsPhaosEnabled;
	}

	void Phaos::SetDebugEnabled(bool enabled)
	{
		PhaosGI::EnableDebug(enabled);
	}

	bool Phaos::IsDebugEnabled()
	{
		return PhaosGI::IsDebugEnabled();
	}

	void Phaos::SetDebugLevel(int level)
	{
		PhaosGI::SetDebugLevel(level);
	}

	int Phaos::GetDebugLevel()
	{
		return PhaosGI::GetDebugLevel();
	}

	void Phaos::SetRegionalDebug(bool enabled)
	{
		PhaosGI::SetRegionalDebug(enabled);
	}

	bool Phaos::IsRegionalDebugEnabled()
	{
		return PhaosGI::IsRegionalDebugEnabled();
	}

	void Phaos::SetRegionalDebugLOD(int lod)
	{
		PhaosGI::SetRegionalDebugLOD(lod);
	}

	int Phaos::GetRegionalDebugLOD()
	{
		return PhaosGI::GetRegionalDebugLOD();
	}

	uint32_t Phaos::GetLevelCount()
	{
		return PhaosGI::LevelCount;
	}

	void Phaos::SetResolution(uint32_t resolution)
	{
		PhaosGI::SetResolution(resolution);
	}

	uint32_t Phaos::GetResolution()
	{
		return PhaosGI::GetResolution();
	}

	PhaosRegionalStats Phaos::GetRegionalStats()
	{
		return PhaosGI::GetRegionalStats();
	}
}
