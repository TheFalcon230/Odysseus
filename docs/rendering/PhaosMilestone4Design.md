# Phaos Milestone 4 — Large-World GI

## Goal

Extend Phaos from five camera-centred clipmaps into a hybrid near-field / regional GI system for an approximately 10 km × 10 km open-world area. The implementation uses sparse, camera-prioritised regional bricks; it does not allocate a dense world-sized voxel volume.

The five existing clipmaps remain the high-detail near-field representation. Regional GI is additive and is sampled by the same PBR cone-tracing contract.

## Coordinate and brick model

- CPU logical brick coordinates use signed 64-bit XYZ plus an 8-bit LOD.
- Brick mapping uses mathematical floor, including for negative world coordinates.
- Brick resolution is 32³.
- LOD0 starts at 1 m voxels / 32 m bricks; each LOD doubles both dimensions.
- LOD4 is 16 m voxels / 512 m bricks.
- LOD5 is 32 m voxels / 1,024 m bricks and provides the far-field coverage tier.
- CPU region origins are calculated in double precision, then converted to float for current GPU scene submission.
- Existing object transforms and mesh world bounds still use float coordinates. Full double-precision scene transforms and camera-relative mesh submission are not yet integrated.

## GPU atlas

PhaosRegionalAtlas owns a fixed 128-slot atlas. Each physical slot stores one 32³ brick. The atlas is laid out as 4 × 4 × 8 bricks (128 × 128 × 256 texels).

Per-voxel resources:
- R32UI albedo/occupancy.
- R32UI packed surface normals.
- RGBA16F direct radiance.
- RGBA16F one-bounce indirect radiance.
- RGBA16F first-order directional radiance moment.

The five atlas volumes use approximately 128 MiB before driver overhead. The 128-slot capacity is a bounded working set, not a claim that every possible world brick is resident simultaneously.

CPU handles retain generation counters. Eviction clears the corresponding GPU slot and removes its shader-table entry before the CPU slot is released. OpenGL command ordering on the renderer context serialises clear and subsequent reuse; asynchronous upload fences are not implemented yet.

## Runtime coverage and streaming

At each Phaos frame:
- Request a 10 × 10 LOD5 grid centred on the camera (100 coarse bricks).
- Request a 3 × 3 × 3 LOD4 near-field volume (27 finer bricks) to cover nearby floors, ceilings, and stacked terrain.
- The desired working set is therefore 127 bricks, within the 128-slot pool.
- LOD5 far-field coverage remains one vertical layer; multi-kilometre vertical coverage at coarse LODs still requires a larger atlas or a separate distant representation.
- Resident bricks outside the current desired set are retained for 300 frames. Under pool pressure, the scheduler evicts least-recently-used bricks first, rather than immediately discarding every brick as soon as the camera moves away.
- Scheduler budgets adapt to pool pressure: up to 8 uploads when more than 32 slots are free, 4 when 9–32 are free, and 1 when 1–8 are free; dirty rebuilds are capped at 2 or 4 based on backlog, and evictions at 8 or 12 based on free slots.
- Work is prioritised by eviction state (least-recently-used first), camera distance, LOD, and deterministic coordinate tie-breaks.
- Resident regional lighting refreshes up to 8 bricks per frame after the current LightBuffer is bound, so moving lights eventually update without revoxelizing unchanged geometry. Newly uploaded and dirty-rebuilt bricks are injected in that same lighting stage.

This is renderer-side residency over currently submitted scene meshes. It does not yet load scene assets or terrain data asynchronously from world-region files; that remains the responsibility of the engine's world/asset streaming layer.

## Geometry and incremental updates

phaosRegionalVoxelize.glsl voxelizes mesh triangles into the physical atlas slot, preserving albedo texture sampling, vertex colour, tiling, and material tint.

- New resident bricks are cleared and voxelized from every submitted mesh intersecting the brick.
- Transform, mesh, material, and tracked texture revision changes dirty the previous and current bounds.
- Removed objects dirty their previous bounds.
- Dirty bricks are rebuilt from all currently submitted intersecting meshes, preserving overlapping static contributions.
- Static brick geometry persists between frames; unchanged bricks are not revoxelized.
- Work is bounded by the scheduler's upload and dirty-update budgets.

Large object bounds spanning more than 512 logical bricks at a given LOD are intentionally not expanded into unbounded invalidation work by the current pass.

## Regional lighting

- Direct point and directional lighting is injected into resident bricks.
- Voxel-space visibility is bounded to the current brick; rays leaving the brick are treated as unoccluded.
- One diffuse bounce is computed from six neighbouring voxels within the same brick.
- The bounce pass does not exchange halo voxels with adjacent bricks. Brick-edge bounce discontinuities remain a known limitation.
- First-order directional radiance currently represents direct outgoing energy; the regional bounce is stored separately and added during PBR sampling.
- Up to eight resident bricks refresh direct lighting and their one-bounce result per frame. This is a bounded rotating refresh, not an instantaneous all-brick lighting update.

