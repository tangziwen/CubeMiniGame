# CubeEngine/EngineSrc/Technique

## Role

Shared runtime materials, explicit material instances, shader parameters, render-state identity, and material/mesh pools.

## Important Objects

- `Material` loads and caches .matdef files. A root supplies techniques and defaults. A derived definition specifies a base and overrides by name. Each stage in `techniques.default.shaders` supplies a `path` and an `entry`. A derived definition may replace one stage and inherit the other. Model slots use the same parser for inline definitions.
- `MaterialBinding::syncRenderProxy()` updates a stable `MaterialRenderProxy` at handoff. It shares the material definition and textures and keeps resolved shader parameters independent of later instance and parent edits.
- `MaterialInstance` provides explicit parameter and texture overrides. `ShadingParams::findVar` resolves a local override or follows the parent. `ensureUniqueMaterial()` also isolates technique state when needed.
- `MaterialTechnique`: vertex and pixel `ShaderSource` objects, `ShaderProgram`, render state, instancing/blend/depth/cull/topology/fill mode, and mutation/material flags.
- `ShadingParams`: uniform/texture name map used by materials and device descriptor updates.
- `TechniqueVar`: typed uniform value container. Texture bindings capture the device handle for Vulkan descriptor updates.
- `MaterialPool`: named `MaterialInstance` and mesh cache.
- `MaterialState`: render-state enums and bit flags.
