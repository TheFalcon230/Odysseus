# Phaos Milestone 1 Validation

This checklist must be completed locally before the milestone PR is opened. Source-level checks alone do not prove shader compilation, GPU resource correctness, or visual equivalence.

## Build validation

- [ ] Regenerate the Visual Studio solution if required by the local Premake workflow.
- [ ] Build the engine/editor in the primary development configuration.
- [ ] Confirm the PBR shader compiles with the relative `#include "phaos_interface.glsl"` expansion.
- [ ] Confirm no shader include resolution or circular-include errors are logged.
- [ ] Confirm clean shutdown without resource-lifetime errors.

## Runtime validation

- [ ] Open the existing Phaos test scene in the editor.
- [ ] Enable Phaos and confirm indirect lighting remains visible.
- [ ] Inspect each debug level (1 through 5) and confirm the selected clipmap is displayed.
- [ ] Change Phaos resolution between 16 and 128 and confirm resources are recreated without crashes or stale bindings.
- [ ] Move a voxelized object and confirm the current per-frame rebuild behaviour remains unchanged (no stale geometry).
- [ ] Confirm albedo texture colour bleeding remains consistent with the pre-refactor baseline.
- [ ] Run the non-editor scene path and confirm it uses the same Phaos lifecycle and PBR binding.
- [ ] Compare representative screenshots against the pre-Milestone-1 baseline.

## Architecture checks

- [ ] Scene and editor code do not call `PhaosGI` directly.
- [ ] Renderer lifecycle enters and exits through `Phaos::Init` / `Phaos::Shutdown`.
- [ ] PBR material code uses only the Phaos shader evaluation functions.
- [ ] Scene and radiance resources can be shut down independently and are released in reverse dependency order.

## Current limitations (not Milestone 1 blockers)

- The voxel backend still stores its GPU resources in static state inside `PhaosGI`; the resource manager coordinates lifecycle but does not yet own individual GPU handles.
- Scene submission still uses `MeshRendererComponent`.
- Geometry and radiance are still rebuilt every frame.
- The Phaos shader implementation is currently the voxel clipmap implementation behind the stable shader interface.