## PBR integration and transitions

phaos_interface.glsl now:
- Binds regional radiance, directional radiance, and bounce atlases.
- Reads a fixed-capacity std140 brick table containing world origin, voxel size, atlas offset, and LOD.
- Selects the finest occupied resident brick containing the sample point.
- Uses regional radiance when clipmaps do not cover the sample.
- Blends regional data with clipmap data as the cone footprint approaches the regional voxel scale.
- Extends cone traversal to 22 steps so rays can reach several kilometres when resident regional bricks cover the path.

The shader currently scans the active brick-table entries for a regional sample. This is intentionally a first functional lookup path; a spatial indirection structure is needed if profiling shows the scan is too expensive. The longer cone traversal and regional lookup require GPU profiling.

## Diagnostics

- PhaosGI::GetRegionalStats() exposes desired, resident, dirty, free-slot, capacity, and deferred-work counts.
- Regional streaming work has a profiler scope.
- The existing voxel debugger still displays the near-field clipmaps; a dedicated regional atlas visualisation/debugger panel is not yet implemented.

## Milestone 4 validation checklist

### Build and shader validation
- [ ] Build Debug, Release, and Dist.
- [ ] Confirm all regional compute shaders compile on the target OpenGL driver.
- [ ] Confirm UBO bindings 12–14 and texture bindings 41–43 match the C++ layouts.
- [ ] Verify the five atlas textures allocate successfully and report no GL errors.

### Coordinate and residency validation
- [ ] Test negative and positive brick boundaries at LOD4 and LOD5.
- [ ] Move across multiple 512 m and 1,024 m boundaries.
- [ ] Verify pool exhaustion defers requests rather than overwriting resident bricks.
- [ ] Verify eviction/reuse does not leave stale table entries or ghost voxels.
- [ ] Verify the 127-brick camera working set converges under the upload budget.
- [ ] Move away from a region and return within the retention window; verify resident bricks are reused without revoxelization.
- [ ] Exhaust the pool and verify pressure-driven LRU eviction frees slots for newly requested bricks.

### Geometry and lighting validation
- [ ] Add, move, remove, and modify overlapping objects in a resident brick.
- [ ] Verify static geometry remains after dirty-region rebuilds.
- [ ] Verify albedo texture and vertex colour appear correctly at coarse LOD.
- [ ] Move point and directional lights and observe bounded regional refresh.
- [ ] Inspect brick-edge bounce discontinuities and quantify their visual impact.

### Large-world and performance validation
- [ ] Test a 10 km × 10 km scene with representative terrain and structures.
- [ ] Verify clipmap-to-regional transitions at LOD4/LOD5 boundaries.
- [ ] Measure the approximately 128 MiB atlas allocation on target hardware.
- [ ] Profile voxelization, regional direct injection, bounce, table lookup, and 22-step cone tracing.
- [ ] Stress camera movement and streaming while checking for stale GI and frame-time spikes.

## Current status and remaining limitations

The regional GPU atlas, mesh voxelization, direct lighting, one-bounce lighting, camera-driven residency, dirty-brick rebuilds, bounded light refresh, and PBR sampling/blending are implemented on phaos/development.

Milestone 4 should not be merged until the user validates the build and visual behaviour. In particular, the following are still pending:
1. Local C++ build and GLSL compile validation.
2. Runtime visual validation in a multi-kilometre test scene.
3. GPU performance and memory profiling.
4. Dedicated regional debugger visualisation.
5. Double-precision / camera-relative scene transforms for genuinely large absolute world coordinates.
6. Cross-brick bounce halo exchange and asynchronous world-asset streaming.


### Radiance filtering and conservative voxelization validation
- [ ] Inspect each clipmap radiance mip level and verify that empty voxels do not darken occupied albedo/radiance.
- [ ] Move the camera across clipmap recentering thresholds and verify mip levels remain world-aligned without seams or ghosting.
- [ ] Verify directional radiance remains stable as cone footprints transition between mip levels and clipmaps.
- [ ] Populate adjacent regional atlas slots with deliberately different radiance colours; verify per-brick mip generation never blends across slot boundaries.
- [ ] Test regional mip sampling at brick edges and across LOD4/LOD5 transitions.
- [ ] Test thin, diagonal, axis-aligned, rotated, and sub-voxel triangles in both clipmap and regional voxelizers; verify every intersected voxel is covered.
- [ ] Measure voxelization GPU time before and after SAT coverage, and measure mip-generation cost for regional brick refreshes.
