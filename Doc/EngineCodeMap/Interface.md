# CubeEngine/EngineSrc/Interface

## Role

Renderable scene-object interfaces shared by 2D, 3D, scene culling, and renderer submission.

## Important Objects

- `Drawable` provides material, camera, color, render priority and the `syncRenderProxy()` hook.
- `Drawable2D`: content size, anchor point, screen/local AABB, alpha, GUI proxy capture and 2D transform behavior.
- `Drawable3D` provides bounds, hit tests, octree membership, draw flags, outline settings, mesh access and the render-view mask updated by `setCastShadow()`.
- `Drawable3D::captureProxyState()` snapshots common per-frame state. `Drawable3D::syncRenderProxy()` uses `syncMeshProxy()` to track single-mesh bindings for primitives.
- `Drawable3DGroup`: helper for ray/AABB/sphere checks over multiple drawables.
- `DepthPolicy`: per-command depth enable/test mode.
