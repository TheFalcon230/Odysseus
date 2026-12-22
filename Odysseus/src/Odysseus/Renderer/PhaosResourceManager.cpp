#include "odcpch.h"
#include "Odysseus/Renderer/PhaosResourceManager.h"

namespace Odysseus
{
	void PhaosResourceManager::Initialize(PhaosSceneRepresentation& scene, PhaosRadianceSystem& radiance)
	{
		if (m_Initialized)
			return;

		scene.Init();
		radiance.Init();
		m_Initialized = true;
	}

	void PhaosResourceManager::Shutdown(PhaosSceneRepresentation& scene, PhaosRadianceSystem& radiance)
	{
		if (!m_Initialized)
			return;

		// Release consumers before the scene data they depend on.
		radiance.Shutdown();
		scene.Shutdown();
		m_Initialized = false;
	}
}
