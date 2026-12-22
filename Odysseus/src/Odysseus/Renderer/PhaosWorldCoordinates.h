#pragma once

#include <cstdint>
#include <cmath>
#include <glm/glm.hpp>

namespace Odysseus
{
	// CPU-side world coordinates stay double precision. GPU-facing positions
	// are converted to camera-relative floats only after subtracting the camera.
	using PhaosWorldPosition = glm::dvec3;

	struct PhaosRegionCoordinate
{
		int64_t X = 0;
		int64_t Y = 0;
		int64_t Z = 0;

		bool operator==(const PhaosRegionCoordinate& other) const
		{ return X == other.X && Y == other.Y && Z == other.Z; }
		bool operator!=(const PhaosRegionCoordinate& other) const
		{ return !(*this == other); }
	};

	struct PhaosRegionLocalPosition
{
		PhaosRegionCoordinate Region;
		glm::dvec3 LocalMeters{ 0.0 };
	};

	class PhaosWorldCoordinates
{
	public:
		// Spatial partition only; brick dimensions and LOD are defined in 4.2.
		static constexpr double RegionSizeMeters = 256.0;

		static PhaosRegionCoordinate ToRegion(const PhaosWorldPosition& p)
		{ return {
			static_cast<int64_t>(std::floor(p.x / RegionSizeMeters)),
			static_cast<int64_t>(std::floor(p.y / RegionSizeMeters)),
			static_cast<int64_t>(std::floor(p.z / RegionSizeMeters)) }; }

		static PhaosWorldPosition RegionOrigin(const PhaosRegionCoordinate& r)
		{ return PhaosWorldPosition(double(r.X) * RegionSizeMeters, double(r.Y) * RegionSizeMeters, double(r.Z) * RegionSizeMeters); }

		static PhaosRegionLocalPosition ToRegionLocal(const PhaosWorldPosition& p)
		{ const auto region = ToRegion(p); return { region, p - RegionOrigin(region) }; }

		// Subtract in double precision before converting to float.
		static glm::vec3 ToCameraRelative(const PhaosWorldPosition& p, const PhaosWorldPosition& camera)
		{ return glm::vec3(p - camera); }

		static glm::vec3 RegionOriginCameraRelative(const PhaosRegionCoordinate& r, const PhaosWorldPosition& camera)
		{ return ToCameraRelative(RegionOrigin(r), camera); }
	};
}
