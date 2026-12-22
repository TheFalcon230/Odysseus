#include "odcpch.h"
#include "PhaosGI.h"
#include "Texture3D.h"
#include "RenderCommand.h"

#include "Odysseus/Debug/Instrumentor.h"

#include <limits>

namespace Odysseus
{
	struct PhaosDebugData // matches PhaosDebugBuffer (std140)
	{
		glm::ivec4 WindowMin, ScrollOffset, Resolution;
		glm::vec4 VoxelSize, LevelColor;
	};

	static Ref<VertexArray> s_DebugCubeVA;
	static Ref<Shader> s_DebugShader;
	static Ref<UniformBuffer> s_DebugUBO;
	static int s_DebugLevel = 0; // 0 = off, 1..5 = level to display

	static bool s_DebugEnabled = false;

	uint32_t PhaosGI::Resolution = 128;

	struct PhaosLevel
	{
		Ref<Texture3D> Volume;
		Ref<Texture3D> NormalVolume;
		Ref<Texture3D> RadianceVolume;
		Ref<Texture3D> BounceVolume;
		Ref<Texture3D> FinalRadianceVolume;
		glm::ivec3 WindowMin{ 0 };
		float VoxelSize = 0.0f;
	};

	struct PhaosVoxelizeData // must match the std140 block in the shader
	{
		glm::mat4  Model;
		glm::vec4  Albedo;
		glm::ivec4 WindowMin;
		glm::ivec4 ScrollOffset;
		glm::ivec4 Resolution;
		glm::vec4  VoxelSize;
		glm::uvec4 TriangleCount;
		glm::ivec4 MaterialFlags;
	};
	struct PhaosBounceData // std140, binding = 11
	{
		glm::ivec4 WindowMin;
		glm::ivec4 ScrollOffset;
		glm::ivec4 Resolution;
		glm::vec4 VoxelSize;
	};
	struct PhaosShaderBuffer // std140, binding = 8 (PBR pass)
	{
		glm::vec4  CenterAndExtent;
		glm::vec4  Settings;      // x = intensity, y = enabled (>0.5), z = resolution
		glm::ivec4 ScrollOffset;  // xyz = toroidal wrap in [0, Resolution)
	};

	static PhaosLevel s_Levels[PhaosGI::LevelCount];
	static Ref<Shader> s_VoxelizeShader;
	static Ref<Shader> s_RadianceInjectShader;
	static Ref<Shader> s_RadianceBounceShader;
	static Ref<UniformBuffer> s_VoxelizeUBO;
	static Ref<UniformBuffer> s_PhaosUBO;
	static Ref<UniformBuffer> s_RadianceBounceUBO;

	static glm::ivec3 ComputeWrap(const glm::ivec3& windowMin)
	{
		const int r = int(PhaosGI::Resolution);
		return ((windowMin % r) + r) % r;
	}

	void PhaosGI::Init()
	{
		s_VoxelizeShader = Shader::Create("assets/shaders/phaosVoxelize.glsl");
		s_RadianceInjectShader = Shader::Create("assets/shaders/phaosRadianceInject.glsl");
		s_RadianceBounceShader = Shader::Create("assets/shaders/phaosRadianceBounce.glsl");
		s_RadianceBounceUBO = UniformBuffer::Create(sizeof(PhaosBounceData), 11, BufferUsageType::DYNAMIC_DRAW);
		s_VoxelizeUBO = UniformBuffer::Create(sizeof(PhaosVoxelizeData), 7, BufferUsageType::DYNAMIC_DRAW);
		s_PhaosUBO = UniformBuffer::Create(sizeof(PhaosShaderBuffer), 8, BufferUsageType::DYNAMIC_DRAW);

		// Create a cube VAO for debugging
		s_DebugShader = Shader::Create("assets/shaders/phaos_debug.glsl");
		s_DebugUBO = UniformBuffer::Create(sizeof(PhaosDebugData), 9, BufferUsageType::DYNAMIC_DRAW);

		float cube[] = { -.5f,-.5f,-.5f,  .5f,-.5f,-.5f,  .5f,.5f,-.5f,  -.5f,.5f,-.5f,
				 -.5f,-.5f, .5f,  .5f,-.5f, .5f,  .5f,.5f, .5f,  -.5f,.5f, .5f };
		uint32_t idx[] = { 0,2,1, 2,0,3,  4,5,6, 6,7,4,  0,3,7, 7,4,0,
						   1,5,6, 6,2,1,  0,4,5, 5,1,0,  3,2,6, 6,7,3 };
		s_DebugCubeVA = VertexArray::Create();
		auto vb = VertexBuffer::Create(cube, sizeof(cube));
		vb->SetLayout({ { ShaderDataType::Float3, "a_Position" } });
		s_DebugCubeVA->AddVertexBuffer(vb);
		s_DebugCubeVA->SetIndexBuffer(IndexBuffer::Create(idx, 36));

		Texture3DSpecification spec;
		spec.Width = spec.Height = spec.Depth = Resolution;
		spec.Format = ImageFormat::R32UI;
		for (auto& level : s_Levels)
			{
			level.Volume = Texture3D::Create(spec);
			level.NormalVolume = Texture3D::Create(spec);
			Texture3DSpecification radianceSpec = spec;
			radianceSpec.Format = ImageFormat::RGBA16F;
			radianceSpec.Linear = true;
			level.RadianceVolume = Texture3D::Create(radianceSpec);
			level.BounceVolume = Texture3D::Create(radianceSpec);
			level.FinalRadianceVolume = level.RadianceVolume;
		}
	}

