#pragma once

#include <cstdint>

namespace tzw
{
class DeviceBuffer;
class Mesh;

// The CPU index vector may already be changing when the render thread draws.
struct MeshRenderProxy
{
    void sync(Mesh* mesh);

    DeviceBuffer* vertexBuffer = nullptr;
    DeviceBuffer* indexBuffer = nullptr;
    uint32_t indexCount = 0;
};
}
