#pragma once

#include <cstdint>
#include "Odysseus/Core/Core.h"
#include "Odysseus/Renderer/Texture3D.h"
#include "Odysseus/Renderer/Shader.h"
#include "Odysseus/Renderer/UniformBuffer.h"

namespace Odysseus
{
	// Fixed-capacity GPU atlas. A slot is a 32^3 brick; the 128 slots are
	// arranged 4 x 4 x 8, keeping each volume within a modest 128 x 128 x 256.
	class ODYSSEUS_API PhaosRegionalAtlas
	{
	public:
		static constexpr uint32_t BrickResolution = 32;
		static constexpr uint32_t GridX = 4;
		static constexpr uint32_t GridY = 4;
		static constexpr uint32_t GridZ = 8;
		static constexpr uint32_t Capacity = GridX * GridY * GridZ;

		bool Initialize();
		void Shutdown();
		bool IsInitialized() const { return m_Albedo && m_Normals && m_Radiance && m_Bounce && m_Directional; }

		bool ClearSlot(uint32_t slot);
		bool SetBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize, uint32_t lod);
		void RemoveBrick(uint32_t slot);
		void InjectDirectLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize);
		void PropagateIndirectLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize);
		void GenerateRadianceMips(uint32_t slot);
		void BindForSampling() const;
		void BindForDebug() const;
		void SetDebugLOD(int lod);
		int GetDebugLOD() const { return m_DebugLOD; }
		uint32_t GetDebugInstanceCount() const { return static_cast<uint32_t>(m_GpuData.Settings.x) * BrickResolution * BrickResolution * BrickResolution; }
		bool IsValidSlot(uint32_t slot) const { return slot < Capacity; }
		static glm::ivec3 GetSlotOrigin(uint32_t slot);

		const Ref<Texture3D>& GetAlbedo() const { return m_Albedo; }
		const Ref<Texture3D>& GetNormals() const { return m_Normals; }
		const Ref<Texture3D>& GetRadiance() const { return m_Radiance; }
		const Ref<Texture3D>& GetBounce() const { return m_Bounce; }
		const Ref<Texture3D>& GetDirectional() const { return m_Directional; }

	private:
		Ref<Texture3D> m_Albedo;
		Ref<Texture3D> m_Normals;
		Ref<Texture3D> m_Radiance;
		Ref<Texture3D> m_Bounce;
		Ref<Texture3D> m_Directional;
		Ref<Shader> m_RadianceInjectShader;
		Ref<Shader> m_RadianceBounceShader;
		Ref<Shader> m_RadianceMipShader;
		Ref<UniformBuffer> m_BrickUBO;
		Ref<UniformBuffer> m_DispatchUBO;
		Ref<UniformBuffer> m_RadianceMipUBO;
		struct RadianceMipData { glm::ivec4 SourceOrigin{0}; glm::ivec4 DestinationOrigin{0}; glm::ivec4 Settings{0}; };
		struct DispatchData { glm::ivec4 AtlasOrigin{0}; glm::vec4 BrickOriginSize{0.0f}; glm::ivec4 BrickSettings{int(BrickResolution), 0, 0, 0}; };
		struct GpuBrickEntry { glm::vec4 OriginAndVoxelSize{0.0f}; glm::ivec4 AtlasOriginAndLOD{0}; };
		struct GpuBrickBuffer { glm::ivec4 Settings{0}; GpuBrickEntry Bricks[Capacity]; };
		GpuBrickBuffer m_GpuData{};
		Ref<UniformBuffer> m_DebugUBO;
		int m_DebugLOD = 5;
		DispatchData m_DispatchData{};
	};
}
