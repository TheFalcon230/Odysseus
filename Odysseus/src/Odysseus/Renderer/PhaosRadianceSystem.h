#pragma once

#include <cstdint>
#include "Odysseus/Core/Core.h"

namespace Odysseus
{
	// Produces and exposes lighting derived from the active scene representation.
	// Geometry storage and radiance storage are separate architectural concerns.
	class ODYSSEUS_API PhaosRadianceSystem
	{
	public:
		virtual ~PhaosRadianceSystem() = default;

		virtual void Init() = 0;
		virtual void Shutdown() = 0;

		virtual void UpdateDirectLighting() = 0;
		virtual void UpdateIndirectLighting(uint32_t bounceCount) = 0;
		virtual void BindForRendering(float intensity, bool enabled) = 0;
		virtual void EndFrame() = 0;
	};
}
