#include "odcpch.h"
#include "Odysseus/Renderer/PhaosRegionalWorld.h"

#include <algorithm>
#include <cmath>

namespace Odysseus
{
	static uint64_t MixHash(uint64_t value)
	{
		value ^= value >> 30;
		value *= 0xbf58476d1ce4e5b9ULL;
		value ^= value >> 27;
		value *= 0x94d049bb133111ebULL;
		return value ^ (value >> 31);
	}

	PhaosBrickCoordinate PhaosBrickLayout::ToBrick(const PhaosWorldPosition& position, uint8_t lod)
	{
		const double size = BrickSizeMeters(lod);
		return {
			static_cast<int64_t>(std::floor(position.x / size)),
			static_cast<int64_t>(std::floor(position.y / size)),
			static_cast<int64_t>(std::floor(position.z / size)),
			lod
		};
	}

	PhaosWorldPosition PhaosBrickLayout::BrickOrigin(const PhaosBrickCoordinate& coordinate)
	{
		const double size = BrickSizeMeters(coordinate.LOD);
		return PhaosWorldPosition(
			static_cast<double>(coordinate.X) * size,
			static_cast<double>(coordinate.Y) * size,
			static_cast<double>(coordinate.Z) * size
		);
	}

	std::size_t PhaosBrickCoordinateHash::operator()(const PhaosBrickCoordinate& value) const noexcept
	{
		const uint64_t x = MixHash(static_cast<uint64_t>(value.X));
		const uint64_t y = MixHash(static_cast<uint64_t>(value.Y) + 0x9e3779b97f4a7c15ULL);
		const uint64_t z = MixHash(static_cast<uint64_t>(value.Z) + 0x3c6ef372fe94f82aULL);
		const uint64_t lod = MixHash(value.LOD);
		return static_cast<std::size_t>(x ^ (y << 1) ^ (z >> 1) ^ lod);
	}

	PhaosBrickPool::PhaosBrickPool(uint32_t capacity) { Reset(capacity); }

	void PhaosBrickPool::Reset(uint32_t capacity)
	{
		m_Slots.assign(capacity, Slot{});
		m_FreeSlots.clear();
		m_FreeSlots.reserve(capacity);
		for (uint32_t i = capacity; i > 0; --i)
			m_FreeSlots.push_back(i - 1);
		m_Lookup.clear();
		m_UsedCount = 0;
	}

	PhaosBrickHandle PhaosBrickPool::Allocate(const PhaosBrickCoordinate& key)
	{
		const auto existing = m_Lookup.find(key);
		if (existing != m_Lookup.end())
		{
			const Slot& slot = m_Slots[existing->second];
			return { existing->second, slot.Generation };
		}
		if (m_FreeSlots.empty())
			return {};

		const uint32_t index = m_FreeSlots.back();
		m_FreeSlots.pop_back();
		Slot& slot = m_Slots[index];
		slot.Key = key;
		slot.Occupied = true;
		if (slot.Generation == 0)
			slot.Generation = 1;
		m_Lookup.emplace(key, index);
		++m_UsedCount;
		return { index, slot.Generation };
	}

	bool PhaosBrickPool::Release(const PhaosBrickCoordinate& key)
	{
		const auto found = m_Lookup.find(key);
		if (found == m_Lookup.end())
			return false;
		const uint32_t index = found->second;
		Slot& slot = m_Slots[index];
		slot.Occupied = false;
		slot.Generation = slot.Generation == UINT32_MAX ? 1 : slot.Generation + 1;
		m_Lookup.erase(found);
		m_FreeSlots.push_back(index);
		--m_UsedCount;
		return true;
	}

	bool PhaosBrickPool::Resolve(const PhaosBrickCoordinate& key, PhaosBrickHandle& outHandle) const
	{
		const auto found = m_Lookup.find(key);
		if (found == m_Lookup.end())
			return false;
		const Slot& slot = m_Slots[found->second];
		outHandle = { found->second, slot.Generation };
		return true;
	}

	bool PhaosBrickPool::IsHandleCurrent(const PhaosBrickHandle& handle) const
	{
		return handle.IsValid() && handle.Slot < m_Slots.size()
			&& m_Slots[handle.Slot].Occupied
			&& m_Slots[handle.Slot].Generation == handle.Generation;
	}

	PhaosRegionalWorld::PhaosRegionalWorld(uint32_t capacity) : m_Pool(capacity) {}

	void PhaosRegionalWorld::Reset(uint32_t capacity)
	{
		m_Pool.Reset(capacity);
		m_Bricks.clear();
		m_Desired.clear();
		m_FrameIndex = 0;
		m_CameraPosition = PhaosWorldPosition(0.0);
	}

	void PhaosRegionalWorld::BeginFrame(const PhaosWorldPosition& cameraPosition, uint64_t frameIndex)
	{
		m_CameraPosition = cameraPosition;
		m_FrameIndex = frameIndex;
		m_Desired.clear();
	}