	void PhaosGI::Shutdown()
	{
	}

	void PhaosGI::BeginFrame(const glm::vec3& cameraPosition)
	{
		for (uint32_t i = 0; i < LevelCount; ++i)
		{
			s_Levels[i].VoxelSize = BaseVoxelSize * float(1u << i);
			glm::ivec3 center = glm::ivec3(glm::floor(cameraPosition / s_Levels[i].VoxelSize));
			s_Levels[i].WindowMin = center - glm::ivec3(Resolution / 2); // snapped to the grid
			s_Levels[i].Volume->Clear(); // Rebuild geometry every frame until incremental updates are implemented.
			s_Levels[i].NormalVolume->Clear();
		}
	}

	static bool IsMeshInsideLevel(const glm::mat4& transform, const Asset::LocalBounds& localBounds, const PhaosLevel& level)
	{
		glm::vec3 worldMin(std::numeric_limits<float>::max());
		glm::vec3 worldMax(std::numeric_limits<float>::lowest());

		// Transform all 8 corners to handle rotation and negative/non-uniform scale.
		for (int x = 0; x < 2; ++x)
		{
			for (int y = 0; y < 2; ++y)
			{
				for (int z = 0; z < 2; ++z)
				{
					const glm::vec3 corner(
						x ? localBounds.Max.x : localBounds.Min.x,
						y ? localBounds.Max.y : localBounds.Min.y,
						z ? localBounds.Max.z : localBounds.Min.z
					);

					const glm::vec3 worldCorner =
						glm::vec3(transform * glm::vec4(corner, 1.0f));

					worldMin = glm::min(worldMin, worldCorner);
					worldMax = glm::max(worldMax, worldCorner);
				}
			}
		}

		const glm::vec3 volumeMin =
			glm::vec3(level.WindowMin) * level.VoxelSize;

		const glm::vec3 volumeMax =
			(glm::vec3(level.WindowMin) + glm::vec3(float(PhaosGI::Resolution)))
			* level.VoxelSize;

		// AABB intersection test.
		return
			worldMin.x <= volumeMax.x && worldMax.x >= volumeMin.x &&
			worldMin.y <= volumeMax.y && worldMax.y >= volumeMin.y &&
			worldMin.z <= volumeMax.z && worldMax.z >= volumeMin.z;
	}

	void PhaosGI::VoxelizeMesh(const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		ODC_PROFILE_SCOPE("PhaosGI VoxelizeMesh");

		if (!mesh.RenderData || !mesh.Mesh)
		{
			ODC_CORE_WARN("PhaosGI::VoxelizeMesh: Missing mesh data or RenderData, skipping voxelization.");
			return;
		}

		const auto& localBounds = mesh.Mesh->GetLocalBounds();

		auto& vb = mesh.RenderData->GetVertexBuffers()[0];
		auto& ib = mesh.RenderData->GetIndexBuffer();
		const uint32_t triCount = ib->GetCount() / 3;

		if (triCount == 0)
			return;

		s_VoxelizeShader->Bind();
		vb->BindAsStorage(0);
		ib->BindAsStorage(1);

		for (uint32_t i = 0; i < LevelCount; ++i)
		{
			const PhaosLevel& level = s_Levels[i];

			// Skip this level if the mesh cannot contribute to its volume.
			if (!IsMeshInsideLevel(transform, localBounds, level))
				continue;

			const glm::ivec3 wrap = ComputeWrap(level.WindowMin);

			PhaosVoxelizeData data{};
			data.Model = transform;
			data.Albedo = mesh.Color;
			data.WindowMin = glm::ivec4(level.WindowMin, 0);
			data.ScrollOffset = glm::ivec4(wrap, 0);
			data.Resolution = glm::ivec4(int(Resolution));
			data.VoxelSize = glm::vec4(level.VoxelSize);
			data.TriangleCount = glm::uvec4(triCount);
			data.MaterialFlags = glm::ivec4(mesh.Albedo ? 1 : 0, 0, 0, 0);

			if (mesh.Albedo)
				mesh.Albedo->Bind(3);

			s_VoxelizeUBO->SetData(0, sizeof(data), &data);

			level.Volume->BindImage(0, true, true);
			level.NormalVolume->BindImage(1, true, true);
			RenderCommand::DispatchCompute((triCount + 63) / 64, 1, 1);
		}
	}

