#pragma once
#include <cstdint>
#include <cmath>
#include "rng.h"

namespace bc {

constexpr int CHUNK = 16;
constexpr int WORLD_CHUNKS_X = 5;
constexpr int WORLD_CHUNKS_Z = 5;
constexpr int WORLD_H = 32;
constexpr int WORLD_W = CHUNK * WORLD_CHUNKS_X; // 80
constexpr int WORLD_D = CHUNK * WORLD_CHUNKS_Z; // 80
constexpr u32 SEED = 1337;
constexpr float REACH = 5.0f;
constexpr int SHEEP_COUNT = 10;
constexpr int SHEEP_MIN = 6;
constexpr int CAVE_SYSTEMS = 4;
constexpr float COAL_CHANCE = 0.02f;
constexpr float IRON_CHANCE = 0.016f;
constexpr int GEN_VERSION = 3;

enum BlockId : uint8_t {
    B_AIR = 0, B_GRASS, B_DIRT, B_STONE, B_BEDROCK, B_WOOD, B_GLASS, B_LEAVES,
    B_COAL, B_IRON, B_WOOL, B_PLANKS, B_BRICKS, B_TORCH, B_LANTERN,
    B_COUNT
};

// Порядок тайлов = TILE_NAMES из веб-версии
enum TileId : int {
    T_GRASS_TOP = 0, T_GRASS_SIDE, T_DIRT, T_STONE, T_BEDROCK, T_WOOD_SIDE, T_WOOD_TOP,
    T_GLASS, T_LEAVES, T_COAL_ORE, T_IRON_ORE, T_WOOL, T_PLANKS, T_STONE_BRICKS,
    T_TORCH, T_LANTERN, TILE_COUNT
};

constexpr int TILE_SIZE = 16;

struct BlockDef {
    const char* name;
    const char* nameEn;
    uint8_t top, bottom, side;
    bool transparent;
    bool breakable;
    bool nonsolid;
    bool needsSupport;
    uint8_t light;
};

constexpr BlockDef BLOCKS[B_COUNT] = {
    /* B_AIR     */ {"", "", 0, 0, 0, false, false, false, false, 0},
    /* B_GRASS   */ {"Трава", "Grass", T_GRASS_TOP, T_DIRT, T_GRASS_SIDE, false, true, false, false, 0},
    /* B_DIRT    */ {"Земля", "Dirt", T_DIRT, T_DIRT, T_DIRT, false, true, false, false, 0},
    /* B_STONE   */ {"Камень", "Stone", T_STONE, T_STONE, T_STONE, false, true, false, false, 0},
    /* B_BEDROCK */ {"Бедрок", "Bedrock", T_BEDROCK, T_BEDROCK, T_BEDROCK, false, false, false, false, 0},
    /* B_WOOD    */ {"Дерево", "Wood", T_WOOD_TOP, T_WOOD_TOP, T_WOOD_SIDE, false, true, false, false, 0},
    /* B_GLASS   */ {"Стекло", "Glass", T_GLASS, T_GLASS, T_GLASS, true, true, false, false, 0},
    /* B_LEAVES  */ {"Листва", "Leaves", T_LEAVES, T_LEAVES, T_LEAVES, false, true, false, false, 0},
    /* B_COAL    */ {"Угольная руда", "Coal ore", T_COAL_ORE, T_COAL_ORE, T_COAL_ORE, false, true, false, false, 0},
    /* B_IRON    */ {"Железная руда", "Iron ore", T_IRON_ORE, T_IRON_ORE, T_IRON_ORE, false, true, false, false, 0},
    /* B_WOOL    */ {"Шерсть", "Wool", T_WOOL, T_WOOL, T_WOOL, false, true, false, false, 0},
    /* B_PLANKS  */ {"Доски", "Planks", T_PLANKS, T_PLANKS, T_PLANKS, false, true, false, false, 0},
    /* B_BRICKS  */ {"Каменные кирпичи", "Stone bricks", T_STONE_BRICKS, T_STONE_BRICKS, T_STONE_BRICKS, false, true, false, false, 0},
    /* B_TORCH   */ {"Факел", "Torch", T_TORCH, T_TORCH, T_TORCH, true, true, true, true, 14},
    /* B_LANTERN */ {"Фонарь", "Lantern", T_LANTERN, T_LANTERN, T_LANTERN, false, true, false, false, 15},
};

struct BlockTables {
    uint8_t solid[B_COUNT];
    uint8_t lopaque[B_COUNT];
    uint8_t emit[B_COUNT];
    constexpr BlockTables() : solid{}, lopaque{}, emit{} {
        for (int id = 1; id < B_COUNT; id++) {
            solid[id] = BLOCKS[id].nonsolid ? 0 : 1;
            lopaque[id] = BLOCKS[id].transparent ? 0 : 1;
            emit[id] = BLOCKS[id].light;
        }
    }
};
constexpr BlockTables BT{};
inline bool isSolidId(int id) { return BT.solid[id] == 1; }
inline bool isOpaqueId(int id) { return BT.lopaque[id] == 1; }
inline uint8_t emitOf(int id) { return BT.emit[id]; }

// Яркость грани при уровне света 0..15
inline float lightBrightness(int L) { return 0.07f + 0.93f * std::pow((float)L / 15.0f, 1.5f); }

constexpr int HOTBAR_SIZE = 9;
constexpr int INV_SIZE = 27;
constexpr int STACK_MAX = 64;
constexpr int CRAFT_CELLS = 4;

// Полная палитра креатива и её хотбар по умолчанию
constexpr BlockId CREATIVE_BLOCKS[] = {B_GRASS, B_DIRT, B_STONE, B_WOOD, B_GLASS, B_LEAVES,
                                       B_COAL, B_IRON, B_WOOL, B_PLANKS, B_BRICKS, B_TORCH, B_LANTERN};
constexpr int CREATIVE_COUNT = 13;
constexpr BlockId CREATIVE_DEFAULT_HOT[HOTBAR_SIZE] = {B_GRASS, B_DIRT, B_STONE, B_WOOD,
                                                       B_PLANKS, B_GLASS, B_TORCH, B_LANTERN, B_WOOL};

// ---------- Процедурный текстурный атлас 16x16 на тайл ----------

inline int clamp255(float v) { return v < 0 ? 0 : v > 255 ? 255 : (int)std::lround(v); }

struct AtlasPixels {
    int w = TILE_SIZE * TILE_COUNT, h = TILE_SIZE;
    uint8_t px[TILE_SIZE * TILE_COUNT * TILE_SIZE * 4];

