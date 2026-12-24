#include "odcpch.h"
#include "PhaosGI.h"
#include "Texture3D.h"
#include "PhaosRegionalAtlas.h"
#include "PhaosRegionalWorld.h"
#include "RenderCommand.h"

#include "Odysseus/Debug/Instrumentor.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <limits>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace Odysseus
{
	struct PhaosDebugData // matches PhaosDebugBuffer (std140)
	{
		glm::ivec4 WindowMin, ScrollOffset, Resolution;
		glm::vec4 VoxelSize;
	};

	static Ref<VertexArray> s_DebugCubeVA;
	static Ref<Shader> s_DebugShader;
	static Ref<Shader> s_RegionalDebugShader;
	static Ref<UniformBuffer> s_DebugUBO;
	static int s_DebugLevel = 0; // 0 = off, 1..5 = level to display

	static bool s_DebugEnabled = false;
	static bool s_RegionalDebugEnabled = false;

	uint32_t PhaosGI::Resolution = 128;

	struct PhaosLevel
	{
		Ref<Texture3D> Volume;
		Ref<Texture3D> NormalVolume;
		Ref<Texture3D> RadianceVolume;
		Ref<Texture3D> BounceVolume;
		Ref<Texture3D> FinalRadianceVolume;
		Ref<Texture3D> DirectionalVolume;
		Ref<Texture3D> DirectionalBounceVolume;
		Ref<Texture3D> RadianceHistoryVolume;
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

	struct PhaosRegionalVoxelizeData // std140, binding = 14
	{
		glm::mat4 Model;
		glm::vec4 Albedo;
		glm::vec4 BrickOriginVoxelSize;
		glm::ivec4 AtlasOrigin;
		glm::uvec4 TriangleCount;
		glm::ivec4 MaterialFlags;
	};

	struct PhaosBounceData // std140, binding = 11
	{
		glm::ivec4 WindowMin;
		glm::ivec4 ScrollOffset;
		glm::ivec4 Resolution;
		glm::vec4 VoxelSize;
		glm::vec4 TemporalSettings; // x = history valid, y = history weight
	};
	struct PhaosRadianceInjectData // std140, binding = 10
	{
		glm::ivec4 WindowMin;
		glm::ivec4 ScrollOffset;
		glm::ivec4 Resolution;
		glm::vec4 VoxelSize;
	};
	struct PhaosRadianceMipData // std140, binding = 16
	{
		glm::ivec4 Settings; // source resolution, destination resolution, source mip
	};
	struct PhaosShaderBuffer // std140, binding = 8 (PBR pass)
	{
		glm::vec4 CenterAndExtent[PhaosGI::LevelCount];
		glm::vec4 Settings; // x = intensity, y = enabled (>0.5), z = resolution
		glm::ivec4 ScrollOffset[PhaosGI::LevelCount];
	};

	static PhaosLevel s_Levels[PhaosGI::LevelCount];
	static PhaosRegionalAtlas s_RegionalAtlas;
	static PhaosRegionalWorld s_RegionalWorld(PhaosRegionalAtlas::Capacity);
	static uint64_t s_RegionalFrameIndex = 0;
	static uint32_t s_RegionalLightingCursor = 0;
	struct PhaosRegionalLightingWork { uint32_t Slot = 0; glm::vec3 Origin{0.0f}; float VoxelSize = 1.0f; };
	static std::vector<PhaosRegionalLightingWork> s_RegionalPendingLighting;
	static PhaosWorldPosition s_RegionalCameraPosition(0.0);
	static Ref<Shader> s_VoxelizeShader;
	static Ref<Shader> s_RegionalVoxelizeShader;
	static Ref<UniformBuffer> s_RegionalVoxelizeUBO;
	static Ref<Shader> s_RadianceInjectShader;
	static Ref<Shader> s_RadianceBounceShader;
	static Ref<Shader> s_RadianceTemporalShader;
	static Ref<Shader> s_RadianceMipShader;
	static Ref<UniformBuffer> s_RadianceMipUBO;
	static bool s_RadianceHistoryValid = false;
	static Ref<UniformBuffer> s_VoxelizeUBO;
	static Ref<UniformBuffer> s_PhaosUBO;
	static Ref<UniformBuffer> s_RadianceBounceUBO;
	static Ref<UniformBuffer> s_RadianceInjectUBO;
	static bool s_SceneResourcesInitialized = false;
	static bool s_RadianceResourcesInitialized = false;

	struct PhaosBounds
	{
		glm::vec3 Min{ 0.0f };
		glm::vec3 Max{ 0.0f };
		bool Valid = false;
	};

	struct PhaosDirtyRegion
	{
		glm::ivec3 Min{ 0 };
		glm::ivec3 Max{ 0 }; // exclusive
	};

	struct PhaosMeshSubmission
	{
		uint32_t ObjectId = 0;
		glm::mat4 Transform{ 1.0f };
		MeshRendererComponent Mesh;
		PhaosBounds WorldBounds;
		uint64_t MeshRevision = 0;
		uint64_t AlbedoRevision = 0;
		uint64_t NormalRevision = 0;
		uint64_t ORMRevision = 0;
	};

	static std::vector<PhaosMeshSubmission> s_FrameSubmissions;
	static std::unordered_map<uint32_t, PhaosMeshSubmission> s_CachedSubmissions;
	static std::array<std::vector<PhaosDirtyRegion>, PhaosGI::LevelCount> s_DirtyRegions;
	static bool s_HasBuiltScene = false;

	static void VoxelizeMeshNow(const glm::mat4& transform, const MeshRendererComponent& mesh, uint32_t levelMask = (1u << PhaosGI::LevelCount) - 1u);

	static PhaosBounds CalculateWorldBounds(const glm::mat4& transform, const Asset::LocalBounds& localBounds)
	{
		PhaosBounds bounds;
		bounds.Min = glm::vec3(std::numeric_limits<float>::max());
		bounds.Max = glm::vec3(std::numeric_limits<float>::lowest());
		for (int x = 0; x < 2; ++x)
		for (int y = 0; y < 2; ++y)
		for (int z = 0; z < 2; ++z)
		{
			const glm::vec3 corner(
				x ? localBounds.Max.x : localBounds.Min.x,
				y ? localBounds.Max.y : localBounds.Min.y,
				z ? localBounds.Max.z : localBounds.Min.z);
			const glm::vec3 world = glm::vec3(transform * glm::vec4(corner, 1.0f));
			bounds.Min = glm::min(bounds.Min, world);
			bounds.Max = glm::max(bounds.Max, world);
		}
		bounds.Valid = true;
		return bounds;
	}

	static bool Intersects(const PhaosBounds& a, const PhaosBounds& b)
	{
		return a.Valid && b.Valid
			&& a.Min.x <= b.Max.x && a.Max.x >= b.Min.x
			&& a.Min.y <= b.Max.y && a.Max.y >= b.Min.y
			&& a.Min.z <= b.Max.z && a.Max.z >= b.Min.z;
	}

	static PhaosBounds GetLevelWorldBounds(const PhaosLevel& level)
	{
		PhaosBounds bounds;
		bounds.Min = glm::vec3(level.WindowMin) * level.VoxelSize;
		bounds.Max = (glm::vec3(level.WindowMin) + glm::vec3(float(PhaosGI::Resolution))) * level.VoxelSize;
		bounds.Valid = true;
		return bounds;
	}

	static void AddDirtyRegion(uint32_t levelIndex, const PhaosBounds& worldBounds)
	{
		PhaosLevel& level = s_Levels[levelIndex];
		if (!Intersects(worldBounds, GetLevelWorldBounds(level)))
			return;

		glm::ivec3 minVoxel = glm::ivec3(glm::floor(worldBounds.Min / level.VoxelSize));
		glm::ivec3 maxVoxel = glm::ivec3(glm::floor(worldBounds.Max / level.VoxelSize)) + glm::ivec3(1);
		const glm::ivec3 windowMax = level.WindowMin + glm::ivec3(int(PhaosGI::Resolution));
		minVoxel = glm::max(minVoxel, level.WindowMin);
		maxVoxel = glm::min(maxVoxel, windowMax);
		if (glm::any(glm::greaterThanEqual(minVoxel, maxVoxel)))
			return;

		// Avoid redundant clears when an existing dirty region already covers this one.
		for (const PhaosDirtyRegion& existing : s_DirtyRegions[levelIndex])
		{
			if (glm::all(glm::lessThanEqual(existing.Min, minVoxel))
				&& glm::all(glm::greaterThanEqual(existing.Max, maxVoxel)))
				return;
		}
		s_DirtyRegions[levelIndex].push_back({ minVoxel, maxVoxel });
	}

	static void AddFullLevelDirtyRegion(uint32_t levelIndex)
	{
		const glm::ivec3 min = s_Levels[levelIndex].WindowMin;
		s_DirtyRegions[levelIndex].push_back({ min, min + glm::ivec3(int(PhaosGI::Resolution)) });
	}

	static bool HasSubmissionChanged(const PhaosMeshSubmission& a, const PhaosMeshSubmission& b)
	{
		const MeshRendererComponent& ma = a.Mesh;
		const MeshRendererComponent& mb = b.Mesh;
		return std::memcmp(&a.Transform, &b.Transform, sizeof(glm::mat4)) != 0
			|| ma.Mesh != mb.Mesh || ma.RenderData != mb.RenderData || ma.Albedo != mb.Albedo
			|| ma.NormalMap != mb.NormalMap || ma.ORMMap != mb.ORMMap || ma.MeshPath != mb.MeshPath
			|| std::memcmp(&ma.Color, &mb.Color, sizeof(glm::vec4)) != 0
			|| ma.TilingFactor != mb.TilingFactor || ma.Roughness != mb.Roughness
			|| ma.Metallic != mb.Metallic || ma.AO != mb.AO
			|| a.MeshRevision != b.MeshRevision
			|| a.AlbedoRevision != b.AlbedoRevision
			|| a.NormalRevision != b.NormalRevision
			|| a.ORMRevision != b.ORMRevision;
	}

	static PhaosMeshSubmission MakeSubmission(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		PhaosMeshSubmission submission;
		submission.ObjectId = objectId;
		submission.Transform = transform;
		submission.Mesh = mesh;
		if (mesh.Mesh)
		{
			submission.WorldBounds = CalculateWorldBounds(transform, mesh.Mesh->GetLocalBounds());
			submission.MeshRevision = mesh.Mesh->GetRevision();
		}
		if (mesh.Albedo) submission.AlbedoRevision = mesh.Albedo->GetContentRevision();
		if (mesh.NormalMap) submission.NormalRevision = mesh.NormalMap->GetContentRevision();
		if (mesh.ORMMap) submission.ORMRevision = mesh.ORMMap->GetContentRevision();
		return submission;
	}

    // Each LOD owns a distance band whose outer radius is proportional to
    // its brick size. This keeps fine bricks near the camera and progressively
    // larger bricks farther away without fixed, world-scale-dependent steps.
    static double RegionalLODOuterRadius(uint8_t lod)
    {
        return PhaosBrickLayout::BrickSizeMeters(lod) * 1.5;
    }

    static bool IsBrickInRegionalLODBand(const PhaosBrickCoordinate& key,
        const PhaosWorldPosition& cameraPosition)
    {
        const PhaosWorldPosition minimum = PhaosBrickLayout::BrickOrigin(key);
        const double brickSize = PhaosBrickLayout::BrickSizeMeters(key.LOD);
        const PhaosWorldPosition maximum = minimum + PhaosWorldPosition(brickSize);

        // Test the brick AABB against the LOD shell, rather than only testing
        // its centre. This keeps the streamed shells spatially covered at LOD
        // transitions even when adjacent levels have different brick widths.
        const PhaosWorldPosition nearestDelta(
            cameraPosition.x < minimum.x ? minimum.x - cameraPosition.x :
                (cameraPosition.x > maximum.x ? cameraPosition.x - maximum.x : 0.0),
            cameraPosition.y < minimum.y ? minimum.y - cameraPosition.y :
                (cameraPosition.y > maximum.y ? cameraPosition.y - maximum.y : 0.0),
            cameraPosition.z < minimum.z ? minimum.z - cameraPosition.z :
                (cameraPosition.z > maximum.z ? cameraPosition.z - maximum.z : 0.0));
        const PhaosWorldPosition farthestDelta(
            std::max(std::abs(cameraPosition.x - minimum.x), std::abs(cameraPosition.x - maximum.x)),
            std::max(std::abs(cameraPosition.y - minimum.y), std::abs(cameraPosition.y - maximum.y)),
            std::max(std::abs(cameraPosition.z - minimum.z), std::abs(cameraPosition.z - maximum.z)));

        const double nearestDistanceSquared = glm::dot(nearestDelta, nearestDelta);
        const double farthestDistanceSquared = glm::dot(farthestDelta, farthestDelta);
        const double innerRadius = key.LOD == 0 ? 0.0 : RegionalLODOuterRadius(key.LOD - 1);
        const double outerRadius = RegionalLODOuterRadius(key.LOD);
        return nearestDistanceSquared < outerRadius * outerRadius
            && farthestDistanceSquared >= innerRadius * innerRadius;
    }

    static void RequestRegionalCameraCoverage(const glm::vec3& cameraPosition)
    {
        s_RegionalCameraPosition = PhaosWorldPosition(cameraPosition);
        s_RegionalWorld.BeginFrame(s_RegionalCameraPosition, ++s_RegionalFrameIndex);

        // Request a full 3D shell for every LOD. The extra brick of padding
        // guarantees that bricks whose centres fall inside a band are visited.
        for (uint8_t lod = 0; lod <= 5; ++lod)
        {
            const double brickSize = PhaosBrickLayout::BrickSizeMeters(lod);
            const double outerRadius = RegionalLODOuterRadius(lod);
            const int extent = static_cast<int>(std::ceil(outerRadius / brickSize)) + 1;
            const PhaosBrickCoordinate centerBrick = PhaosBrickLayout::ToBrick(s_RegionalCameraPosition, lod);
            for (int z = -extent; z <= extent; ++z)
            for (int y = -extent; y <= extent; ++y)
            for (int x = -extent; x <= extent; ++x)
            {
                PhaosBrickCoordinate key = centerBrick;
                key.X += x; key.Y += y; key.Z += z;
                if (!IsBrickInRegionalLODBand(key, s_RegionalCameraPosition))
                    continue;

                const PhaosWorldPosition origin = PhaosBrickLayout::BrickOrigin(key);
                const PhaosWorldPosition brickCenter = origin + PhaosWorldPosition(brickSize * 0.5);
                const PhaosWorldPosition delta = brickCenter - s_RegionalCameraPosition;
                s_RegionalWorld.RequestBrick(key, glm::dot(delta, delta));
            }
        }
    }

    static bool IsInRegionalCameraCoverage(const PhaosBrickCoordinate& key)
    {
        if (key.LOD > 5) return false;
        return IsBrickInRegionalLODBand(key, s_RegionalCameraPosition);
    }

    static void MarkRegionalBoundsDirty(const PhaosBounds& bounds)
    {
        if (!bounds.Valid) return;
        const PhaosWorldPosition minimum(bounds.Min);
        const PhaosWorldPosition maximum(
            std::nextafter(double(bounds.Max.x), -std::numeric_limits<double>::infinity()),
            std::nextafter(double(bounds.Max.y), -std::numeric_limits<double>::infinity()),
            std::nextafter(double(bounds.Max.z), -std::numeric_limits<double>::infinity()));

        for (uint8_t lod : { uint8_t(4), uint8_t(5) })
        {
            const PhaosBrickCoordinate first = PhaosBrickLayout::ToBrick(minimum, lod);
            const PhaosBrickCoordinate last = PhaosBrickLayout::ToBrick(maximum, lod);
            const int64_t sx = last.X - first.X + 1;
            const int64_t sy = last.Y - first.Y + 1;
            const int64_t sz = last.Z - first.Z + 1;
            if (sx <= 0 || sy <= 0 || sz <= 0 || sx * sy * sz > 512) continue;

            for (int64_t z = first.Z; z <= last.Z; ++z)
            for (int64_t y = first.Y; y <= last.Y; ++y)
            for (int64_t x = first.X; x <= last.X; ++x)
            {
                PhaosBrickCoordinate key{ x, y, z, lod };
                PhaosRegionalBrick existing;
                if (!IsInRegionalCameraCoverage(key) && !s_RegionalWorld.TryGetBrick(key, existing))
                    continue;
                s_RegionalWorld.MarkDirty(key, s_RegionalFrameIndex);
            }
        }
    }

    static bool SubmissionIntersectsBrick(const PhaosMeshSubmission& submission, const PhaosBrickCoordinate& key)
    {
        if (!submission.WorldBounds.Valid) return false;
        const PhaosWorldPosition origin = PhaosBrickLayout::BrickOrigin(key);
        const float size = static_cast<float>(PhaosBrickLayout::BrickSizeMeters(key.LOD));
        PhaosBounds brickBounds;
        brickBounds.Min = glm::vec3(origin);
        brickBounds.Max = brickBounds.Min + glm::vec3(size);
        brickBounds.Valid = true;
        return Intersects(submission.WorldBounds, brickBounds);
    }

    static void RebuildRegionalBrick(const PhaosBrickCoordinate& key, uint32_t slot)
    {
        const glm::vec3 origin(PhaosBrickLayout::BrickOrigin(key));
        const float voxelSize = static_cast<float>(PhaosBrickLayout::VoxelSizeMeters(key.LOD));
        if (!PhaosGI::RegisterRegionalBrick(slot, origin, voxelSize, key.LOD)) return;
        for (PhaosMeshSubmission& submission : s_FrameSubmissions)
            if (SubmissionIntersectsBrick(submission, key))
                PhaosGI::VoxelizeRegionalBrick(slot, origin, voxelSize, submission.Transform, submission.Mesh);
        s_RegionalPendingLighting.push_back({ slot, origin, voxelSize });
    }

    static void ProcessRegionalWork()
    {
        if (!s_RadianceResourcesInitialized || !s_RegionalAtlas.IsInitialized()) return;
        ODC_PROFILE_SCOPE("PhaosGI Regional Brick Streaming");
        const PhaosRegionalStats pressure = s_RegionalWorld.GetStats();
        PhaosRegionalWorkBudget budget;
        budget.MaxRequests = 16;
        budget.MaxUploads = pressure.FreePoolSlots > 32 ? 8u : (pressure.FreePoolSlots > 8 ? 4u : 1u);
        budget.MaxDirtyUpdates = pressure.DirtyBricks > 24 ? 2u : 4u;
        budget.MaxEvictions = pressure.FreePoolSlots < 16 ? 12u : 8u;
        const PhaosRegionalWork work = s_RegionalWorld.BuildWork(budget);

        for (const PhaosBrickCoordinate& key : work.Evictions)
        {
            PhaosRegionalBrick brick;
            if (!s_RegionalWorld.TryGetBrick(key, brick)) continue;
            if (brick.Handle.IsValid()) PhaosGI::ClearRegionalBrick(brick.Handle.Slot);
            s_RegionalWorld.CompleteEviction(key);
        }
        for (const PhaosBrickCoordinate& key : work.Uploads)
        {
            if (!s_RegionalWorld.CompleteUpload(key)) continue;
            PhaosRegionalBrick brick;
            if (s_RegionalWorld.TryGetBrick(key, brick) && brick.Handle.IsValid())
                RebuildRegionalBrick(key, brick.Handle.Slot);
        }
        for (const PhaosBrickCoordinate& key : work.DirtyUpdates)
        {
            PhaosRegionalBrick brick;
            if (!s_RegionalWorld.TryGetBrick(key, brick) || !brick.Handle.IsValid()) continue;
            RebuildRegionalBrick(key, brick.Handle.Slot);
            s_RegionalWorld.CompleteDirtyUpdate(key);
        }


    }

	static void ClearWrappedRegion(const Ref<Texture3D>& texture, const PhaosDirtyRegion& region)
	{
		const int resolution = int(PhaosGI::Resolution);
		struct Segment { uint32_t Start, Length; };
		auto split = [resolution](int start, int length)
		{
			std::array<Segment, 2> segments{};
			const int wrapped = ((start % resolution) + resolution) % resolution;
			const int firstLength = std::min(length, resolution - wrapped);
			segments[0] = { static_cast<uint32_t>(wrapped), static_cast<uint32_t>(firstLength) };
			if (length > firstLength)
				segments[1] = { 0u, static_cast<uint32_t>(length - firstLength) };
			return segments;
		};
		const auto xs = split(region.Min.x, region.Max.x - region.Min.x);
		const auto ys = split(region.Min.y, region.Max.y - region.Min.y);
		const auto zs = split(region.Min.z, region.Max.z - region.Min.z);
		for (const Segment& z : zs) if (z.Length)
		for (const Segment& y : ys) if (y.Length)
		for (const Segment& x : xs) if (x.Length)
			texture->ClearRegion(x.Start, y.Start, z.Start, x.Length, y.Length, z.Length);
	}

	static PhaosBounds RegionToWorldBounds(const PhaosDirtyRegion& region, const PhaosLevel& level)
	{
		PhaosBounds bounds;
		bounds.Min = glm::vec3(region.Min) * level.VoxelSize;
		bounds.Max = glm::vec3(region.Max) * level.VoxelSize;
		bounds.Valid = true;
		return bounds;
	}

	static glm::ivec3 ComputeWrap(const glm::ivec3& windowMin)
	{
		const int r = int(PhaosGI::Resolution);
		return ((windowMin % r) + r) % r;
	}

	void PhaosGI::Init()
	{
		InitSceneResources();
		InitRadianceResources();
	}

	void PhaosGI::InitSceneResources()
	{
		if (s_SceneResourcesInitialized) return;

		s_VoxelizeShader = Shader::Create("assets/shaders/phaosVoxelize.glsl");
		s_RegionalVoxelizeShader = Shader::Create("assets/shaders/phaosRegionalVoxelize.glsl");
		s_RegionalVoxelizeUBO = UniformBuffer::Create(sizeof(PhaosRegionalVoxelizeData), 14, BufferUsageType::DYNAMIC_DRAW);
		s_VoxelizeUBO = UniformBuffer::Create(sizeof(PhaosVoxelizeData), 7, BufferUsageType::DYNAMIC_DRAW);
		s_DebugShader = Shader::Create("assets/shaders/phaos_debug.glsl");
		s_RegionalDebugShader = Shader::Create("assets/shaders/phaos_regional_debug.glsl");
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
		}
		s_SceneResourcesInitialized = true;
		s_HasBuiltScene = false;
		s_CachedSubmissions.clear();
		s_FrameSubmissions.clear();
		for (auto& regions : s_DirtyRegions) regions.clear();
	}

	void PhaosGI::InitRadianceResources()
	{
		if (s_RadianceResourcesInitialized) return;

		s_RadianceInjectShader = Shader::Create("assets/shaders/phaosRadianceInject.glsl");
		s_RadianceBounceShader = Shader::Create("assets/shaders/phaosRadianceBounce.glsl");
		s_RadianceTemporalShader = Shader::Create("assets/shaders/phaosRadianceTemporal.glsl");
		s_RadianceMipShader = Shader::Create("assets/shaders/phaosRadianceMip.glsl");
		s_RadianceMipUBO = UniformBuffer::Create(sizeof(PhaosRadianceMipData), 16, BufferUsageType::DYNAMIC_DRAW);
		s_RadianceBounceUBO = UniformBuffer::Create(sizeof(PhaosBounceData), 11, BufferUsageType::DYNAMIC_DRAW);
		s_RadianceInjectUBO = UniformBuffer::Create(sizeof(PhaosRadianceInjectData), 10, BufferUsageType::DYNAMIC_DRAW);
		s_PhaosUBO = UniformBuffer::Create(sizeof(PhaosShaderBuffer), 8, BufferUsageType::DYNAMIC_DRAW);
		s_RegionalAtlas.Initialize();
		s_RegionalWorld.Reset(PhaosRegionalAtlas::Capacity);
		s_RegionalPendingLighting.clear();
		s_RegionalFrameIndex = 0;
		s_RegionalLightingCursor = 0;

		Texture3DSpecification spec;
		spec.Width = spec.Height = spec.Depth = Resolution;
		spec.Format = ImageFormat::RGBA16F;
		spec.Linear = true;
		spec.Repeat = false; // Clipmap sampling wraps coordinates explicitly, then clamps filtering at the window edge.
		Texture3DSpecification historySpec = spec;
		historySpec.Repeat = false; // Mip filtering must clamp at clipmap window edges, not wrap across unrelated world bounds.
		uint32_t radianceMipLevels = 1;
		uint32_t mipAlignment = 1;
		while (radianceMipLevels < 5 && Resolution % (mipAlignment * 2u) == 0u)
		{
			mipAlignment *= 2u;
			++radianceMipLevels;
		}
		historySpec.MipLevels = radianceMipLevels;
		Texture3DSpecification directionalSpec = spec;
		directionalSpec.MipLevels = radianceMipLevels;
		for (auto& level : s_Levels)
		{
			level.RadianceVolume = Texture3D::Create(spec);
			level.BounceVolume = Texture3D::Create(spec);
			level.FinalRadianceVolume = level.RadianceVolume;
			level.DirectionalVolume = Texture3D::Create(directionalSpec);
			level.DirectionalBounceVolume = Texture3D::Create(directionalSpec);
			level.RadianceHistoryVolume = Texture3D::Create(historySpec);
		}
		s_RadianceHistoryValid = false;
		s_RadianceResourcesInitialized = true;
	}

	void PhaosGI::ShutdownRadianceResources()
	{
		if (!s_RadianceResourcesInitialized) return;
		for (auto& level : s_Levels)
		{
			level.RadianceVolume = nullptr;
			level.BounceVolume = nullptr;
			level.FinalRadianceVolume = nullptr;
			level.DirectionalVolume = nullptr;
			level.DirectionalBounceVolume = nullptr;
			level.RadianceHistoryVolume = nullptr;
		}
		s_RadianceInjectShader = nullptr;
		s_RadianceBounceShader = nullptr;
		s_RadianceTemporalShader = nullptr;
		s_RadianceMipShader = nullptr;
		s_RadianceMipUBO = nullptr;
		s_RadianceHistoryValid = false;
		s_RadianceBounceUBO = nullptr;
		s_RadianceInjectUBO = nullptr;
		s_PhaosUBO = nullptr;
		s_RegionalAtlas.Shutdown();
		s_RegionalWorld.Reset(PhaosRegionalAtlas::Capacity);
		s_RegionalPendingLighting.clear();
		s_RegionalFrameIndex = 0;
		s_RegionalLightingCursor = 0;
		s_RadianceResourcesInitialized = false;
	}

	void PhaosGI::ShutdownSceneResources()
	{
		if (!s_SceneResourcesInitialized) return;
		for (auto& level : s_Levels)
		{
			level.Volume = nullptr;
			level.NormalVolume = nullptr;
		}
		s_VoxelizeShader = nullptr;
		s_RegionalVoxelizeShader = nullptr;
		s_RegionalVoxelizeUBO = nullptr;
		s_VoxelizeUBO = nullptr;
		s_DebugCubeVA = nullptr;
		s_DebugShader = nullptr;
		s_RegionalDebugShader = nullptr;
		s_DebugUBO = nullptr;
		s_SceneResourcesInitialized = false;
		s_HasBuiltScene = false;
		s_CachedSubmissions.clear();
		s_FrameSubmissions.clear();
		for (auto& regions : s_DirtyRegions) regions.clear();
	}

	void PhaosGI::Shutdown()
	{
		ShutdownRadianceResources();
		ShutdownSceneResources();
	}

	void PhaosGI::BeginFrame(const glm::vec3& cameraPosition)
	{
		if (!s_SceneResourcesInitialized) return;
		RequestRegionalCameraCoverage(cameraPosition);
		s_FrameSubmissions.clear();
		for (auto& regions : s_DirtyRegions)
			regions.clear();

		for (uint32_t i = 0; i < LevelCount; ++i)
		{
			PhaosLevel& level = s_Levels[i];
			level.VoxelSize = BaseVoxelSize * float(1u << i);
			const glm::ivec3 center = glm::ivec3(glm::floor(cameraPosition / level.VoxelSize));
			const glm::ivec3 rawWindowMin = center - glm::ivec3(int(Resolution / 2));
			// Keep the toroidal origin aligned to the radiance mip footprint so each
			// mip texel always represents the same world-space voxel block.
			uint32_t mipLevels = 1;
			uint32_t mipAlignment = 1;
			while (mipLevels < 5 && Resolution % (mipAlignment * 2u) == 0u)
			{
				mipAlignment *= 2u;
				++mipLevels;
			}
			const glm::ivec3 newWindowMin = glm::ivec3(glm::floor(glm::vec3(rawWindowMin) / float(mipAlignment)) * float(mipAlignment));
			const glm::ivec3 oldWindowMin = level.WindowMin;
			level.WindowMin = newWindowMin;

			if (!s_HasBuiltScene)
			{
				AddFullLevelDirtyRegion(i);
				continue;
			}

			const glm::ivec3 delta = newWindowMin - oldWindowMin;
			if (delta == glm::ivec3(0))
				continue;
			s_RadianceHistoryValid = false;

			if (glm::any(glm::greaterThanEqual(glm::abs(delta), glm::ivec3(int(Resolution)))))
			{
				AddFullLevelDirtyRegion(i);
				continue;
			}

			// Retain the overlapping toroidal data and clear only the newly exposed slabs.
			for (int axis = 0; axis < 3; ++axis)
			{
				const int shift = delta[axis];
				if (shift == 0) continue;
				PhaosDirtyRegion slab;
				slab.Min = newWindowMin;
				slab.Max = newWindowMin + glm::ivec3(int(Resolution));
				if (shift > 0)
					slab.Min[axis] = slab.Max[axis] - shift;
				else
					slab.Max[axis] = slab.Min[axis] - shift;
				s_DirtyRegions[i].push_back(slab);
			}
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

	void PhaosGI::SubmitMesh(uint32_t objectId, const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		if (!s_SceneResourcesInitialized) return;
		s_FrameSubmissions.emplace_back(MakeSubmission(objectId, transform, mesh));
	}

	void PhaosGI::FinalizeScene()
	{
		if (!s_SceneResourcesInitialized) return;

		// Removed and modified objects dirty their previous bounds; modified and
		// newly-added objects also dirty their current bounds.
		for (const auto& [objectId, cached] : s_CachedSubmissions)
		{
			auto current = std::find_if(s_FrameSubmissions.begin(), s_FrameSubmissions.end(),
				[objectId](const PhaosMeshSubmission& item) { return item.ObjectId == objectId; });
			if (current == s_FrameSubmissions.end() || HasSubmissionChanged(cached, *current))
				for (uint32_t level = 0; level < LevelCount; ++level)
					AddDirtyRegion(level, cached.WorldBounds);
		}

		for (const PhaosMeshSubmission& current : s_FrameSubmissions)
		{
			auto cached = s_CachedSubmissions.find(current.ObjectId);
			if (cached == s_CachedSubmissions.end() || HasSubmissionChanged(cached->second, current))
				for (uint32_t level = 0; level < LevelCount; ++level)
					AddDirtyRegion(level, current.WorldBounds);
		}
        for (const auto& pair : s_CachedSubmissions)
        {
            auto current = std::find_if(s_FrameSubmissions.begin(), s_FrameSubmissions.end(),
                [&pair](const PhaosMeshSubmission& item) { return item.ObjectId == pair.first; });
            if (current == s_FrameSubmissions.end() || HasSubmissionChanged(pair.second, *current))
                MarkRegionalBoundsDirty(pair.second.WorldBounds);
        }
        for (const PhaosMeshSubmission& current : s_FrameSubmissions)
        {
            auto cached = s_CachedSubmissions.find(current.ObjectId);
            if (cached == s_CachedSubmissions.end() || HasSubmissionChanged(cached->second, current))
                MarkRegionalBoundsDirty(current.WorldBounds);
        }

		bool hasDirtyWork = false;
		for (const auto& regions : s_DirtyRegions)
			hasDirtyWork = hasDirtyWork || !regions.empty();

		if (hasDirtyWork)
		{
			s_RadianceHistoryValid = false;
			ODC_PROFILE_SCOPE("PhaosGI Incremental Scene Update");
			for (uint32_t levelIndex = 0; levelIndex < LevelCount; ++levelIndex)
			{
				auto& regions = s_DirtyRegions[levelIndex];
				if (regions.empty()) continue;

				PhaosLevel& level = s_Levels[levelIndex];
				std::vector<PhaosBounds> dirtyWorldBounds;
				dirtyWorldBounds.reserve(regions.size());
				for (const PhaosDirtyRegion& region : regions)
				{
					ClearWrappedRegion(level.Volume, region);
					ClearWrappedRegion(level.NormalVolume, region);
					dirtyWorldBounds.emplace_back(RegionToWorldBounds(region, level));
				}

				// Clearing a region can erase contributions from static objects that
				// overlap it. Revoxelize every current object intersecting any dirty region.
				for (const PhaosMeshSubmission& submission : s_FrameSubmissions)
				{
					const bool affected = std::any_of(dirtyWorldBounds.begin(), dirtyWorldBounds.end(),
						[&submission](const PhaosBounds& dirty) { return Intersects(submission.WorldBounds, dirty); });
					if (affected)
						VoxelizeMeshNow(submission.Transform, submission.Mesh, 1u << levelIndex);
				}
			}
		}

		s_CachedSubmissions.clear();
		for (const PhaosMeshSubmission& submission : s_FrameSubmissions)
			s_CachedSubmissions.emplace(submission.ObjectId, submission);

		s_HasBuiltScene = true;
		ProcessRegionalWork();
	}

	static void VoxelizeMeshNow(const glm::mat4& transform, const MeshRendererComponent& mesh, uint32_t levelMask)
	{
		if (!s_SceneResourcesInitialized) return;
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

		for (uint32_t i = 0; i < PhaosGI::LevelCount; ++i)
		{
			if ((levelMask & (1u << i)) == 0)
				continue;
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
			data.Resolution = glm::ivec4(int(PhaosGI::Resolution));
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

	void PhaosGI::InjectDirectLighting()
	{
		if (!s_SceneResourcesInitialized || !s_RadianceResourcesInitialized) return;
		ODC_PROFILE_SCOPE("PhaosGI Cascaded Direct Radiance Injection");
		for (uint32_t levelIndex = 0; levelIndex < LevelCount; ++levelIndex)
		{
		PhaosLevel& level = s_Levels[levelIndex];
		level.RadianceVolume->Clear();
		level.BounceVolume->Clear();
		level.DirectionalVolume->Clear();
		level.DirectionalBounceVolume->Clear();
		level.FinalRadianceVolume = level.RadianceVolume;

		PhaosRadianceInjectData data{};
		data.WindowMin = glm::ivec4(level.WindowMin, 0);
		data.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		data.Resolution = glm::ivec4(int(Resolution));
		data.VoxelSize = glm::vec4(level.VoxelSize);
		s_RadianceInjectUBO->SetData(0, sizeof(data), &data);
		s_RadianceInjectShader->Bind();
		level.Volume->Bind(0);
		level.NormalVolume->Bind(1);
		level.RadianceVolume->BindImage(0, false, true);
		level.DirectionalVolume->BindImage(1, false, true);
		RenderCommand::DispatchCompute((Resolution + 3) / 4, (Resolution + 3) / 4, (Resolution + 3) / 4);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
		}

        // Geometry work is completed in FinalizeScene, but radiance is injected
        // here so the current frame's LightBuffer is already bound.
        std::vector<uint32_t> refreshedSlots;
        refreshedSlots.reserve(s_RegionalPendingLighting.size() + 8);
        for (const PhaosRegionalLightingWork& pending : s_RegionalPendingLighting)
        {
            InjectRegionalBrickLighting(pending.Slot, pending.Origin, pending.VoxelSize);
            PropagateRegionalBrickLighting(pending.Slot, pending.Origin, pending.VoxelSize);
            refreshedSlots.push_back(pending.Slot);
        }
        s_RegionalPendingLighting.clear();

        std::vector<PhaosRegionalBrick> resident = s_RegionalWorld.GetResidentBricks();
        if (!resident.empty())
        {
            s_RegionalLightingCursor %= static_cast<uint32_t>(resident.size());
            uint32_t refreshed = 0;
            uint32_t visited = 0;
            while (refreshed < 8 && visited < resident.size())
            {
                const PhaosRegionalBrick& brick = resident[s_RegionalLightingCursor];
                s_RegionalLightingCursor = (s_RegionalLightingCursor + 1) % static_cast<uint32_t>(resident.size());
                ++visited;
                if (!brick.Handle.IsValid()
                    || std::find(refreshedSlots.begin(), refreshedSlots.end(), brick.Handle.Slot) != refreshedSlots.end())
                    continue;
                const glm::vec3 origin(PhaosBrickLayout::BrickOrigin(brick.Coordinate));
                const float voxelSize = static_cast<float>(PhaosBrickLayout::VoxelSizeMeters(brick.Coordinate.LOD));
                InjectRegionalBrickLighting(brick.Handle.Slot, origin, voxelSize);
                PropagateRegionalBrickLighting(brick.Handle.Slot, origin, voxelSize);
                ++refreshed;
            }
        }

	}

	void PhaosGI::PropagateIndirectLighting(uint32_t bounceCount)
	{
		if (!s_SceneResourcesInitialized || !s_RadianceResourcesInitialized) return;
		ODC_PROFILE_SCOPE("PhaosGI Indirect Radiance Bounces");
		if (bounceCount == 0)
			return;
		// Bound the cost and energy accumulation of the diffuse bounce solver.
		bounceCount = std::min(bounceCount, 4u);

		for (uint32_t levelIndex = 0; levelIndex < LevelCount; ++levelIndex)
		{
		PhaosLevel& level = s_Levels[levelIndex];
		PhaosBounceData data{};
		data.WindowMin = glm::ivec4(level.WindowMin, 0);
		data.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		data.Resolution = glm::ivec4(int(Resolution));
		data.VoxelSize = glm::vec4(level.VoxelSize);
		data.TemporalSettings = glm::vec4(s_RadianceHistoryValid ? 1.0f : 0.0f, 0.65f, 0.0f, 0.0f);
		s_RadianceBounceUBO->SetData(0, sizeof(data), &data);

		Ref<Texture3D> source = level.RadianceVolume;
		Ref<Texture3D> destination = level.BounceVolume;
		Ref<Texture3D> directionalSource = level.DirectionalVolume;
		Ref<Texture3D> directionalDestination = level.DirectionalBounceVolume;
		s_RadianceBounceShader->Bind();
		level.Volume->Bind(0);
		level.NormalVolume->Bind(1);

		for (uint32_t bounce = 0; bounce < bounceCount; ++bounce)
		{
			source->Bind(2);
			destination->BindImage(0, false, true);
			directionalSource->Bind(3);
			directionalDestination->BindImage(1, false, true);
			RenderCommand::DispatchCompute((Resolution + 3) / 4, (Resolution + 3) / 4, (Resolution + 3) / 4);
			RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
			std::swap(source, destination);
			std::swap(directionalSource, directionalDestination);
		}

		// Temporal accumulation doubles as a persistent radiance cache. The
        // history is reset when geometry or clipmap windows change.
        s_RadianceTemporalShader->Bind();
        level.Volume->Bind(0);
        level.NormalVolume->Bind(1);
        source->Bind(2);
        level.RadianceHistoryVolume->BindImage(0, false, true);
        RenderCommand::DispatchCompute((Resolution + 3) / 4, (Resolution + 3) / 4, (Resolution + 3) / 4);
        RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);

        // Reduce radiance and directional radiance together. RGB is weighted by
        // occupancy/vector magnitude, while alpha retains average coverage.
        const uint32_t mipCount = level.RadianceHistoryVolume->GetSpecification().MipLevels;
        if (s_RadianceMipShader && s_RadianceMipUBO)
        {
            for (uint32_t mip = 1; mip < mipCount; ++mip)
            {
                const uint32_t destinationResolution = Resolution >> mip;
                PhaosRadianceMipData mipData{};
                mipData.Settings = glm::ivec4(int(Resolution >> (mip - 1u)), int(destinationResolution), int(mip - 1u), 0);
                s_RadianceMipUBO->SetData(0, sizeof(mipData), &mipData);
                s_RadianceMipUBO->Bind();
                s_RadianceMipShader->Bind();
                level.RadianceHistoryVolume->Bind(0);
                directionalSource->Bind(1);
                level.RadianceHistoryVolume->BindImage(0, false, true, mip);
                directionalSource->BindImage(1, false, true, mip);
                RenderCommand::DispatchCompute((destinationResolution + 3u) / 4u,
                    (destinationResolution + 3u) / 4u, (destinationResolution + 3u) / 4u);
                RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
            }
        }
        level.FinalRadianceVolume = level.RadianceHistoryVolume;
        level.DirectionalVolume = directionalSource;
		level.DirectionalBounceVolume = directionalDestination;
		}
		s_RadianceHistoryValid = true;
	}

	void PhaosGI::DrawPhaos(float intensity, bool enabled)
	{
		if (!s_RadianceResourcesInitialized) return;
		ODC_PROFILE_SCOPE("PhaosGI DrawPhaos");

		PhaosShaderBuffer gpuData{};
		gpuData.Settings = glm::vec4(intensity, enabled ? 1.0f : 0.0f, float(Resolution), 0.0f);
		for (uint32_t levelIndex = 0; levelIndex < LevelCount; ++levelIndex)
		{
			const PhaosLevel& level = s_Levels[levelIndex];
			const float extent = 0.5f * float(Resolution) * level.VoxelSize;
			const glm::vec3 center = (glm::vec3(level.WindowMin) + glm::vec3(0.5f * float(Resolution))) * level.VoxelSize;
			gpuData.CenterAndExtent[levelIndex] = glm::vec4(center, extent);
			gpuData.ScrollOffset[levelIndex] = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		}
		s_PhaosUBO->SetData(0, sizeof(gpuData), &gpuData);
		s_PhaosUBO->Bind();
		s_RegionalAtlas.BindForSampling();
		for (uint32_t levelIndex = 0; levelIndex < LevelCount; ++levelIndex)
		{
			const PhaosLevel& level = s_Levels[levelIndex];
			(level.FinalRadianceVolume ? level.FinalRadianceVolume : level.RadianceVolume)->Bind(31 + levelIndex);
			level.DirectionalVolume->Bind(36 + levelIndex);
		}
	}

	void PhaosGI::PropagateRegionalBrickLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize)
	{
		s_RegionalAtlas.PropagateIndirectLighting(slot, worldOrigin, voxelSize);
	}

	void PhaosGI::VoxelizeRegionalBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize,
		const glm::mat4& transform, MeshRendererComponent& mesh)
	{
		if (!s_SceneResourcesInitialized || !s_RegionalVoxelizeShader
			|| !s_RegionalVoxelizeUBO || !s_RegionalAtlas.IsInitialized()
			|| !mesh.RenderData || !mesh.Mesh || voxelSize <= 0.0f
			|| !s_RegionalAtlas.IsValidSlot(slot))
			return;

		auto& vertexBuffer = mesh.RenderData->GetVertexBuffers()[0];
		auto& indexBuffer = mesh.RenderData->GetIndexBuffer();
		const uint32_t triangleCount = indexBuffer->GetCount() / 3;
		if (triangleCount == 0)
			return;

		PhaosRegionalVoxelizeData data{};
		data.Model = transform;
		data.Albedo = mesh.Color;
		data.BrickOriginVoxelSize = glm::vec4(worldOrigin, voxelSize);
		data.AtlasOrigin = glm::ivec4(PhaosRegionalAtlas::GetSlotOrigin(slot), 0);
		data.TriangleCount = glm::uvec4(triangleCount, 0, 0, 0);
		data.MaterialFlags = glm::ivec4(mesh.Albedo ? 1 : 0, 0, 0, 0);
		s_RegionalVoxelizeUBO->SetData(0, sizeof(data), &data);
		s_RegionalVoxelizeUBO->Bind();

		s_RegionalVoxelizeShader->Bind();
		vertexBuffer->BindAsStorage(0);
		indexBuffer->BindAsStorage(1);
		if (mesh.Albedo)
			mesh.Albedo->Bind(3);
		s_RegionalAtlas.GetAlbedo()->BindImage(0, true, true);
		s_RegionalAtlas.GetNormals()->BindImage(1, true, true);
		RenderCommand::DispatchCompute((triangleCount + 63) / 64, 1, 1);
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
	}

	bool PhaosGI::RegisterRegionalBrick(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize, uint32_t lod)
	{
		if (!s_RegionalAtlas.ClearSlot(slot)) return false;
		return s_RegionalAtlas.SetBrick(slot, worldOrigin, voxelSize, lod);
	}

	bool PhaosGI::ClearRegionalBrick(uint32_t slot)
	{
		s_RegionalPendingLighting.erase(std::remove_if(s_RegionalPendingLighting.begin(), s_RegionalPendingLighting.end(),
			[slot](const PhaosRegionalLightingWork& work) { return work.Slot == slot; }), s_RegionalPendingLighting.end());
		s_RegionalAtlas.RemoveBrick(slot);
		return s_RegionalAtlas.ClearSlot(slot);
	}

	void PhaosGI::InjectRegionalBrickLighting(uint32_t slot, const glm::vec3& worldOrigin, float voxelSize)
	{
		s_RegionalAtlas.InjectDirectLighting(slot, worldOrigin, voxelSize);
	}

	void PhaosGI::EndFrame()
	{
		RenderCommand::InsertBarrier(RendererAPI::BarrierBits::Barrier_ShaderImageAccess | RendererAPI::BarrierBits::Barrier_TextureFetch);
	}

	void PhaosGI::SetResolution(uint32_t resolution)
	{
		resolution = std::max(16u, std::min(resolution, 128u));
		if (Resolution == resolution)
			return;

		const bool rebuildScene = s_SceneResourcesInitialized;
		const bool rebuildRadiance = s_RadianceResourcesInitialized;
		if (rebuildRadiance)
			ShutdownRadianceResources();
		if (rebuildScene)
			ShutdownSceneResources();

		Resolution = resolution;

		if (rebuildScene)
			InitSceneResources();
		if (rebuildRadiance)
			InitRadianceResources();
	}

	uint32_t PhaosGI::GetResolution()
	{
		return Resolution;
	}

	void PhaosGI::SetDebugLevel(int level)
	{
		s_DebugLevel = std::max(0, std::min(level, static_cast<int>(LevelCount)));
	}

	int PhaosGI::GetDebugLevel()
	{
		return s_DebugLevel;
	}

	void PhaosGI::SetRegionalDebug(bool enabled)
	{
		s_RegionalDebugEnabled = enabled;
	}

	bool PhaosGI::IsRegionalDebugEnabled()
	{
		return s_RegionalDebugEnabled;
	}

	void PhaosGI::SetRegionalDebugLOD(int lod)
	{
		s_RegionalAtlas.SetDebugLOD(lod);
	}

	int PhaosGI::GetRegionalDebugLOD()
	{
		return s_RegionalAtlas.GetDebugLOD();
	}

	void PhaosGI::DrawDebug()
	{
		if (!s_SceneResourcesInitialized || !s_DebugEnabled) return;

		if (s_RegionalDebugEnabled)
		{
			if (!s_RegionalAtlas.IsInitialized() || !s_RegionalDebugShader)
				return;

			const uint32_t instanceCount = s_RegionalAtlas.GetDebugInstanceCount();
			if (instanceCount == 0)
				return;

			s_RegionalDebugShader->Bind();
			s_RegionalAtlas.BindForDebug();
			RenderCommand::DrawIndexedInstanced(s_DebugCubeVA, 36, instanceCount);
			return;
		}

		if (s_DebugLevel <= 0)
			return;
		const PhaosLevel& level = s_Levels[s_DebugLevel - 1];

		PhaosDebugData d{};
		d.WindowMin = glm::ivec4(level.WindowMin, 0);
		d.ScrollOffset = glm::ivec4(ComputeWrap(level.WindowMin), 0);
		d.Resolution = glm::ivec4(int(Resolution));
		d.VoxelSize = glm::vec4(level.VoxelSize);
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

	PhaosRegionalStats PhaosGI::GetRegionalStats()
	{
		return s_RegionalWorld.GetStats();
	}
}