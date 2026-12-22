# CubeEngine/EngineSrc/Scene

## Role

Scene lifetime, root traversal, gameplay queries, picking and proxy synchronization.

## Important Objects

- `Scene`: owns root node, default 3D/GUI cameras, ambient/directional light, skybox, octree scene and debug/console panels.
- `SceneMgr`: current-scene singleton and `doVisit()` entry.
- `Scene::visit()` updates the node hierarchy and the gameplay octree. `Scene::syncProxies()` captures visible, valid subtrees after pointer events and before handing off the frame.
- `OctreeScene` serves gameplay range and ray queries. It removes objects through their stored node index. Per-view rendering queries live in `RenderScene`.
- `ScenePickingSystem`: lightweight registered pick targets with category mask, priority, payload, and shape.
- `BoxPickShape`: local AABB plus world transform pick shape.