    void set(int x, int y, int r, int g, int b, int a = 255) {
        int i = (y * w + x) * 4;
        px[i] = (uint8_t)r; px[i + 1] = (uint8_t)g; px[i + 2] = (uint8_t)b; px[i + 3] = (uint8_t)a;
    }
    // смешивание поверх уже нарисованного (как ctx.fillStyle с альфой)
    void blend(int x, int y, int r, int g, int b, float a) {
        int i = (y * w + x) * 4;
        float da = px[i + 3] / 255.0f;
        float outA = a + da * (1 - a);
        if (outA <= 0) { set(x, y, 0, 0, 0, 0); return; }
        float outR = (r * a + px[i] * da * (1 - a)) / outA;
        float outG = (g * a + px[i + 1] * da * (1 - a)) / outA;
        float outB = (b * a + px[i + 2] * da * (1 - a)) / outA;
        set(x, y, (int)std::lround(outR), (int)std::lround(outG), (int)std::lround(outB), (int)std::lround(outA * 255));
    }
    void clearTile(int ox) {
        for (int y = 0; y < TILE_SIZE; y++)
            for (int x = 0; x < TILE_SIZE; x++) set(ox + x, y, 0, 0, 0, 0);
    }
};

inline void noisyFill(AtlasPixels& a, int ox, RNG& rand, int base0, int base1, int base2, float variation) {
    for (int y = 0; y < TILE_SIZE; y++)
        for (int x = 0; x < TILE_SIZE; x++) {
            float k = (rand.next() - 0.5f) * variation;
            a.set(ox + x, y, clamp255(base0 + k), clamp255(base1 + k), clamp255(base2 + k));
        }
}

inline void paintOre(AtlasPixels& a, int ox, RNG& rand, int c0r, int c0g, int c0b, int c1r, int c1g, int c1b, int c2r, int c2g, int c2b) {
    // stone
    noisyFill(a, ox, rand, 126, 126, 128, 30);
    for (int i = 0; i < 14; i++) {
        int x = rand.floorMul(16), y = rand.floorMul(16);
        int wpx = 1 + rand.floorMul(2);
        for (int k = 0; k < wpx; k++) a.blend(ox + x + k, y, 60, 60, 60, 0.45f);
    }
    for (int i = 0; i < 7; i++) {
        int cx = 1 + rand.floorMul(13), cy = 1 + rand.floorMul(13);
        int sel = rand.floorMul(3);
        int r = sel == 0 ? c0r : sel == 1 ? c1r : c2r;
        int g = sel == 0 ? c0g : sel == 1 ? c1g : c2g;
        int b = sel == 0 ? c0b : sel == 1 ? c1b : c2b;
        a.set(ox + cx, cy, r, g, b);
        a.set(ox + cx + 1, cy, r, g, b);
        a.set(ox + cx, cy + 1, r, g, b);
        a.set(ox + cx + 1, cy + 1, r, g, b);
        if (rand.next() < 0.6f) a.set(ox + cx + 2, cy + 1, r, g, b);
        if (rand.next() < 0.6f) a.set(ox + cx - 1, cy, r, g, b);
    }
}

// Рисует все тайлы атласа детерминированно (как makeAtlasCanvas веб-версии)
inline AtlasPixels paintAtlas() {
    AtlasPixels a{};
    for (int t = 0; t < TILE_COUNT; t++) {
        int ox = t * TILE_SIZE;
        RNG rand(1000 + t * 77);
        switch (t) {
        case T_GRASS_TOP:
            noisyFill(a, ox, rand, 92, 158, 58, 44);
            break;
        case T_DIRT:
            noisyFill(a, ox, rand, 134, 96, 67, 30);
            for (int i = 0; i < 10; i++)
                a.blend(ox + rand.floorMul(16), rand.floorMul(16), 70, 45, 30, 0.5f);
            break;
        case T_GRASS_SIDE: {
            // dirt
            noisyFill(a, ox, rand, 134, 96, 67, 30);
            for (int i = 0; i < 10; i++)
                a.blend(ox + rand.floorMul(16), rand.floorMul(16), 70, 45, 30, 0.5f);
            for (int x = 0; x < TILE_SIZE; x++) {
                int depth = 3 + (rand.next() < 0.45f ? 1 : 0) + (rand.next() < 0.2f ? 1 : 0);
                for (int y = 0; y < depth; y++) {
                    float k = (rand.next() - 0.5f) * 40;
                    a.set(ox + x, y, clamp255(92 + k), clamp255(158 + k), clamp255(58 + k));
                }
            }
            break;
        }
        case T_STONE:
            noisyFill(a, ox, rand, 126, 126, 128, 30);
            for (int i = 0; i < 14; i++) {
                int x = rand.floorMul(16), y = rand.floorMul(16);
                int wpx = 1 + rand.floorMul(2);
                for (int k = 0; k < wpx; k++) a.blend(ox + x + k, y, 60, 60, 60, 0.45f);
            }
            break;
        case T_BEDROCK:
            noisyFill(a, ox, rand, 58, 58, 60, 70);
            break;
        case T_WOOD_SIDE:
            for (int x = 0; x < TILE_SIZE; x++) {
                float stripe = (x % 4 == 0 || x % 4 == 3) ? -14 : 8;
                for (int y = 0; y < TILE_SIZE; y++) {
                    float k = stripe + (rand.next() - 0.5f) * 18;
                    a.set(ox + x, y, clamp255(104 + k), clamp255(82 + k), clamp255(50 + k));
                }
            }
            break;
        case T_WOOD_TOP:
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++) {
                    float dx = x - 7.5f, dy = y - 7.5f;
                    float d = std::fmax(std::fabs(dx), std::fabs(dy));
                    int ring = (int)std::floor(d) % 2;
                    float edge = d > 6.5f ? -35 : 0;
                    float k = (ring ? -14 : 8) + edge + (rand.next() - 0.5f) * 10;
                    a.set(ox + x, y, clamp255(160 + k), clamp255(130 + k), clamp255(80 + k));
                }
            break;
        case T_GLASS:
            a.clearTile(ox);
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++) a.blend(ox + x, y, 190, 225, 255, 0.18f);
            for (int x = 0; x < TILE_SIZE; x++) {
                a.blend(ox + x, 0, 210, 235, 255, 0.9f);
                a.blend(ox + x, TILE_SIZE - 1, 210, 235, 255, 0.9f);
            }
            for (int y = 0; y < TILE_SIZE; y++) {
                a.blend(ox, y, 210, 235, 255, 0.9f);
                a.blend(ox + TILE_SIZE - 1, y, 210, 235, 255, 0.9f);
            }
            for (int i = 0; i < 4; i++) a.blend(ox + 3 + i, 3 + i, 255, 255, 255, 0.7f);
            for (int i = 0; i < 2; i++) a.blend(ox + 3 + i, 8 + i, 255, 255, 255, 0.7f);
            break;
        case T_LEAVES:
            noisyFill(a, ox, rand, 46, 118, 38, 70);
            for (int i = 0; i < 18; i++) {
                int x = rand.floorMul(16), y = rand.floorMul(16);
                a.blend(ox + x, y, 20, 60, 20, 0.6f);
                if (x + 1 < TILE_SIZE) a.blend(ox + x + 1, y, 20, 60, 20, 0.6f);
            }
            break;
        case T_WOOL:
            noisyFill(a, ox, rand, 236, 236, 231, 16);
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++)
                    if ((x + y * 2) % 5 == 0) a.blend(ox + x, y, 160, 160, 150, 0.28f);
            break;
        case T_COAL_ORE:
            paintOre(a, ox, rand, 28, 28, 30, 46, 46, 50, 20, 20, 22);
            break;
        case T_IRON_ORE:
            paintOre(a, ox, rand, 214, 172, 142, 196, 150, 120, 232, 196, 168);
            break;
        case T_PLANKS:
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++) {
                    int row = y >> 2;
                    float k = (row % 2 ? -8 : 8) + (rand.next() - 0.5f) * 16;
                    if (y % 4 == 3) k -= 34;
                    if ((x + (row % 2 ? 8 : 0)) % 16 == 0 && y % 4 != 3) k -= 26;
                    a.set(ox + x, y, clamp255(178 + k), clamp255(140 + k), clamp255(84 + k));
                }
            break;
        case T_STONE_BRICKS:
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++) {
                    int row = y >> 2;
                    bool mortar = (y % 4 == 3) || ((x + (row % 2 ? 4 : 0)) % 8 == 0);
                    float k = (rand.next() - 0.5f) * 18;
                    if (mortar) a.set(ox + x, y, clamp255(88 + k / 2), clamp255(88 + k / 2), clamp255(92 + k / 2));
                    else a.set(ox + x, y, clamp255(136 + k), clamp255(136 + k), clamp255(140 + k));
                }
            break;
        case T_TORCH:
            a.clearTile(ox);
            for (int y = 8; y < TILE_SIZE; y++)
                for (int x = 7; x <= 8; x++) {
                    float k = (rand.next() - 0.5f) * 24 + (x == 7 ? 8 : -8);
                    a.set(ox + x, y, clamp255(130 + k), clamp255(92 + k), clamp255(50 + k));
                }
            a.set(ox + 6, 4, 255, 150, 30); a.set(ox + 7, 4, 255, 150, 30);
            a.set(ox + 8, 4, 255, 150, 30); a.set(ox + 9, 4, 255, 150, 30);
            a.set(ox + 7, 3, 255, 150, 30); a.set(ox + 8, 3, 255, 150, 30);
            a.set(ox + 7, 5, 255, 214, 70); a.set(ox + 8, 5, 255, 214, 70);
            a.set(ox + 7, 6, 255, 214, 70); a.set(ox + 8, 6, 255, 214, 70);
            a.set(ox + 7, 7, 255, 214, 70); a.set(ox + 8, 7, 255, 214, 70);
            a.set(ox + 7, 6, 255, 244, 170); a.set(ox + 8, 6, 255, 244, 170);
            break;
        case T_LANTERN:
            for (int y = 0; y < TILE_SIZE; y++)
                for (int x = 0; x < TILE_SIZE; x++) {
                    bool edge = x == 0 || y == 0 || x == 15 || y == 15;
                    bool mid = x == 7 || x == 8 || y == 7 || y == 8;
                    bool core = x >= 4 && x <= 11 && y >= 4 && y <= 11;
                    float k = (rand.next() - 0.5f) * 14;
                    int c[3];
                    if (edge) { c[0] = 118; c[1] = 82; c[2] = 34; }
                    else if (mid) { c[0] = 200; c[1] = 144; c[2] = 46; }
                    else if (core) { c[0] = 255; c[1] = 246; c[2] = 190; }
                    else { c[0] = 255; c[1] = 222; c[2] = 120; }
                    a.set(ox + x, y, clamp255(c[0] + k), clamp255(c[1] + k), clamp255(c[2] + k));
                }
            break;
        }
    }
    return a;
}

} // namespace bc
