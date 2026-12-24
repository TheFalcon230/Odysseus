# Sky Atmosphere and Sky Light

Odysseus includes a lightweight procedural sky atmosphere rendered as a fullscreen background before opaque scene geometry.

## Atmosphere

- A view-direction gradient blends horizon, zenith, and ground colours.
- A compact sun disk and broad warm glow follow the first directional light in the scene.
- If the scene has no directional light, a default elevated sun direction is used.
- The sky shader writes the background colour and a non-entity ID without writing scene depth.

## Sky light

The PBR shader receives a hemispherical ambient approximation from the same sky palette:

- upward-facing surfaces sample between horizon and zenith colours;
- downward-facing surfaces sample between horizon and ground colours;
- the contribution is modulated by material albedo, ambient occlusion, and non-metallic energy.

This is an inexpensive diffuse sky-light approximation, not a prefiltered cubemap or physically integrated atmospheric multiple-scattering model. Phaos remains a separate GI contribution.

The sky atmosphere UBO uses binding 20 to avoid Phaos' voxelization binding 7, the SSGI UBO at binding 6, and the Phaos rendering/debug bindings.
