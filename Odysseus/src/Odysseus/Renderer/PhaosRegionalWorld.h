#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "Odysseus/Core/Core.h"
#include "Odysseus/Renderer/PhaosWorldCoordinates.h"

namespace Odysseus
{
	// A logical brick is independent of its physical GPU pool slot.
	struct PhaosBrickCoordinate
	{
		int64_t X = 0, Y = 0, Z = 0;
		uint8_t LOD = 0;

		bool operator==(const PhaosBrickCoordinate& other) const
		{
			return X == other.X && Y == other.Y && Z == other.Z && LOD == other.LOD;
		}
	};

	struct ODYSSEUS_API PhaosBrickLayout
	{
		static constexpr uint32_t BrickResolution = 32;
		static constexpr double BaseVoxelSizeMeters = 1.0;
		static double VoxelSizeMeters(uint8_t lod)
		{ return BaseVoxelSizeMeters * static_cast<double>(uint64_t(1) << (lod > 30 ? 30 : lod)); }
		static double BrickSizeMeters(uint8_t lod)
		{ return BrickResolution * VoxelSizeMeters(lod); }
		static PhaosBrickCoordinate ToBrick(const PhaosWorldPosition& position, uint8_t lod);
		static PhaosWorldPosition BrickOrigin(const PhaosBrickCoordinate& coordinate);
	};

	struct ODYSSEUS_API PhaosBrickCoordinateHash
	{
		std::size_t operator()(const PhaosBrickCoordinate& value) const noexcept;
	};

	struct PhaosBrickHandle
	{
		uint32_t Slot = UINT32_MAX;
		uint32_t Generation = 0;
		bool IsValid() const { return Slot != UINT32_MAX; }
	};

	// CPU-side allocator contract for a future fixed-capacity GPU brick pool.
	// Generation checks prevent stale logical mappings from accessing reused slots.
	class ODYSSEUS_API PhaosBrickPool
	{
	public:
		explicit PhaosBrickPool(uint32_t capacity = 0);
		void Reset(uint32_t capacity);
		PhaosBrickHandle Allocate(const PhaosBrickCoordinate& key);
		bool Release(const PhaosBrickCoordinate& key);
		bool Resolve(const PhaosBrickCoordinate& key, PhaosBrickHandle& outHandle) const;
		bool IsHandleCurrent(const PhaosBrickHandle& handle) const;
		uint32_t GetCapacity() const { return static_cast<uint32_t>(m_Slots.size()); }
		uint32_t GetUsedCount() const { return m_UsedCount; }
		uint32_t GetFreeCount() const { return GetCapacity() - m_UsedCount; }

	private:
		struct Slot
		{
			PhaosBrickCoordinate Key;
			uint32_t Generation = 1;
			bool Occupied = false;
		};
		std::vector<Slot> m_Slots;
		std::vector<uint32_t> m_FreeSlots;
		std::unordered_map<PhaosBrickCoordinate, uint32_t, PhaosBrickCoordinateHash> m_Lookup;
		uint32_t m_UsedCount = 0;
	};

	enum class PhaosRegionalBrickState : uint8_t
	{
		Unloaded, Requested, Resident, Dirty, EvictionPending
	};

	struct PhaosRegionalBrick
	{
		PhaosBrickCoordinate Coordinate;
		PhaosBrickHandle Handle;
		PhaosRegionalBrickState State = PhaosRegionalBrickState::Unloaded;
		double DistanceSquared = 0.0;
		uint64_t LastTouchedFrame = 0;
		uint64_t ContentRevision = 0;
	};

	struct PhaosRegionalWorkBudget
	{
		uint32_t MaxRequests = 16;
		uint32_t MaxUploads = 4;
		uint32_t MaxEvictions = 4;
		uint32_t MaxDirtyUpdates = 8;
	};

	struct PhaosRegionalWork
	{
		std::vector<PhaosBrickCoordinate> Requests;
		std::vector<PhaosBrickCoordinate> Uploads;
		std::vector<PhaosBrickCoordinate> Evictions;
		std::vector<PhaosBrickCoordinate> DirtyUpdates;
	};

	struct PhaosRegionalStats
	{
		uint32_t DesiredBricks = 0;
		uint32_t ResidentBricks = 0;
		uint32_t DirtyBricks = 0;
		uint32_t FreePoolSlots = 0;
		uint32_t PoolCapacity = 0;
		uint32_t DeferredRequests = 0;
		uint32_t DeferredUpdates = 0;
	};

	// CPU residency/scheduling layer. It deliberately does not issue GL calls:
	// renderer-thread upload and radiance work consume the returned work lists.
	class ODYSSEUS_API PhaosRegionalWorld
	{
	public:
		explicit PhaosRegionalWorld(uint32_t brickPoolCapacity = 4096);
		void Reset(uint32_t brickPoolCapacity);
		void BeginFrame(const PhaosWorldPosition& cameraPosition, uint64_t frameIndex);
		void RequestBrick(const PhaosBrickCoordinate& coordinate, double distanceSquared);
		void MarkDirty(const PhaosBrickCoordinate& coordinate, uint64_t contentRevision);
		void TouchBrick(const PhaosBrickCoordinate& coordinate);
		PhaosRegionalWork BuildWork(const PhaosRegionalWorkBudget& budget);
		bool CompleteUpload(const PhaosBrickCoordinate& coordinate);
		bool CompleteDirtyUpdate(const PhaosBrickCoordinate& coordinate);
		bool CompleteEviction(const PhaosBrickCoordinate& coordinate);
		bool TryGetBrick(const PhaosBrickCoordinate& coordinate, PhaosRegionalBrick& outBrick) const;
		PhaosRegionalStats GetStats() const;
		std::vector<PhaosRegionalBrick> GetResidentBricks() const;
		const PhaosWorldPosition& GetCameraPosition() const { return m_CameraPosition; }

	private:
		PhaosBrickPool m_Pool;
		std::unordered_map<PhaosBrickCoordinate, PhaosRegionalBrick, PhaosBrickCoordinateHash> m_Bricks;
		std::unordered_set<PhaosBrickCoordinate, PhaosBrickCoordinateHash> m_Desired;
		PhaosWorldPosition m_CameraPosition{ 0.0 };
		uint64_t m_FrameIndex = 0;
	};
}
