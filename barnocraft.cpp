// Barnocraft — воксельная песочница (порт веб-версии three.js) на C++17 + raylib.
// Весь код в одном файле. Сборка: g++ -O2 -std=c++17 barnocraft.cpp -o barnocraft $(pkg-config --cflags --libs raylib)
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#ifndef MAX_MATERIAL_MAPS
#define MAX_MATERIAL_MAPS 12
#endif

#include <array>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <ctime>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <vector>

// ==================== src/rng.h ====================
#include <cstdint>
#include <cmath>

namespace bc {

using u32 = uint32_t;

inline u32 imul32(u32 a, u32 b) { return (u32)((uint64_t)a * b); }

struct RNG {
    u32 s;
    explicit RNG(u32 seed) : s(seed) {}
    float next() {
        s += 0x6D2B79F5u;
        u32 t = s;
        t = imul32(t ^ (t >> 15), t | 1u);
        t ^= t + imul32(t ^ (t >> 7), t | 61u);
        return (float)(t ^ (t >> 14)) / 4294967296.0f;
    }
    // (rand() * n) | 0
    int floorMul(int n) { return (int)(next() * (float)n); }
    int range(int lo, int hi) { return lo + floorMul(hi - lo + 1); }
};

inline float hash2(int x, int z, int s) {
    u32 h = imul32((u32)x, 374761393u) ^ imul32((u32)z, 668265263u) ^ imul32((u32)(s + 1), 1442695041u);
    h = imul32(h ^ (h >> 13), 1274126177u);
    h ^= h >> 16;
    return (float)h / 4294967296.0f;
}

// Детерминированный сид чанка от его координат (мир бесконечный, чанки независимы)
inline u32 chunkSeed(int cx, int cz, u32 salt) {
    u32 h = imul32((u32)cx, 374761393u) ^ imul32((u32)cz, 668265263u) ^ imul32(salt + 1, 1442695041u);
    h = imul32(h ^ (h >> 13), 1274126177u);
    return h ^ (h >> 16);
}

inline float valueNoise(float x, float z, int s) {
    int xi = (int)std::floor(x), zi = (int)std::floor(z);
    float fx = x - (float)xi, fz = z - (float)zi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    float a = hash2(xi, zi, s), b = hash2(xi + 1, zi, s);
    float c = hash2(xi, zi + 1, s), d = hash2(xi + 1, zi + 1, s);
    return (a + (b - a) * fx) * (1.0f - fz) + (c + (d - c) * fx) * fz;
}

} // namespace bc

// ==================== src/blocks.h ====================
#include <cstdint>
#include <cmath>

namespace bc {

constexpr int CHUNK = 16;
constexpr int WORLD_H = 32;
// Мир бесконечный: чанки 16x32x16 генерируются вокруг игрока.
constexpr int RENDER_RADIUS = 3; // радиус мешей вокруг игрока (7x7 чанков)
constexpr int GEN_RADIUS = 4;    // радиус сгенерированных данных (9x9 чанков)
// Сид текущего мира (задаётся при создании/загрузке мира в main)
inline u32 g_seed = 1337;
constexpr float REACH = 5.0f;
constexpr int SHEEP_COUNT = 10;
constexpr int SHEEP_MIN = 6;
constexpr int CAVE_SYSTEMS = 4;
constexpr float COAL_CHANCE = 0.02f;
constexpr float IRON_CHANCE = 0.016f;
constexpr int GEN_VERSION = 4;

enum BlockId : uint8_t {
    B_AIR = 0, B_GRASS, B_DIRT, B_STONE, B_BEDROCK, B_WOOD, B_GLASS, B_LEAVES,
    B_COAL, B_IRON, B_WOOL, B_PLANKS, B_BRICKS, B_TORCH, B_LANTERN,
    B_BOOKSHELF, B_IRON_BLOCK,
    B_COUNT
};

// Порядок тайлов = TILE_NAMES из веб-версии
enum TileId : int {
    T_GRASS_TOP = 0, T_GRASS_SIDE, T_DIRT, T_STONE, T_BEDROCK, T_WOOD_SIDE, T_WOOD_TOP,
    T_GLASS, T_LEAVES, T_COAL_ORE, T_IRON_ORE, T_WOOL, T_PLANKS, T_STONE_BRICKS,
    T_TORCH, T_LANTERN, T_BOOKSHELF, T_IRON_BLOCK, TILE_COUNT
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
    /* B_BOOKSHELF */ {"Книжный шкаф", "Bookshelf", T_PLANKS, T_PLANKS, T_BOOKSHELF, false, true, false, false, 0},
    /* B_IRON_BLOCK */ {"Железный блок", "Iron block", T_IRON_BLOCK, T_IRON_BLOCK, T_IRON_BLOCK, false, true, false, false, 0},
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
                                       B_COAL, B_IRON, B_WOOL, B_PLANKS, B_BRICKS, B_TORCH, B_LANTERN,
                                       B_BOOKSHELF, B_IRON_BLOCK};
constexpr int CREATIVE_COUNT = 15;
constexpr BlockId CREATIVE_DEFAULT_HOT[HOTBAR_SIZE] = {B_GRASS, B_DIRT, B_STONE, B_WOOD,
                                                       B_PLANKS, B_GLASS, B_TORCH, B_LANTERN, B_WOOL};

// ---------- Процедурный текстурный атлас 16x16 на тайл ----------

inline int clamp255(float v) { return v < 0 ? 0 : v > 255 ? 255 : (int)std::lround(v); }

} // namespace bc

// ==================== src/world.h ====================
#include <vector>
#include <set>
#include <cstdint>
#include <cmath>
#include <unordered_map>

namespace bc {

constexpr int CHUNK_CELLS = CHUNK * CHUNK * WORLD_H;

struct Chunk {
    int cx = 0, cz = 0;
    uint8_t data[CHUNK_CELLS];   // id блоков
    uint8_t sky[CHUNK_CELLS];    // свет неба 0..15
    uint8_t blk[CHUNK_CELLS];    // свет от факелов и фонарей 0..15
};

inline uint64_t chunkKey(int cx, int cz) {
    return ((uint64_t)(uint32_t)cx << 32) | (uint32_t)cz;
}
inline int keyCx(uint64_t k) { return (int)(uint32_t)(k >> 32); }
inline int keyCz(uint64_t k) { return (int)(uint32_t)k; }

class World {
public:
    World(); // генерирует стартовую область вокруг начала координат

    static inline int cidx(int lx, int y, int lz) { return lx + (lz << 4) + (y << 8); }
    // Мир бесконечный по X/Z: в границах всегда только высота
    inline bool inBounds(int, int y, int) const { return y >= 0 && y < WORLD_H; }

    Chunk* chunkAt(int cx, int cz) {
        auto it = chunks.find(chunkKey(cx, cz));
        return it == chunks.end() ? nullptr : &it->second;
    }
    const Chunk* chunkAt(int cx, int cz) const {
        auto it = chunks.find(chunkKey(cx, cz));
        return it == chunks.end() ? nullptr : &it->second;
    }
    bool hasChunk(int cx, int cz) const { return chunkAt(cx, cz) != nullptr; }
    size_t chunkCount() const { return chunks.size(); }

    // Несгенерированный чанк читается как воздух (для лучей/меша),
    // но коллизии в нём — сплошная стена, чтобы никто не провалился в пустоту
    inline uint8_t get(int x, int y, int z) const {
        if (y < 0 || y >= WORLD_H) return 0;
        const Chunk* c = chunkAt(x >> 4, z >> 4);
        return c ? c->data[cidx(x & 15, y, z & 15)] : 0;
    }
    inline void set(int x, int y, int z, uint8_t id) {
        if (y < 0 || y >= WORLD_H) return;
        Chunk* c = chunkAt(x >> 4, z >> 4);
        if (c) c->data[cidx(x & 15, y, z & 15)] = id;
    }
    inline bool isSolid(int x, int y, int z) const {
        if (y >= WORLD_H) return false;
        if (y < 0) return true;
        const Chunk* c = chunkAt(x >> 4, z >> 4);
        if (!c) return true;
        return isSolidId(c->data[cidx(x & 15, y, z & 15)]);
    }
    // AABB-тест на пересечение с твёрдыми блоками (общий для игрока и мобов)
    bool boxCollides(float px, float py, float pz, float hw, float h) const;

    static int heightAtI(int x, int z);

    // ---------- стриминг чанков ----------
    // Сгенерировать чанк (данные + свет), если его ещё нет
    void ensureChunk(int cx, int cz);
    // Синхронно сгенерировать все чанки в квадрате GEN_RADIUS вокруг (pcx,pcz)
    void prepareArea(int pcx, int pcz);
    // Сгенерировать до maxN ближайших недостающих чанков; в dirty — какие пересветить/перестроить
    void generateAround(int pcx, int pcz, int maxN, std::set<uint64_t>* dirty);
    // Перезажечь окно 3x3 чанков вокруг (cx,cz) — свет бьёт не дальше 15 блоков
    void relightAround(int cx, int cz);
    // После изменения блока в колонке (x,z): окно ±16 по X/Z на всю высоту.
    // Возвращает множество ключей чанков, у которых могла измениться яркость граней.
    std::set<uint64_t> updateLight(int x, int z);

    int lightAt(int x, int y, int z) const;
    float brightness(float x, float y, float z) const;
    int surfaceY(int x, int z) const;

    template <class F>
    void forEachChunk(F f) const {
        for (const auto& kv : chunks) f(kv.second.cx, kv.second.cz, kv.second);
    }

    // Эталонная генерация чанка без правок игрока (для сохранений)
    static void baselineChunk(int cx, int cz, std::vector<uint8_t>& out);

private:
    std::unordered_map<uint64_t, Chunk> chunks;

    static void generateChunkData(int cx, int cz, Chunk& c);
    static void generateCaves(int bx, int bz, Chunk& c, RNG& rand);
    static void carve(float cx, float cy, float cz, float radius, bool entrance, int bx, int bz, Chunk& c);
    static bool caveWall(int x, int y, int z, int bx, int bz, const Chunk& c);
    static void generateCaveOres(int bx, int bz, Chunk& c, RNG& rand);
    static void generateOres(int bx, int bz, Chunk& c, RNG& rand);
    // Перезажечь прямоугольник колонок [x0..x1]x[z0..z1] (чанки в окне могут отсутствовать)
    void relightWindow(int x0, int x1, int z0, int z1);
};

} // namespace bc

// ==================== src/mesher.h ====================
#include <vector>
#include <cstdint>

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

// ==================== src/entities.h ====================
#include <vector>
#include <cmath>

namespace bc {

// ---------- игрок ----------
constexpr float PLAYER_HALF_W = 0.3f;
constexpr float PLAYER_H = 1.8f;
constexpr float EYE_H = 1.62f;

struct PlayerInput {
    bool fwd = false, back = false, left = false, right = false;
    bool sprint = false, jump = false;
};

struct Vec3f {
    float x = 0, y = 0, z = 0;
};

class Player {
public:
    const World* world = nullptr;
    Vec3f pos; // ноги
    Vec3f vel;
    float yaw = 0, pitch = 0;
    bool onGround = false;

    void bind(const World* w) { world = w; }
    void spawn();
    bool collides(float px, float py, float pz) const { return world->boxCollides(px, py, pz, PLAYER_HALF_W, PLAYER_H); }
    bool overlapsBlock(int bx, int by, int bz) const;
    void update(float dt, const PlayerInput& in);
    Vec3f eye() const { return {pos.x, pos.y + EYE_H, pos.z}; }
    Vec3f lookDir() const;
};

// Amanatides–Woo: луч через воксели. Возвращает true и заполняет hit, если попали.
struct RayHit {
    int x, y, z;
    int normal[3];
    float dist;
};
bool raycastVoxels(const World& world, const Vec3f& o, const Vec3f& d, float maxDist, RayHit& hit);

// Пересечение луча с AABB; возвращает расстояние входа или -1
float rayAABB(const Vec3f& o, const Vec3f& d, const float minV[3], const float maxV[3], float maxDist);

// ---------- овца ----------
constexpr float SHEEP_HALF_W = 0.4f;
constexpr float SHEEP_H = 1.2f;

inline float angleDiff(float a, float b) {
    float d = std::fmod(b - a, (float)M_PI * 2.0f);
    if (d > (float)M_PI) d -= (float)M_PI * 2.0f;
    if (d < -(float)M_PI) d += (float)M_PI * 2.0f;
    return d;
}

class Sheep {
public:
    const World* world = nullptr;
    RNG rand{12345};
    Vec3f pos;
    float vy = 0;
    float yaw = 0, targetYaw = 0;
    enum State { IDLE, WALK, PANIC } state = IDLE;
    float timer = 1;
    int hp = 8;
    bool onGround = false;
    float kbx = 0, kbz = 0; // отбрасывание
    float blocked = 0;
    float hurt = 0;
    float walkPhase = 0;
    float speed = 0;
    float visBr = -1; // сглаженная яркость для отрисовки

    Sheep(const World* w, float px, float py, float pz, RNG rng = RNG(1));
    bool collides(float x, float y, float z) const { return world->boxCollides(x, y, z, SHEEP_HALF_W, SHEEP_H); }
    // Удар: возвращает true, если овца осталась жива
    bool hit(float fromX, float fromZ);
    void update(float dt);
};

std::vector<Vec3f> findSheepSpawns(const World& world, int count, RNG& rng);
// Новое место для овцы в кольце вокруг игрока (для возрождения)
bool findSheepSpawnNear(const World& world, float px, float pz, RNG& rng, float minR, float maxR, Vec3f& out);

// ---------- выпавшие предметы ----------
constexpr float DROP_HALF = 0.14f;
constexpr float DROP_H = 0.28f;

class DroppedItem {
public:
    const World* world = nullptr;
    int id = 0, count = 1;
    Vec3f pos, vel;
    float age = 0;
    bool onGround = false;
    float phase = 0;

    DroppedItem(const World* w, int bid, int cnt, float x, float y, float z, float vx, float vy, float vz);
    void update(float dt);
};

} // namespace bc

// ==================== src/inventory.h ====================
#include <array>
#include <vector>
#include <algorithm>

namespace bc {

struct Stack {
    int id = -1; // -1 = пусто
    int count = 0;
    explicit operator bool() const { return id >= 0 && count > 0; }
};

// 27 ячеек (0–8 = хотбар), стопки до 64
class Inventory {
public:
    int size = INV_SIZE;
    std::vector<Stack> slots;

    explicit Inventory(int n = INV_SIZE) : size(n), slots(n) {}

    // Кладёт предметы в существующие стопки, затем в пустые ячейки; возвращает остаток
    int add(int id, int count) {
        for (int i = 0; i < size && count > 0; i++) {
            Stack& st = slots[i];
            if (st && st.id == id && st.count < STACK_MAX) {
                int m = std::min(STACK_MAX - st.count, count);
                st.count += m;
                count -= m;
            }
        }
        for (int i = 0; i < size && count > 0; i++) {
            if (!slots[i]) {
                int m = std::min(STACK_MAX, count);
                slots[i] = {id, m};
                count -= m;
            }
        }
        return count;
    }

    int count(int id) const {
        int n = 0;
        for (const Stack& st : slots)
            if (st && st.id == id) n += st.count;
        return n;
    }

    Inventory clone() const {
        Inventory c(size);
        c.slots = slots;
        return c;
    }

