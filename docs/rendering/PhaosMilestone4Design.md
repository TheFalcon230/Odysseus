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
## Implemented foundation — Steps 4.2 to 4.7

### 4.2 Regional brick data model
- Logical brick identity is signed 64-bit XYZ plus an 8-bit LOD.
- Brick resolution is 32³.
- LOD 0 uses 1 metre voxels (32 metre bricks); each LOD doubles voxel and brick size.
- Brick identity is independent of physical pool slot identity.
- Mapping uses floor, including for negative world positions.

### 4.3 Bounded brick pool
- Fixed-capacity CPU-side slot allocator with a free list.
- Repeated allocation of the same logical brick returns its existing handle.
- Release increments a generation counter. Old handles cannot resolve after slot reuse.
- Pool exhaustion returns an invalid handle; it never silently overwrites another brick.
- This is the allocator contract for GPU storage, not yet a GPU texture/SSBO allocator.

### 4.4 Residency and streaming scheduler
- PhaosRegionalWorld tracks requested, resident, dirty, and eviction-pending bricks.
- Callers submit desired bricks and squared camera distance.
- BuildWork returns bounded request, upload, dirty-update, and eviction work lists.
- Renderer-thread code is expected to consume the work lists and call completion methods only after the relevant operation succeeds.
- No worker threads or asynchronous asset IO are started by this CPU scheduler.

### 4.5 Incremental regional update contract
- Content revisions are tracked per logical brick.
- Dirty bricks are separated from newly requested bricks.
- Dirty updates are budgeted independently from uploads.
- The scheduler provides the invalidation/work contract; regional voxelisation and radiance compute kernels are not yet implemented.

### 4.6 Distant GI and transition policy
- The design retains the existing clipmaps as the only active GI representation.
- Regional bricks currently have no radiance texture and are not sampled by the PBR shader.
- Therefore there is not yet a visual distant-GI contribution or clipmap-to-region blend. This remains a required GPU integration task, not something claimed complete by the CPU residency framework.

### 4.7 Adaptive work budgets and diagnostics
- Per-frame budgets independently cap requests, uploads, dirty updates, and evictions.
- Stats expose desired/resident/dirty counts, pool capacity/free slots, and deferred request/update counts.
- The returned work lists are prioritised by eviction class and distance; equal-distance ties are not guaranteed stable across hash-map iteration.
- GPU timings, streaming latency, and runtime stress measurements remain to be added once the GPU backend is connected.

## Integration boundary and validation status

PhaosRegionalWorld.h/.cpp is a renderer-independent CPU subsystem added to the engine project. It is not yet owned by the Phaos frame lifecycle and does not issue GPU commands. Existing clipmap GI code and PBR bindings are intentionally unchanged.

This is the safe first regional infrastructure pass. It establishes coordinate, identity, allocation, residency, and scheduling contracts without pretending that 10 km regional GI is already rendered. The next integration pass must connect:
1. scene bounds and object revisions to logical brick dirtying;
2. the CPU slot allocator to GPU brick textures/buffers and upload fences;
3. regional voxelisation and radiance updates to the work queues;
4. distant radiance sampling and overlap blending to the PBR path;
5. scheduler stats to the Phaos debugger/profiler.

## Validation checklist
- [ ] Compile Debug, Release, and Dist configurations.
- [ ] Test region and brick mapping around zero and negative boundaries.
- [ ] Test LOD brick sizes and stable logical identity.
- [ ] Allocate to capacity, verify exhaustion, release, and verify generation changes on reuse.
- [ ] Verify duplicate allocation returns the same live handle.
- [ ] Verify per-frame work budgets are never exceeded.
- [ ] Verify dirty revisions survive deferred scheduling.
- [ ] Verify eviction never releases a brick still requested for the current frame.
- [ ] Integrate GPU storage and validate no stale data after slot reuse.
- [ ] Validate regional/clipmap blending in a multi-kilometre test scene.
- [ ] Profile memory, upload latency, update cost, and frame-time impact on target hardware.
