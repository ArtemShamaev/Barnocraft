#pragma once
#include <vector>
#include <cmath>
#include "world.h"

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
