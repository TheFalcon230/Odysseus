# Unified Shadow System

Odysseus routes directional and point-light shadows through one renderer-owned shadow resource manager and a shared shadow-pass lifecycle.

## Shared infrastructure

- A single `ShadowResources` owner controls shadow framebuffer/texture allocation, active target state, viewport restoration, and sampling binds.
- Directional cascades and point-light cube faces use the same begin/end target helpers.
- Both light types use the same shadow caster draw entry points and depth-only shadow shader.
- Point-light casters are conservatively culled against each cube-face frustum before draw submission.
- Shadow visibility uses PCF filtering for both light types.

## Projection-specific storage remains

The GPU storage is intentionally not forced into one texture object:

- Directional shadows use a 2D array with four orthographic cascade layers at the configurable directional resolution.
- Point shadows use a cube-map array with six perspective faces per point light at 1024².
- The PBR shader samples each target through its projection-appropriate shadow sampler.

This is deliberate. A single physical texture would require a common resolution and projection remapping, wasting substantial memory or reducing quality. The manager unifies ownership and scheduling without sacrificing the properties of either projection.

## Filtering

- Directional cascades use the existing rotated 16-tap Poisson PCF and cascade blending.
- Point-light shadows now use a 12-tap angular Poisson kernel. Each tap is evaluated through the cube-array sampler, allowing hardware face selection across cube seams.
- Bias remains projection-aware: directional bias scales with cascade depth and texel footprint; point bias scales with distance and cube-face texel footprint.

The architecture is intended to make future spot-light shadows a third projection type managed by the same resource/pass infrastructure.
