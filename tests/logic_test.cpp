// Headless-тест игровой логики (без raylib): генерация мира, свет, коллизии,
// рейкаст, инвентарь, крафт, сохранение/загрузка, овцы, игрок, дропы.
#include <cassert>
#include <cstdio>
#include <cmath>

#include "rng.h"
#include "blocks.h"
#include "world.h"
#include "mesher.h"
#include "entities.h"
#include "inventory.h"
#include "savegame.h"

using namespace bc;

static int failures = 0;
#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } \
} while (0)

static void testWorldGen() {
    World w;
    CHECK((int)w.data.size() == WORLD_W * WORLD_H * WORLD_D);
    bool bedrock = true;
    for (int x = 0; x < WORLD_W; x++)
        for (int z = 0; z < WORLD_D; z++)
            if (w.get(x, 0, z) != B_BEDROCK) bedrock = false;
    CHECK(bedrock);

    int trees = 0, ores = 0, airUnderground = 0, stone = 0;
    for (int y = 1; y < WORLD_H; y++)
        for (int z = 0; z < WORLD_D; z++)
            for (int x = 0; x < WORLD_W; x++) {
                uint8_t id = w.get(x, y, z);
                if (id == B_WOOD || id == B_LEAVES) trees++;
                if (id == B_COAL || id == B_IRON) ores++;
                if (id == B_AIR && y < 14) airUnderground++;
                if (id == B_STONE) stone++;
            }
    CHECK(trees > 50);
    CHECK(ores > 20);
    CHECK(airUnderground > 100);   // пещеры
    CHECK(stone > 1000);
}

static void testLighting() {
    World w;
    int sx = WORLD_W / 2, sz = WORLD_D / 2;
    int sy = w.surfaceY(sx, sz);
    CHECK(w.lightAt(sx, sy + 1, sz) == 15);   // над землёй — полный свет
    CHECK(w.brightness((float)sx, (float)sy + 1, (float)sz) > 0.9f);

    // тёмная пещера: выкапываем яму глубиной 4 и накрываем её камнем
    int dy = sy - 4;
    for (int y = dy; y < sy; y++)
        w.set(sx, y, sz, B_AIR);
    w.set(sx, sy, sz, B_STONE);
    w.relightAll();
    CHECK(w.lightAt(sx, dy, sz) < 4);

    // факел на дне ямы освещает её
    w.set(sx, dy, sz, B_TORCH);
    w.relightAll();
    CHECK(w.lightAt(sx, dy + 1, sz) >= 12);
    CHECK(w.brightness((float)sx, (float)dy + 1, (float)sz) > 0.7f);
}

static void testCollisionsAndRay() {
    World w;
    CHECK(w.boxCollides(1.5f, 0.0f, 1.5f, 0.3f, 1.8f));    // внутри бедрока
    int sy = w.surfaceY(WORLD_W / 2, WORLD_D / 2);
    float fy = (float)sy + 1.02f;
    CHECK(!w.boxCollides(WORLD_W / 2 + 0.5f, fy, WORLD_D / 2 + 0.5f, 0.3f, 1.8f));

    Vec3f o{WORLD_W / 2 + 0.5f, fy + 1.62f, WORLD_D / 2 + 0.5f};
    Vec3f down{0, -1, 0};
    RayHit hit;
    CHECK(raycastVoxels(w, o, down, 10, hit));
    CHECK(hit.y == sy);

    Vec3f up{0, 1, 0};
    CHECK(!raycastVoxels(w, o, up, 10, hit));

    const float minV[3] = {2, 2, 2}, maxV[3] = {3, 3, 3};
    Vec3f o2{2.5f, 6.5f, 2.5f};
    CHECK(rayAABB(o2, down, minV, maxV, 10) >= 0);
    CHECK(rayAABB(o2, Vec3f{1, 0, 0}, minV, maxV, 10) < 0);
}

static void testInventoryCraft() {
    Inventory inv;
    CHECK(inv.add(B_STONE, 100) == 0);
    CHECK(inv.count(B_STONE) == 100);
    CHECK(inv.add(B_STONE, 10) == 0);      // дозаполнение стопки до 64 + новая
    CHECK(inv.count(B_STONE) == 110);

    Inventory one;
    CHECK(one.add(B_DIRT, 5) == 0);
    Stack out;
    CHECK(!craftOnce(one.slots, out));     // dirt не крафтится

    Inventory st;
    for (int i = 0; i < 4; i++) st.slots[i] = Stack{B_STONE, 1};   // 4 камня в 4 ячейках
    CHECK(craftOnce(st.slots, out));
    CHECK(out.id == B_BRICKS && out.count == 4);
    CHECK(st.count(B_STONE) == 0);

    // fillRecipe: всё или ничего
    Inventory inv2;
    inv2.add(B_STONE, 2);
    inv2.add(B_WOOD, 3);
    Inventory grid(CRAFT_CELLS);
    FillResult fr = fillRecipe(grid.slots, inv2, RECIPES[2]);
    CHECK(!fr.ok && fr.missingId == B_STONE);
    inv2.add(B_STONE, 2);
    fr = fillRecipe(grid.slots, inv2, RECIPES[2]);
    CHECK(fr.ok);
    CHECK(grid.count(B_STONE) == 4);
    CHECK(inv2.count(B_STONE) == 0);

    Stack cursor;
    CHECK(takeCraftResult(grid.slots, cursor));
    CHECK(cursor.id == B_BRICKS && cursor.count == 4);
    CHECK(grid.count(B_STONE) == 0);
}

