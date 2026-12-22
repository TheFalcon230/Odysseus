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
- The clipmap geometry and radiance volumes are currently cleared and rebuilt each frame.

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

**Progress:** Steps 1.1–1.5 are implemented on `phaos/development`; Step 1.6 is pending local build and visual validation. The public `Phaos` API is used by scene rendering, renderer lifecycle, and editor diagnostics. Scene geometry and radiance processing have separate contracts and voxel-backed adapters. `PhaosResourceManager` coordinates ordered initialization and reverse-order shutdown; the voxel backend now allocates and releases scene/debug resources separately from radiance resources. Runtime resolution changes rebuild the active resource groups and are capped at the current 128³ per-cascade allocation budget. PBR material code consumes the stable shader functions `IsPhaosEnabled`, `GetPhaosIntensity`, and `EvaluatePhaosIrradiance`; the current voxel clipmap sampler is isolated in `phaos_interface.glsl`, expanded through the shader loader's relative-include support. The existing `PhaosGI` implementation remains the compatibility backend behind the adapters. Scene submission still uses `MeshRendererComponent`, and the actual GPU resource objects remain statically stored inside the legacy backend; those are transitional limitations, not the desired final backend-neutral scene data/resource ownership model.


1. **Implemented:** define and introduce the Phaos core API while preserving the existing `PhaosGI` compatibility entry points.
2. **Implemented:** define `PhaosSceneRepresentation` and adapt the current voxel clipmap implementation behind it.
3. **Implemented:** introduce a radiance-system contract and route lighting updates/output through its voxel adapter.
4. **Implemented:** split scene/radiance resource allocation and release; coordinate module lifecycle through `PhaosResourceManager`.
5. **Implemented:** migrate scene, renderer lifecycle, editor diagnostics, and PBR shader evaluation to the Phaos-facing contracts.
6. **Pending:** build the engine and compare the existing voxel GI output/debug controls against the pre-refactor baseline before merging the milestone.

## Out of scope for this first architecture step

- Persistent voxel geometry and dirty-region tracking (Milestone 2).
- Temporal radiance accumulation and advanced visibility (Milestone 3).
- Large-world brick streaming and distant radiance (Milestone 4).
- SDF or hardware ray-tracing backends (later milestones).

## Acceptance criteria for the core API

- Scene, renderer lifecycle, editor diagnostics, and PBR material code use Phaos-facing APIs rather than calling the voxel backend directly.
- The current voxel clipmap backend can be used through the core contract.
- The PBR output must remain functionally equivalent to the pre-refactor baseline (requires local visual validation).
- Existing debug controls continue to work.
- No new representation is required to complete this milestone.
