# CubeEngine/EngineSrc/Scene

## Role

Scene lifetime, root traversal, spatial culling, picking, and render-command collection.

## Important Objects

- `Scene`: owns root node, default 3D/GUI cameras, ambient/directional light, skybox, octree scene, debug/console panels, and direct draw list.
- `SceneMgr`: current-scene singleton and `doVisit()` entry.
- `SceneCuller::syncProxies()` visits the direct draw list and occupied octree nodes once to capture active model and terrain state independent of any camera.
- `SceneCuller::collect(RenderView*)` still submits legacy scene and shadow draws per view, including callbacks, foliage and instancing.
- `OctreeScene::occupiedNodes()` exposes populated nodes in traversal order for synchronization. Render-view queries skip proxy draws while gameplay range and picking queries still include them.
- `ScenePickingSystem`: lightweight registered pick targets with category mask, priority, payload, and shape.
- `BoxPickShape`: local AABB plus world transform pick shape.
