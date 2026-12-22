# Phaos Milestone 3 Validation

## Status

Steps 3.1–3.6 are implemented on `phaos/development`. This checklist is not yet locally validated. No C++ build, shader compilation, GPU execution, visual comparison, or profiling is claimed by the implementation work.

## Build and shader checks

- [ ] Build the full Odysseus solution in the target configuration.
- [ ] Confirm `phaosRadianceInject.glsl` compiles.
- [ ] Confirm `phaosRadianceBounce.glsl` compiles.
- [ ] Confirm `phaosRadianceTemporal.glsl` compiles.
- [ ] Confirm `phaos_interface.glsl` compiles as part of the PBR fragment shader.
- [ ] Check the GPU supports the sampler/image binding indices used by the Phaos interface.
- [ ] Check allocation success and GPU memory use for the added directional and history volumes.

## Directional radiance (3.1)

- [ ] Inspect a lit voxel and verify directional moment values are non-zero.
- [ ] Verify moments propagate through one and multiple diffuse bounces.
- [ ] Compare cone tracing with directional weighting enabled and disabled.
- [ ] Test surfaces with opposing normals to ensure directional weighting does not invert or suppress valid energy.

## Visibility (3.2)

- [ ] Place a point light, receiver and voxelized occluder in a line.
- [ ] Confirm the occluder reduces direct radiance reaching the receiver.
- [ ] Repeat with a directional light.
- [ ] Test thin geometry, near-contact surfaces and clipmap edges.
- [ ] Record false shadows and light leaks; voxel visibility is an approximation bounded by the current cascade.

## Filtering (3.3)

- [ ] Compare unfiltered and filtered radiance in a static scene.
- [ ] Confirm similar-facing neighbouring surfaces smooth without bleeding across opposing normals.
- [ ] Check thin geometry and corners for excessive smoothing.

## Temporal accumulation (3.4)

- [ ] Hold a static scene and verify radiance stabilizes.
- [ ] Move a point light and verify history responds without long trails.
- [ ] Change directional-light intensity and colour.
- [ ] Move, add and remove geometry; verify history is invalidated and rebuilt.
- [ ] Move the camera across clipmap windows; verify newly exposed regions do not inherit stale history.

## Radiance cache (3.5)

- [ ] Confirm history volumes persist across unchanged frames.
- [ ] Confirm stable scenes reduce temporal noise.
- [ ] Confirm scene/window invalidation resets history correctly.
- [ ] Measure the cost of the full-volume temporal pass.
- [ ] Track memory use for all five cascades.

## Dynamic lighting and multi-bounce (3.6)

- [ ] Test zero, one, two and four bounces.
- [ ] Confirm bounce counts above four are safely clamped.
- [ ] Check high-intensity lights for unstable or excessive radiance.
- [ ] Move lights continuously and verify temporal responsiveness.
- [ ] Compare indirect colour bleeding and energy stability at different bounce counts.

## Performance

- [ ] Capture GPU timings for injection, bounce propagation and temporal filtering separately.
- [ ] Capture total Phaos GPU time at 16³, 32³, 64³ and 128³ per cascade where supported.
- [ ] Record memory use for occupancy, normals, radiance, directional moments, bounce and history volumes.
- [ ] Verify no unexpected full scene voxelization occurs on unchanged frames.
