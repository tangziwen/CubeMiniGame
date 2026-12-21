# CubeEngine/EngineSrc/Technique

## Role

Shared runtime materials, explicit material instances, shader parameters, render-state identity, and material/mesh pools.

## Important Objects

- `Material` loads and caches .matdef files. A root supplies techniques and defaults. A derived definition specifies a base and overrides by name. Each stage in `techniques.default.shaders` supplies a `path` and an `entry`. A derived definition may replace one stage and inherit the other. Model slots use the same parser for inline definitions.
- `MaterialBinding` exposes the resolved material and shading parameters to draw submission for both shared materials and instances.
- `MaterialInstance` provides explicit parameter and texture overrides. `ShadingParams::findVar` resolves a local override or follows the parent. `ensureUniqueMaterial()` also isolates technique state when needed.
- `MaterialTechnique`: vertex and pixel `ShaderSource` objects, `ShaderProgram`, render state, instancing/blend/depth/cull/topology/fill mode, and mutation/material flags.
- `ShadingParams`: uniform/texture name map used by materials and device descriptor updates.
- `TechniqueVar`: typed uniform value container.
- `MaterialPool`: named `MaterialInstance` and mesh cache.
- `MaterialState`: render-state enums and bit flags.