    // Клик по ячейке: cursor — стопка «в руке». Возвращает новое значение cursor.
    Stack clickSlot(int i, Stack cursor, bool right) {
        Stack& st = slots[i];
        if (!right) {
            if (!cursor) {
                Stack out = st;
                slots[i] = Stack{};
                return out;
            }
            if (!st) {
                slots[i] = cursor;
                return Stack{};
            }
            if (st.id == cursor.id) {
                int m = std::min(STACK_MAX - st.count, cursor.count);
                st.count += m;
                cursor.count -= m;
                return cursor.count > 0 ? cursor : Stack{};
            }
            slots[i] = cursor;
            return st;
        }
        if (!cursor) {
            if (!st) return Stack{};
            int take = (st.count + 1) / 2;
            st.count -= take;
            if (st.count <= 0) slots[i] = Stack{};
            return {st.id, take};
        }
        if (!st) {
            slots[i] = {cursor.id, 1};
            cursor.count--;
            return cursor.count > 0 ? cursor : Stack{};
        }
        if (st.id == cursor.id && st.count < STACK_MAX) {
            st.count++;
            cursor.count--;
            return cursor.count > 0 ? cursor : Stack{};
        }
        slots[i] = cursor;
        return st;
    }
};

// ---------- крафт: рецепты (без учёта расположения), сетка 2x2 ----------

struct Recipe {
    std::array<int, 4> ing;
    int ning;
    int out, n;
};

inline const Recipe RECIPES[] = {
    {{B_WOOD, 0, 0, 0}, 1, B_PLANKS, 4},                                   // брёвна -> доски
    {{B_COAL, B_PLANKS, 0, 0}, 2, B_TORCH, 4},                             // факелы
    {{B_STONE, B_STONE, B_STONE, B_STONE}, 4, B_BRICKS, 4},                // каменные кирпичи
    {{B_TORCH, B_GLASS, B_IRON, 0}, 3, B_LANTERN, 1},                      // фонарь
    {{B_STONE, B_COAL, 0, 0}, 2, B_GLASS, 2},                              // обжиг стекла
    {{B_PLANKS, B_PLANKS, B_PLANKS, B_PLANKS}, 4, B_BOOKSHELF, 1},         // книжный шкаф
    {{B_IRON, B_IRON, B_IRON, 0}, 3, B_IRON_BLOCK, 1},                     // переплавка железа
};
inline const int RECIPE_COUNT = 7;

// Рецепт, которому в точности соответствует содержимое ячеек (лишнего быть не должно)
inline const Recipe* matchRecipe(const std::vector<Stack>& cells) {
    std::vector<int> ids;
    for (const Stack& st : cells)
        if (st) ids.push_back(st.id);
    std::sort(ids.begin(), ids.end());
    for (int k = 0; k < RECIPE_COUNT; k++) {
        std::vector<int> need(RECIPES[k].ing.begin(), RECIPES[k].ing.begin() + RECIPES[k].ning);
        std::sort(need.begin(), need.end());
        if (need == ids) return &RECIPES[k];
    }
    return nullptr;
}

// Один крафт: по предмету из каждой занятой ячейки; возвращает результат или false
inline bool craftOnce(std::vector<Stack>& gridSlots, Stack& out) {
    const Recipe* r = matchRecipe(gridSlots);
    if (!r) return false;
    for (Stack& st : gridSlots) {
        if (st) {
            st.count--;
            if (st.count <= 0) st = Stack{};
        }
    }
    out = {r->out, r->n};
    return true;
}

// Клик по результату: кладёт его в «руку» (или добавляет к такой же стопке). false — нельзя
inline bool takeCraftResult(std::vector<Stack>& gridSlots, Stack& cursor) {
    const Recipe* r = matchRecipe(gridSlots);
    if (!r) return false;
    if (cursor && (cursor.id != r->out || cursor.count + r->n > STACK_MAX)) return false;
    Stack out;
    if (!craftOnce(gridSlots, out)) return false;
    if (cursor) cursor.count += out.count;
    else cursor = out;
    return true;
}

// Выкладывает рецепт на сетку из инвентаря (всё или ничего); прежнее содержимое сетки возвращается в инвентарь
struct FillResult {
    bool ok = false;
    int missingId = -1; // 0 = «нет места»
};
inline FillResult fillRecipe(std::vector<Stack>& gridSlots, Inventory& inv, const Recipe& recipe) {
    Inventory t = inv.clone();
    for (const Stack& st : gridSlots)
        if (st && t.add(st.id, st.count) > 0) return {false, 0};
    std::vector<Stack> g(gridSlots.size());
    int k = 0;
    for (int j = 0; j < recipe.ning; j++) {
        int id = recipe.ing[j];
        int i = -1;
        for (int s = 0; s < t.size; s++)
            if (t.slots[s] && t.slots[s].id == id) { i = s; break; }
        if (i < 0) return {false, id};
        t.slots[i].count--;
        if (t.slots[i].count <= 0) t.slots[i] = Stack{};
        g[k++] = {id, 1};
    }
    inv.slots = t.slots;
    gridSlots = g;
    return {true, -1};
}

// Можно ли поставить блок id в клетку (x,y,z): свободно, в мире, у факела — твёрдая опора снизу
template <typename WorldT>
inline bool placementOk(const WorldT& world, int id, int x, int y, int z) {
    if (!world.inBounds(x, y, z) || world.get(x, y, z) != B_AIR) return false;
    if (BLOCKS[id].needsSupport && !world.isSolid(x, y - 1, z)) return false;
    return true;
}

} // namespace bc

// ==================== src/savegame.h ====================
#include <optional>
#include <string>
#include <vector>

namespace bc {

struct DropRec {
    int id, count;
    float x, y, z;
};
struct SheepRec {
    float x, y, z, yaw;
    int hp;
};

// Правки игрока в одном чанке: пары (локальный индекс, id)
struct ChunkModRec {
    int cx = 0, cz = 0;
    std::vector<uint32_t> pairs;
};

struct SaveData {
    bool ok = false;
    int seed = 1337;          // сид мира (BARCOSAVE3)
    std::string name;         // имя мира (BARCOSAVE3; для старых сейвов пустое)
    float px, py, pz, yaw, pitch;
    int slot;
    bool creative;
    int chot[HOTBAR_SIZE];
    std::vector<Stack> inv; // INV_SIZE записей, id = -1 → пусто
    std::vector<DropRec> drops;
    std::vector<SheepRec> sheep;
    std::vector<ChunkModRec> chunks; // правки по чанкам
};

bool saveGameFile(const std::string& path, const World& world, const Player& player,
                  const std::vector<Sheep>& sheepList, const std::vector<DroppedItem>& drops,
                  const Inventory& inv, bool creative, const int* chot, int slot,
                  const std::string& name);

std::optional<SaveData> loadGameFile(const std::string& path);

// Применяет отличия от сгенерированного мира (создавая чанки) и пересчитывает свет
void applyMods(World& world, const std::vector<ChunkModRec>& chunks);

void removeSaveFile(const std::string& path);

} // namespace bc

// ==================== src/world.cpp ====================

#include <array>

namespace bc {

World::World() {
    // Стартовая область: достаточно, чтобы игрок появился и стоял на земле.
    // Остальное догенерирует main через prepareArea/generateAround.
    for (int cz = -1; cz <= 1; cz++)
        for (int cx = -1; cx <= 1; cx++)
            ensureChunk(cx, cz);
}

bool World::boxCollides(float px, float py, float pz, float hw, float h) const {
    const float e = 1e-6f;
    int x0 = (int)std::floor(px - hw), x1 = (int)std::floor(px + hw - e);
    int y0 = (int)std::floor(py), y1 = (int)std::floor(py + h - e);
    int z0 = (int)std::floor(pz - hw), z1 = (int)std::floor(pz + hw - e);
    for (int y = y0; y <= y1; y++)
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++)
                if (isSolid(x, y, z)) return true;
    return false;
}

int World::heightAtI(int x, int z) {
    float n = 0.65f * valueNoise(x / 20.0f, z / 20.0f, (int)g_seed) +
              0.35f * valueNoise(x / 8.0f, z / 8.0f, (int)g_seed + 1);
    return 9 + (int)std::floor(n * 10); // примерно 9..18
}

void World::ensureChunk(int cx, int cz) {
    uint64_t k = chunkKey(cx, cz);
    if (chunks.count(k)) return;
    Chunk& c = chunks[k];
    c.cx = cx;
    c.cz = cz;
    generateChunkData(cx, cz, c);
    relightAround(cx, cz);
}

void World::prepareArea(int pcx, int pcz) {
    for (int dz = -GEN_RADIUS; dz <= GEN_RADIUS; dz++)
        for (int dx = -GEN_RADIUS; dx <= GEN_RADIUS; dx++)
            if (!chunks.count(chunkKey(pcx + dx, pcz + dz))) ensureChunk(pcx + dx, pcz + dz);
}

void World::generateAround(int pcx, int pcz, int maxN, std::set<uint64_t>* dirty) {
    for (int r = 0; r <= GEN_RADIUS && maxN > 0; r++) {
        // собираем недостающие чанки на кольце r, ближайшие — первыми
        std::vector<std::pair<int, int>> ring;
        for (int dz = -r; dz <= r; dz++)
            for (int dx = -r; dx <= r; dx++) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                if (!chunks.count(chunkKey(pcx + dx, pcz + dz))) ring.push_back({pcx + dx, pcz + dz});
            }
        for (size_t i = 0; i < ring.size() && maxN > 0; i++, maxN--) {
            ensureChunk(ring[i].first, ring[i].second);
            if (dirty)
                for (int dz = -1; dz <= 1; dz++)
                    for (int dx = -1; dx <= 1; dx++)
                        dirty->insert(chunkKey(ring[i].first + dx, ring[i].second + dz));
        }
    }
}

/* Генерация одного чанка целиком детерминирована его координатами и SEED:
   соседние чанки можно генерировать в любом порядке — результат тот же. */
void World::generateChunkData(int cx, int cz, Chunk& c) {
    int bx = cx * CHUNK, bz = cz * CHUNK;
    RNG rand(chunkSeed(cx, cz, g_seed + 700));
    auto gh = [&](int x, int z) { return heightAtI(x, z); };
    for (int lz = 0; lz < CHUNK; lz++)
        for (int lx = 0; lx < CHUNK; lx++) {
            int h = gh(bx + lx, bz + lz);
            for (int y = 0; y <= h; y++) {
                uint8_t id;
                if (y == 0) id = B_BEDROCK;
                else if (y == h) id = B_GRASS;
                else if (y >= h - 3) id = B_DIRT;
                else id = B_STONE;
                c.data[cidx(lx, y, lz)] = id;
            }
        }
    generateCaves(bx, bz, c, rand);
    generateCaveOres(bx, bz, c, rand);
    generateOres(bx, bz, c, rand); // редкие «слепые» жилы глубоко в камне
    // деревья: обходим колонки с запасом ±2, чтобы кроны через границу чанка совпадали
    for (int z = bz - 2; z < bz + CHUNK + 2; z++)
        for (int x = bx - 2; x < bx + CHUNK + 2; x++) {
            if (hash2(x, z, (int)g_seed + 7) >= 0.012f) continue;
            int ground = gh(x, z);
            bool inside = x >= bx && x < bx + CHUNK && z >= bz && z < bz + CHUNK;
            if (inside && c.data[cidx(x - bx, ground, z - bz)] != B_GRASS) continue; // не сажаем над входами в пещеры
            int trunk = 4 + (int)std::floor(hash2(x, z, (int)g_seed + 8) * 2); // 4..5
            int top = ground + trunk;
            if (top + 2 >= WORLD_H) continue;
            auto put = [&](int wx, int wy, int wz, uint8_t id) {
                if (wx < bx || wx >= bx + CHUNK || wz < bz || wz >= bz + CHUNK) return;
                int i = cidx(wx - bx, wy, wz - bz);
                if (c.data[i] == B_AIR) c.data[i] = id;
            };
            for (int dy = top - 2; dy <= top + 1; dy++) {
                int r = dy <= top ? 2 : 1;
                for (int dz = -r; dz <= r; dz++)
                    for (int dx = -r; dx <= r; dx++) {
                        if (r == 2 && std::abs(dx) == 2 && std::abs(dz) == 2 &&
                            hash2(x + dx, z + dz + dy * 31, (int)g_seed + 9) < 0.55f) continue;
                        put(x + dx, dy, z + dz, B_LEAVES);
                    }
            }
            if (inside)
                for (int y = ground + 1; y <= top; y++) c.data[cidx(x - bx, y, z - bz)] = B_WOOD;
        }
}

/* Пещеры: «черви» из шаров, спускающиеся под землю, + проход к поверхности.
   На чанк — не больше одной системы (примерно та же плотность, что в веб-версии). */
void World::generateCaves(int bx, int bz, Chunk& c, RNG& rand) {
    auto gh = [&](float x, float z) { return heightAtI((int)std::floor(x), (int)std::floor(z)); };
    auto prot = [&](float x, float z) {
        return std::fabs(x) <= 6 && std::fabs(z) <= 6; // стартовая поляна цела
    };
    if (rand.next() >= 0.16f) return;
    int sx = 0, sz = 0;
    bool found = false;
    for (int a = 0; a < 100; a++) {
        sx = bx + 3 + rand.floorMul(CHUNK - 6);
        sz = bz + 3 + rand.floorMul(CHUNK - 6);
        if (!prot((float)sx, (float)sz) && gh((float)sx, (float)sz) >= 10) { found = true; break; }
    }
    if (!found) return;
    float x = sx + 0.5f, z = sz + 0.5f, y = (float)gh((float)sx, (float)sz) - 3.5f;
    float startY = y;
    float heading = rand.next() * (float)M_PI * 2.0f;
    float entranceHeading = heading + (float)M_PI;
    for (int step = 0; step < 110; step++) {
        carve(x, y, z, 1.7f + rand.next() * 0.6f, false, bx, bz, c);
        if (step % 24 == 12) carve(x, y, z, 3.0f, false, bx, bz, c); // каверна
        heading += (rand.next() - 0.5f) * 0.45f;
        x = std::max(bx + 3.0f, std::min(bx + CHUNK - 3.0f, x + std::cos(heading) * 0.85f));
        z = std::max(bz + 3.0f, std::min(bz + CHUNK - 3.0f, z + std::sin(heading) * 0.85f));
        y += (rand.next() - 0.5f) * 0.4f - (step < 65 ? 0.18f : 0.0f);
        y = std::max(3.0f, std::min((float)gh(x, z) - 3.0f, y));
    }
    // плавно поднимающийся проход выводит систему на поверхность
    float ex = std::max(bx + 2.0f, std::min(bx + CHUNK - 2.0f, sx + 0.5f + std::cos(entranceHeading) * 8.0f));
    float ez = std::max(bz + 2.0f, std::min(bz + CHUNK - 2.0f, sz + 0.5f + std::sin(entranceHeading) * 8.0f));
    float ey = (float)gh(ex, ez) + 2.0f;
    for (int step = 0; step <= 24; step++) {
        float t = (float)step / 24.0f;
        carve(sx + 0.5f + (ex - sx - 0.5f) * t, startY + (ey - startY) * t, sz + 0.5f + (ez - sz - 0.5f) * t, 1.8f, true, bx, bz, c);
    }
}

void World::carve(float cx, float cy, float cz, float radius, bool entrance, int bx, int bz, Chunk& c) {
    auto prot = [&](int x, int z) { return std::abs(x) <= 6 && std::abs(z) <= 6; };
    for (int x = (int)std::floor(cx - radius); x <= (int)std::ceil(cx + radius); x++)
        for (int z = (int)std::floor(cz - radius); z <= (int)std::ceil(cz + radius); z++) {
            if (x < bx + 1 || z < bz + 1 || x >= bx + CHUNK - 1 || z >= bz + CHUNK - 1 || prot(x, z)) continue;
            for (int y = std::max(1, (int)std::floor(cy - 2)); y <= std::min(WORLD_H - 1, (int)std::ceil(cy + 2)); y++) {
                float dx = (x + 0.5f - cx) / radius, dy = (y + 0.5f - cy) / 2.0f, dz = (z + 0.5f - cz) / radius;
                if (dx * dx + dy * dy + dz * dz > 1.0f) continue;
                if (!entrance && y > heightAtI(x, z) - 2) continue; // не вскрываем поверхность вне входов
                uint8_t b = c.data[cidx(x - bx, y, z - bz)];
                if (b == B_STONE || b == B_DIRT || (entrance && b == B_GRASS)) c.data[cidx(x - bx, y, z - bz)] = B_AIR;
            }
        }
}

