// Barnocraft — воксельная игра, порт веб-версии (three.js) на C++ + raylib.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#ifndef MAX_MATERIAL_MAPS
#define MAX_MATERIAL_MAPS 12
#endif

#include <vector>
#include <set>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <ctime>

#include "rng.h"
#include "blocks.h"
#include "world.h"
#include "mesher.h"
#include "entities.h"
#include "inventory.h"
#include "savegame.h"

using namespace bc;

static const char* SAVE_PATH = "barnocraft-save.txt";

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

    AtlasPixels ap = paintAtlas();
    Image atlasImg = {
        .data = ap.px, .width = ap.w, .height = ap.h,
        .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D atlas = LoadTextureFromImage(atlasImg);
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

    auto setToast = [&](const char* s, float t) { toast = s; toastTimer = t; };

    bool saved = false;
    if (auto sd = loadGameFile(SAVE_PATH)) {
        saved = true;
        applyMods(world, sd->mods);
        if (!player.collides(sd->px, sd->py, sd->pz)) {
            player.pos.x = sd->px;
            player.pos.y = sd->py;
            player.pos.z = sd->pz;
            player.yaw = sd->yaw;
            player.pitch = std::max(-1.55f, std::min(1.55f, sd->pitch));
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
        for (const SheepRec& s : sd->sheep) {
            sheepList.push_back(Sheep(&world, s.x, s.y, s.z, RNG((u32)(std::fabs(s.x * 13.7f + s.z * 7.3f) * 1000.0f) + 7 + si++)));
            Sheep& sh = sheepList.back();
            if (std::isfinite(s.yaw)) { sh.yaw = s.yaw; sh.targetYaw = s.yaw; }
            if (s.hp > 0) sh.hp = s.hp;
            for (int k = 0; k < 40 && sh.collides(sh.pos.x, sh.pos.y, sh.pos.z); k++) sh.pos.y += 0.5f;
        }
    } else {
        player.spawn();
        for (const Vec3f& p : findSheepSpawns(world, SHEEP_COUNT, spawnRng))
            sheepList.push_back(Sheep(&world, p.x, p.y, p.z));
    }

    playText = saved ? TR(cyr, "Нажмите, чтобы продолжить", "Click to continue")
                     : TR(cyr, "Нажмите, чтобы играть", "Click to play");

    // ---------- меши чанков ----------
    std::vector<ChunkMeshes> chunks(WORLD_CHUNKS_X * WORLD_CHUNKS_Z);
    auto rebuildChunk = [&](int ci) {
        ChunkGeom geom = buildChunkGeom(world, ci % WORLD_CHUNKS_X, ci / WORLD_CHUNKS_X);
        uploadBufs(chunks[ci].opaque, geom.opaque);
        uploadBufs(chunks[ci].trans, geom.trans);
        chunks[ci].built = true;
    };
    for (int ci = 0; ci < (int)chunks.size(); ci++) rebuildChunk(ci);

    auto setBlock = [&](int x, int y, int z, uint8_t id) {
        world.set(x, y, z, id);
        int cx = x / CHUNK, cz = z / CHUNK;
        int lx = x - cx * CHUNK, lz = z - cz * CHUNK;
        std::set<int> dirty = {cx + cz * WORLD_CHUNKS_X};
        if (lx == 0 && cx > 0) dirty.insert(cx - 1 + cz * WORLD_CHUNKS_X);
        if (lx == CHUNK - 1 && cx < WORLD_CHUNKS_X - 1) dirty.insert(cx + 1 + cz * WORLD_CHUNKS_X);
        if (lz == 0 && cz > 0) dirty.insert(cx + (cz - 1) * WORLD_CHUNKS_X);
        if (lz == CHUNK - 1 && cz < WORLD_CHUNKS_Z - 1) dirty.insert(cx + (cz + 1) * WORLD_CHUNKS_X);
        for (int ci : world.updateLight(x, z)) dirty.insert(ci);
        for (int ci : dirty) rebuildChunk(ci);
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
        if (!started) return;
        if (saveGameFile(SAVE_PATH, world, player, sheepList, drops, inv, creative, creativeHot, slot)) {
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

    auto newGame = [&]() {
        removeSaveFile(SAVE_PATH);
        world = World();
        player.bind(&world);
        player.spawn();
        inv = Inventory();
        creative = false;
        slot = 0;
        for (int i = 0; i < HOTBAR_SIZE; i++) creativeHot[i] = CREATIVE_DEFAULT_HOT[i];
        sheepList.clear();
        drops.clear();
        for (const Vec3f& p : findSheepSpawns(world, SHEEP_COUNT, spawnRng))
            sheepList.push_back(Sheep(&world, p.x, p.y, p.z));
        for (int ci = 0; ci < (int)chunks.size(); ci++) rebuildChunk(ci);
        saved = false;
        started = false;
        invOpen = false;
        cursorStack = Stack{};
        craftGrid = Inventory(CRAFT_CELLS);
        playText = TR(cyr, "Нажмите, чтобы играть", "Click to play");
        blockNameFlash.clear();
        nameTimer = 0;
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
        int need[16] = {0};
        int order[16], no = 0;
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
        int need[16] = {0};
        for (int j = 0; j < r.ning; j++) need[r.ing[j]]++;
        for (int id = 0; id < 16; id++)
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

        if (IsKeyPressed(KEY_E)) {
            if (invOpen) closeInventory(true);
            else if (locked) openInventory();
        }
        if (IsKeyPressed(KEY_G)) {
            creative = !creative;
            setToast(creative ? TR(cyr, "Творческий режим", "Creative mode")
                              : TR(cyr, "Режим выживания", "Survival mode"), 1.8f);
        }
        if (IsKeyPressed(KEY_F5)) saveGame(false);

        if (IsKeyPressed(KEY_ESCAPE)) {
            if (invOpen) closeInventory(false);
            else if (locked) {
                locked = false;
                EnableCursor();
                playText = TR(cyr, "Нажмите, чтобы продолжить", "Click to continue");
                saveGame(true);
            } else break;
        }

        if (!locked && !invOpen) {
            if (IsKeyPressed(KEY_N)) newGame();
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                DisableCursor();
                locked = true;
                started = true;
                if (!saved && !firstTipShown) {
                    firstTipShown = true;
                    setToast(TR(cyr,
                                "Ударь дерево: брёвна -> доски -> факелы. N — новый мир, G — творческий режим",
                                "Punch a tree: logs -> planks -> torches. N = new world, G = creative"), 8.0f);
                }
            }
        }

        if (locked && !invOpen) {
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
                if (saveGameFile(SAVE_PATH, world, player, sheepList, drops, inv, creative, creativeHot, slot))
                    setToast(TR(cyr, "Автосохранение", "Autosaved"), 1.5f);
            }

            float wheel = GetMouseWheelMove();
            if (wheel != 0) selectSlot((slot + (wheel > 0 ? -1 : 1) + HOTBAR_SIZE) % HOTBAR_SIZE);
            for (int k = 0; k < HOTBAR_SIZE; k++)
                if (IsKeyPressed(KEY_ONE + k)) selectSlot(k);
        }

        if (invOpen) handleInventoryInput();
        updateHit();

        Vec3f eye = player.eye(), dir = player.lookDir();
        float targetFov = IsKeyDown(KEY_C) ? ZOOM_FOV : BASE_FOV;
        fov += (targetFov - fov) * std::min(1.0f, dt * 14);
        camera.position = {eye.x, eye.y, eye.z};
        camera.target = {eye.x + dir.x, eye.y + dir.y, eye.z + dir.z};
        camera.fovy = fov;

        // ---------- 3D ----------
        ClearBackground(Color{0x87, 0xce, 0xeb, 255});
        BeginMode3D(camera);

        for (const ChunkMeshes& cm : chunks)
            for (const Mesh& m : cm.opaque)
                DrawMesh(m, matOpaque, MatrixIdentity());

        rlDisableDepthMask();
        for (const ChunkMeshes& cm : chunks)
            for (const Mesh& m : cm.trans)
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

        EndMode3D();

        // ---------- 2D UI ----------
        int sw = GetScreenWidth(), shh = GetScreenHeight();

        if (locked && !invOpen) {
            DrawRectangle(sw / 2 - 9, shh / 2 - 1, 18, 2, Color{255, 255, 255, 180});
            DrawRectangle(sw / 2 - 1, shh / 2 - 9, 2, 18, Color{255, 255, 255, 180});
        }

        {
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

        {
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
            snprintf(b, sizeof b, "%s: %d/15 | %s: %d", TR(cyr, "Свет", "Light"), L,
                     TR(cyr, "Овец", "Sheep"), (int)sheepList.size());
            drawText(font, b, 11, 71, 16, BLACK);
            drawText(font, b, 10, 70, 16, WHITE);
        }

        if (invOpen) {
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

        if (!locked && !invOpen) {
            float mw = 500, mh = 340;
            float mx = (sw - mw) / 2, my = (shh - mh) / 2;
            DrawRectangle(0, 0, (float)sw, (float)shh, Color{0, 0, 0, 120});
            DrawRectangle(mx, my, mw, mh, Color{15, 15, 20, 240});
            DrawRectangleLinesEx({mx, my, mw, mh}, 2, Color{130, 130, 140, 255});
            float fs = 40;
            Vector2 ts = MeasureTextEx(font, "BARCOCRAFT", fs, 1.0f);
            drawText(font, "BARCOCRAFT", mx + mw / 2 - ts.x / 2, my + 20, fs, Color{120, 220, 120, 255});
            Vector2 ps = MeasureTextEx(font, playText.c_str(), 20, 1.0f);
            drawText(font, playText.c_str(), mx + mw / 2 - ps.x / 2, my + 76, 20, Color{255, 255, 150, 255});
            const char* rows[] = {
                TR(cyr, "WASD — движение, Shift — бег, Space — прыжок", "WASD — move, Shift — sprint, Space — jump"),
                TR(cyr, "ЛКМ — копать/бить, ПКМ — ставить блок", "LMB — mine/punch, RMB — place block"),
                TR(cyr, "Колесо или 1–9 — слот, C — зум (зажать)", "Wheel or 1–9 — hotbar slot, C — zoom (hold)"),
                TR(cyr, "E — инвентарь и крафт, G — творческий режим", "E — inventory & crafting, G — creative mode"),
                TR(cyr, "N — новый мир, F5 — сохранить", "N — new world, F5 — save"),
                TR(cyr, "Esc — пауза (ещё раз — выход)", "Esc — pause (again — quit)"),
                saved ? TR(cyr, "Сохранение: barnocraft-save.txt", "Save file: barnocraft-save.txt")
                      : TR(cyr, "Мир ещё не сохранялся", "World not saved yet"),
            };
            float ry = my + 116;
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
    for (ChunkMeshes& cm : chunks) {
        for (Mesh& m : cm.opaque) UnloadMesh(m);
        for (Mesh& m : cm.trans) UnloadMesh(m);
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
