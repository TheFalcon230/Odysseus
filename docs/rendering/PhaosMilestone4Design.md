# Phaos Milestone 4 — Large-World GI Design

## Goal
Extend Phaos from fixed camera-centred clipmaps into a hybrid system covering a streamed 10 km × 10 km world area (5 km radius), without allocating a dense volume for the entire world.
The existing five clipmaps remain the near-field high-detail representation throughout this milestone. Regional data is introduced alongside them and must not replace the current path until residency, radiance generation, and transitions are validated.

## Architecture
- **Near field:** existing five 128³ clipmaps retain high-frequency geometry and responsive lighting near the camera.
- **Regional field:** sparse, independently resident regions own bounded voxel-brick data and coarse radiance.
- **GPU pool:** a fixed-capacity allocator maps logical brick coordinates to physical GPU slots. Logical identity never depends on physical slot identity.
- **Streaming:** CPU residency decisions prioritise regions by camera distance, visibility/relevance, and update urgency. Upload and eviction obey explicit budgets.
- **Lighting:** resident regional data updates incrementally. Distant radiance is coarser than near-field geometry.
- **Composition:** near-field clipmap GI and regional GI blend over a defined overlap band. Missing regional data falls back gracefully.

## Coordinate contract — Step 4.1
1. Authoritative world positions and region origins use double precision on the CPU.
2. Region identity uses signed 64-bit integer coordinates; negative world coordinates are valid.
3. Region lookup uses mathematical floor, not truncation toward zero.
4. Local positions are computed relative to a region origin in double precision.
5. GPU-facing positions are camera-relative floats. Subtraction occurs in double precision before conversion.
6. Absolute large-world coordinates are never uploaded directly as float transforms.
7. Region size is fixed at 256 metres as a spatial partitioning constant. It does not define brick size, voxel resolution, or LOD; those are decided in step 4.2.

PhaosWorldCoordinates.h provides the shared contract. Existing clipmap APIs still use their current float camera position during this transitional step; migrating scene submission is deferred until the regional data model is ready.

## Step 4.2 — Regional brick data model
Define logical region/brick coordinates, brick dimensions, LOD identity, bounds, and stable logical keys. Separate logical identity from physical GPU pool slots.

## Step 4.3 — GPU brick allocator
Implement a bounded pool, free-list allocation, generation counters, slot reuse safety, and GPU metadata. Pool exhaustion must be explicit and must never silently alias live bricks.

## Step 4.4 — Regional streaming
Track desired and resident regions, prioritise work around the camera, budget uploads and evictions, and preserve the near-field clipmap fallback while regional data streams.

## Step 4.5 — Incremental regional GI
Update only changed resident bricks. Geometry/material edits, object movement/removal, and region eviction must invalidate affected regional radiance without stale contributions.

## Step 4.6 — Distant GI and transitions
Add coarse distant radiance and a defined overlap/blending policy with near-field clipmaps. Transitions remain stable when regional data is unavailable or changes residency.

## Step 4.7 — Adaptive scheduler and validation
Add per-frame work budgets, profiling, stress tests, and diagnostics for residency, pool pressure, upload cost, radiance update cost, and transition quality.

## Non-goals
- No dense 10 km voxel volume.
- No immediate removal of the current clipmaps.
- No assumption that every region inside the 5 km radius must be fully resident simultaneously.
- No production-readiness claim until pool pressure, memory, update latency, and transitions are measured in the running engine.

## Step 4.1 validation
- [ ] Region coordinates are stable at positive and negative positions.
- [ ] Exact region boundaries map consistently.
- [ ] Local coordinates remain in [0, 256) on each axis.
- [ ] Camera-relative conversion subtracts in double precision before float conversion.
- [ ] Positions several kilometres from origin produce expected local GPU coordinates relative to the camera.
- [ ] Existing clipmap GI builds and behaves unchanged; the new contract is additive.
