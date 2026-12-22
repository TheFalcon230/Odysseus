# Phaos Milestone 2 Validation

## 2.1 Persistent scene cache

- [ ] Open a scene containing several mesh objects and enable Phaos.
- [ ] Confirm the first frame builds voxel occupancy and normal volumes.
- [ ] Keep the camera and scene unchanged for several frames; confirm Phaos voxelization dispatches stop after the initial build.
- [ ] Confirm direct/indirect radiance still updates as lights change while geometry remains cached.

## 2.2 Per-object dirty tracking

- [ ] Move one object; confirm its old and new bounds are dirtied.
- [ ] Confirm the object's previous position no longer contributes stale voxels.
- [ ] Delete an object; confirm its previous voxel contribution disappears.
- [ ] Add an object; confirm it appears without rebuilding unrelated clipmap regions.
- [ ] Change tracked material properties; confirm only affected bounds are invalidated.
- [ ] Move an object outside a particular clipmap; confirm that level is not needlessly updated.

## 2.3 Partial voxel updates and overlap restoration

- [ ] Place two objects so their voxel bounds overlap; move one and confirm the stationary object's contribution remains.
- [ ] Delete one of two overlapping objects and confirm the remaining object is restored in the cleared region.
- [ ] Change an object's albedo and confirm its old colour is removed.
- [ ] Test dirty regions crossing one texture edge and multiple texture edges.
- [ ] Confirm clear-region dimensions never exceed the allocated 3D texture dimensions.

## 2.4 Toroidal clipmap updates

- [ ] Move the camera without crossing a voxel-grid snap boundary; confirm cached geometry is reused.
- [ ] Cross one voxel boundary on each axis; confirm only the newly exposed slabs are cleared and repopulated.
- [ ] Move diagonally across two and three axes; confirm no stale or missing geometry at slab intersections.
- [ ] Move by more than one full clipmap resolution; confirm that level is fully rebuilt.
- [ ] Repeat at each clipmap scale and verify correct wraparound at positive and negative world coordinates.

## 2.5 Mesh and texture revision tracking

- [ ] Call `I3DMesh::MarkDirty()` after changing mesh asset contents; confirm GPU render data is rebuilt before Phaos voxelization.
- [ ] Confirm mesh revision changes invalidate the old and new object bounds.
- [ ] Update texture pixels through `Texture::SetData`; confirm the texture revision increments automatically.
- [ ] Call `Texture::MarkContentDirty()` after an in-place GPU texture edit; confirm the Phaos cache invalidates.
- [ ] Confirm albedo, normal and ORM texture revisions are observed.
- [ ] Confirm unchanged asset revisions do not cause repeated voxelization.

## Regression and resource lifecycle

- [ ] Build Debug x64 and confirm all Phaos interfaces and OpenGL texture implementations link.
- [ ] Confirm PBR indirect lighting remains visible after scene finalization.
- [ ] Confirm voxel debugger displays the updated geometry.
- [ ] Change Phaos resolution; confirm the scene cache is invalidated and rebuilt.
- [ ] Shut down and reinitialize Phaos; confirm the cache starts empty and rebuilds correctly.
- [ ] Verify no OpenGL errors occur during region clears or wrapped slab updates.

## Known boundaries

Dirty regions are currently processed independently and may overlap; region coalescing and profiling counters are later optimization work. Mesh asset edits must call `MarkDirty()`; texture edits performed through `SetData` increment revision automatically, while edits through other GPU paths must call `MarkContentDirty()`. Radiance data is still recomputed every frame.
