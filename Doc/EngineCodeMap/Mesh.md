# CubeEngine/EngineSrc/Mesh

## Role

Geometry storage, GPU buffer submission, ray intersection, AABB calculation, and instancing payloads.

## Important Objects

- `Mesh`: vertices/indices/instances, AABB, VBO/IBO/render buffers, merge/subdivide/normal/tangent helpers, ray intersection, and GPU submit/resubmit.
- `Mesh::bufferRevision()` tracks buffer creation and index uploads for persistent render sections. `InstancedMesh::submitInstanced()` copies the batch directly into the reusable device buffer.
- `VertexData`: position, normal, UV, color, barycentric, material blend, tangent, overlay color.
- `InstanceData`: per-instance transform/color data.
