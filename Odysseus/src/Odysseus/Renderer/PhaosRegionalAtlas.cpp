#include "odcpch.h"
#include "Odysseus/Renderer/PhaosRegionalAtlas.h"

namespace Odysseus
{
	bool PhaosRegionalAtlas::Initialize()
	{
		if (IsInitialized())
			return true;

		Texture3DSpecification integerSpec;
		integerSpec.Width = GridX * BrickResolution;
		integerSpec.Height = GridY * BrickResolution;
		integerSpec.Depth = GridZ * BrickResolution;
		integerSpec.Format = ImageFormat::R32UI;
		integerSpec.Linear = false;
		integerSpec.Repeat = false;

		Texture3DSpecification radianceSpec = integerSpec;
		radianceSpec.Format = ImageFormat::RGBA16F;
		radianceSpec.Linear = true;

		m_Albedo = Texture3D::Create(integerSpec);
		m_Normals = Texture3D::Create(integerSpec);
		m_Radiance = Texture3D::Create(radianceSpec);
		m_Directional = Texture3D::Create(radianceSpec);

		if (!IsInitialized())
		{
			Shutdown();
			return false;
		}
		return true;
	}

	void PhaosRegionalAtlas::Shutdown()
	{
		m_Albedo = nullptr;
		m_Normals = nullptr;
		m_Radiance = nullptr;
		m_Directional = nullptr;
	}

	glm::ivec3 PhaosRegionalAtlas::GetSlotOrigin(uint32_t slot)
	{
		if (slot >= Capacity)
			return glm::ivec3(-1);

		const uint32_t x = slot % GridX;
		const uint32_t y = (slot / GridX) % GridY;
		const uint32_t z = slot / (GridX * GridY);
		return glm::ivec3(x, y, z) * int(BrickResolution);
	}

	bool PhaosRegionalAtlas::ClearSlot(uint32_t slot)
	{
		if (!IsInitialized() || !IsValidSlot(slot))
			return false;

		const glm::ivec3 origin = GetSlotOrigin(slot);
		const uint32_t x = static_cast<uint32_t>(origin.x);
		const uint32_t y = static_cast<uint32_t>(origin.y);
		const uint32_t z = static_cast<uint32_t>(origin.z);
		m_Albedo->ClearRegion(x, y, z, BrickResolution, BrickResolution, BrickResolution);
		m_Normals->ClearRegion(x, y, z, BrickResolution, BrickResolution, BrickResolution);
		m_Radiance->ClearRegion(x, y, z, BrickResolution, BrickResolution, BrickResolution);
		m_Directional->ClearRegion(x, y, z, BrickResolution, BrickResolution, BrickResolution);
		return true;
	}
}
