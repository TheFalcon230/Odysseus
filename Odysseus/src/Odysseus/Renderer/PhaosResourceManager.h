#pragma once

#include "Odysseus/Renderer/PhaosSceneRepresentation.h"
#include "Odysseus/Renderer/PhaosRadianceSystem.h"

namespace Odysseus
{
	// Coordinates the lifetime of Phaos modules. Each module owns its own GPU
	// objects; this manager guarantees a single, ordered initialization/shutdown.
	class ODYSSEUS_API PhaosResourceManager
	{
	public:
		void Initialize(PhaosSceneRepresentation& scene, PhaosRadianceSystem& radiance);
		void Shutdown(PhaosSceneRepresentation& scene, PhaosRadianceSystem& radiance);
		bool IsInitialized() const { return m_Initialized; }

	private:
		bool m_Initialized = false;
	};
}
