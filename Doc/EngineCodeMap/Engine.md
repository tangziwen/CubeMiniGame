# CubeEngine/EngineSrc/Engine

## Role

Runtime root, app lifecycle, frame order, worker jobs, and debug drawing.

## Important Objects

- `Engine`: singleton-style runtime facade. Owns window size/config, render backend pointer, app delegate, frame timing, draw counters, and full update/render ordering. `setGameViewport()` attaches an optional host. `winSize()` and the width/height accessors give gameplay the current view extent. `framebufferSize()` gives presentation code the native framebuffer extent.
- `Engine::setCursorImage()` forwards an RGBA cursor to the window backend. Calling it without arguments restores the standard pointer.
- `Engine::getRootDir()`: returns the root selected by `--root-dir` or discovered by walking up from the executable. The process working directory stays unchanged. `getSavedDataDir()` locates player data under `SavedData/`.
- `EngineConfig`: reads and validates `EngineConfig.json` under that root before asset lookup starts. `Rendering.RenderThreadEnable` defaults to true. `serializeOptions()` updates window and rendering options while preserving other settings.
- `AppEntry`: application callback boundary used by `Engine::run()` / `Engine::onStart()` / `Engine::update()`.
- `WorkerThreadSystem`: queued background jobs plus main-thread callbacks; `Engine::update()` pumps `mainThreadUpdate()`.
- `DebugSystem` owns immediate and retained `DebugPrimitive` lines. `syncProxies()` captures both for the frame. `SceneView` builds the wireframe overlay queue on the render thread.
- `EngineDef`: global engine version, render-device enum, reflection helpers, and common definitions.
