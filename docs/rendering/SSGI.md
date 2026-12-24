# Screen-Space Global Illumination

## Current pipeline

SSGI is an optional screen-space effect and remains independent of Phaos.

1. Copy the lit scene color and bind the scene depth buffer.
2. Trace hemisphere rays at 1/16 of the scene width and height. Ray positions are reconstructed from the full-resolution depth buffer and radiance is sampled from the full-resolution scene color.
3. Validate candidate hits against neighboring depth continuity and the reconstructed hit-surface plane. Reject hits at depth silhouettes to avoid radiance bleeding through openings. Hit depth and radiance use point-sampled texels rather than bilinear samples across foreground/background boundaries.
4. Denoise the low-resolution GI signal with two depth- and normal-aware spatial passes.
5. Reproject the current GI into the previous frame using the previous view-projection matrix. Reject history when the reprojected depth disagrees, and clamp accepted history to the current 3x3 GI neighborhood.
6. Store temporally accumulated GI and the current device depth in a persistent history texture.
7. Upsample at full resolution using depth/normal-aware 3x3 weighting, then add indirect radiance to the scene in linear space.

The trace targets use ceil(width / 16) x ceil(height / 16), with a minimum dimension of one pixel. This keeps the expensive ray-marching pass at 1/256 of the full-resolution pixel count.

## Temporal history

History is invalidated when the trace target dimensions change. Reprojection uses world positions reconstructed from the current depth buffer and the previous view-projection matrix. The history alpha channel stores previous-frame device depth. A depth mismatch rejects the sample; accepted history is neighborhood-clamped before blending to reduce ghosting. The initial history blend weight is 0.65 to limit persistence while screen-space hit validation is still view-dependent.

This initial implementation does not consume object motion vectors. Moving objects can therefore leave residual history in cases where depth alone cannot disambiguate the surface. A future motion-vector pass and a hierarchical depth traversal are potential improvements.

## Quality and performance controls

The editor exposes ray count, steps per ray, ray distance, thickness, intensity and second-bounce energy. These ray controls apply to the 1/16-resolution trace. Increasing ray count or step count raises the cost of the trace pass; the spatial reconstruction and temporal accumulation are separate passes.