bool World::caveWall(int x, int y, int z, int bx, int bz, const Chunk& c) {
    static const int S[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& d : S) {
        int nx = x + d[0], ny = y + d[1], nz = z + d[2];
        if (ny >= 1 && ny <= heightAtI(nx, nz) && c.data[cidx(nx - bx, ny, nz - bz)] == B_AIR)
            return true;
    }
    return false;
}

/* Руда у стен пещер: исследуя пещеру, игрок сразу её видит */
void World::generateCaveOres(int bx, int bz, Chunk& c, RNG& rand) {
    auto vein = [&](int x, int y, int z, uint8_t ore, int minDepth, int size) {
        std::vector<std::array<int, 3>> frontier = {{x, y, z}};
        int placed = 0;
        while (!frontier.empty() && placed < size) {
            int pick = rand.floorMul((int)frontier.size());
            auto [vx, vy, vz] = frontier[pick];
            frontier.erase(frontier.begin() + pick);
            if (vx < bx || vx >= bx + CHUNK || vz < bz || vz >= bz + CHUNK) continue;
            if (vy < 1 || c.data[cidx(vx - bx, vy, vz - bz)] != B_STONE ||
                heightAtI(vx, vz) - vy < minDepth) continue;
            c.data[cidx(vx - bx, vy, vz - bz)] = ore;
            placed++;
            frontier.push_back({vx + 1, vy, vz});
            frontier.push_back({vx - 1, vy, vz});
            frontier.push_back({vx, vy + 1, vz});
            frontier.push_back({vx, vy - 1, vz});
            frontier.push_back({vx, vy, vz + 1});
            frontier.push_back({vx, vy, vz - 1});
        }
    };
    for (int lz = 1; lz < CHUNK - 1; lz++)
        for (int lx = 1; lx < CHUNK - 1; lx++)
            for (int y = 1; y < heightAtI(bx + lx, bz + lz); y++) {
                if (c.data[cidx(lx, y, lz)] != B_STONE || !caveWall(bx + lx, y, bz + lz, bx, bz, c)) continue;
                float roll = rand.next();
                if (roll < COAL_CHANCE) vein(bx + lx, y, bz + lz, B_COAL, 2, 3 + rand.floorMul(4));
                else if (roll < COAL_CHANCE + IRON_CHANCE) vein(bx + lx, y, bz + lz, B_IRON, 4, 3 + rand.floorMul(4));
            }
}

/* Жилы руды: случайное блуждание внутри камня, детерминированно от координат чанка */
void World::generateOres(int bx, int bz, Chunk& c, RNG& rand) {
    struct VeinDef { uint8_t id; int count; int minY, maxY, min, max; };
    const VeinDef veins[] = {
        {B_COAL, 2, 2, 17, 4, 9},
        {B_IRON, 1, 2, 11, 3, 6}, // железная жила не в каждом чанке (см. ниже)
    };
    for (int v = 0; v < 2; v++) {
        const VeinDef& vd = veins[v];
        int n = vd.count;
        if (v == 1 && rand.next() >= 0.8f) n = 0;
        for (int k = 0; k < n; k++) {
            int x = bx + rand.floorMul(CHUNK);
            int y = vd.minY + rand.floorMul(vd.maxY - vd.minY + 1);
            int z = bz + rand.floorMul(CHUNK);
            int size = vd.min + rand.floorMul(vd.max - vd.min + 1);
            for (int s = 0; s < size; s++) {
                if (x >= bx && x < bx + CHUNK && z >= bz && z < bz + CHUNK && y >= 0 && y < WORLD_H &&
                    c.data[cidx(x - bx, y, z - bz)] == B_STONE)
                    c.data[cidx(x - bx, y, z - bz)] = vd.id;
                int axis = rand.floorMul(3);
                int dir = rand.next() < 0.5f ? -1 : 1;
                if (axis == 0) x += dir;
                else if (axis == 1) y += dir;
                else z += dir;
            }
        }
    }
}

void World::baselineChunk(int cx, int cz, std::vector<uint8_t>& out) {
    out.resize(CHUNK_CELLS);
    // отдельный экземпляр: generateChunkData не зависит от состояния мира
    Chunk tmp;
    tmp.cx = cx;
    tmp.cz = cz;
    generateChunkData(cx, cz, tmp);
    std::memcpy(out.data(), tmp.data, CHUNK_CELLS);
}

/* ---------- свет ---------- */

void World::relightAround(int cx, int cz) {
    relightWindow(cx * CHUNK - CHUNK, cx * CHUNK + CHUNK - 1,
                  cz * CHUNK - CHUNK, cz * CHUNK + CHUNK - 1);
}

std::set<uint64_t> World::updateLight(int x, int z) {
    const int R = 16; // радиус света 15 + запас 1
    int x0 = x - R, x1 = x + R, z0 = z - R, z1 = z + R;
    // копии света всех чанков окна (не больше 3x3)
    std::unordered_map<uint64_t, std::vector<uint8_t>> oldSky, oldBlk;
    for (int cz = z0 >> 4; cz <= z1 >> 4; cz++)
        for (int cx = x0 >> 4; cx <= x1 >> 4; cx++) {
            const Chunk* c = chunkAt(cx, cz);
            if (!c) continue;
            oldSky[chunkKey(cx, cz)].assign(c->sky, c->sky + CHUNK_CELLS);
            oldBlk[chunkKey(cx, cz)].assign(c->blk, c->blk + CHUNK_CELLS);
        }
    relightWindow(x0, x1, z0, z1);
    std::set<uint64_t> changed;
    for (auto& kv : oldSky) {
        const Chunk* c = chunkAt(keyCx(kv.first), keyCz(kv.first));
        if (!c) continue;
        const std::vector<uint8_t>& os = kv.second;
        const std::vector<uint8_t>& ob = oldBlk[kv.first];
        for (int y = 0; y < WORLD_H; y++)
            for (int lz = 0; lz < CHUNK; lz++)
                for (int lx = 0; lx < CHUNK; lx++) {
                    int i = cidx(lx, y, lz);
                    if (c->sky[i] == os[i] && c->blk[i] == ob[i]) continue;
                    changed.insert(kv.first);
                    if (lx == 0) changed.insert(chunkKey(keyCx(kv.first) - 1, keyCz(kv.first)));
                    if (lx == 15) changed.insert(chunkKey(keyCx(kv.first) + 1, keyCz(kv.first)));
                    if (lz == 0) changed.insert(chunkKey(keyCx(kv.first), keyCz(kv.first) - 1));
                    if (lz == 15) changed.insert(chunkKey(keyCx(kv.first), keyCz(kv.first) + 1));
                    y = WORLD_H;
                    break;
                }
    }
    return changed;
}

void World::relightWindow(int x0, int x1, int z0, int z1) {
    const int H = WORLD_H;
    std::vector<int> qS, qB; // тройки x,y,z
    // 1) сброс окна: небо — по открытым колонкам, блоки — только источники
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            Chunk* c = chunkAt(x >> 4, z >> 4);
            if (!c) continue;
            int lx = x & 15, lz = z & 15;
            bool open = true;
            for (int y = H - 1; y >= 0; y--) {
                int i = cidx(lx, y, lz);
                uint8_t id = c->data[i];
                if (open && isOpaqueId(id)) open = false;
                c->sky[i] = open ? 15 : 0;
                uint8_t e = emitOf(id);
                c->blk[i] = e;
                if (e) { qB.push_back(x); qB.push_back(y); qB.push_back(z); }
            }
        }
    // источники неба: открытые клетки, рядом с которыми есть тёмная проходимая клетка
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            Chunk* c = chunkAt(x >> 4, z >> 4);
            if (!c) continue;
            int lx = x & 15, lz = z & 15;
            for (int y = H - 1; y >= 0; y--) {
                int i = cidx(lx, y, lz);
                if (c->sky[i] != 15) break;
                auto dark = [&](int nx, int ny, int nz) {
                    const Chunk* nc = chunkAt(nx >> 4, nz >> 4);
                    if (!nc) return false;
                    int j = cidx(nx & 15, ny, nz & 15);
                    return nc->sky[j] < 14 && !isOpaqueId(nc->data[j]);
                };
                if ((x > x0 && dark(x - 1, y, z)) || (x < x1 && dark(x + 1, y, z)) ||
                    (z > z0 && dark(x, y, z - 1)) || (z < z1 && dark(x, y, z + 1))) {
                    qS.push_back(x); qS.push_back(y); qS.push_back(z);
                }
            }
        }
    // 2) свет, приходящий в окно снаружи (там значения не менялись)
    auto seed = [&](int x, int z, int ox, int oz) {
        Chunk* c = chunkAt(x >> 4, z >> 4);
        const Chunk* o = chunkAt(ox >> 4, oz >> 4);
        if (!c || !o) return;
        int lx = x & 15, lz = z & 15, olx = ox & 15, olz = oz & 15;
        for (int y = 0; y < H; y++) {
            int i = cidx(lx, y, lz), oi = cidx(olx, y, olz);
            if (isOpaqueId(c->data[i])) continue;
            if (o->sky[oi] - 1 > c->sky[i]) { c->sky[i] = o->sky[oi] - 1; qS.push_back(x); qS.push_back(y); qS.push_back(z); }
            if (o->blk[oi] - 1 > c->blk[i]) { c->blk[i] = o->blk[oi] - 1; qB.push_back(x); qB.push_back(y); qB.push_back(z); }
        }
    };
    seed(x0, z0, x0 - 1, z0); seed(x0, z1, x0 - 1, z1);
    seed(x1, z0, x1 + 1, z0); seed(x1, z1, x1 + 1, z1);
    for (int x = x0; x <= x1; x++) { seed(x, z0, x, z0 - 1); seed(x, z1, x, z1 + 1); }
    for (int z = z0; z <= z1; z++) { seed(x0, z, x0 - 1, z); seed(x1, z, x1 + 1, z); }
    // 3) заливка в пределах окна
    auto flood = [&](uint8_t (Chunk::* arr)[CHUNK_CELLS], std::vector<int>& q) {
        for (size_t h = 0; h < q.size(); h += 3) {
            int x = q[h], y = q[h + 1], z = q[h + 2];
            Chunk* c = chunkAt(x >> 4, z >> 4);
            if (!c) continue;
            int v = (c->*arr)[cidx(x & 15, y, z & 15)] - 1;
            if (v < 1) continue;
            static const int DX[6] = {1, -1, 0, 0, 0, 0};
            static const int DY[6] = {0, 0, 1, -1, 0, 0};
            static const int DZ[6] = {0, 0, 0, 0, 1, -1};
            for (int d = 0; d < 6; d++) {
                int nx = x + DX[d], ny = y + DY[d], nz = z + DZ[d];
                if (ny < 0 || ny >= H) continue;
                if (nx < x0 || nx > x1 || nz < z0 || nz > z1) continue;
                Chunk* nc = chunkAt(nx >> 4, nz >> 4);
                if (!nc) continue;
                int j = cidx(nx & 15, ny, nz & 15);
                if ((nc->*arr)[j] < v && !isOpaqueId(nc->data[j])) {
                    (nc->*arr)[j] = (uint8_t)v;
                    q.push_back(nx); q.push_back(ny); q.push_back(nz);
                }
            }
        }
    };
    flood(&Chunk::sky, qS);
    flood(&Chunk::blk, qB);
}

int World::lightAt(int x, int y, int z) const {
    if (y >= WORLD_H) return 15;
    if (y < 0) return 0;
    const Chunk* c = chunkAt(x >> 4, z >> 4);
    if (!c) return 0;
    int i = cidx(x & 15, y, z & 15);
    return c->sky[i] > c->blk[i] ? c->sky[i] : c->blk[i];
}

float World::brightness(float x, float y, float z) const {
    return lightBrightness(lightAt((int)std::floor(x), (int)std::floor(y), (int)std::floor(z)));
}

int World::surfaceY(int x, int z) const {
    for (int y = WORLD_H - 1; y >= 0; y--)
        if (get(x, y, z) != B_AIR) return y;
    return 0;
}

} // namespace bc

// ==================== src/mesher.cpp ====================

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

// ==================== src/entities.cpp ====================

#include <limits>
#include <cstdlib>

