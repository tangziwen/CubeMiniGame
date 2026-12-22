# CubeEngine/EngineSrc/Shader

## Role

HLSL program loading, compiler defines, mutation variants, and backend shader collection creation. Material paths refer directly to `HLSL/*.hlsl` through the configured asset search paths. Compute stages are loaded by `RenderGraph::createComputeShader` with `CSMain`.

## Important Objects

- `ShaderSource` holds `path` and `entry`. The `techniques.default.shaders.vs` and `.fs` objects in a `.matdef` each supply both fields. They can share a path. The current files use `VSMain` and `PSMain`.
- `ShaderProgram`: stage sources, mutation flag, uniform/attribute caches, macro selection, reload, and backend `DeviceShaderCollection`. Cached Vulkan pipelines and materials share the shader collection they were built with.
- `ShaderMgr`: caches programs by the path and entry of each stage plus the mutation flag. It owns global shader macros.
- `shaderInfo`: cache key for shader variants.
