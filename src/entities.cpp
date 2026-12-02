#include "entities.h"

#include <limits>
#include <cstdlib>

namespace bc {

void Player::spawn() {
    int x = WORLD_W / 2, z = WORLD_D / 2;
    pos.x = x + 0.5f;
    pos.z = z + 0.5f;
    pos.y = (float)world->surfaceY(x, z) + 1.01f;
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
    float cx = WORLD_W / 2.0f, cz = WORLD_D / 2.0f;
    for (int tries = 0; tries < 3000 && (int)out.size() < count; tries++) {
        int x = 4 + rng.floorMul(WORLD_W - 8), z = 4 + rng.floorMul(WORLD_D - 8);
        if (std::hypot(x - cx, z - cz) < 4) continue;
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
        if (x < 2 || z < 2 || x >= WORLD_W - 2 || z >= WORLD_D - 2) continue;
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