namespace bc {

void Player::spawn() {
    pos.x = 0.5f;
    pos.z = 0.5f;
    pos.y = (float)world->surfaceY(0, 0) + 1.01f;
    vel.x = vel.y = vel.z = 0;
}

bool Player::overlapsBlock(int bx, int by, int bz) const {
    return pos.x + PLAYER_HALF_W > bx && pos.x - PLAYER_HALF_W < bx + 1 &&
           pos.y + PLAYER_H > by && pos.y < by + 1 &&
           pos.z + PLAYER_HALF_W > bz && pos.z - PLAYER_HALF_W < bz + 1;
}

void Player::update(float dt, const PlayerInput& in) {
    float speed = in.sprint ? 6.5f : 4.3f;
    float fwd = (in.fwd ? 1.0f : 0.0f) - (in.back ? 1.0f : 0.0f);
    float strafe = (in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f);
    float len = std::hypot(fwd, strafe);
    if (len <= 0) len = 1;
    fwd /= len;
    strafe /= len;
    float sy = std::sin(yaw), cy = std::cos(yaw);
    vel.x = (-sy * fwd + cy * strafe) * speed;
    vel.z = (-cy * fwd - sy * strafe) * speed;
    if (in.jump && onGround) { vel.y = 8.6f; onGround = false; }

    int steps = std::max(1, (int)std::ceil(dt / 0.01f));
    float h = dt / steps;
    for (int i = 0; i < steps; i++) {
        vel.y = std::max(vel.y - 28.0f * h, -50.0f);
        float nx = pos.x + vel.x * h;
        if (!collides(nx, pos.y, pos.z)) pos.x = nx;
        float nz = pos.z + vel.z * h;
        if (!collides(pos.x, pos.y, nz)) pos.z = nz;
        float ny = pos.y + vel.y * h;
        if (!collides(pos.x, ny, pos.z)) {
            pos.y = ny;
            if (std::fabs(vel.y) > 0.5f) onGround = false;
        } else {
            if (vel.y < 0) onGround = true;
            vel.y = 0;
        }
    }
    if (pos.y < -20) spawn(); // страховка
}

Vec3f Player::lookDir() const {
    float cp = std::cos(pitch);
    return {-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

bool raycastVoxels(const World& world, const Vec3f& o, const Vec3f& d, float maxDist, RayHit& hit) {
    int x = (int)std::floor(o.x), y = (int)std::floor(o.y), z = (int)std::floor(o.z);
    const float inf = std::numeric_limits<float>::infinity();
    int sx = d.x > 0 ? 1 : -1, sy = d.y > 0 ? 1 : -1, sz = d.z > 0 ? 1 : -1;
    float tdx = d.x != 0 ? std::fabs(1.0f / d.x) : inf;
    float tdy = d.y != 0 ? std::fabs(1.0f / d.y) : inf;
    float tdz = d.z != 0 ? std::fabs(1.0f / d.z) : inf;
    float tmx = d.x != 0 ? (d.x > 0 ? (x + 1 - o.x) : (o.x - x)) * tdx : inf;
    float tmy = d.y != 0 ? (d.y > 0 ? (y + 1 - o.y) : (o.y - y)) * tdy : inf;
    float tmz = d.z != 0 ? (d.z > 0 ? (z + 1 - o.z) : (o.z - z)) * tdz : inf;
    int normal[3] = {0, 0, 0};
    for (int i = 0; i < 64; i++) {
        float t;
        if (tmx < tmy && tmx < tmz) { t = tmx; x += sx; tmx += tdx; normal[0] = -sx; normal[1] = 0; normal[2] = 0; }
        else if (tmy < tmz) { t = tmy; y += sy; tmy += tdy; normal[0] = 0; normal[1] = -sy; normal[2] = 0; }
        else { t = tmz; z += sz; tmz += tdz; normal[0] = 0; normal[1] = 0; normal[2] = -sz; }
        if (t > maxDist) return false;
        if (world.get(x, y, z) != B_AIR) {
            hit.x = x; hit.y = y; hit.z = z;
            hit.normal[0] = normal[0]; hit.normal[1] = normal[1]; hit.normal[2] = normal[2];
            hit.dist = t;
            return true;
        }
    }
    return false;
}

float rayAABB(const Vec3f& o, const Vec3f& d, const float minV[3], const float maxV[3], float maxDist) {
    float tmin = 0, tmax = maxDist;
    const float oo[3] = {o.x, o.y, o.z};
    const float dd[3] = {d.x, d.y, d.z};
    for (int i = 0; i < 3; i++) {
        if (std::fabs(dd[i]) < 1e-9f) {
            if (oo[i] < minV[i] || oo[i] > maxV[i]) return -1;
        } else {
            float t1 = (minV[i] - oo[i]) / dd[i], t2 = (maxV[i] - oo[i]) / dd[i];
            if (t1 > t2) { float t = t1; t1 = t2; t2 = t; }
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return -1;
        }
    }
    return tmin;
}

Sheep::Sheep(const World* w, float px, float py, float pz, RNG rng) : world(w), rand(rng) {
    pos.x = px; pos.y = py; pos.z = pz;
    yaw = rand.next() * (float)M_PI * 2.0f;
    targetYaw = yaw;
    timer = 1 + rand.next() * 3;
}

bool Sheep::hit(float fromX, float fromZ) {
    float dx = pos.x - fromX, dz = pos.z - fromZ;
    float l = std::hypot(dx, dz);
    if (l <= 0) l = 1;
    dx /= l; dz /= l;
    hp -= 2;
    kbx = dx * 6;
    kbz = dz * 6;
    vy = 5;
    onGround = false;
    state = PANIC;
    timer = 3;
    targetYaw = std::atan2(-dx, -dz); // бежать прочь
    hurt = 0.25f;
    return hp > 0;
}

void Sheep::update(float dt) {
    RNG& r = rand;
    timer -= dt;
    if (hurt > 0) hurt -= dt;
    if (state == IDLE) {
        if (timer <= 0) { state = WALK; timer = 2 + r.next() * 3; targetYaw = r.next() * (float)M_PI * 2.0f; }
    } else if (state == WALK) {
        if (timer <= 0) { state = IDLE; timer = 1.5f + r.next() * 3.5f; }
    } else if (timer <= 0) {
        state = IDLE;
        timer = 1;
    } else if (r.next() < dt * 1.2f) {
        targetYaw += (r.next() - 0.5f) * 1.5f;
    }
    bool moving = state != IDLE;
    float speed2 = state == PANIC ? 3.2f : state == WALK ? 1.0f : 0.0f;
    float turn = (state == PANIC ? 8.0f : 3.0f) * dt;
    float d = angleDiff(yaw, targetYaw);
    yaw += std::max(-turn, std::min(turn, d));
    float mvx = moving ? -std::sin(yaw) * speed2 : 0.0f;
    float mvz = moving ? -std::cos(yaw) * speed2 : 0.0f;
    float decay = std::max(0.0f, 1.0f - 5.0f * dt);
    kbx *= decay;
    kbz *= decay;
    float vx = mvx + kbx, vz = mvz + kbz;
    speed = std::hypot(mvx, mvz);
    walkPhase += speed * dt * 4;

    int steps = std::max(1, (int)std::ceil(dt / 0.02f));
    float h = dt / steps;
    bool blockedNow = false;
    for (int i = 0; i < steps; i++) {
        vy = std::max(vy - 28.0f * h, -50.0f);
        float nx = pos.x + vx * h;
        if (!collides(nx, pos.y, pos.z)) pos.x = nx;
        else if (moving && std::fabs(mvx) > 0.01f) blockedNow = true;
        float nz = pos.z + vz * h;
        if (!collides(pos.x, pos.y, nz)) pos.z = nz;
        else if (moving && std::fabs(mvz) > 0.01f) blockedNow = true;
        float ny = pos.y + vy * h;
        if (!collides(pos.x, ny, pos.z)) {
            pos.y = ny;
            if (std::fabs(vy) > 0.5f) onGround = false;
        } else {
            if (vy < 0) onGround = true;
            vy = 0;
        }
    }
    if (blockedNow) {
        blocked += dt;
        if (onGround) { vy = 8.2f; onGround = false; } // перепрыгнуть ступеньку
        if (blocked > 0.7f) { targetYaw = yaw + (float)M_PI / 2 + r.next() * (float)M_PI; blocked = 0; }
    } else {
        blocked = 0;
    }
    if (pos.y < -20) { pos.y = (float)world->surfaceY((int)std::floor(pos.x), (int)std::floor(pos.z)) + 1.01f; vy = 0; }
}

std::vector<Vec3f> findSheepSpawns(const World& world, int count, RNG& rng) {
    std::vector<Vec3f> out;
    for (int tries = 0; tries < 3000 && (int)out.size() < count; tries++) {
        int x = -48 + rng.floorMul(97), z = -48 + rng.floorMul(97);
        if (std::hypot((float)x, (float)z) < 4) continue;
        if (!world.hasChunk(x >> 4, z >> 4)) continue;
        int y = world.surfaceY(x, z);
        if (world.get(x, y, z) != B_GRASS) continue;
        if (world.get(x, y + 1, z) != B_AIR || world.get(x, y + 2, z) != B_AIR) continue;
        bool tooClose = false;
        for (auto& p : out)
            if (std::hypot(p.x - x - 0.5f, p.z - z - 0.5f) < 3) { tooClose = true; break; }
        if (tooClose) continue;
        out.push_back({x + 0.5f, y + 1.01f, z + 0.5f});
    }
    return out;
}

bool findSheepSpawnNear(const World& world, float px, float pz, RNG& rng, float minR, float maxR, Vec3f& out) {
    for (int t = 0; t < 60; t++) {
        float a = rng.next() * (float)M_PI * 2.0f;
        float r = minR + rng.next() * (maxR - minR);
        int x = (int)std::floor(px + std::cos(a) * r);
        int z = (int)std::floor(pz + std::sin(a) * r);
        if (!world.hasChunk(x >> 4, z >> 4)) continue;
        int y = world.surfaceY(x, z);
        if (world.get(x, y, z) != B_GRASS || world.get(x, y + 1, z) != B_AIR || world.get(x, y + 2, z) != B_AIR) continue;
        out = {x + 0.5f, y + 1.01f, z + 0.5f};
        return true;
    }
    return false;
}

DroppedItem::DroppedItem(const World* w, int bid, int cnt, float x, float y, float z, float vx, float vy, float vz)
    : world(w), id(bid), count(cnt) {
    pos.x = x; pos.y = y; pos.z = z;
    vel.x = vx; vel.y = vy; vel.z = vz;
    phase = ((float)std::rand() / RAND_MAX) * (float)M_PI * 2.0f;
}

void DroppedItem::update(float dt) {
    age += dt;
    Vec3f& p = pos;
    Vec3f& v = vel;
    const World& w = *world;
    for (int k = 0; k < 12 && w.boxCollides(p.x, p.y, p.z, DROP_HALF, DROP_H); k++) p.y += 0.25f; // поставили блок поверх — выталкиваем
    int steps = std::max(1, (int)std::ceil(dt / 0.02f));
    float h = dt / steps;
    for (int i = 0; i < steps; i++) {
        v.y = std::max(v.y - 20.0f * h, -30.0f);
        float nx = p.x + v.x * h;
        if (!w.boxCollides(nx, p.y, p.z, DROP_HALF, DROP_H)) p.x = nx; else v.x = 0;
        float nz = p.z + v.z * h;
        if (!w.boxCollides(p.x, p.y, nz, DROP_HALF, DROP_H)) p.z = nz; else v.z = 0;
        float ny = p.y + v.y * h;
        if (!w.boxCollides(p.x, ny, p.z, DROP_HALF, DROP_H)) { p.y = ny; onGround = false; }
        else { if (v.y < 0) onGround = true; v.y = 0; }
    }
    if (onGround) {
        float f = std::max(0.0f, 1.0f - 8.0f * dt);
        v.x *= f;
        v.z *= f;
    }
    if (p.y < -20) age = 1e9f;
}

} // namespace bc

// ==================== src/savegame.cpp ====================
#include <cstdio>
#include <cstring>
#include <fstream>
#include <ctime>

namespace bc {

static void computeChunkMods(const World& world, std::vector<ChunkModRec>& out) {
    out.clear();
    std::vector<uint8_t> base;
    world.forEachChunk([&](int cx, int cz, const Chunk& c) {
        World::baselineChunk(cx, cz, base);
        ChunkModRec r;
        r.cx = cx;
        r.cz = cz;
        for (int i = 0; i < CHUNK_CELLS; i++)
            if (c.data[i] != base[i]) {
                r.pairs.push_back((uint32_t)i);
                r.pairs.push_back(c.data[i]);
            }
        if (!r.pairs.empty()) out.push_back(std::move(r));
    });
}

bool saveGameFile(const std::string& path, const World& world, const Player& player,
                  const std::vector<Sheep>& sheepList, const std::vector<DroppedItem>& drops,
                  const Inventory& inv, bool creative, const int* chot, int slot,
                  const std::string& name) {
    std::ofstream f(path);
    if (!f) return false;
    std::vector<ChunkModRec> recs;
    computeChunkMods(world, recs);
    f << "BARCOSAVE3\n";
    f << "meta " << (int)g_seed << " " << GEN_VERSION << " " << (long long)time(nullptr) << "\n";
    f << "name " << name << "\n";
    f << "player " << player.pos.x << " " << player.pos.y << " " << player.pos.z << " "
      << player.yaw << " " << player.pitch << "\n";
    f << "mode " << slot << " " << (creative ? 1 : 0) << "\n";
    f << "chot";
    for (int i = 0; i < HOTBAR_SIZE; i++) f << " " << chot[i];
    f << "\n";
    f << "inv";
    for (int i = 0; i < INV_SIZE; i++) {
        const Stack& st = inv.slots[i];
        if (st) f << " " << st.id << " " << st.count;
        else f << " -";
    }
    f << "\n";
    size_t nd = std::min(drops.size(), (size_t)200);
    f << "drops " << nd << "\n";
    for (size_t i = 0; i < nd; i++) {
        const DroppedItem& d = drops[i];
        f << d.id << " " << d.count << " " << d.pos.x << " " << d.pos.y << " " << d.pos.z << "\n";
    }
    f << "sheep " << sheepList.size() << "\n";
    for (const Sheep& sh : sheepList)
        f << sh.pos.x << " " << sh.pos.y << " " << sh.pos.z << " " << sh.yaw << " " << sh.hp << "\n";
    f << "chunks " << recs.size() << "\n";
    for (const ChunkModRec& r : recs) {
        f << "chunk " << r.cx << " " << r.cz << " " << r.pairs.size() << "\n";
        for (size_t i = 0; i < r.pairs.size(); i++) {
            f << r.pairs[i];
            if ((i % 16) == 15 || i + 1 == r.pairs.size()) f << "\n";
            else f << " ";
        }
    }
    return (bool)f;
}

std::optional<SaveData> loadGameFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return std::nullopt;
    std::string tag;
    if (!(f >> tag)) return std::nullopt;
    bool v3 = (tag == "BARCOSAVE3");
    if (!v3 && tag != "BARCOSAVE2") return std::nullopt; // неизвестный формат
    SaveData sd;
    std::string tok;
    int seed = -1, gen = -1;
    if (!(f >> tok) || tok != "meta") return std::nullopt;
    if (!(f >> seed >> gen)) return std::nullopt;
    if (gen != GEN_VERSION) return std::nullopt; // другая версия генерации
    sd.seed = seed;
    long long savedAt = 0;
    f >> savedAt;
    if (v3) {
        if (!(f >> tok) || tok != "name") return std::nullopt;
        std::getline(f, sd.name);
        if (!sd.name.empty() && sd.name.front() == ' ') sd.name.erase(0, 1);
    }
    if (!(f >> tok) || tok != "player") return std::nullopt;
    if (!(f >> sd.px >> sd.py >> sd.pz >> sd.yaw >> sd.pitch)) return std::nullopt;
    if (!(f >> tok) || tok != "mode") return std::nullopt;
    if (!(f >> sd.slot >> sd.creative)) return std::nullopt;
    if (!(f >> tok) || tok != "chot") return std::nullopt;
    for (int i = 0; i < HOTBAR_SIZE; i++)
        if (!(f >> sd.chot[i])) return std::nullopt;
    if (!(f >> tok) || tok != "inv") return std::nullopt;
    sd.inv.assign(INV_SIZE, Stack{});
    for (int i = 0; i < INV_SIZE; i++) {
        std::string e;
        if (!(f >> e)) return std::nullopt;
        if (e != "-") {
            int id = std::atoi(e.c_str());
            int cnt;
            if (!(f >> cnt)) return std::nullopt;
            if (id >= 0 && id < B_COUNT && cnt > 0 && cnt <= STACK_MAX) sd.inv[i] = {id, cnt};
        }
    }
    if (!(f >> tok) || tok != "drops") return std::nullopt;
    int nd;
    if (!(f >> nd)) return std::nullopt;
    for (int i = 0; i < nd && i < 200; i++) {
        DropRec d{};
        if (!(f >> d.id >> d.count >> d.x >> d.y >> d.z)) return std::nullopt;
        if (d.id >= 0 && d.id < B_COUNT && d.count > 0) sd.drops.push_back(d);
    }
    if (!(f >> tok) || tok != "sheep") return std::nullopt;
    int ns;
    if (!(f >> ns)) return std::nullopt;
    for (int i = 0; i < ns && i < 1000; i++) {
        SheepRec s{};
        if (!(f >> s.x >> s.y >> s.z >> s.yaw >> s.hp)) return std::nullopt;
        sd.sheep.push_back(s);
    }
    if (!(f >> tok) || tok != "chunks") return std::nullopt;
    int nc;
    if (!(f >> nc)) return std::nullopt;
    for (int i = 0; i < nc && i < 100000; i++) {
        if (!(f >> tok) || tok != "chunk") return std::nullopt;
        ChunkModRec r;
        size_t np;
        if (!(f >> r.cx >> r.cz >> np)) return std::nullopt;
        for (size_t k = 0; k < np; k++) {
            uint32_t v;
            if (!(f >> v)) return std::nullopt;
            r.pairs.push_back(v);
        }
        sd.chunks.push_back(std::move(r));
    }
    sd.ok = true;
    return sd;
}

void applyMods(World& world, const std::vector<ChunkModRec>& chunks) {
    for (const ChunkModRec& r : chunks) {
        world.ensureChunk(r.cx, r.cz);
        Chunk* c = world.chunkAt(r.cx, r.cz);
        if (!c) continue;
        for (size_t i = 0; i + 1 < r.pairs.size(); i += 2) {
            uint32_t idx = r.pairs[i], id = r.pairs[i + 1];
            if (idx < (uint32_t)CHUNK_CELLS && (id == 0 || id < B_COUNT)) c->data[idx] = (uint8_t)id;
        }
    }
    for (const ChunkModRec& r : chunks)
        world.relightAround(r.cx, r.cz);
}

void removeSaveFile(const std::string& path) { std::remove(path.c_str()); }

} // namespace bc

// ==================== src/main.cpp ====================
// Barnocraft — воксельная игра, порт веб-версии (three.js) на C++ + raylib.


#include <vector>
#include <set>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <fstream>
#include <algorithm>
#include <unordered_map>


using namespace bc;

static const char* WORLD_PREFIX = "world_";
static const char* LEGACY_SAVE = "barnocraft-save.txt";

enum MenuScreen { MENU_MAIN, MENU_WORLDS, MENU_NEW };

struct WorldInfo {
    std::string path, name;
    int seed = 0;
};

// читает только заголовок сейва, не загружая мир
static bool peekWorldInfo(const std::string& path, int& seed, std::string& name) {
    std::ifstream f(path);
    if (!f) return false;
    std::string tag;
    if (!(f >> tag)) return false;
    bool v3 = (tag == "BARCOSAVE3");
    if (!v3 && tag != "BARCOSAVE2") return false;
    std::string tok;
    int gen = -1;
    if (!(f >> tok) || tok != "meta") return false;
    if (!(f >> seed >> gen)) return false;
    if (gen != GEN_VERSION) return false;
    name.clear();
    if (v3 && (f >> tok) && tok == "name") {
        std::getline(f, name);
        if (!name.empty() && name.front() == ' ') name.erase(0, 1);
    }
    return true;
}

static std::vector<WorldInfo> scanWorlds() {
    std::vector<WorldInfo> out;
    FilePathList files = LoadDirectoryFiles(".");
    for (unsigned int i = 0; i < files.count; i++) {
        const char* p = files.paths[i];
        const char* base = strrchr(p, '/');
        base = base ? base + 1 : p;
        if (strncmp(base, WORLD_PREFIX, strlen(WORLD_PREFIX)) != 0) continue;
        if (!strstr(base, ".txt")) continue;
        WorldInfo wi;
        wi.path = p;
        peekWorldInfo(p, wi.seed, wi.name);
        out.push_back(std::move(wi));
    }
    UnloadDirectoryFiles(files);
    std::sort(out.begin(), out.end(),
              [](const WorldInfo& a, const WorldInfo& b) { return a.path < b.path; });
    return out;
}

static unsigned char c255(float v) { return (unsigned char)clamp255(v * 255.0f); }

// ---------- шрифт с кириллицей ----------
static Font loadGameFont(bool& cyr) {
    const char* candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Regular.ttf",
        "/usr/share/fonts/gsfonts/FreeSans.ttf",
    };
    static int codepoints[1200];
    int n = 0;
    for (int c = 32; c < 0x460 && n < 1200; c++) codepoints[n++] = c;
    for (const char* p : candidates) {
        if (FileExists(p)) {
            Font f = LoadFontEx(p, 28, codepoints, n);
            if (f.texture.id != 0) { cyr = true; return f; }
        }
    }
    cyr = false;
    return GetFontDefault();
}

