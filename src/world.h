#pragma once
#include <vector>
#include <set>
#include <cstdint>
#include <cmath>
#include "rng.h"
#include "blocks.h"

namespace bc {

class World {
public:
    std::vector<uint8_t> data;      // id блоков
    std::vector<uint8_t> sky;       // свет неба 0..15
    std::vector<uint8_t> blk;       // свет от факелов и фонарей 0..15
    std::vector<uint8_t> baseline;  // исходный мир — для сохранений (хранятся только отличия)

    World();

    inline int idx(int x, int y, int z) const { return x + WORLD_W * (z + WORLD_D * y); }
    inline bool inBounds(int x, int y, int z) const {
        return x >= 0 && x < WORLD_W && y >= 0 && y < WORLD_H && z >= 0 && z < WORLD_D;
    }
    inline uint8_t get(int x, int y, int z) const { return inBounds(x, y, z) ? data[idx(x, y, z)] : 0; }
    inline void set(int x, int y, int z, uint8_t id) { if (inBounds(x, y, z)) data[idx(x, y, z)] = id; }
    // Для столкновений: границы мира по X/Z и дно — непроходимые стены
    inline bool isSolid(int x, int y, int z) const {
        if (y >= WORLD_H) return false;
        if (y < 0 || x < 0 || x >= WORLD_W || z < 0 || z >= WORLD_D) return true;
        return isSolidId(data[idx(x, y, z)]);
    }
    // AABB-тест на пересечение с твёрдыми блоками (общий для игрока и мобов)
    bool boxCollides(float px, float py, float pz, float hw, float h) const;

    int heightAtI(int x, int z) const;
    void generate();
    void relightAll();
    // После изменения блока в колонке (x,z): окно ±15 по X/Z на всю высоту.
    // Возвращает множество индексов чанков, у которых могла измениться яркость граней.
    std::set<int> updateLight(int x, int z);
    // Уровень света клетки: выше мира — полное небо, вне мира по бокам — тьма
    int lightAt(int x, int y, int z) const;
    float brightness(float x, float y, float z) const;
    int surfaceY(int x, int z) const;

private:
    void generateCaves(const std::vector<int16_t>& heights);
    void carve(float cx, float cy, float cz, float radius, bool entrance, const std::vector<int16_t>& heights);
    bool caveWall(int x, int y, int z, const std::vector<int16_t>& heights) const;
    void generateCaveOres(const std::vector<int16_t>& heights);
    void generateOres();
    void relight(int x0, int x1, int z0, int z1, std::set<int>* changed);
};

} // namespace bc
