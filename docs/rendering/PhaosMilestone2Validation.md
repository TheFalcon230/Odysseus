# Phaos Milestone 2 Validation

## Persistent scene cache

- [ ] Open a scene containing several mesh objects and enable Phaos.
- [ ] Confirm the first frame builds voxel occupancy and normal volumes.
- [ ] Keep the camera and scene unchanged for several frames; confirm the Phaos voxelization dispatches stop after the initial build.
- [ ] Move one object; confirm the scene cache invalidates and the object appears at its new position.
- [ ] Confirm the object's previous position no longer contributes stale voxels.
- [ ] Delete an object; confirm its previous voxel contribution disappears after invalidation.
- [ ] Change an object's albedo texture reference or material parameters; confirm the cache rebuilds.
- [ ] Add an object; confirm it appears after invalidation.
- [ ] Switch scenes; confirm no geometry from the previous scene remains.

## Clipmap invalidation

- [ ] Move the camera without crossing a voxel-grid snap boundary; confirm cached geometry is reused.
- [ ] Cross a clipmap snap boundary; confirm all current scene meshes are rebuilt into the new clipmap windows.
- [ ] Repeat at each clipmap scale and confirm no stale geometry remains.

## Regression and resource lifecycle

- [ ] Build Debug x64 and confirm all Phaos interface implementations link.
- [ ] Confirm PBR indirect lighting remains visible after scene finalization.
- [ ] Confirm voxel debugger displays the cached geometry.
- [ ] Change Phaos resolution; confirm the scene cache is invalidated and rebuilt.
- [ ] Shut down and reinitialize Phaos; confirm the cache starts empty and rebuilds correctly.

## Current implementation boundaries

The current cache is intentionally conservative: any detected scene mutation or clipmap-window change clears and rebuilds all five voxel levels. This is the first persistence step and provides correctness for additions, removals, transforms, and tracked material changes. It does not yet implement per-object dirty-region clearing or partial toroidal slab updates.

The cache detects transform changes, mesh/render-data/albedo references, mesh path, color, tiling factor, roughness, metallic, and AO changes. In-place edits to mesh buffers or texture contents are not detectable without explicit asset revision tracking; add that before relying on cache persistence for live asset editing.
