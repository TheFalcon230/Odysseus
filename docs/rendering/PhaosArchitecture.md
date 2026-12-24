# Phaos Rendering Architecture

## Purpose

Phaos is Odysseus' renderer-level global illumination system. It is intended to become a scalable, representation-independent lighting system rather than remain a voxel-GI feature. The renderer should consume Phaos through a stable API and must not depend on the internal scene representation used to produce GI.

This document establishes the architectural contract for the Milestone 1 core-architecture work. It does not claim that the target architecture is already implemented.

## Current baseline

The current implementation is a five-level camera-centred voxel clipmap system:

- Geometry is voxelized into packed occupancy/albedo and normal volumes.
- Direct radiance is injected into per-level radiance volumes with voxel-space visibility tests.
- First-order directional radiance moments are stored alongside isotropic radiance and propagated through diffuse bounces.
- Edge-aware spatial reconstruction and adaptive temporal accumulation produce a persistent radiance history.
- The PBR path consumes cascaded radiance and directional moments through the stable shader interface.
- Clipmap geometry is retained between frames and rebuilt when tracked scene content or clipmap windows change. Radiance history is retained between frames and invalidated when geometry or clipmap windows change.

The existing `PhaosGI` entry points are the compatibility baseline. Existing rendering behaviour should remain available throughout the architecture migration.

## Target module boundaries

### Phaos core

Owns the public lifecycle and renderer-facing contract:

- initialization and shutdown;
- beginning and ending a GI frame;
- scene contribution submission;
- lighting update;
- binding or exposing the result to renderer passes;
- configuration and diagnostics.

The core coordinates work but does not contain representation-specific voxel algorithms.

### Scene representations

A scene representation owns a particular spatial encoding of scene data. The first implementation remains the existing voxel clipmaps. Future candidates may include sparse voxel bricks, signed-distance representations, or distant radiance data.

A representation must be replaceable or composable without requiring PBR materials or scene code to know its concrete type.

### Radiance system

Consumes scene representations and lighting inputs to produce indirect-lighting data. Geometry storage and radiance storage must have independent lifetimes and update policies.

### Renderer integration

PBR and other renderer passes consume Phaos outputs through a stable binding/evaluation contract. They should not select clipmap levels, address voxel textures, or otherwise encode representation-specific policy.

### Debugging and diagnostics

Debug views may inspect representation-specific data, but they must be isolated from the production lighting interface. Debugging one representation must not become a dependency of the core API.

## Core invariants

1. **Representation independence:** renderer-facing code does not depend on voxel clipmap implementation details.
2. **Compatibility:** the existing voxel GI remains the initial backend and its current output remains usable during migration.
3. **Independent lifetimes:** geometry data and radiance data can be updated, retained, invalidated, and released independently.
4. **Explicit frame phases:** scene updates, representation updates, radiance updates, and renderer consumption have defined ordering.
5. **Scalability:** the API must not assume a single camera-centred volume or a fixed number of clipmap levels.
6. **Incremental evolution:** new abstractions are introduced behind the existing working path; no wholesale rewrite is required.
7. **Observable correctness:** each architectural step has debugger visibility and measurable acceptance criteria.

## Milestone 1 implementation sequence

**Progress:** Milestone 1 is merged into `main`. The user confirmed the engine builds successfully after the follow-up syntax fix. Runtime visual equivalence remains a separate validation item. The public `Phaos` API is used by scene rendering, renderer lifecycle, and editor diagnostics. Scene geometry and radiance processing have separate contracts and voxel-backed adapters. `PhaosResourceManager` coordinates ordered initialization and reverse-order shutdown; the voxel backend now allocates and releases scene/debug resources separately from radiance resources. Runtime resolution changes rebuild the active resource groups and are capped at the current 128³ per-cascade allocation budget. PBR material code consumes the stable shader functions `IsPhaosEnabled`, `GetPhaosIntensity`, and `EvaluatePhaosIrradiance`; the current voxel clipmap sampler is isolated in `phaos_interface.glsl`, expanded through the shader loader's relative-include support. The existing `PhaosGI` implementation remains the compatibility backend behind the adapters. Scene submission still uses `MeshRendererComponent`, and the actual GPU resource objects remain statically stored inside the legacy backend; those are transitional limitations, not the desired final backend-neutral scene data/resource ownership model.


