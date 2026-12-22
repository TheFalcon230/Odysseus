# Phaos Rendering Architecture

## Purpose

Phaos is Odysseus' renderer-level global illumination system. It is intended to become a scalable, representation-independent lighting system rather than remain a voxel-GI feature. The renderer should consume Phaos through a stable API and must not depend on the internal scene representation used to produce GI.

This document establishes the architectural contract for the Milestone 1 core-architecture work. It does not claim that the target architecture is already implemented.

## Current baseline

The current implementation is a five-level camera-centred voxel clipmap system:

- Geometry is voxelized into packed occupancy/albedo and normal volumes.
- Direct radiance is injected into per-level radiance volumes.
- Indirect radiance is propagated through per-level bounce volumes.
- The PBR path consumes the resulting radiance volumes.
- Clipmap geometry is retained between frames and rebuilt when tracked scene content or clipmap windows change. Radiance volumes are still regenerated each frame.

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

**Current implementation progress:** the first persistence layer is implemented on `phaos/development`.

- Scene submissions now carry a stable EnTT object identifier through the Phaos core and scene-representation contract.
- Submission is separated from scene finalization. The renderer submits the complete current mesh set, then calls `Phaos::FinalizeScene()` before lighting updates.
- The voxel backend retains a CPU-side snapshot of submitted objects and their transforms/material references.
- An unchanged scene with unchanged clipmap windows reuses the existing voxel occupancy/albedo and normal volumes. It no longer clears or voxelizes those volumes every frame.
- Object addition/removal, transform changes, mesh/render-data changes, material parameter or albedo-texture reference changes, and clipmap-window movement invalidate the cache.
- Invalidation currently uses a conservative full-clipmap rebuild. This guarantees removed or moved geometry does not leave stale voxels, but it is an intermediate step rather than the final dirty-region implementation.

### Remaining Milestone 2 work

1. Track per-object world bounds and map changed objects to affected clipmap regions.
2. Add partial region clearing/revoxelization instead of rebuilding all five clipmaps.
3. Handle toroidal clipmap movement by clearing and rebuilding only newly exposed slabs.
4. Add explicit mesh/material revision notifications so in-place asset or texture content edits invalidate cached voxels.
5. Separate static and dynamic update scheduling and add profiling counters for cache hits, dirty objects, cleared voxels, and voxelization dispatches.
6. Validate movement, removal, material edits, camera traversal, scene switching, and resolution changes in the editor.

### Current cache limitations

- The cache snapshots mesh component references and scalar/vector material properties; it cannot detect in-place changes to the contents of an existing mesh or texture object unless its reference or tracked component values change.
- Any detected scene mutation currently rebuilds every clipmap. This is correct but can still be expensive for scenes with frequent dynamic changes.
- Clipmap movement currently triggers a full rebuild rather than incremental toroidal slab updates.
- Radiance volumes are still regenerated each frame; radiance persistence and temporal accumulation belong to later work.

## Later milestones

- Milestone 3: temporal radiance accumulation, advanced visibility, filtering, and radiance stability.
- Milestone 4: large-world regional brick streaming and distant radiance.
- Later representation work: SDF or hardware ray-tracing backends.

## Acceptance criteria for the core API

- Scene, renderer lifecycle, editor diagnostics, and PBR material code use Phaos-facing APIs rather than calling the voxel backend directly.
- The current voxel clipmap backend can be used through the core contract.
- The PBR output must remain functionally equivalent to the pre-refactor baseline (requires local visual validation).
- Existing debug controls continue to work.
- No new representation is required to complete this milestone.
