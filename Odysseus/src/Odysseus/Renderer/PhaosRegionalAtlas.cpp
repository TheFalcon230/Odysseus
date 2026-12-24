#include "odcpch.h"
#include "Odysseus/Renderer/PhaosRegionalAtlas.h"
#include "Odysseus/Renderer/RenderCommand.h"

#include <algorithm>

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
		radianceSpec.MipLevels = 6; // 32^3 brick hierarchy: 32, 16, 8, 4, 2, 1.
		m_Radiance = Texture3D::Create(radianceSpec);
		m_Bounce = Texture3D::Create(radianceSpec);
		m_Directional = Texture3D::Create(radianceSpec);

		if (!IsInitialized())
		{
			Shutdown();
			return false;
		}

		m_RadianceInjectShader = Shader::Create("assets/shaders/phaosRegionalRadianceInject.glsl");
		m_RadianceBounceShader = Shader::Create("assets/shaders/phaosRegionalRadianceBounce.glsl");
		m_RadianceMipShader = Shader::Create("assets/shaders/phaosRegionalRadianceMip.glsl");
		m_BrickUBO = UniformBuffer::Create(sizeof(GpuBrickBuffer), 13, BufferUsageType::DYNAMIC_DRAW);
		m_DispatchUBO = UniformBuffer::Create(sizeof(DispatchData), 12, BufferUsageType::DYNAMIC_DRAW);
		m_RadianceMipUBO = UniformBuffer::Create(sizeof(RadianceMipData), 15, BufferUsageType::DYNAMIC_DRAW);
		m_DebugUBO = UniformBuffer::Create(sizeof(glm::ivec4), 17, BufferUsageType::DYNAMIC_DRAW);
		m_GpuData = GpuBrickBuffer{};
		m_GpuData.Settings = glm::ivec4(0, BrickResolution, GridX * BrickResolution, GridY * BrickResolution);
		if (!m_RadianceInjectShader || !m_RadianceBounceShader || !m_RadianceMipShader || !m_BrickUBO || !m_DispatchUBO || !m_RadianceMipUBO || !m_DebugUBO)
		{
			Shutdown();
			return false;
		}
		m_BrickUBO->SetData(0, sizeof(m_GpuData), &m_GpuData);
		const glm::ivec4 debugSettings(m_DebugLOD, 0, 0, 0);
		m_DebugUBO->SetData(0, sizeof(debugSettings), &debugSettings);
		return true;
	}

	void PhaosRegionalAtlas::Shutdown()
	{
		m_Albedo = nullptr;
		m_Normals = nullptr;
		m_Radiance = nullptr;
		m_Bounce = nullptr;
		m_Directional = nullptr;
		m_RadianceInjectShader = nullptr;
		m_RadianceBounceShader = nullptr;
		m_RadianceMipShader = nullptr;
		m_BrickUBO = nullptr;
		m_DispatchUBO = nullptr;
		m_RadianceMipUBO = nullptr;
		m_DebugUBO = nullptr;
		m_GpuData = GpuBrickBuffer{};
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

	bool PhaosRegionalAtlas::SetBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize, uint32_t lod)
	{
		if (!IsInitialized() || !m_BrickUBO || !IsValidSlot(slot) || voxelSize <= 0.0f)
			return false;
		const glm::ivec3 atlasOrigin = GetSlotOrigin(slot);
		m_GpuData.Bricks[slot].OriginAndVoxelSize = glm::vec4(worldOrigin, voxelSize);
		m_GpuData.Bricks[slot].AtlasOriginAndLOD = glm::ivec4(atlasOrigin, static_cast<int>(lod));
		m_GpuData.Settings.x = glm::max(m_GpuData.Settings.x, static_cast<int>(slot + 1));
		m_BrickUBO->SetData(0, sizeof(m_GpuData), &m_GpuData);
		return true;
	}

	void PhaosRegionalAtlas::RemoveBrick(uint32_t slot)
	{
		if (!IsInitialized() || !m_BrickUBO || !IsValidSlot(slot))
			return;
		m_GpuData.Bricks[slot] = GpuBrickEntry{};
		if (static_cast<int>(slot + 1) == m_GpuData.Settings.x)
		{
			int lastActive = static_cast<int>(slot) - 1;
			while (lastActive >= 0 && m_GpuData.Bricks[lastActive].OriginAndVoxelSize.w <= 0.0f)
				--lastActive;
			m_GpuData.Settings.x = lastActive + 1;
		}
		m_BrickUBO->SetData(0, sizeof(m_GpuData), &m_GpuData);
	}

	void PhaosRegionalAtlas::InjectDirectLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize)
	{
		if (!IsInitialized() || !m_DispatchUBO || !IsValidSlot(slot) || voxelSize <= 0.0f || !m_RadianceInjectShader)
			return;

		const glm::ivec3 atlasOrigin = GetSlotOrigin(slot);
		m_GpuData.Bricks[slot].OriginAndVoxelSize = glm::vec4(worldOrigin, voxelSize);
		m_DispatchData.AtlasOrigin = glm::ivec4(atlasOrigin, 0);
		m_DispatchData.BrickOriginSize = glm::vec4(worldOrigin, voxelSize);
		m_DispatchData.BrickSettings = glm::ivec4(int(BrickResolution), 0, 0, 0);
		m_DispatchUBO->SetData(0, sizeof(m_DispatchData), &m_DispatchData);
		m_DispatchUBO->Bind();
		m_RadianceInjectShader->Bind();
		m_Albedo->Bind(0);
		m_Normals->Bind(1);
		m_Radiance->BindImage(0, false, true);
		m_Directional->BindImage(1, false, true);
		RenderCommand::DispatchCompute(BrickResolution / 4, BrickResolution / 4, BrickResolution / 4);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
	}


	void PhaosRegionalAtlas::PropagateIndirectLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize)
	{
		if (!IsInitialized() || !m_DispatchUBO || !IsValidSlot(slot) || voxelSize <= 0.0f || !m_RadianceBounceShader)
			return;

		const glm::ivec3 atlasOrigin = GetSlotOrigin(slot);
		m_DispatchData.AtlasOrigin = glm::ivec4(atlasOrigin, 0);
		m_DispatchData.BrickOriginSize = glm::vec4(worldOrigin, voxelSize);
		m_DispatchData.BrickSettings = glm::ivec4(int(BrickResolution), 0, 0, 0);
		m_DispatchUBO->SetData(0, sizeof(m_DispatchData), &m_DispatchData);
		m_DispatchUBO->Bind();
		m_RadianceBounceShader->Bind();
		m_Albedo->Bind(0);
		m_Normals->Bind(1);
		m_Radiance->Bind(2);
		m_Bounce->BindImage(0, false, true);
		RenderCommand::DispatchCompute(BrickResolution / 4, BrickResolution / 4, BrickResolution / 4);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
		GenerateRadianceMips(slot);
	}

	void PhaosRegionalAtlas::GenerateRadianceMips(uint32_t slot)
	{
		if (!IsInitialized() || !m_RadianceMipShader || !m_RadianceMipUBO || !IsValidSlot(slot))
			return;

		const glm::ivec3 baseOrigin = GetSlotOrigin(slot);
		for (uint32_t mip = 1; mip < 6; ++mip)
		{
			const int sourceResolution = int(BrickResolution >> (mip - 1));
			const int destinationResolution = int(BrickResolution >> mip);
			RadianceMipData data{};
			data.SourceOrigin = glm::ivec4(baseOrigin / int(1u << (mip - 1)), 0);
			data.DestinationOrigin = glm::ivec4(baseOrigin / int(1u << mip), 0);
			data.Settings = glm::ivec4(sourceResolution, destinationResolution, int(mip - 1), 0);
			m_RadianceMipUBO->SetData(0, sizeof(data), &data);
			m_RadianceMipUBO->Bind();
			m_RadianceMipShader->Bind();
			m_Radiance->Bind(0);
			m_Bounce->Bind(1);
			m_Directional->Bind(2);
			m_Radiance->BindImage(0, false, true, mip);
			m_Bounce->BindImage(1, false, true, mip);
			m_Directional->BindImage(2, false, true, mip);
			RenderCommand::DispatchCompute((destinationResolution + 3) / 4,
				(destinationResolution + 3) / 4, (destinationResolution + 3) / 4);
			RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
		}
	}

	void PhaosRegionalAtlas::BindForDebug() const
	{
		if (!IsInitialized() || !m_BrickUBO || !m_DebugUBO) return;
		m_BrickUBO->Bind();
		m_DebugUBO->Bind();
		m_Albedo->Bind(0);
	}

	void PhaosRegionalAtlas::SetDebugLOD(int lod)
	{
		m_DebugLOD = std::max(0, std::min(lod, 5));
		if (m_DebugUBO)
		{
			const glm::ivec4 settings(m_DebugLOD, 0, 0, 0);
			m_DebugUBO->SetData(0, sizeof(settings), &settings);
		}
	}

	void PhaosRegionalAtlas::BindForSampling() const
	{
		if (!IsInitialized() || !m_BrickUBO)
			return;
		m_BrickUBO->Bind();
		m_Radiance->Bind(41);
		m_Bounce->Bind(43);
		m_Directional->Bind(42);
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
		auto clearMipChain = [x, y, z](const Ref<Texture3D>& texture)
		{
			for (uint32_t mip = 0; mip < texture->GetSpecification().MipLevels; ++mip)
			{
				const uint32_t scale = 1u << mip;
				const uint32_t brickSize = std::max(1u, BrickResolution / scale);
				texture->ClearRegion(x / scale, y / scale, z / scale,
					brickSize, brickSize, brickSize, mip);
			}
		};
		clearMipChain(m_Radiance);
		clearMipChain(m_Bounce);
		clearMipChain(m_Directional);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
		return true;
	}
}
