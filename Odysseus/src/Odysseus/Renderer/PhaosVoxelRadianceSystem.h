#pragma once

#include "Odysseus/Renderer/PhaosRadianceSystem.h"

namespace Odysseus
{
	// Transitional radiance adapter around the current PhaosGI implementation.
	class ODYSSEUS_API PhaosVoxelRadianceSystem final : public PhaosRadianceSystem
	{
	public:
		void Init() override;
		void Shutdown() override;

		void UpdateDirectLighting() override;
		void UpdateIndirectLighting(uint32_t bounceCount) override;
		void BindForRendering(float intensity, bool enabled) override;
		void EndFrame() override;
	};
}