	void PhaosRegionalWorld::RequestBrick(const PhaosBrickCoordinate& coordinate, double distanceSquared)
	{
		m_Desired.insert(coordinate);
		auto [it, inserted] = m_Bricks.emplace(coordinate, PhaosRegionalBrick{});
		PhaosRegionalBrick& brick = it->second;
		if (inserted)
			brick.Coordinate = coordinate;
		brick.DistanceSquared = std::max(0.0, distanceSquared);
		brick.LastTouchedFrame = m_FrameIndex;
		if (brick.State == PhaosRegionalBrickState::Unloaded)
			brick.State = PhaosRegionalBrickState::Requested;
		else if (brick.State == PhaosRegionalBrickState::EvictionPending)
			brick.State = brick.Handle.IsValid() ? PhaosRegionalBrickState::Resident : PhaosRegionalBrickState::Requested;
	}

	void PhaosRegionalWorld::MarkDirty(const PhaosBrickCoordinate& coordinate, uint64_t contentRevision)
	{
		m_Desired.insert(coordinate);
		auto found = m_Bricks.find(coordinate);
		if (found == m_Bricks.end())
		{
			PhaosRegionalBrick brick;
			brick.Coordinate = coordinate;
			brick.ContentRevision = contentRevision;
			brick.State = PhaosRegionalBrickState::Requested;
			brick.LastTouchedFrame = m_FrameIndex;
			m_Bricks.emplace(coordinate, brick);
			return;
		}
		PhaosRegionalBrick& brick = found->second;
		brick.ContentRevision = contentRevision;
		brick.LastTouchedFrame = m_FrameIndex;
		brick.State = brick.Handle.IsValid() ? PhaosRegionalBrickState::Dirty : PhaosRegionalBrickState::Requested;
	}

	void PhaosRegionalWorld::TouchBrick(const PhaosBrickCoordinate& coordinate)
	{
		auto found = m_Bricks.find(coordinate);
		if (found != m_Bricks.end())
			found->second.LastTouchedFrame = m_FrameIndex;
	}

	PhaosRegionalWork PhaosRegionalWorld::BuildWork(const PhaosRegionalWorkBudget& budget)
	{
		PhaosRegionalWork work;
		std::vector<PhaosRegionalBrick*> candidates;
		candidates.reserve(m_Bricks.size());

		// Keep recently visited bricks resident instead of treating the camera's
		// current request set as the lifetime of world GI. Recycle only expired
		// entries, or use LRU eviction when new work is blocked by pool pressure.
		constexpr uint64_t RetentionFrames = 300;
		bool hasWaitingRequests = false;
		for (const auto& pair : m_Bricks)
		{
			if (pair.second.State == PhaosRegionalBrickState::Requested
				&& m_Desired.find(pair.first) != m_Desired.end())
			{
				hasWaitingRequests = true;
				break;
			}
		}
		const bool poolPressure = hasWaitingRequests && m_Pool.GetFreeCount() <= 8;

		for (auto& pair : m_Bricks)
		{
			PhaosRegionalBrick& brick = pair.second;
			if (m_Desired.find(pair.first) == m_Desired.end())
			{
				if (brick.Handle.IsValid() && brick.State != PhaosRegionalBrickState::EvictionPending)
				{
					const uint64_t age = m_FrameIndex >= brick.LastTouchedFrame
						? m_FrameIndex - brick.LastTouchedFrame : 0;
					if (age >= RetentionFrames || poolPressure)
						brick.State = PhaosRegionalBrickState::EvictionPending;
				}
				else if (!brick.Handle.IsValid() && (brick.State == PhaosRegionalBrickState::Requested
					|| brick.State == PhaosRegionalBrickState::Dirty))
					brick.State = PhaosRegionalBrickState::Unloaded;
			}

			if (brick.State == PhaosRegionalBrickState::Requested
				|| brick.State == PhaosRegionalBrickState::Dirty
				|| brick.State == PhaosRegionalBrickState::EvictionPending)
				candidates.push_back(&brick);
		}

		const uint32_t availableUploadSlots = std::min(budget.MaxUploads, m_Pool.GetFreeCount());

		std::sort(candidates.begin(), candidates.end(), [](const PhaosRegionalBrick* a, const PhaosRegionalBrick* b)
		{
			if (a->State == PhaosRegionalBrickState::EvictionPending
				&& b->State != PhaosRegionalBrickState::EvictionPending) return true;
			if (b->State == PhaosRegionalBrickState::EvictionPending
				&& a->State != PhaosRegionalBrickState::EvictionPending) return false;
			if (a->State == PhaosRegionalBrickState::EvictionPending
				&& b->State == PhaosRegionalBrickState::EvictionPending
				&& a->LastTouchedFrame != b->LastTouchedFrame)
				return a->LastTouchedFrame < b->LastTouchedFrame;
			if (a->DistanceSquared != b->DistanceSquared)
				return a->DistanceSquared < b->DistanceSquared;
			if (a->Coordinate.LOD != b->Coordinate.LOD)
				return a->Coordinate.LOD < b->Coordinate.LOD;
			if (a->Coordinate.X != b->Coordinate.X)
				return a->Coordinate.X < b->Coordinate.X;
			if (a->Coordinate.Y != b->Coordinate.Y)
				return a->Coordinate.Y < b->Coordinate.Y;
			return a->Coordinate.Z < b->Coordinate.Z;
		});

		for (PhaosRegionalBrick* brick : candidates)
		{
			if (brick->State == PhaosRegionalBrickState::EvictionPending)
			{
				if (work.Evictions.size() < budget.MaxEvictions)
					work.Evictions.push_back(brick->Coordinate);
			}
			else if (brick->State == PhaosRegionalBrickState::Dirty)
			{
				if (work.DirtyUpdates.size() < budget.MaxDirtyUpdates)
					work.DirtyUpdates.push_back(brick->Coordinate);
			}
			else if (brick->State == PhaosRegionalBrickState::Requested)
			{
				if (work.Requests.size() < budget.MaxRequests)
					work.Requests.push_back(brick->Coordinate);
				if (work.Uploads.size() < availableUploadSlots)
					work.Uploads.push_back(brick->Coordinate);
			}
		}
		return work;
	}