static const char* TR(bool cyr, const char* ru, const char* en) { return cyr ? ru : en; }
static const char* blockName(bool cyr, int id) { return cyr ? BLOCKS[id].name : BLOCKS[id].nameEn; }

static void drawText(Font font, const char* s, float x, float y, float size, Color col) {
    DrawTextEx(font, s, {x, y}, size, 1.0f, col);
}

// Материалы нужны независимые: у каждого свой массив maps (иначе цвет-tint общий)
static Material makeMaterial(Texture2D tex) {
    Material def = LoadMaterialDefault();
    Material m = def;
    m.maps = (MaterialMap*)RL_MALLOC(MAX_MATERIAL_MAPS * sizeof(MaterialMap));
    memcpy(m.maps, def.maps, MAX_MATERIAL_MAPS * sizeof(MaterialMap));
    UnloadMaterial(def);
    SetMaterialTexture(&m, MATERIAL_MAP_DIFFUSE, tex);
    return m;
}

// ---------- меши чанков ----------
struct ChunkMeshes {
    std::vector<Mesh> opaque, trans;
    bool built = false;
};

static void uploadBufs(std::vector<Mesh>& dst, const std::vector<MeshBuf>& bufs) {
    for (Mesh& m : dst) UnloadMesh(m);
    dst.clear();
    for (const MeshBuf& b : bufs) {
        if (b.idx.empty()) continue;
        Mesh m{};
        size_t vc = b.vertexCount();
        m.vertexCount = (int)vc;
        m.triangleCount = (int)(b.idx.size() / 3);
        m.vertices = (float*)RL_MALLOC(b.pos.size() * sizeof(float));
        memcpy(m.vertices, b.pos.data(), b.pos.size() * sizeof(float));
        m.texcoords = (float*)RL_MALLOC(b.uv.size() * sizeof(float));
        memcpy(m.texcoords, b.uv.data(), b.uv.size() * sizeof(float));
        m.indices = (unsigned short*)RL_MALLOC(b.idx.size() * sizeof(uint16_t));
        memcpy(m.indices, b.idx.data(), b.idx.size() * sizeof(uint16_t));
        m.colors = (unsigned char*)RL_MALLOC(vc * 4);
        for (size_t i = 0; i < vc; i++) {
            unsigned char c = c255(b.col[i * 3]);
            m.colors[i * 4 + 0] = c;
            m.colors[i * 4 + 1] = c;
            m.colors[i * 4 + 2] = c;
            m.colors[i * 4 + 3] = 255;
        }
        UploadMesh(&m, false);
        dst.push_back(m);
    }
}

// единичный куб с затенением граней (для овец и предметов)
static Mesh makeShadedCube(bool textured, int tile = -1) {
    struct F { float v[4][3]; float shade; };
    static const F faces[6] = {
        {{{ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}}, 0.85f},
        {{{-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}}, 0.85f},
        {{{-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}}, 1.00f},
        {{{-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}}, 0.55f},
        {{{-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}}, 0.70f},
        {{{ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}}, 0.70f},
    };
    Mesh m{};
    int vc = 24;
    m.vertexCount = vc;
    m.triangleCount = 12;
    m.vertices = (float*)RL_MALLOC(vc * 3 * sizeof(float));
    m.texcoords = (float*)RL_MALLOC(vc * 2 * sizeof(float));
    m.colors = (unsigned char*)RL_MALLOC(vc * 4);
    m.indices = (unsigned short*)RL_MALLOC(36 * sizeof(uint16_t));
    const float eps = 0.0005f;
    int vi = 0, ii = 0;
    for (int f = 0; f < 6; f++) {
        float u0, v0, u1, v1;
        if (textured && tile >= 0) {
            u0 = (float)tile / TILE_COUNT + eps;
            u1 = (float)(tile + 1) / TILE_COUNT - eps;
            v0 = eps;      // низ тайла
            v1 = 1 - eps;  // верх тайла
        } else {
            u0 = v0 = u1 = v1 = 0.5f;
        }
        float uvs[4][2] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
        for (int i = 0; i < 4; i++) {
            m.vertices[vi * 3 + 0] = faces[f].v[i][0];
            m.vertices[vi * 3 + 1] = faces[f].v[i][1];
            m.vertices[vi * 3 + 2] = faces[f].v[i][2];
            m.texcoords[vi * 2 + 0] = uvs[i][0];
            m.texcoords[vi * 2 + 1] = uvs[i][1];
            unsigned char c = c255(faces[f].shade);
            m.colors[vi * 4 + 0] = c;
            m.colors[vi * 4 + 1] = c;
            m.colors[vi * 4 + 2] = c;
            m.colors[vi * 4 + 3] = 255;
            vi++;
        }
        uint16_t base = (uint16_t)(f * 4);
        m.indices[ii++] = base;
        m.indices[ii++] = (uint16_t)(base + 1);
        m.indices[ii++] = (uint16_t)(base + 2);
        m.indices[ii++] = base;
        m.indices[ii++] = (uint16_t)(base + 2);
        m.indices[ii++] = (uint16_t)(base + 3);
    }
    UploadMesh(&m, false);
    return m;
}

struct Rect {
    float x, y, w, h;
    bool contains(Vector2 p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};

struct InvLayout {
    Rect invSlots[INV_SIZE];
    Rect craftCells[CRAFT_CELLS];
    Rect craftOut;
    Rect recipeLines[RECIPE_COUNT];
    Rect palSlots[CREATIVE_COUNT];
    Rect palHotSlots[HOTBAR_SIZE];
};

int main() {
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Barnocraft");
    SetExitKey(KEY_NULL);
    SetWindowMinSize(960, 540);

    bool cyr = false;
    Font font = loadGameFont(cyr);

    Texture2D atlas = LoadTexture("textures.png");
    if (atlas.id == 0) {
        while (!WindowShouldClose()) {
            BeginDrawing();
            ClearBackground(Color{20, 20, 25, 255});
            drawText(font,
                     TR(cyr, "Нет файла textures.png — запустите: python3 make_textures.py",
                        "textures.png not found — run: python3 make_textures.py"),
                     40, (float)GetScreenHeight() / 2, 20, Color{255, 120, 120, 255});
            EndDrawing();
        }
        CloseWindow();
        return 1;
    }
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);

    Image whiteImg = GenImageColor(1, 1, WHITE);
    Texture2D texWhite = LoadTextureFromImage(whiteImg);
    UnloadImage(whiteImg);

    Material matOpaque = makeMaterial(atlas);
    Material matTrans = makeMaterial(atlas);
    Material matDrop = makeMaterial(atlas);
    Material matSheep = makeMaterial(texWhite);

    // ---------- состояние игры ----------
    World world;
    Player player;
    player.bind(&world);
    Inventory inv;
    bool creative = false;
    int creativeHot[HOTBAR_SIZE];
    for (int i = 0; i < HOTBAR_SIZE; i++) creativeHot[i] = CREATIVE_DEFAULT_HOT[i];
    int slot = 0;
    std::vector<Sheep> sheepList;
    std::vector<DroppedItem> drops;
    RNG spawnRng((u32)(time(nullptr) & 0xffffff) + 4242);

    // ---------- UI-состояние ----------
    std::string toast;
    float toastTimer = 0;
    std::string blockNameFlash;
    float nameTimer = 0;
    Inventory craftGrid(CRAFT_CELLS);
    Stack cursorStack;
    bool invOpen = false;
    bool locked = false;
    bool started = false;
    bool firstTipShown = false;
    std::string playText;

    // ---------- состояние меню/миров ----------
    bool inGame = false;
    bool paused = false;
    bool quit = false;
    MenuScreen menu = MENU_MAIN;
    std::string worldPath, worldName;
    std::vector<WorldInfo> worldsCache;
    bool worldsRescan = true;
    int worldsScroll = 0;
    int selectedWorld = -1;
    int deleteArm = -1;
    std::string newWorldName;
    float backspaceTimer = 0;

    auto setToast = [&](const char* s, float t) { toast = s; toastTimer = t; };


    // ---------- меши чанков (мир бесконечный: карта чанк -> меши) ----------
    std::unordered_map<uint64_t, ChunkMeshes> meshes;
    std::set<uint64_t> dirtyMeshes;
    auto rebuildChunkKey = [&](uint64_t k) {
        ChunkGeom geom = buildChunkGeom(world, keyCx(k), keyCz(k));
        ChunkMeshes& cm = meshes[k];
        uploadBufs(cm.opaque, geom.opaque);
        uploadBufs(cm.trans, geom.trans);
        cm.built = true;
    };
    auto unloadAllMeshes = [&]() {
        for (auto& kv : meshes) {
            for (Mesh& m : kv.second.opaque) UnloadMesh(m);
            for (Mesh& m : kv.second.trans) UnloadMesh(m);
        }
        meshes.clear();
        dirtyMeshes.clear();
    };
    auto buildMeshesAroundPlayer = [&]() {
        int pcx = (int)std::floor(player.pos.x) >> 4, pcz = (int)std::floor(player.pos.z) >> 4;
        for (int dz = -RENDER_RADIUS; dz <= RENDER_RADIUS; dz++)
            for (int dx = -RENDER_RADIUS; dx <= RENDER_RADIUS; dx++)
                rebuildChunkKey(chunkKey(pcx + dx, pcz + dz));
    };

    auto beginGame = [&](const std::string& path, const SaveData* sd, const std::string& name) {
        worldPath = path;
        worldName = name;
        world = World();
        player.bind(&world);
        inv = Inventory();
        creative = false;
        slot = 0;
        for (int i = 0; i < HOTBAR_SIZE; i++) creativeHot[i] = CREATIVE_DEFAULT_HOT[i];
        sheepList.clear();
        drops.clear();
        invOpen = false;
        paused = false;
        cursorStack = Stack{};
        craftGrid = Inventory(CRAFT_CELLS);
        blockNameFlash.clear();
        nameTimer = 0;
        if (sd) {
            g_seed = (u32)sd->seed;
            applyMods(world, sd->chunks);
            world.prepareArea((int)std::floor(sd->px) >> 4, (int)std::floor(sd->pz) >> 4);
            if (!player.collides(sd->px, sd->py, sd->pz)) {
                player.pos.x = sd->px;
                player.pos.y = sd->py;
                player.pos.z = sd->pz;
                player.yaw = sd->yaw;
                player.pitch = std::max(-1.55f, std::min(1.55f, sd->pitch));
            } else {
                player.spawn();
            }
            if (sd->slot >= 0 && sd->slot < HOTBAR_SIZE) slot = sd->slot;
            creative = sd->creative;
            bool chotOk = true;
            for (int i = 0; i < HOTBAR_SIZE; i++) {
                bool found = false;
                for (int k = 0; k < CREATIVE_COUNT; k++)
                    if ((int)CREATIVE_BLOCKS[k] == sd->chot[i]) { found = true; break; }
                if (!found) chotOk = false;
            }
            if (chotOk)
                for (int i = 0; i < HOTBAR_SIZE; i++) creativeHot[i] = sd->chot[i];
            for (int i = 0; i < INV_SIZE; i++) inv.slots[i] = sd->inv[i];
            for (const DropRec& d : sd->drops) {
                if (drops.size() >= 300) break;
                drops.push_back(DroppedItem(&world, d.id, std::min(d.count, STACK_MAX), d.x, d.y, d.z, 0, 0, 0));
            }
            int si = 0;
            for (const SheepRec& sr : sd->sheep) {
                sheepList.push_back(Sheep(&world, sr.x, sr.y, sr.z, RNG((u32)(std::fabs(sr.x * 13.7f + sr.z * 7.3f) * 1000.0f) + 7 + si++)));
                Sheep& sh = sheepList.back();
                if (std::isfinite(sr.yaw)) { sh.yaw = sr.yaw; sh.targetYaw = sr.yaw; }
                if (sr.hp > 0) sh.hp = sr.hp;
                for (int k = 0; k < 40 && sh.collides(sh.pos.x, sh.pos.y, sh.pos.z); k++) sh.pos.y += 0.5f;
            }
        } else {
            RNG sr((u32)time(nullptr) ^ 0x19D317u);
            g_seed = (u32)(sr.next() * 4294967296.0);
            world.prepareArea(0, 0);
            player.spawn();
            for (const Vec3f& p : findSheepSpawns(world, SHEEP_COUNT, spawnRng))
                sheepList.push_back(Sheep(&world, p.x, p.y, p.z));
        }
        unloadAllMeshes();
        buildMeshesAroundPlayer();
        inGame = true;
        paused = false;
        locked = false;
        started = false;
        playText = TR(cyr, "Нажмите, чтобы играть", "Click to play");
        if (!sd)
            saveGameFile(worldPath, world, player, sheepList, drops, inv, creative, creativeHot, slot, worldName);
    };

