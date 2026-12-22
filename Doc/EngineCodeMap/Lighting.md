# CubeEngine/EngineSrc/Lighting

## Role

Light data objects used by scenes and deferred lighting.

## Important Objects

- `BaseLight`: color and intensity.
- `DirectionalLight`: sun direction, latitude/longitude/time, and day-elapse helpers.
- `PointLight` captures position, radius, color and bounds in `PointLightRenderProxy` for per-view culling in `RenderScene`.
- `SpotLight`: point light plus direction.
- `AmbientLight`: global ambient light value.