1. **Implemented:** define and introduce the Phaos core API while preserving the existing `PhaosGI` compatibility entry points.
2. **Implemented:** define `PhaosSceneRepresentation` and adapt the current voxel clipmap implementation behind it.
3. **Implemented:** introduce a radiance-system contract and route lighting updates/output through its voxel adapter.
4. **Implemented:** split scene/radiance resource allocation and release; coordinate module lifecycle through `PhaosResourceManager`.
5. **Implemented:** migrate scene, renderer lifecycle, editor diagnostics, and PBR shader evaluation to the Phaos-facing contracts.
6. **Pending:** build the engine and compare the existing voxel GI output/debug controls against the pre-refactor baseline before merging the milestone.

## Milestone 2 — Incremental Scene Representation

**Implementation progress:** Steps 2.1–2.5 are implemented on `phaos/development`; local build and runtime validation are pending.

- **2.1 Persistent scene cache:** stable EnTT object IDs and per-object snapshots are retained between frames. Unchanged scenes do not clear or voxelize the scene volumes again.
- **2.2 Per-object dirty tracking:** world-space AABBs are stored for every submitted mesh. Additions, removals, transform/material/asset changes dirty the previous and/or current object bounds.
- **2.3 Partial voxel updates:** `Texture3D::ClearRegion` clears only dirty voxel boxes. After clearing, all current objects intersecting those boxes are revoxelized so overlapping static geometry is restored.
- **2.4 Toroidal clipmap updates:** absolute voxel coordinates map consistently to physical texture coordinates. Small clipmap shifts retain overlapping data and clear only newly exposed slabs; shifts at least one full resolution rebuild that level.
- **2.5 Asset revision tracking:** `I3DMesh::MarkDirty()` increments the mesh revision; `Texture::MarkContentDirty()` increments texture content revision, and OpenGL texture `SetData` increments it automatically. Renderer mesh preparation rebuilds GPU vertex/index buffers when the mesh revision changes. Phaos snapshots mesh, albedo, normal and ORM revisions and invalidates affected bounds when any tracked revision changes.

### Dirty-region correctness policy

A dirty object's old and new bounds are cleared. Since a cleared voxel may also contain another object's contribution, Phaos revoxelizes every current object intersecting any dirty region. This preserves overlapping static geometry while avoiding a full clipmap rebuild. Toroidal clear operations split wrapped boxes at texture edges before issuing bounded subresource clears.

### Current boundaries

- Dirty boxes are not yet coalesced; multiple overlapping edits can issue redundant region clears.
- A mesh or texture edited in place must call its explicit `MarkDirty()` / `MarkContentDirty()` API. Texture `SetData` already marks itself automatically.
- The mesh revision refreshes the renderer-owned GPU buffers on the next scene submission. Callers that mutate mesh asset contents must increment the asset revision after the edit.
- Radiance volumes are still regenerated every frame. Persistent radiance and temporal accumulation are Milestone 3 work.
- Build, shader/runtime and visual validation of partial clears, overlap restoration, and clipmap scrolling remain pending.

## Milestone 3 — Advanced Radiance System

**Implementation progress:** Steps 3.1–3.6 have been implemented on `phaos/development`. They are source-level changes only at this stage; local C++ compilation, GLSL compilation, GPU execution, visual quality and performance validation remain pending.

- **3.1 Directional radiance:** each cascade has directional-moment volumes. Direct outgoing radiance is weighted by the occupied surface normal; the moment is propagated alongside radiance during diffuse bounces and consumed by the PBR cone tracer to orient energy.
- **3.2 Voxel visibility:** direct point and directional light injection performs bounded occupancy ray checks through the current voxel clipmap before adding direct energy. This is a conservative voxel-space visibility approximation, not a replacement for shadow maps or ray-traced visibility.
- **3.3 Filtering and reconstruction:** a dedicated compute pass performs edge-aware six-neighbour radiance reconstruction, weighting neighbours by normal similarity to reduce noise without indiscriminately blending opposing surfaces.
- **3.4 Temporal accumulation:** radiance is blended with a persistent per-cascade history. History weight adapts to relative lighting changes, reducing ghosting when dynamic lights change. History is reset after scene geometry or clipmap-window changes.
- **3.5 Radiance caching:** the history volumes persist across frames and are reused by the temporal pass. Geometry/window invalidation conservatively resets the history; finer dirty-region history invalidation is a future optimization.
- **3.6 Dynamic lighting and multi-bounce:** direct light is reinjected each frame from the current light buffer; temporal responsiveness increases when lighting changes. Diffuse bounce propagation carries directional moments, clamps extreme energy, and limits the bounce count to four.