	void PhaosGI::InjectDirectLighting(int activeLevel)
	{
		ODC_PROFILE_SCOPE("PhaosGI Direct Radiance Injection");
		const int levelIndex = std::clamp(activeLevel, 0, int(LevelCount) - 1);
		PhaosLevel& level = s_Levels[levelIndex];
		level.RadianceVolume->Clear();
		level.BounceVolume->Clear();
		level.FinalRadianceVolume = level.RadianceVolume;

		struct RadianceInjectData
		{
			glm::ivec4 WindowMin;
			glm::ivec4 ScrollOffset;
			glm::ivec4 Resolution;
			glm::vec4 VoxelSize;
		};
		RadianceInjectData data{};
		data.WindowMin = glm::ivec4(level.WindowMin, 0);
		data.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		data.Resolution = glm::ivec4(int(Resolution));
		data.VoxelSize = glm::vec4(level.VoxelSize);
		static Ref<UniformBuffer> injectUBO = UniformBuffer::Create(sizeof(RadianceInjectData), 10, BufferUsageType::DYNAMIC_DRAW);
		injectUBO->SetData(0, sizeof(data), &data);
		s_RadianceInjectShader->Bind();
		level.Volume->Bind(0);
		level.NormalVolume->Bind(1);
		level.RadianceVolume->BindImage(0, false, true);
		RenderCommand::DispatchCompute((Resolution + 3) / 4, (Resolution + 3) / 4, (Resolution + 3) / 4);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
	}


	void PhaosGI::PropagateIndirectLighting(int activeLevel, uint32_t bounceCount)
	{
		ODC_PROFILE_SCOPE("PhaosGI Indirect Radiance Bounces");
		if (bounceCount == 0)
			return;

		PhaosLevel& level = s_Levels[std::clamp(activeLevel, 0, int(LevelCount) - 1)];
		PhaosBounceData data{};
		data.WindowMin = glm::ivec4(level.WindowMin, 0);
		data.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		data.Resolution = glm::ivec4(int(Resolution));
		data.VoxelSize = glm::vec4(level.VoxelSize);
		s_RadianceBounceUBO->SetData(0, sizeof(data), &data);

		Ref<Texture3D> source = level.RadianceVolume;
		Ref<Texture3D> destination = level.BounceVolume;
		s_RadianceBounceShader->Bind();
		level.Volume->Bind(0);
		level.NormalVolume->Bind(1);

		for (uint32_t bounce = 0; bounce < bounceCount; ++bounce)
		{
			source->Bind(2);
			destination->BindImage(0, false, true);
			RenderCommand::DispatchCompute((Resolution + 3) / 4, (Resolution + 3) / 4, (Resolution + 3) / 4);
			RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
			std::swap(source, destination);
		}

		level.FinalRadianceVolume = source;
	}

	void PhaosGI::DrawPhaos(int activeLevel, float intensity, bool enabled)
	{
		ODC_PROFILE_SCOPE("PhaosGI DrawPhaos");

		const int levelIndex = std::clamp(activeLevel, 0, int(LevelCount) - 1);
		const PhaosLevel& level = s_Levels[levelIndex];
		const float extent = 0.5f * float(Resolution) * level.VoxelSize;
		const glm::vec3 center = (glm::vec3(level.WindowMin) + glm::vec3(0.5f * float(Resolution))) * level.VoxelSize;

		PhaosShaderBuffer gpuData{};
		gpuData.CenterAndExtent = glm::vec4(center, extent);
		gpuData.Settings = glm::vec4(intensity, enabled ? 1.0f : 0.0f, float(Resolution), 0.0f);
		gpuData.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);

		s_PhaosUBO->SetData(0, sizeof(gpuData), &gpuData);
		s_PhaosUBO->Bind(); // if your UniformBuffer supports explicit re-binding
		(level.FinalRadianceVolume ? level.FinalRadianceVolume : level.RadianceVolume)->Bind(31);
	}

	void PhaosGI::EndFrame()
	{
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
	}

	void PhaosGI::SetResolution(uint32_t resolution)
	{
		Resolution = resolution;
	}

	uint32_t PhaosGI::GetResolution()
	{
		return Resolution;
	}

	void PhaosGI::SetDebugLevel(int level)
	{
		s_DebugLevel = level;
	}

	int PhaosGI::GetDebugLevel()
	{
		return s_DebugLevel;
	}

	void PhaosGI::DrawDebug()
	{
		if (s_DebugLevel <= 0 || !s_DebugEnabled) return;
		const PhaosLevel& level = s_Levels[s_DebugLevel - 1];

		PhaosDebugData d{};
		d.WindowMin = glm::ivec4(level.WindowMin, 0);
		d.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		d.Resolution = glm::ivec4(int(Resolution));
		d.VoxelSize = glm::vec4(level.VoxelSize);
		d.LevelColor = glm::vec4(float(s_DebugLevel - 1) / 4.0f, 0.5f, 1.0f - float(s_DebugLevel - 1) / 4.0f, 1.0f);
		s_DebugUBO->SetData(0, sizeof(d), &d);

		s_DebugShader->Bind();
		level.Volume->Bind(0);
		RenderCommand::DrawIndexedInstanced(s_DebugCubeVA, 36, Resolution * Resolution * Resolution);
	}

	void PhaosGI::EnableDebug(bool enable)
	{
		s_DebugEnabled = enable;
	}

	bool PhaosGI::IsDebugEnabled()
	{
		return s_DebugEnabled;
	}
}