	bool PhaosRegionalWorld::CompleteUpload(const PhaosBrickCoordinate& coordinate)
	{
		auto found = m_Bricks.find(coordinate);
		if (found == m_Bricks.end() || found->second.State != PhaosRegionalBrickState::Requested)
			return false;
		const PhaosBrickHandle handle = m_Pool.Allocate(coordinate);
		if (!handle.IsValid())
			return false;
		found->second.Handle = handle;
		found->second.State = PhaosRegionalBrickState::Resident;
		return true;
	}

	bool PhaosRegionalWorld::CompleteDirtyUpdate(const PhaosBrickCoordinate& coordinate)
	{
		auto found = m_Bricks.find(coordinate);
		if (found == m_Bricks.end() || found->second.State != PhaosRegionalBrickState::Dirty
			|| !m_Pool.IsHandleCurrent(found->second.Handle))
			return false;
		found->second.State = PhaosRegionalBrickState::Resident;
		return true;
	}

	bool PhaosRegionalWorld::CompleteEviction(const PhaosBrickCoordinate& coordinate)
	{
		auto found = m_Bricks.find(coordinate);
		if (found == m_Bricks.end() || found->second.State != PhaosRegionalBrickState::EvictionPending)
			return false;
		if (found->second.Handle.IsValid())
			m_Pool.Release(coordinate);
		m_Bricks.erase(found);
		return true;
	}

	bool PhaosRegionalWorld::TryGetBrick(const PhaosBrickCoordinate& coordinate, PhaosRegionalBrick& outBrick) const
	{
		const auto found = m_Bricks.find(coordinate);
		if (found == m_Bricks.end())
			return false;
		outBrick = found->second;
		return true;
	}

	std::vector<PhaosRegionalBrick> PhaosRegionalWorld::GetResidentBricks() const
	{
		std::vector<PhaosRegionalBrick> resident;
		resident.reserve(m_Pool.GetUsedCount());
		for (const auto& pair : m_Bricks)
			if (pair.second.State == PhaosRegionalBrickState::Resident)
				resident.push_back(pair.second);
		std::sort(resident.begin(), resident.end(), [](const PhaosRegionalBrick& a, const PhaosRegionalBrick& b)
		{
			if (a.Coordinate.LOD != b.Coordinate.LOD) return a.Coordinate.LOD < b.Coordinate.LOD;
			if (a.Coordinate.X != b.Coordinate.X) return a.Coordinate.X < b.Coordinate.X;
			if (a.Coordinate.Y != b.Coordinate.Y) return a.Coordinate.Y < b.Coordinate.Y;
			return a.Coordinate.Z < b.Coordinate.Z;
		});
		return resident;
	}

	PhaosRegionalStats PhaosRegionalWorld::GetStats() const
	{
		PhaosRegionalStats stats;
		stats.DesiredBricks = static_cast<uint32_t>(m_Desired.size());
		stats.PoolCapacity = m_Pool.GetCapacity();
		stats.FreePoolSlots = m_Pool.GetFreeCount();
		stats.ResidentBricks = m_Pool.GetUsedCount();
		for (const auto& pair : m_Bricks)
		{
			if (pair.second.State == PhaosRegionalBrickState::Dirty)
				++stats.DirtyBricks;
			if (pair.second.State == PhaosRegionalBrickState::Requested)
				++stats.DeferredRequests;
			if (pair.second.State == PhaosRegionalBrickState::Dirty)
				++stats.DeferredUpdates;
		}
		return stats;
	}
}