static void testSaveRoundtrip() {
    World w;
    int sx = WORLD_W / 2, sz = WORLD_D / 2;
    int sy = w.surfaceY(sx, sz);
    w.set(sx, sy, sz, B_TORCH);
    w.set(sx + 3, sy, sz, B_AIR);
    w.relightAll();

    Player p;
    p.bind(&w);
    p.pos = {sx + 0.5f, (float)sy + 1.01f, sz + 0.5f};
    p.yaw = 1.23f;
    p.pitch = -0.2f;

    Inventory inv;
    inv.add(B_WOOD, 17);
    inv.add(B_TORCH, 4);

    std::vector<Sheep> sheep;
    RNG rng(99);
    for (const Vec3f& sp : findSheepSpawns(w, 3, rng))
        sheep.push_back(Sheep(&w, sp.x, sp.y, sp.z, rng));
    std::vector<DroppedItem> drops;
    drops.push_back(DroppedItem(&w, B_DIRT, 2, 5.5f, 20.5f, 5.5f, 0, 0, 0));

    const char* path = "/tmp/barnocraft-test-save.txt";
    int chot[HOTBAR_SIZE];
    for (int i = 0; i < HOTBAR_SIZE; i++) chot[i] = (int)CREATIVE_DEFAULT_HOT[i];
    CHECK(saveGameFile(path, w, p, sheep, drops, inv, true, chot, 3));

    auto sd = loadGameFile(path);
    CHECK(sd.has_value());
    if (!sd) return;
    CHECK(std::fabs(sd->px - p.pos.x) < 0.01f);
    CHECK(std::fabs(sd->yaw - 1.23f) < 0.001f);
    CHECK(sd->slot == 3 && sd->creative);
    CHECK(sd->inv[0].id == B_WOOD && sd->inv[0].count == 17);
    CHECK(sd->inv[1].id == B_TORCH && sd->inv[1].count == 4);
    CHECK((int)sd->drops.size() == 1 && sd->drops[0].id == B_DIRT);
    CHECK((int)sd->sheep.size() == 3);
    CHECK(!sd->mods.empty());   // 2 отличия от baseline

    World w2;
    applyMods(w2, sd->mods);
    CHECK(w2.get(sx, sy, sz) == B_TORCH);
    CHECK(w2.get(sx + 3, sy, sz) == B_AIR);
    CHECK(w2.baseline[w2.idx(sx, sy, sz)] != B_TORCH);
}

static void testEntities() {
    World w;
    Player p;
    p.bind(&w);
    p.spawn();
    float y0 = p.pos.y;
    PlayerInput in;   // ничего не нажато — стоим на земле
    for (int i = 0; i < 120; i++) p.update(1.0f / 60.0f, in);
    CHECK(std::fabs(p.pos.y - y0) < 0.5f);
    CHECK(p.onGround);

    PlayerInput jump;
    jump.jump = true;
    p.update(1.0f / 60.0f, jump);
    CHECK(p.vel.y > 0);   // прыжок

    // овцы живут и не проваливаются
    std::vector<Sheep> sheep;
    RNG rng(7);
    for (const Vec3f& sp : findSheepSpawns(w, 4, rng))
        sheep.push_back(Sheep(&w, sp.x, sp.y, sp.z, rng));
    CHECK((int)sheep.size() == 4);
    for (int i = 0; i < 300; i++)
        for (Sheep& sh : sheep) sh.update(1.0f / 30.0f);
    for (const Sheep& sh : sheep) {
        CHECK(sh.pos.y > -1.0f);
        CHECK(sh.pos.y < (float)WORLD_H);
        CHECK(!w.boxCollides(sh.pos.x, sh.pos.y, sh.pos.z, SHEEP_HALF_W, SHEEP_H));
    }

    // дроп падает и задерживается на земле
    DroppedItem d(&w, B_DIRT, 1, WORLD_W / 2 + 0.5f, (float)w.surfaceY(WORLD_W / 2, WORLD_D / 2) + 3, WORLD_D / 2 + 0.5f, 0, 0, 0);
    for (int i = 0; i < 200; i++) d.update(1.0f / 60.0f);
    CHECK(d.onGround);
    CHECK(d.pos.y > 0.5f);
}

static void testMesher() {
    World w;
    ChunkGeom g = buildChunkGeom(w, 0, 0);
    size_t tris = 0, verts = 0;
    for (const MeshBuf& b : g.opaque) {
        CHECK(b.pos.size() == b.uv.size() / 2 * 3);
        CHECK(b.col.size() == b.vertexCount() * 3);
        CHECK(b.idx.size() % 3 == 0);
        for (uint16_t i : b.idx) CHECK((int)i < (int)b.vertexCount());
        tris += b.idx.size() / 3;
        verts += b.vertexCount();
    }
    CHECK(tris > 100 && verts > 100);
    CHECK(verts <= 60000 * g.opaque.size() + 4);   // лимит разбиения
}

int main() {
    testWorldGen();
    testLighting();
    testCollisionsAndRay();
    testInventoryCraft();
    testSaveRoundtrip();
    testEntities();
    testMesher();
    if (failures == 0) printf("ALL TESTS PASSED\n");
    else printf("%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
