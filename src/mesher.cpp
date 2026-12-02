#include "mesher.h"

namespace bc {

namespace {

// Углы подобраны так, чтобы обход был против часовой стрелки снаружи.
// uv — порядок как в веб-версии (three.js); при добавлении в буфер v инвертируется под raylib.
struct Face {
    int n[3];
    int kind; // 0 = side, 1 = top, 2 = bottom
    float shade;
    float v[4][3];
};

constexpr Face FACES[6] = {
    {{ 1, 0, 0}, 0, 0.80f, {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}}},
    {{-1, 0, 0}, 0, 0.80f, {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}},
    {{ 0, 1, 0}, 1, 1.00f, {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}},
    {{ 0, -1, 0}, 2, 0.50f, {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}},
    {{ 0, 0, 1}, 0, 0.65f, {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}},
    {{ 0, 0, -1}, 0, 0.65f, {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}},
};

// Один буфер не может превышать лимит индексов unsigned short
constexpr size_t MAX_VERTS_PER_MESH = 60000;

struct Builder {
    std::vector<MeshBuf>* list;
    MeshBuf* cur;

    explicit Builder(std::vector<MeshBuf>& l) : list(&l), cur(nullptr) {}
    MeshBuf& buf() {
        if (!cur) { list->emplace_back(); cur = &list->back(); }
        return *cur;
    }
    void checkSplit() {
        if (cur && cur->vertexCount() + 4 > MAX_VERTS_PER_MESH) cur = nullptr;
    }
    void addQuad(const float p[4][3], const float uvs[4][2], const float shades[4]) {
        checkSplit();
        MeshBuf& b = buf();
        uint16_t base = (uint16_t)b.vertexCount();
        for (int i = 0; i < 4; i++) {
            b.pos.push_back(p[i][0]);
            b.pos.push_back(p[i][1]);
            b.pos.push_back(p[i][2]);
            b.uv.push_back(uvs[i][0]);
            b.uv.push_back(uvs[i][1]);
            b.col.push_back(shades[i]);
            b.col.push_back(shades[i]);
            b.col.push_back(shades[i]);
        }
        b.idx.push_back(base);
        b.idx.push_back((uint16_t)(base + 1));
        b.idx.push_back((uint16_t)(base + 2));
        b.idx.push_back(base);
        b.idx.push_back((uint16_t)(base + 2));
        b.idx.push_back((uint16_t)(base + 3));
    }
};

// Факел: тонкий столбик 2x10 пикселей в центре клетки (без нижней грани), светится сам
void emitTorch(Builder& opaque, int x, int y, int z, int tile) {
    const int N = TILE_COUNT;
    const float e = 0.002f;
    float t0 = (float)tile / N, tw = 1.0f / N;
    float ua = t0 + (7.0f / 16) * tw + e * tw, ub = t0 + (9.0f / 16) * tw - e * tw;
    float x0 = x + 7.0f / 16, x1 = x + 9.0f / 16, z0 = z + 7.0f / 16, z1 = z + 9.0f / 16, y1 = y + 10.0f / 16;
    float facesV[5][4][3] = {
        {{x1, (float)y, z1}, {x1, (float)y, z0}, {x1, y1, z0}, {x1, y1, z1}},
        {{x0, (float)y, z0}, {x0, (float)y, z1}, {x0, y1, z1}, {x0, y1, z0}},
        {{x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}},
        {{x0, (float)y, z1}, {x1, (float)y, z1}, {x1, y1, z1}, {x0, y1, z1}},
        {{x1, (float)y, z0}, {x0, (float)y, z0}, {x0, y1, z0}, {x1, y1, z0}},
    };
    const float shades[4] = {1, 1, 1, 1};
    for (int fi = 0; fi < 5; fi++) {
        float uvs[4][2];
        if (fi == 2) {
            float vTop = 1.0f - 8.0f / 16, vBot = 1.0f - (10.0f / 16 - e); // raylib: v инвертирован
            uvs[0][0] = ua; uvs[0][1] = vTop;
            uvs[1][0] = ub; uvs[1][1] = vTop;
            uvs[2][0] = ub; uvs[2][1] = vBot;
            uvs[3][0] = ua; uvs[3][1] = vBot;
        } else {
            float vTop = 1.0f - e, vBot = 1.0f - (10.0f / 16 - e);
            uvs[0][0] = ua; uvs[0][1] = vTop;
            uvs[1][0] = ub; uvs[1][1] = vTop;
            uvs[2][0] = ub; uvs[2][1] = vBot;
            uvs[3][0] = ua; uvs[3][1] = vBot;
        }
        opaque.addQuad(facesV[fi], uvs, shades);
    }
}

} // namespace

ChunkGeom buildChunkGeom(const World& world, int cx, int cz) {
    ChunkGeom geom;
    Builder opaqueB(geom.opaque), transB(geom.trans);
    int x0 = cx * CHUNK, z0 = cz * CHUNK;
    const int N = TILE_COUNT;
    const float eps = 0.0005f;
    for (int y = 0; y < WORLD_H; y++)
        for (int lz = 0; lz < CHUNK; lz++)
            for (int lx = 0; lx < CHUNK; lx++) {
                int wx = x0 + lx, wz = z0 + lz;
                uint8_t id = world.get(wx, y, wz);
                if (id == B_AIR) continue;
                const BlockDef& def = BLOCKS[id];
                if (def.side == T_TORCH && id == B_TORCH) {
                    emitTorch(opaqueB, wx, y, wz, T_TORCH);
                    continue;
                }
                Builder& b = def.transparent ? transB : opaqueB;
                for (int fi = 0; fi < 6; fi++) {
                    const Face& f = FACES[fi];
                    int nx = wx + f.n[0], ny = y + f.n[1], nz = wz + f.n[2];
                    if (ny < 0) continue;
                    if (nx < 0 || nx >= WORLD_W || nz < 0 || nz >= WORLD_D) continue; // внешняя стена мира
                    uint8_t nb = world.get(nx, ny, nz);
                    if (nb != B_AIR && (nb == id || !BLOCKS[nb].transparent)) continue; // грань закрыта соседом
                    int tile = f.kind == 1 ? def.top : f.kind == 2 ? def.bottom : def.side;
                    // яркость грани: свет клетки перед ней (источники светятся сами) x направленное затенение
                    float sh = f.shade * (def.light ? 1.0f : lightBrightness(world.lightAt(nx, ny, nz)));
                    float u0 = (float)tile / N + eps, u1 = (float)(tile + 1) / N - eps;
                    float p[4][3];
                    float uvs[4][2];
                    float shades[4] = {sh, sh, sh, sh};
                    for (int i = 0; i < 4; i++) {
                        p[i][0] = (float)(wx + f.v[i][0]);
                        p[i][1] = (float)(y + f.v[i][1]);
                        p[i][2] = (float)(wz + f.v[i][2]);
                    }
                    // web (three): v=0 у низа грани; в raylib текстура не перевёрнута → v' = 1 - v
                    uvs[0][0] = u0; uvs[0][1] = 1.0f;
                    uvs[1][0] = u1; uvs[1][1] = 1.0f;
                    uvs[2][0] = u1; uvs[2][1] = 0.0f;
                    uvs[3][0] = u0; uvs[3][1] = 0.0f;
                    b.addQuad(p, uvs, shades);
                }
            }
    return geom;
}

} // namespace bc