    auto setBlock = [&](int x, int y, int z, uint8_t id) {
        world.set(x, y, z, id);
        int cx = x >> 4, cz = z >> 4, lx = x & 15, lz = z & 15;
        dirtyMeshes.insert(chunkKey(cx, cz));
        if (lx == 0) dirtyMeshes.insert(chunkKey(cx - 1, cz));
        if (lx == CHUNK - 1) dirtyMeshes.insert(chunkKey(cx + 1, cz));
        if (lz == 0) dirtyMeshes.insert(chunkKey(cx, cz - 1));
        if (lz == CHUNK - 1) dirtyMeshes.insert(chunkKey(cx, cz + 1));
        for (uint64_t k : world.updateLight(x, z)) dirtyMeshes.insert(k);
        for (uint64_t k : dirtyMeshes)
            if (meshes.count(k)) rebuildChunkKey(k);
        dirtyMeshes.clear();
    };

    std::vector<Mesh> dropMeshes(B_COUNT);
    auto dropMeshFor = [&](int id) -> Mesh& {
        if (dropMeshes[id].vertexCount == 0) dropMeshes[id] = makeShadedCube(true, BLOCKS[id].side);
        return dropMeshes[id];
    };
    Mesh sheepBodyMesh = makeShadedCube(true, T_WOOL);
    Mesh sheepPartMesh = makeShadedCube(false);

    // ---------- действия ----------
    RayHit hit{};
    bool hasHit = false;
    const Sheep* sheepTarget = nullptr;

    auto updateHit = [&]() {
        Vec3f eye = player.eye(), dir = player.lookDir();
        hasHit = raycastVoxels(world, eye, dir, REACH, hit);
        sheepTarget = nullptr;
        float best = hasHit ? hit.dist : REACH;
        for (const Sheep& sh : sheepList) {
            float minV[3] = {sh.pos.x - SHEEP_HALF_W, sh.pos.y, sh.pos.z - SHEEP_HALF_W};
            float maxV[3] = {sh.pos.x + SHEEP_HALF_W, sh.pos.y + SHEEP_H, sh.pos.z + SHEEP_HALF_W};
            float t = rayAABB(eye, dir, minV, maxV, best);
            if (t >= 0 && t < best) { best = t; sheepTarget = &sh; }
        }
    };

    auto addDrop = [&](int id, int count, float x, float y, float z, float vx, float vy, float vz) {
        if (drops.size() >= 300) drops.erase(drops.begin());
        drops.push_back(DroppedItem(&world, id, count, x, y, z, vx, vy, vz));
    };
    auto spawnDrop = [&](int id, int count, float x, float y, float z) {
        addDrop(id, count, x, y, z, ((float)std::rand() / RAND_MAX - 0.5f) * 2.2f, 3.0f,
                ((float)std::rand() / RAND_MAX - 0.5f) * 2.2f);
    };

    auto selectedName = [&]() -> const char* {
        Stack st = creative ? Stack{creativeHot[slot], 1} : inv.slots[slot];
        return st ? blockName(cyr, st.id) : "";
    };
    auto flashName = [&](const char* s) { blockNameFlash = s; nameTimer = 1.5f; };

    auto primaryAction = [&]() {
        if (sheepTarget) {
            Sheep* target = (Sheep*)sheepTarget;
            if (!target->hit(player.pos.x, player.pos.z)) {
                if (!creative)
                    spawnDrop(B_WOOL, 1 + (std::rand() % 2), target->pos.x, target->pos.y + 0.4f, target->pos.z);
                for (size_t i = 0; i < sheepList.size(); i++)
                    if (&sheepList[i] == target) { sheepList.erase(sheepList.begin() + i); break; }
            }
            sheepTarget = nullptr;
            return;
        }
        if (!hasHit) return;
        int id = world.get(hit.x, hit.y, hit.z);
        if (id == B_AIR || !BLOCKS[id].breakable) return;
        setBlock(hit.x, hit.y, hit.z, B_AIR);
        if (!creative) spawnDrop(id, 1, hit.x + 0.5f, hit.y + 0.1f, hit.z + 0.5f);
        int above = world.get(hit.x, hit.y + 1, hit.z); // факел без опоры не держится
        if (above != B_AIR && BLOCKS[above].needsSupport) {
            setBlock(hit.x, hit.y + 1, hit.z, B_AIR);
            if (!creative) spawnDrop(above, 1, hit.x + 0.5f, hit.y + 1.1f, hit.z + 0.5f);
        }
    };

    auto secondaryAction = [&]() {
        if (sheepTarget || !hasHit) return;
        int id;
        if (creative) id = creativeHot[slot];
        else {
            Stack st = inv.slots[slot];
            if (!st) return;
            id = st.id;
        }
        int tx = hit.x + hit.normal[0], ty = hit.y + hit.normal[1], tz = hit.z + hit.normal[2];
        if (!placementOk(world, id, tx, ty, tz)) {
            if (BLOCKS[id].needsSupport && world.inBounds(tx, ty, tz) && world.get(tx, ty, tz) == B_AIR)
                setToast(TR(cyr, "Факел ставится только на твёрдый блок", "Torches need a solid block below"), 1.6f);
            return;
        }
        if (isSolidId(id) && player.overlapsBlock(tx, ty, tz)) return;
        bool overlapsSheep = false;
        for (const Sheep& sh : sheepList) {
            if (sh.pos.x + SHEEP_HALF_W > tx && sh.pos.x - SHEEP_HALF_W < tx + 1 &&
                sh.pos.y + SHEEP_H > ty && sh.pos.y < ty + 1 &&
                sh.pos.z + SHEEP_HALF_W > tz && sh.pos.z - SHEEP_HALF_W < tz + 1) {
                overlapsSheep = true;
                break;
            }
        }
        if (isSolidId(id) && overlapsSheep) return;
        setBlock(tx, ty, tz, (uint8_t)id);
        if (!creative) {
            Stack& st = inv.slots[slot];
            st.count--;
            if (st.count <= 0) inv.slots[slot] = Stack{};
        }
    };

    // ---------- сохранения ----------
    float autosaveTimer = 0;
    auto saveGame = [&](bool silent) {
        if (!started || worldPath.empty()) return;
        if (saveGameFile(worldPath, world, player, sheepList, drops, inv, creative, creativeHot, slot, worldName)) {
            if (!silent) setToast(TR(cyr, "Игра сохранена", "Game saved"), 1.8f);
        }
    };

    auto openInventory = [&]() {
        invOpen = true;
        cursorStack = Stack{};
        EnableCursor();
    };
    auto closeInventory = [&](bool relock) {
        auto giveBack = [&](Stack st) {
            if (!st) return;
            int left = inv.add(st.id, st.count);
            if (left > 0) spawnDrop(st.id, left, player.pos.x, player.pos.y + 1, player.pos.z);
        };
        giveBack(cursorStack);
        cursorStack = Stack{};
        for (Stack& st : craftGrid.slots) giveBack(st);
        craftGrid = Inventory(CRAFT_CELLS);
        invOpen = false;
        if (relock) {
            DisableCursor();
            locked = true;
        } else {
            locked = false;
            playText = TR(cyr, "Нажмите, чтобы продолжить", "Click to continue");
            saveGame(true);
        }
    };

    auto selectSlot = [&](int i) { slot = i; flashName(selectedName()); };

    auto exitToMenu = [&]() {
        saveGame(true);
        unloadAllMeshes();
        sheepList.clear();
        drops.clear();
        inGame = false;
        paused = false;
        invOpen = false;
        started = false;
        EnableCursor();
        menu = MENU_MAIN;
        worldsRescan = true;
        selectedWorld = -1;
        deleteArm = -1;
    };

    auto nextWorldPath = [&]() {
        for (int n = 1; n <= 999; n++) {
            std::string p = std::string(WORLD_PREFIX) + std::to_string(n) + ".txt";
            if (!FileExists(p.c_str())) return p;
        }
        return std::string(WORLD_PREFIX) + "999.txt";
    };

