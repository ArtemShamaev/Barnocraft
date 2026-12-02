#pragma once
#include <vector>
#include <cstdint>
#include "world.h"

namespace bc {

struct MeshBuf {
    std::vector<float> pos; // xyz
    std::vector<float> uv;  // uv (v: 0 = верх тайла, как в raylib)
    std::vector<float> col; // rgb
    std::vector<uint16_t> idx;

    size_t vertexCount() const { return pos.size() / 3; }
};

struct ChunkGeom {
    std::vector<MeshBuf> opaque;
    std::vector<MeshBuf> trans;
};

// Построение геометрии чанка (только видимые грани). Чистая логика, без raylib.
ChunkGeom buildChunkGeom(const World& world, int cx, int cz);

} // namespace bc