### Milestone 3 implementation boundaries

- The directional representation is a first-order surface-normal-weighted moment, not a full six-lobe or spherical-harmonic radiance field.
- Voxel visibility is bounded to the active cascade and can miss occluders outside it.
- Temporal history is invalidated globally when any scene dirty work or clipmap shift occurs. Per-region radiance invalidation is not implemented yet.
- The current radiance path still evaluates all voxels in each cascade; this milestone improves quality and stability but does not yet provide a fully sparse radiance update scheduler.
- Additional directional and history textures increase GPU memory use. Measure actual allocation and frame cost on target hardware before increasing resolution or cascade count.

### Milestone 3 validation criteria

1. Build the C++ engine and compile all three Phaos compute shaders.
2. Confirm directional moments are non-zero on lit surfaces and visible cone tracing remains stable.
3. Test point and directional lights with an occluder between the light and a receiver; check for plausible voxel shadowing and note clipmap-boundary limitations.
4. Compare filtering disabled/enabled in the debugger or controlled scene; ensure edges do not bleed excessively.
5. Hold a static scene for several seconds; confirm temporal history settles without flicker or visible trails.
6. Move a light, change its intensity, move/delete geometry, and move the camera across clipmap boundaries; confirm history responds and no stale radiance remains.
7. Profile GPU time and memory at all five cascades and supported resolutions. Compare against the pre-Milestone-3 baseline.

## Later milestones

- Milestone 4: large-world regional brick streaming and distant radiance.
- Later representation work: SDF or hardware ray-tracing backends.

## Acceptance criteria for the core API

- Scene, renderer lifecycle, editor diagnostics, and PBR material code use Phaos-facing APIs rather than calling the voxel backend directly.
- The current voxel clipmap backend can be used through the core contract.
- The PBR output must remain functionally equivalent to the pre-refactor baseline (requires local visual validation).
- Existing debug controls continue to work.
- No new representation is required to complete this milestone.


## Radiance mip hierarchy and conservative voxelization

Phaos builds an alpha-aware radiance mip hierarchy for both clipmap and regional representations. Clipmap mip footprints are aligned to the toroidal window origin; their mip reduction averages radiance over occupied samples while preserving average coverage in alpha. The regional atlas builds each brick's mip levels independently, so filtering never downsamples across atlas-slot boundaries. Cone tracing selects mip levels from the cone footprint and clamps regional sampling footprints inside each brick.

Voxelization remains compute-driven and portable across OpenGL implementations. Each triangle tests candidate voxel AABBs with the full triangle-box separating-axis theorem (box axes, triangle normal, and edge-cross axes). This conservative coverage test is used by both clipmap and regional voxelization. Material attributes are interpolated separately after coverage is established.

## Voxel debug visualization

The editor voxel debugger supports two views:

- **Clipmap view**: displays one selected near-field clipmap level for close inspection.
- **Regional view**: displays occupied albedo voxels from every currently resident regional atlas brick in world space. Brick world origins, voxel sizes, and atlas offsets are read from the same GPU brick table used by Phaos sampling, so bricks are visualized at their actual world scale rather than as a small atlas sample.

The regional view draws individual occupied voxel cubes using stored albedo. Regional residency is selected by six nested distance bands: each LOD's outer radius is 1.5 times its brick width, and the next LOD begins at the previous LOD's outer radius. This makes transition distances scale with actual brick dimensions rather than fixed metre increments. Camera coverage is requested as a full 3D shell per LOD, and brick work remains prioritized by camera distance under the atlas upload budget. The debugger's maximum-LOD control is cumulative: selecting LOD N displays every resident LOD from 0 through N, so coarse context remains visible while inspecting finer levels. The view is intentionally debug-only and potentially expensive. Its coverage is limited to resident bricks; it does not imply that the entire world has been voxelized or streamed.