    auto drawButton = [&](Rect r, const char* label, bool danger) {
        Vector2 mp = GetMousePosition();
        bool hov = r.contains(mp);
        Color bg = hov ? (danger ? Color{120, 40, 40, 240} : Color{60, 110, 60, 240})
                       : (danger ? Color{70, 30, 30, 220} : Color{35, 60, 35, 220});
        DrawRectangleRec({r.x, r.y, r.w, r.h}, bg);
        DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, 2, hov ? WHITE : Color{130, 130, 140, 255});
        Vector2 ts = MeasureTextEx(font, label, 20, 1.0f);
        drawText(font, label, r.x + r.w / 2 - ts.x / 2, r.y + r.h / 2 - ts.y / 2, 20, WHITE);
        return hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    };
    auto button = [&](float x, float y, float w, float h, const char* label, bool danger = false) {
        return drawButton(Rect{x, y, w, h}, label, danger);
    };

    // ---------- раскладка инвентаря ----------
    constexpr float CELL = 52, GAP = 4;
    auto computeLayout = [&](InvLayout& L) {
        int sw = GetScreenWidth(), shh = GetScreenHeight();
        if (!creative) {
            float pw = 18 + 9 * (CELL + GAP) + 24 + 250 + 18;
            float ph = 44 + 3 * (CELL + GAP) + 12 + CELL + 18;
            float px = (sw - pw) / 2, py = (shh - ph) / 2;
            float gx = px + 18, gy = py + 44;
            for (int row = 0; row < 3; row++)
                for (int col = 0; col < 9; col++) {
                    int i = HOTBAR_SIZE + row * 9 + col;
                    L.invSlots[i] = {gx + col * (CELL + GAP), gy + row * (CELL + GAP), CELL, CELL};
                }
            float hy = gy + 3 * (CELL + GAP) + 12;
            for (int i = 0; i < HOTBAR_SIZE; i++)
                L.invSlots[i] = {gx + i * (CELL + GAP), hy, CELL, CELL};
            float rx = gx + 9 * (CELL + GAP) + 24;
            for (int i = 0; i < 2; i++)
                for (int j = 0; j < 2; j++)
                    L.craftCells[i * 2 + j] = {rx + j * (CELL + GAP), gy + i * (CELL + GAP), CELL, CELL};
            L.craftOut = {rx + 2 * (CELL + GAP) + 44, gy + (CELL + GAP) / 2, CELL, CELL};
            for (int k = 0; k < RECIPE_COUNT; k++)
                L.recipeLines[k] = {rx, gy + 2 * (CELL + GAP) + 22 + k * 24.0f, 240, 22};
        } else {
            float pw = 18 + 9 * (CELL + GAP) + 18;
            float ph = 40 + 2 * (CELL + GAP) + 14 + CELL + 18;
            float px = (sw - pw) / 2, py = (shh - ph) / 2;
            float gx = px + 18, gy = py + 40;
            for (int k = 0; k < CREATIVE_COUNT; k++) {
                int col = k % 9, row = k / 9;
                L.palSlots[k] = {gx + col * (CELL + GAP), gy + row * (CELL + GAP), CELL, CELL};
            }
            float hy = gy + 2 * (CELL + GAP) + 14;
            for (int i = 0; i < HOTBAR_SIZE; i++)
                L.palHotSlots[i] = {gx + i * (CELL + GAP), hy, CELL, CELL};
        }
    };

    auto recipeText = [&](int k, char* buf, size_t n) {
        const Recipe& r = RECIPES[k];
        std::string s = std::to_string(r.n) + "x " + blockName(cyr, r.out) + "  <-  ";
        int need[32] = {0};
        int order[32], no = 0;
        for (int j = 0; j < r.ning; j++) {
            int id = r.ing[j];
            if (need[id] == 0) order[no++] = id;
            need[id]++;
        }
        for (int j = 0; j < no; j++) {
            if (j) s += " + ";
            if (need[order[j]] > 1) s += std::to_string(need[order[j]]) + "x ";
            s += blockName(cyr, order[j]);
        }
        snprintf(buf, n, "%s", s.c_str());
    };

    auto recipeAvailable = [&](int k) {
        const Recipe& r = RECIPES[k];
        int need[32] = {0};
        for (int j = 0; j < r.ning; j++) need[r.ing[j]]++;
        for (int id = 0; id < 32; id++)
            if (need[id] > 0 && inv.count(id) + craftGrid.count(id) < need[id]) return false;
        return true;
    };

    auto drawSlot = [&](Rect r, const Stack& st, bool active, const char* label) {
        Color bg = active ? Color{90, 90, 90, 210} : Color{30, 30, 30, 200};
        Color border = active ? WHITE : Color{85, 85, 85, 255};
        DrawRectangleRec({r.x, r.y, r.w, r.h}, bg);
        DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, active ? 3.0f : 2.0f, border);
        if (st) {
            int tile = BLOCKS[st.id].side;
            Rectangle src = {(float)tile * TILE_SIZE, 0, TILE_SIZE, TILE_SIZE};
            Rectangle dst = {r.x + r.w / 2 - 18, r.y + r.h / 2 - 18, 36, 36};
            DrawTexturePro(atlas, src, dst, {0, 0}, 0, WHITE);
            if (st.count > 1) {
                char cnt[16];
                snprintf(cnt, sizeof cnt, "%d", st.count);
                drawText(font, cnt, r.x + r.w - 24, r.y + r.h - 20, 13, WHITE);
            }
        }
        if (label && label[0]) drawText(font, label, r.x + 3, r.y + 1, 12, WHITE);
    };

    // клики в открытом инвентаре
    auto handleInventoryInput = [&]() {
        InvLayout L;
        computeLayout(L);
        Vector2 mp = GetMousePosition();
        bool left = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        bool right = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        if (!left && !right) return;
        if (!creative) {
            for (int i = 0; i < INV_SIZE; i++)
                if (L.invSlots[i].contains(mp)) {
                    cursorStack = inv.clickSlot(i, cursorStack, right);
                    return;
                }
            for (int i = 0; i < CRAFT_CELLS; i++)
                if (L.craftCells[i].contains(mp)) {
                    cursorStack = craftGrid.clickSlot(i, cursorStack, right);
                    return;
                }
            if (L.craftOut.contains(mp)) {
                takeCraftResult(craftGrid.slots, cursorStack);
                return;
            }
            for (int k = 0; k < RECIPE_COUNT; k++)
                if (L.recipeLines[k].contains(mp)) {
                    FillResult fr = fillRecipe(craftGrid.slots, inv, RECIPES[k]);
                    if (!fr.ok) {
                        if (fr.missingId == 0)
                            setToast(TR(cyr, "Нет места в инвентаре", "Inventory is full"), 1.8f);
                        else
                            setToast((std::string(TR(cyr, "Не хватает: ", "Missing: ")) +
                                      blockName(cyr, fr.missingId)).c_str(), 1.8f);
                    }
                    return;
                }
        } else {
            for (int k = 0; k < CREATIVE_COUNT; k++)
                if (L.palSlots[k].contains(mp)) {
                    creativeHot[slot] = CREATIVE_BLOCKS[k];
                    return;
                }
            for (int i = 0; i < HOTBAR_SIZE; i++)
                if (L.palHotSlots[i].contains(mp)) {
                    slot = i;
                    return;
                }
        }
    };

    // ---------- главный цикл ----------
    const float BASE_FOV = 75.0f, ZOOM_FOV = 28.0f;
    Camera3D camera{};
    camera.up = {0, 1, 0};
    camera.projection = CAMERA_PERSPECTIVE;
    camera.fovy = BASE_FOV;
    float fov = BASE_FOV;
    float actionTimer = 0;
    float clockTime = 0;
    float sheepTimer = 0;
    bool attacking = false;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        clockTime += dt;
        if (toastTimer > 0) toastTimer -= dt;
        if (nameTimer > 0) nameTimer -= dt;

        if (inGame) {
            if (IsKeyPressed(KEY_E)) {
                if (invOpen) closeInventory(true);
                else if (locked && !paused) openInventory();
            }
            if (IsKeyPressed(KEY_G) && locked && !paused) {
                creative = !creative;
                setToast(creative ? TR(cyr, "Творческий режим", "Creative mode")
                                  : TR(cyr, "Режим выживания", "Survival mode"), 1.8f);
            }
            if (IsKeyPressed(KEY_F5) && locked && !paused) saveGame(false);

            if (IsKeyPressed(KEY_ESCAPE)) {
                if (invOpen) closeInventory(false);
                else if (locked && !paused) {
                    paused = true;
                    EnableCursor();
                    saveGame(true);
                } else if (paused) {
                    paused = false;
                    locked = true;
                    DisableCursor();
                }
            }

            if (!locked && !invOpen && !paused) {
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    DisableCursor();
                    locked = true;
                    started = true;
                    if (!firstTipShown) {
                        firstTipShown = true;
                        setToast(TR(cyr,
                                    "Ударь дерево: брёвна -> доски -> факелы. G — творческий режим, Esc — пауза",
                                    "Punch a tree: logs -> planks -> torches. G = creative, Esc = pause"), 8.0f);
                    }
                }
            }
        }

        if (inGame && locked && !invOpen && !paused) {
            // стриминг мира: догенерация чанков вокруг игрока (по 2 за кадр)
            int pcxs = (int)std::floor(player.pos.x) >> 4, pczs = (int)std::floor(player.pos.z) >> 4;
            world.generateAround(pcxs, pczs, 2, &dirtyMeshes);

            Vector2 md = GetMouseDelta();
            player.yaw -= md.x * 0.0022f;
            player.pitch -= md.y * 0.0022f;
            float lim = (float)M_PI / 2 - 0.01f;
            player.pitch = std::max(-lim, std::min(lim, player.pitch));

            PlayerInput pin;
            pin.fwd = IsKeyDown(KEY_W);
            pin.back = IsKeyDown(KEY_S);
            pin.left = IsKeyDown(KEY_A);
            pin.right = IsKeyDown(KEY_D);
            pin.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            pin.jump = IsKeyDown(KEY_SPACE);
            player.update(dt, pin);

            for (Sheep& sh : sheepList) sh.update(dt);

            for (size_t i = 0; i < drops.size();) {
                DroppedItem& d = drops[i];
                d.update(dt);
                d.age += dt;
                if (d.age > 300) { drops.erase(drops.begin() + i); continue; }
                float dx = d.pos.x - player.pos.x;
                float dy = d.pos.y - player.pos.y;
                float dz = d.pos.z - player.pos.z;
                if (dy > -0.2f && dy < 1.8f && dx * dx + dz * dz < 2.25f) {
                    int left = inv.add(d.id, d.count);
                    if (left < d.count) {
                        flashName(blockName(cyr, d.id));
                        if (left > 0) d.count = left;
                        else { drops.erase(drops.begin() + i); continue; }
                    }
                }
                i++;
            }

            sheepTimer += dt;
            if (sheepTimer >= 8) {
                sheepTimer = 0;
                if ((int)sheepList.size() < SHEEP_MIN) {
                    Vec3f p;
                    if (findSheepSpawnNear(world, player.pos.x, player.pos.z, spawnRng, 14, 34, p))
                        sheepList.push_back(Sheep(&world, p.x, p.y, p.z, spawnRng));
                }
            }

            updateHit();
            bool lmb = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
            bool rmb = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
            bool pressL = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            bool pressR = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
            actionTimer -= dt;
            if (pressL || pressR) {
                if (lmb) primaryAction();
                else secondaryAction();
                attacking = lmb;
                actionTimer = 0.25f;
            } else if ((lmb || rmb) && actionTimer <= 0) {
                if (lmb) primaryAction();
                else secondaryAction();
                attacking = lmb;
                actionTimer = attacking ? 0.45f : 0.18f;
            }

            autosaveTimer += dt;
            if (autosaveTimer >= 20) {
                autosaveTimer = 0;
                if (saveGameFile(worldPath, world, player, sheepList, drops, inv, creative, creativeHot, slot, worldName))
                    setToast(TR(cyr, "Автосохранение", "Autosaved"), 1.5f);
            }

            float wheel = GetMouseWheelMove();
            if (wheel != 0) selectSlot((slot + (wheel > 0 ? -1 : 1) + HOTBAR_SIZE) % HOTBAR_SIZE);
            for (int k = 0; k < HOTBAR_SIZE; k++)
                if (IsKeyPressed(KEY_ONE + k)) selectSlot(k);
        }

        if (inGame && invOpen) handleInventoryInput();
        if (inGame) updateHit();

        // ---------- перестройка мешей чанков ----------
        int pcxm = (int)std::floor(player.pos.x) >> 4, pczm = (int)std::floor(player.pos.z) >> 4;
        if (inGame) {
            int rebuilt = 0;
            for (auto it = dirtyMeshes.begin(); it != dirtyMeshes.end();) {
                uint64_t k = *it;
                if (meshes.count(k)) {
                    if (rebuilt >= 8) break;
                    rebuildChunkKey(k);
                    rebuilt++;
                }
                it = dirtyMeshes.erase(it);
            }
            int builtNew = 0;
            for (int r = 0; r <= RENDER_RADIUS && builtNew < 2; r++)
                for (int dz = -r; dz <= r && builtNew < 2; dz++)
                    for (int dx = -r; dx <= r && builtNew < 2; dx++) {
                        if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                        uint64_t k = chunkKey(pcxm + dx, pczm + dz);
                        if (meshes.count(k) || !world.hasChunk(pcxm + dx, pczm + dz)) continue;
                        rebuildChunkKey(k);
                        builtNew++;
                    }
            for (auto it = meshes.begin(); it != meshes.end();) {
                int dx = keyCx(it->first) - pcxm, dz = keyCz(it->first) - pczm;
                if (std::max(std::abs(dx), std::abs(dz)) > RENDER_RADIUS + 1) {
                    for (Mesh& m : it->second.opaque) UnloadMesh(m);
                    for (Mesh& m : it->second.trans) UnloadMesh(m);
                    it = meshes.erase(it);
                } else it++;
            }
        }

        if (inGame) {
            Vec3f eye = player.eye(), dir = player.lookDir();
            float targetFov = IsKeyDown(KEY_C) ? ZOOM_FOV : BASE_FOV;
            fov += (targetFov - fov) * std::min(1.0f, dt * 14);
            camera.position = {eye.x, eye.y, eye.z};
            camera.target = {eye.x + dir.x, eye.y + dir.y, eye.z + dir.z};
            camera.fovy = fov;
        }

        // ---------- 3D ----------
        ClearBackground(Color{0x87, 0xce, 0xeb, 255});
        if (inGame) BeginMode3D(camera);

        for (auto& kv : meshes)
            for (const Mesh& m : kv.second.opaque)
                DrawMesh(m, matOpaque, MatrixIdentity());

        rlDisableDepthMask();
        for (auto& kv : meshes)
            for (const Mesh& m : kv.second.trans)
                DrawMesh(m, matTrans, MatrixIdentity());
        rlEnableDepthMask();

        for (const DroppedItem& d : drops) {
            Mesh& m = dropMeshFor(d.id);
            float bob = std::sin(clockTime * 2.5f + d.phase) * 0.06f;
            float br = world.brightness(d.pos.x, d.pos.y + 0.2f, d.pos.z);
            Matrix S = MatrixScale(0.28f, 0.28f, 0.28f);
            Matrix R = MatrixRotateY(clockTime * 1.5f + d.phase);
            Matrix T = MatrixTranslate(d.pos.x, d.pos.y + 0.2f + bob, d.pos.z);
            Matrix M = MatrixMultiply(MatrixMultiply(S, R), T);
            unsigned char c = c255(br);
            matDrop.maps[MATERIAL_MAP_DIFFUSE].color = Color{c, c, c, 255};
            DrawMesh(m, matDrop, M);
        }

        for (Sheep& sh : sheepList) {
            float br = world.brightness(sh.pos.x, sh.pos.y + 0.6f, sh.pos.z);
            sh.visBr = sh.visBr < 0 ? br : sh.visBr + (br - sh.visBr) * std::min(1.0f, dt * 8);
            unsigned char c = c255(sh.visBr);
            Color tint = sh.hurt > 0 ? Color{255, (unsigned char)(c * 0.45f), (unsigned char)(c * 0.45f), 255}
                                     : Color{c, c, c, 255};
            Matrix base = MatrixMultiply(MatrixTranslate(sh.pos.x, sh.pos.y, sh.pos.z), MatrixRotateY(sh.yaw));

            matSheep.maps[MATERIAL_MAP_DIFFUSE].color = tint;
            DrawMesh(sheepBodyMesh, matSheep,
                     MatrixMultiply(base, MatrixMultiply(MatrixTranslate(0, 0.78f, 0), MatrixScale(0.8f, 0.62f, 1.0f))));
            Color white = Color{c, c, c, 255};
            matSheep.maps[MATERIAL_MAP_DIFFUSE].color = white;
            DrawMesh(sheepPartMesh, matSheep,
                     MatrixMultiply(base, MatrixMultiply(MatrixTranslate(0, 1.0f, -0.62f), MatrixScale(0.42f, 0.42f, 0.42f))));
            matSheep.maps[MATERIAL_MAP_DIFFUSE].color = Color{30, 30, 30, 255};
            for (int e = 0; e < 2; e++) {
                Matrix em = MatrixMultiply(base,
                    MatrixMultiply(MatrixTranslate(e == 0 ? -0.1f : 0.1f, 1.05f, -0.845f),
                                   MatrixScale(0.07f, 0.07f, 0.03f)));
                DrawMesh(sheepPartMesh, matSheep, em);
            }
            matSheep.maps[MATERIAL_MAP_DIFFUSE].color = white;
            float amp = std::min(1.0f, sh.speed / 1.5f) * 0.7f;
            for (int i = 0; i < 4; i++) {
                float ang = std::sin(sh.walkPhase + ((i == 1 || i == 2) ? (float)M_PI : 0.0f)) * amp;
                float lx = (i % 2 == 0) ? -0.22f : 0.22f;
                float lz = (i < 2) ? -0.32f : 0.32f;
                Matrix lm = MatrixMultiply(base,
                    MatrixMultiply(MatrixTranslate(lx, 0.45f, lz),
                        MatrixMultiply(MatrixRotateX(ang),
                            MatrixMultiply(MatrixTranslate(0, -0.225f, 0), MatrixScale(0.16f, 0.45f, 0.16f)))));
                DrawMesh(sheepPartMesh, matSheep, lm);
            }
        }

        if (hasHit && !sheepTarget)
            DrawCubeWires({hit.x + 0.5f, hit.y + 0.5f, hit.z + 0.5f}, 1.004f, 1.004f, 1.004f, BLACK);

        if (inGame) EndMode3D();

        // ---------- 2D UI ----------
        int sw = GetScreenWidth(), shh = GetScreenHeight();

        if (inGame && locked && !invOpen && !paused) {
            DrawRectangle(sw / 2 - 9, shh / 2 - 1, 18, 2, Color{255, 255, 255, 180});
            DrawRectangle(sw / 2 - 1, shh / 2 - 9, 2, 18, Color{255, 255, 255, 180});
        }

        if (inGame) {
            const float HS = 56, HG = 6;
            float total = HOTBAR_SIZE * HS + (HOTBAR_SIZE - 1) * HG;
            float hx = (sw - total) / 2, hy = shh - HS - 12;
            for (int i = 0; i < HOTBAR_SIZE; i++) {
                bool act = i == slot;
                Stack st = creative ? Stack{creativeHot[i], 1} : inv.slots[i];
                Rect r{hx + i * (HS + HG), hy + (act ? -4.0f : 0.0f), HS, HS};
                drawSlot(r, st, act, nullptr);
                char num[4];
                snprintf(num, sizeof num, "%d", i + 1);
                drawText(font, num, r.x + 3, r.y + 1, 12, Color{255, 255, 255, 160});
            }
            if (nameTimer > 0 && !blockNameFlash.empty()) {
                float a = std::min(1.0f, nameTimer / 0.4f);
                float fs = 20;
                Vector2 ts = MeasureTextEx(font, blockNameFlash.c_str(), fs, 1.0f);
                drawText(font, blockNameFlash.c_str(), sw / 2 - ts.x / 2 + 1, hy - 34 + 1, fs,
                         Color{0, 0, 0, (unsigned char)(200 * a)});
                drawText(font, blockNameFlash.c_str(), sw / 2 - ts.x / 2, hy - 34, fs,
                         Color{255, 255, 255, (unsigned char)(255 * a)});
            }
        }

        if (inGame) {
            char b[192];
            snprintf(b, sizeof b, "%d FPS | %s", GetFPS(),
                     creative ? TR(cyr, "Творческий", "Creative") : TR(cyr, "Выживание", "Survival"));
            drawText(font, b, 11, 11, 16, BLACK);
            drawText(font, b, 10, 10, 16, WHITE);
            snprintf(b, sizeof b, "XYZ: %.1f / %.1f / %.1f", player.pos.x, player.pos.y, player.pos.z);
            drawText(font, b, 11, 31, 16, BLACK);
            drawText(font, b, 10, 30, 16, WHITE);
            if (hasHit)
                snprintf(b, sizeof b, "%s: %s", TR(cyr, "Цель", "Target"), blockName(cyr, world.get(hit.x, hit.y, hit.z)));
            else
                snprintf(b, sizeof b, "%s: -", TR(cyr, "Цель", "Target"));
            drawText(font, b, 11, 51, 16, BLACK);
            drawText(font, b, 10, 50, 16, WHITE);
            int L = world.lightAt((int)player.pos.x, (int)(player.pos.y + 1), (int)player.pos.z);
            snprintf(b, sizeof b, "%s: %d/15 | %s: %d | %s: %d", TR(cyr, "Свет", "Light"), L,
                     TR(cyr, "Овец", "Sheep"), (int)sheepList.size(),
                     TR(cyr, "Чанков", "Chunks"), (int)world.chunkCount());
            drawText(font, b, 11, 71, 16, BLACK);
            drawText(font, b, 10, 70, 16, WHITE);
        }

        if (inGame && invOpen) {
            InvLayout L;
            computeLayout(L);
            if (!creative) {
                float pw = 18 + 9 * (CELL + GAP) + 24 + 250 + 18;
                float ph = 44 + 3 * (CELL + GAP) + 12 + CELL + 18;
                float px = (sw - pw) / 2, py = (shh - ph) / 2;
                DrawRectangle(px, py, pw, ph, Color{20, 20, 25, 235});
                DrawRectangleLinesEx({px, py, pw, ph}, 2, Color{120, 120, 130, 255});
                drawText(font, TR(cyr, "Инвентарь и крафт", "Inventory & Crafting"), px + 18, py + 12, 20, WHITE);
                for (int i = HOTBAR_SIZE; i < INV_SIZE; i++)
                    drawSlot(L.invSlots[i], inv.slots[i], false, nullptr);
                for (int i = 0; i < HOTBAR_SIZE; i++)
                    drawSlot(L.invSlots[i], inv.slots[i], i == slot, nullptr);
                for (int i = 0; i < CRAFT_CELLS; i++)
                    drawSlot(L.craftCells[i], craftGrid.slots[i], false, nullptr);
                const Recipe* mr = matchRecipe(craftGrid.slots);
                drawSlot(L.craftOut, mr ? Stack{mr->out, mr->n} : Stack{}, false, nullptr);
                drawText(font, "->", L.craftOut.x - 42, L.craftOut.y + 14, 22, WHITE);
                drawText(font, TR(cyr, "Рецепты (клик — разложить):", "Recipes (click to fill):"),
                         L.recipeLines[0].x, L.recipeLines[0].y - 24, 14, Color{200, 200, 200, 255});
                Vector2 mp = GetMousePosition();
                for (int k = 0; k < RECIPE_COUNT; k++) {
                    char rb[192];
                    recipeText(k, rb, sizeof rb);
                    bool av = recipeAvailable(k);
                    bool hov = L.recipeLines[k].contains(mp);
                    if (hov)
                        DrawRectangleRec({L.recipeLines[k].x, L.recipeLines[k].y, L.recipeLines[k].w, L.recipeLines[k].h},
                                         Color{255, 255, 255, 25});
                    Color col = hov ? Color{255, 255, 180, 255}
                                    : av ? Color{140, 220, 140, 255} : Color{150, 150, 150, 200};
                    drawText(font, rb, L.recipeLines[k].x, L.recipeLines[k].y, 14, col);
                }
            } else {
                float pw = 18 + 9 * (CELL + GAP) + 18;
                float ph = 40 + 2 * (CELL + GAP) + 14 + CELL + 18;
                float px = (sw - pw) / 2, py = (shh - ph) / 2;
                DrawRectangle(px, py, pw, ph, Color{20, 20, 25, 235});
                DrawRectangleLinesEx({px, py, pw, ph}, 2, Color{120, 120, 130, 255});
                drawText(font, TR(cyr, "Творческий режим", "Creative mode"), px + 18, py + 10, 20, WHITE);
                for (int k = 0; k < CREATIVE_COUNT; k++)
                    drawSlot(L.palSlots[k], Stack{CREATIVE_BLOCKS[k], 1}, false, nullptr);
                for (int i = 0; i < HOTBAR_SIZE; i++)
                    drawSlot(L.palHotSlots[i], Stack{creativeHot[i], 1}, i == slot, nullptr);
            }
            if (cursorStack) {
                Vector2 mp = GetMousePosition();
                drawSlot({mp.x - 18, mp.y - 18, 36, 36}, cursorStack, false, nullptr);
            }
        }

        if (!inGame) {
            float mw = 560, mh = 420;
            float mx = (sw - mw) / 2, my = (shh - mh) / 2;
            DrawRectangle(0, 0, (float)sw, (float)shh, Color{0, 0, 0, 90});
            DrawRectangle(mx, my, mw, mh, Color{15, 15, 20, 240});
            DrawRectangleLinesEx({mx, my, mw, mh}, 2, Color{130, 130, 140, 255});
            float fs = 40;
            Vector2 ts = MeasureTextEx(font, "BARCOCRAFT", fs, 1.0f);
            drawText(font, "BARCOCRAFT", mx + mw / 2 - ts.x / 2, my + 16, fs, Color{120, 220, 120, 255});
            float bx = mx + 40, bw = mw - 80;
            if (menu == MENU_MAIN) {
                if (button(bx, my + 96, bw, 46, TR(cyr, "Играть", "Play")))
                    menu = MENU_WORLDS;
                if (button(bx, my + 152, bw, 46, TR(cyr, "Новый мир", "New world"))) {
                    menu = MENU_NEW;
                    newWorldName.clear();
                }
                if (button(bx, my + 208, bw, 46, TR(cyr, "Выход", "Quit"), true))
                    quit = true;
                const char* rows[] = {
                    TR(cyr, "WASD — движение, Shift — бег, Space — прыжок", "WASD — move, Shift — sprint, Space — jump"),
                    TR(cyr, "ЛКМ — копать/бить, ПКМ — ставить блок", "LMB — mine/punch, RMB — place block"),
                    TR(cyr, "Колесо или 1–9 — слот, C — зум (зажать)", "Wheel or 1–9 — hotbar slot, C — zoom (hold)"),
                    TR(cyr, "E — инвентарь и крафт, G — творческий режим", "E — inventory & crafting, G — creative mode"),
                    TR(cyr, "Esc — пауза: продолжить / сохранить / в меню", "Esc — pause: resume / save / main menu"),
                    TR(cyr, "Мир бесконечный — чанки генерируются на ходу", "The world is endless — chunks stream in as you walk"),
                };
                float ry = my + 274;
                for (const char* row : rows) {
                    drawText(font, row, mx + 26, ry, 15, Color{190, 190, 200, 255});
                    ry += 22;
                }
            } else if (menu == MENU_WORLDS) {
                drawText(font, TR(cyr, "Выбор мира", "Select world"), mx + 40, my + 74, 22, WHITE);
                if (worldsRescan) {
                    worldsCache = scanWorlds();
                    worldsRescan = false;
                    worldsScroll = 0;
                    selectedWorld = -1;
                    deleteArm = -1;
                }
                bool hasLegacy = worldsCache.empty() && FileExists(LEGACY_SAVE);
                int total = (int)worldsCache.size() + (hasLegacy ? 1 : 0);
                if (total == 0) {
                    drawText(font, TR(cyr, "Миров пока нет — создайте новый", "No worlds yet — create a new one"),
                             mx + 40, my + 160, 16, Color{200, 200, 210, 255});
                } else {
                    if (total > 3) {
                        float wheel = GetMouseWheelMove();
                        if (wheel != 0)
                            worldsScroll = std::max(0, std::min(total - 3, worldsScroll - (int)wheel));
                    } else worldsScroll = 0;
                    if (selectedWorld >= total) selectedWorld = -1;
                    float ly = my + 106;
                    for (int i = worldsScroll; i < total && i < worldsScroll + 3; i++) {
                        bool isLegacy = hasLegacy && i == (int)worldsCache.size();
                        std::string label = isLegacy
                            ? std::string(TR(cyr, "Старое сохранение", "Legacy save"))
                            : (worldsCache[i].name.empty() ? worldsCache[i].path : worldsCache[i].name);
                        std::string sub = isLegacy
                            ? std::string(LEGACY_SAVE)
                            : worldsCache[i].path + "  \u00b7  " + TR(cyr, "сид: ", "seed: ") + std::to_string(worldsCache[i].seed);
                        Rect lr{mx + 30, ly, mw - 60, 46};
                        Vector2 mp = GetMousePosition();
                        bool hov = lr.contains(mp);
                        bool sel = i == selectedWorld;
                        DrawRectangleRec({lr.x, lr.y, lr.w, lr.h},
                                         sel ? Color{50, 80, 50, 240} : hov ? Color{40, 55, 40, 230} : Color{28, 28, 34, 220});
                        DrawRectangleLinesEx({lr.x, lr.y, lr.w, lr.h}, sel ? 3.0f : 2.0f,
                                             sel ? Color{120, 220, 120, 255} : hov ? WHITE : Color{100, 100, 110, 255});
                        drawText(font, label.c_str(), lr.x + 12, ly + 4, 17, WHITE);
                        drawText(font, sub.c_str(), lr.x + 12, ly + 26, 13, Color{170, 175, 185, 255});
                        if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                            selectedWorld = i;
                            deleteArm = -1;
                        }
                        ly += 50;
                    }
                }
                if (button(bx, my + 268, bw / 2 - 6, 44, TR(cyr, "Играть", "Play"))) {
                    if (selectedWorld < 0 || selectedWorld >= total) {
                        setToast(TR(cyr, "Выберите мир", "Select a world"), 1.5f);
                    } else {
                        bool isLegacy = hasLegacy && selectedWorld == (int)worldsCache.size();
                        std::string path = isLegacy ? std::string(LEGACY_SAVE) : worldsCache[selectedWorld].path;
                        std::string name = isLegacy ? std::string() : worldsCache[selectedWorld].name;
                        if (auto sd = loadGameFile(path)) {
                            beginGame(path, &*sd, name);
                        } else {
                            setToast(TR(cyr, "Не удалось загрузить мир", "Failed to load world"), 2.0f);
                        }
                    }
                }
                bool canDelete = selectedWorld >= 0 && selectedWorld < (int)worldsCache.size();
                bool armed = canDelete && deleteArm == selectedWorld;
                bool legacySel = hasLegacy && selectedWorld == (int)worldsCache.size();
                if (button(mx + mw / 2 + 6, my + 268, bw / 2 - 6, 44,
                           armed ? TR(cyr, "Точно удалить?", "Really delete?") : TR(cyr, "Удалить", "Delete"), armed)) {
                    if (armed) {
                        removeSaveFile(worldsCache[selectedWorld].path);
                        worldsRescan = true;
                    } else if (canDelete) {
                        deleteArm = selectedWorld;
                    } else if (legacySel) {
                        removeSaveFile(LEGACY_SAVE);
                        worldsRescan = true;
                    } else {
                        setToast(TR(cyr, "Выберите мир", "Select a world"), 1.5f);
                    }
                }
                if (button(bx, my + 322, bw / 2 - 6, 44, TR(cyr, "Новый мир", "New world"))) {
                    menu = MENU_NEW;
                    newWorldName.clear();
                }
                if (button(mx + mw / 2 + 6, my + 322, bw / 2 - 6, 44, TR(cyr, "Назад", "Back")))
                    menu = MENU_MAIN;
            } else {
                drawText(font, TR(cyr, "Новый мир", "New world"), mx + 40, my + 74, 22, WHITE);
                drawText(font, TR(cyr, "Название мира:", "World name:"), mx + 40, my + 112, 16, Color{200, 200, 210, 255});
                Rect nr{mx + 40, my + 136, mw - 80, 48};
                DrawRectangleRec({nr.x, nr.y, nr.w, nr.h}, Color{28, 28, 34, 220});
                DrawRectangleLinesEx({nr.x, nr.y, nr.w, nr.h}, 2, Color{100, 100, 110, 255});
                std::string shown = newWorldName;
                if (std::fmod(clockTime, 1.0) < 0.5) shown += "|";
                drawText(font, shown.c_str(), nr.x + 12, nr.y + 12, 20, WHITE);
                drawText(font, TR(cyr, "Сид будет сгенерирован случайно", "The seed is generated randomly"),
                         mx + 40, my + 196, 14, Color{170, 175, 185, 255});
                int ch;
                while ((ch = GetCharPressed()) != 0) {
                    std::string add;
                    if (ch >= 32 && ch <= 127) {
                        add.assign(1, (char)ch);
                    } else if ((ch >= 0x410 && ch <= 0x44F) || ch == 0x401 || ch == 0x451) {
                        add.assign(1, (char)(0xC0 | (ch >> 6)));
                        add += (char)(0x80 | (ch & 0x3F));
                    } else continue;
                    if (newWorldName.size() + add.size() <= 56) newWorldName += add;
                }
                bool bs = IsKeyPressed(KEY_BACKSPACE);
                if (IsKeyDown(KEY_BACKSPACE)) {
                    backspaceTimer += dt;
                    if (backspaceTimer > 0.4f) { bs = true; backspaceTimer = 0.35f; }
                } else backspaceTimer = 0;
                if (bs && !newWorldName.empty()) {
                    size_t n = 0;
                    while (n < newWorldName.size() &&
                           ((unsigned char)newWorldName[newWorldName.size() - 1 - n] & 0xC0) == 0x80)
                        n++;
                    if (n < newWorldName.size()) n++;
                    newWorldName.erase(newWorldName.size() - n);
                }
                if (button(bx, my + 258, bw, 46, TR(cyr, "Создать мир", "Create world"))) {
                    std::string name = newWorldName.empty() ? std::string(TR(cyr, "Новый мир", "New world")) : newWorldName;
                    beginGame(nextWorldPath(), nullptr, name);
                }
                if (button(bx, my + 314, bw, 46, TR(cyr, "Назад", "Back"))) {
                    menu = MENU_WORLDS;
                    worldsRescan = true;
                }
            }
        } else if (paused) {
            float mw = 460, mh = 300;
            float mx = (sw - mw) / 2, my = (shh - mh) / 2;
            DrawRectangle(0, 0, (float)sw, (float)shh, Color{0, 0, 0, 120});
            DrawRectangle(mx, my, mw, mh, Color{15, 15, 20, 240});
            DrawRectangleLinesEx({mx, my, mw, mh}, 2, Color{130, 130, 140, 255});
            std::string title = worldName.empty() ? std::string(TR(cyr, "Пауза", "Paused")) : worldName;
            Vector2 ts = MeasureTextEx(font, title.c_str(), 26, 1.0f);
            drawText(font, title.c_str(), mx + mw / 2 - ts.x / 2, my + 16, 26, Color{120, 220, 120, 255});
            float bx = mx + 50, bw = mw - 100;
            if (button(bx, my + 64, bw, 44, TR(cyr, "Продолжить", "Resume"))) {
                paused = false;
                locked = true;
                DisableCursor();
            }
            if (button(bx, my + 116, bw, 44, TR(cyr, "Сохранить", "Save")))
                saveGame(false);
            if (button(bx, my + 168, bw, 44, TR(cyr, "В главное меню", "Main menu")))
                exitToMenu();
            if (button(bx, my + 220, bw, 44, TR(cyr, "Выход из игры", "Quit game"), true))
                quit = true;
        } else if (!locked && !invOpen) {
            float mw = 500, mh = 300;
            float mx = (sw - mw) / 2, my = (shh - mh) / 2;
            DrawRectangle(0, 0, (float)sw, (float)shh, Color{0, 0, 0, 120});
            DrawRectangle(mx, my, mw, mh, Color{15, 15, 20, 240});
            DrawRectangleLinesEx({mx, my, mw, mh}, 2, Color{130, 130, 140, 255});
            Vector2 ps = MeasureTextEx(font, playText.c_str(), 24, 1.0f);
            drawText(font, playText.c_str(), mx + mw / 2 - ps.x / 2, my + 50, 24, Color{255, 255, 150, 255});
            const char* rows[] = {
                TR(cyr, "WASD — движение, Shift — бег, Space — прыжок", "WASD — move, Shift — sprint, Space — jump"),
                TR(cyr, "ЛКМ — копать/бить, ПКМ — ставить блок", "LMB — mine/punch, RMB — place block"),
                TR(cyr, "Колесо или 1–9 — слот, C — зум (зажать)", "Wheel or 1–9 — hotbar slot, C — zoom (hold)"),
                TR(cyr, "E — инвентарь и крафт, G — творческий режим", "E — inventory & crafting, G — creative mode"),
                TR(cyr, "Esc — пауза (сохранить / в главное меню)", "Esc — pause (save / main menu)"),
                TR(cyr, "Мир бесконечный — чанки генерируются на ходу", "The world is endless — chunks stream in as you walk"),
            };
            float ry = my + 104;
            for (const char* row : rows) {
                drawText(font, row, mx + 26, ry, 15, Color{190, 190, 200, 255});
                ry += 26;
            }
        }

        if (toastTimer > 0 && !toast.empty()) {
            float a = std::min(1.0f, toastTimer / 0.3f);
            Vector2 ts = MeasureTextEx(font, toast.c_str(), 18, 1.0f);
            float tx = sw - ts.x - 26, ty = 18;
            DrawRectangle(tx - 10, ty - 6, ts.x + 20, ts.y + 12, Color{0, 0, 0, (unsigned char)(160 * a)});
            drawText(font, toast.c_str(), tx, ty, 18, Color{255, 255, 255, (unsigned char)(255 * a)});
        }

        EndDrawing();
    }

    saveGame(true);
    for (auto& kv : meshes) {
        for (Mesh& m : kv.second.opaque) UnloadMesh(m);
        for (Mesh& m : kv.second.trans) UnloadMesh(m);
    }
    for (Mesh& m : dropMeshes)
        if (m.vertexCount > 0) UnloadMesh(m);
    UnloadMesh(sheepBodyMesh);
    UnloadMesh(sheepPartMesh);
    RL_FREE(matOpaque.maps);
    RL_FREE(matTrans.maps);
    RL_FREE(matDrop.maps);
    RL_FREE(matSheep.maps);
    UnloadTexture(atlas);
    UnloadTexture(texWhite);
    CloseWindow();
    return 0;
}
