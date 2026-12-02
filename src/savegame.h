#pragma once
#include <optional>
#include <string>
#include <vector>
#include "world.h"
#include "entities.h"
#include "inventory.h"

namespace bc {

struct DropRec {
    int id, count;
    float x, y, z;
};
struct SheepRec {
    float x, y, z, yaw;
    int hp;
};

struct SaveData {
    bool ok = false;
    float px, py, pz, yaw, pitch;
    int slot;
    bool creative;
    int chot[HOTBAR_SIZE];
    std::vector<Stack> inv; // INV_SIZE записей, id = -1 → пусто
    std::vector<DropRec> drops;
    std::vector<SheepRec> sheep;
    std::vector<uint32_t> mods; // пары (индекс, id)
};

bool saveGameFile(const std::string& path, const World& world, const Player& player,
                  const std::vector<Sheep>& sheepList, const std::vector<DroppedItem>& drops,
                  const Inventory& inv, bool creative, const int* chot, int slot);

std::optional<SaveData> loadGameFile(const std::string& path);

// Применяет отличия от сгенерированного мира и пересчитывает свет
void applyMods(World& world, const std::vector<uint32_t>& mods);

void removeSaveFile(const std::string& path);

} // namespace bc
