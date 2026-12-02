#include "world.h"

#include <array>

namespace bc {

World::World() {
    data.assign((size_t)WORLD_W * WORLD_H * WORLD_D, 0);
    sky.assign(data.size(), 0);
    blk.assign(data.size(), 0);
    generate();
    baseline = data;
    relightAll();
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

int World::heightAtI(int x, int z) const {
    float n = 0.65f * valueNoise(x / 20.0f, z / 20.0f, (int)SEED) +
              0.35f * valueNoise(x / 8.0f, z / 8.0f, (int)SEED + 1);
    return 9 + (int)std::floor(n * 10); // примерно 9..18
}

void World::generate() {
    std::vector<int16_t> heights((size_t)WORLD_W * WORLD_D);
    for (int z = 0; z < WORLD_D; z++)
        for (int x = 0; x < WORLD_W; x++) {
            int h = heightAtI(x, z);
            heights[x + z * WORLD_W] = (int16_t)h;
            for (int y = 0; y <= h; y++) {
                uint8_t id;
                if (y == 0) id = B_BEDROCK;
                else if (y == h) id = B_GRASS;
                else if (y >= h - 3) id = B_DIRT;
                else id = B_STONE;
                set(x, y, z, id);
            }
        }
    generateCaves(heights);
    generateCaveOres(heights);
    generateOres(); // редкие «слепые» жилы глубоко в камне
    // деревья
    for (int z = 3; z < WORLD_D - 3; z++)
        for (int x = 3; x < WORLD_W - 3; x++) {
            if (hash2(x, z, (int)SEED + 7) >= 0.012f) continue;
            int ground = heights[x + z * WORLD_W];
            if (get(x, ground, z) != B_GRASS) continue; // не сажаем над входами в пещеры
            int trunk = 4 + (int)std::floor(hash2(x, z, (int)SEED + 8) * 2); // 4..5
            int top = ground + trunk;
            if (top + 2 >= WORLD_H) continue;
            for (int dy = top - 2; dy <= top + 1; dy++) {
                int r = dy <= top ? 2 : 1;
                for (int dz = -r; dz <= r; dz++)
                    for (int dx = -r; dx <= r; dx++) {
                        if (r == 2 && std::abs(dx) == 2 && std::abs(dz) == 2 &&
                            hash2(x + dx, z + dz + dy * 31, (int)SEED + 9) < 0.55f) continue;
                        if (get(x + dx, dy, z + dz) == B_AIR) set(x + dx, dy, z + dz, B_LEAVES);
                    }
            }
            for (int y = ground + 1; y <= top; y++) set(x, y, z, B_WOOD);
        }
}

/* Пещеры: «черви» из шаров, спускающиеся под землю, + проход к поверхности */
void World::generateCaves(const std::vector<int16_t>& heights) {
    RNG rand(SEED + 700);
    auto gh = [&](float x, float z) {
        int xi = std::max(0, std::min(WORLD_W - 1, (int)std::floor(x)));
        int zi = std::max(0, std::min(WORLD_D - 1, (int)std::floor(z)));
        return heights[xi + zi * WORLD_W];
    };
    auto prot = [&](float x, float z) {
        return std::fabs(x - WORLD_W / 2.0f) <= 6 && std::fabs(z - WORLD_D / 2.0f) <= 6; // стартовая поляна цела
    };
    for (int sys = 0; sys < CAVE_SYSTEMS; sys++) {
        int sx = 0, sz = 0;
        bool found = false;
        for (int a = 0; a < 100; a++) {
            sx = 10 + rand.floorMul(WORLD_W - 20);
            sz = 10 + rand.floorMul(WORLD_D - 20);
            if (!prot((float)sx, (float)sz) && gh((float)sx, (float)sz) >= 10) { found = true; break; }
        }
        if (!found) continue;
        float x = sx + 0.5f, z = sz + 0.5f, y = (float)gh((float)sx, (float)sz) - 3.5f;
        float startY = y;
        float heading = rand.next() * (float)M_PI * 2.0f;
        float entranceHeading = heading + (float)M_PI;
        for (int step = 0; step < 110; step++) {
            carve(x, y, z, 1.7f + rand.next() * 0.6f, false, heights);
            if (step % 24 == 12) carve(x, y, z, 3.0f, false, heights); // каверна
            heading += (rand.next() - 0.5f) * 0.45f;
            x = std::max(4.0f, std::min((float)WORLD_W - 5, x + std::cos(heading) * 0.85f));
            z = std::max(4.0f, std::min((float)WORLD_D - 5, z + std::sin(heading) * 0.85f));
            y += (rand.next() - 0.5f) * 0.4f - (step < 65 ? 0.18f : 0.0f);
            y = std::max(3.0f, std::min((float)gh(x, z) - 3.0f, y));
        }
        // плавно поднимающийся проход выводит систему на поверхность
        float ex = std::max(3.0f, std::min((float)WORLD_W - 4, sx + 0.5f + std::cos(entranceHeading) * 10.0f));
        float ez = std::max(3.0f, std::min((float)WORLD_D - 4, sz + 0.5f + std::sin(entranceHeading) * 10.0f));
        float ey = (float)gh(ex, ez) + 2.0f;
        for (int step = 0; step <= 24; step++) {
            float t = (float)step / 24.0f;
            carve(sx + 0.5f + (ex - sx - 0.5f) * t, startY + (ey - startY) * t, sz + 0.5f + (ez - sz - 0.5f) * t, 1.8f, true, heights);
        }
    }
}

void World::carve(float cx, float cy, float cz, float radius, bool entrance, const std::vector<int16_t>& heights) {
    auto gh = [&](int x, int z) { return heights[x + z * WORLD_W]; };
    auto prot = [&](int x, int z) { return std::abs(x - WORLD_W / 2) <= 6 && std::abs(z - WORLD_D / 2) <= 6; };
    for (int x = (int)std::floor(cx - radius); x <= (int)std::ceil(cx + radius); x++)
        for (int z = (int)std::floor(cz - radius); z <= (int)std::ceil(cz + radius); z++) {
            if (x < 2 || z < 2 || x >= WORLD_W - 2 || z >= WORLD_D - 2 || prot(x, z)) continue;
            for (int y = std::max(1, (int)std::floor(cy - 2)); y <= std::min(WORLD_H - 1, (int)std::ceil(cy + 2)); y++) {
                float dx = (x + 0.5f - cx) / radius, dy = (y + 0.5f - cy) / 2.0f, dz = (z + 0.5f - cz) / radius;
                if (dx * dx + dy * dy + dz * dz > 1.0f) continue;
                if (!entrance && y > gh(x, z) - 2) continue; // не вскрываем поверхность вне входов
                uint8_t b = get(x, y, z);
                if (b == B_STONE || b == B_DIRT || (entrance && b == B_GRASS)) set(x, y, z, B_AIR);
            }
        }
}

bool World::caveWall(int x, int y, int z, const std::vector<int16_t>& heights) const {
    static const int S[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& d : S) {
        int nx = x + d[0], ny = y + d[1], nz = z + d[2];
        if (inBounds(nx, ny, nz) && ny >= 1 && ny <= heights[nx + nz * WORLD_W] && get(nx, ny, nz) == B_AIR)
            return true;
    }
    return false;
}

/* Руда у стен пещер: исследуя пещеру, игрок сразу её видит */
void World::generateCaveOres(const std::vector<int16_t>& heights) {
    RNG rand(SEED + 800);
    auto vein = [&](int x, int y, int z, uint8_t ore, int minDepth, int size) {
        std::vector<std::array<int, 3>> frontier = {{x, y, z}};
        int placed = 0;
        while (!frontier.empty() && placed < size) {
            int pick = rand.floorMul((int)frontier.size());
            auto [cx, cy, cz] = frontier[pick];
            frontier.erase(frontier.begin() + pick);
            if (!inBounds(cx, cy, cz) || cy < 1 || get(cx, cy, cz) != B_STONE ||
                heights[cx + cz * WORLD_W] - cy < minDepth) continue;
            set(cx, cy, cz, ore);
            placed++;
            frontier.push_back({cx + 1, cy, cz});
            frontier.push_back({cx - 1, cy, cz});
            frontier.push_back({cx, cy + 1, cz});
            frontier.push_back({cx, cy - 1, cz});
            frontier.push_back({cx, cy, cz + 1});
            frontier.push_back({cx, cy, cz - 1});
        }
    };
    for (int z = 1; z < WORLD_D - 1; z++)
        for (int x = 1; x < WORLD_W - 1; x++)
            for (int y = 1; y < heights[x + z * WORLD_W]; y++) {
                if (get(x, y, z) != B_STONE || !caveWall(x, y, z, heights)) continue;
                float roll = rand.next();
                if (roll < COAL_CHANCE) vein(x, y, z, B_COAL, 2, 3 + rand.floorMul(4));
                else if (roll < COAL_CHANCE + IRON_CHANCE) vein(x, y, z, B_IRON, 4, 3 + rand.floorMul(4));
            }
}

/* Жилы руды: случайное блуждание внутри камня, детерминированно от SEED */
void World::generateOres() {
    struct VeinDef { uint8_t id; int count, minY, maxY, min, max; };
    RNG rand(SEED + 500);
    const VeinDef veins[] = {
        {B_COAL, 50, 2, 17, 4, 9},
        {B_IRON, 20, 2, 11, 3, 6},
    };
    for (const VeinDef& v : veins) {
        for (int n = 0; n < v.count; n++) {
            int x = rand.floorMul(WORLD_W);
            int y = v.minY + rand.floorMul(v.maxY - v.minY + 1);
            int z = rand.floorMul(WORLD_D);
            int size = v.min + rand.floorMul(v.max - v.min + 1);
            for (int k = 0; k < size; k++) {
                if (get(x, y, z) == B_STONE) set(x, y, z, v.id);
                int axis = rand.floorMul(3);
                int dir = rand.next() < 0.5f ? -1 : 1;
                if (axis == 0) x += dir;
                else if (axis == 1) y += dir;
                else z += dir;
            }
        }
    }
}

void World::relightAll() { relight(0, WORLD_W - 1, 0, WORLD_D - 1, nullptr); }

std::set<int> World::updateLight(int x, int z) {
    const int R = 15;
    std::set<int> changed;
    relight(std::max(0, x - R), std::min(WORLD_W - 1, x + R),
            std::max(0, z - R), std::min(WORLD_D - 1, z + R), &changed);
    return changed;
}

void World::relight(int x0, int x1, int z0, int z1, std::set<int>* changed) {
    const int W = WORLD_W, D = WORLD_D, H = WORLD_H;
    std::vector<uint8_t> oldSky, oldBlk;
    if (changed) { oldSky = sky; oldBlk = blk; }
    std::vector<int> qS, qB;
    // 1) сброс окна: небо — по открытым колонкам, блоки — только источники
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            bool open = true;
            for (int y = H - 1; y >= 0; y--) {
                int i = x + W * (z + D * y);
                uint8_t id = data[i];
                if (open && isOpaqueId(id)) open = false;
                sky[i] = open ? 15 : 0;
                uint8_t e = emitOf(id);
                blk[i] = e;
                if (e) qB.push_back(i);
            }
        }
    // источники неба: открытые клетки, рядом с которыми есть тёмная проходимая клетка
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++)
            for (int y = H - 1; y >= 0; y--) {
                int i = x + W * (z + D * y);
                if (sky[i] != 15) break;
                if ((x > x0 && sky[i - 1] < 14 && !isOpaqueId(data[i - 1])) ||
                    (x < x1 && sky[i + 1] < 14 && !isOpaqueId(data[i + 1])) ||
                    (z > z0 && sky[i - W] < 14 && !isOpaqueId(data[i - W])) ||
                    (z < z1 && sky[i + W] < 14 && !isOpaqueId(data[i + W])))
                    qS.push_back(i);
            }
    // 2) свет, приходящий в окно снаружи (там значения не менялись)
    auto seed = [&](int x, int z, int ox, int oz) {
        for (int y = 0; y < H; y++) {
            int i = x + W * (z + D * y);
            if (isOpaqueId(data[i])) continue;
            int o = ox + W * (oz + D * y);
            if (sky[o] - 1 > sky[i]) { sky[i] = sky[o] - 1; qS.push_back(i); }
            if (blk[o] - 1 > blk[i]) { blk[i] = blk[o] - 1; qB.push_back(i); }
        }
    };
    if (z0 > 0) for (int x = x0; x <= x1; x++) seed(x, z0, x, z0 - 1);
    if (z1 < D - 1) for (int x = x0; x <= x1; x++) seed(x, z1, x, z1 + 1);
    if (x0 > 0) for (int z = z0; z <= z1; z++) seed(x0, z, x0 - 1, z);
    if (x1 < W - 1) for (int z = z0; z <= z1; z++) seed(x1, z, x1 + 1, z);
    // 3) заливка
    auto flood = [](std::vector<uint8_t>& arr, std::vector<int>& q, const std::vector<uint8_t>& dat,
                    int wx0, int wx1, int wz0, int wz1) {
        for (size_t h = 0; h < q.size(); h++) {
            int i = q[h];
            int v = arr[i] - 1;
            if (v < 1) continue;
            int x = i % W, r = (i - x) / W, z = r % D, y = (r - z) / D;
            int j;
            if (x > wx0) { j = i - 1; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
            if (x < wx1) { j = i + 1; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
            if (z > wz0) { j = i - W; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
            if (z < wz1) { j = i + W; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
            if (y > 0) { j = i - W * D; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
            if (y < H - 1) { j = i + W * D; if (arr[j] < v && !isOpaqueId(dat[j])) { arr[j] = (uint8_t)v; q.push_back(j); } }
        }
    };
    flood(sky, qS, data, x0, x1, z0, z1);
    flood(blk, qB, data, x0, x1, z0, z1);
    // 4) какие чанки поменялись (с соседями по границе)
    if (changed) {
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++)
                for (int y = 0; y < H; y++) {
                    int i = x + W * (z + D * y);
                    if (sky[i] == oldSky[i] && blk[i] == oldBlk[i]) continue;
                    int cx = x >> 4, cz = z >> 4, lx = x & 15, lz = z & 15;
                    changed->insert(cx + cz * WORLD_CHUNKS_X);
                    if (lx == 0 && cx > 0) changed->insert(cx - 1 + cz * WORLD_CHUNKS_X);
                    if (lx == 15 && cx < WORLD_CHUNKS_X - 1) changed->insert(cx + 1 + cz * WORLD_CHUNKS_X);
                    if (lz == 0 && cz > 0) changed->insert(cx + (cz - 1) * WORLD_CHUNKS_X);
                    if (lz == 15 && cz < WORLD_CHUNKS_Z - 1) changed->insert(cx + (cz + 1) * WORLD_CHUNKS_X);
                    break;
                }
    }
}

int World::lightAt(int x, int y, int z) const {
    if (y >= WORLD_H) return 15;
    if (y < 0 || x < 0 || x >= WORLD_W || z < 0 || z >= WORLD_D) return 0;
    int i = idx(x, y, z);
    return sky[i] > blk[i] ? sky[i] : blk[i];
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
