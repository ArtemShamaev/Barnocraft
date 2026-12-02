#include "savegame.h"
#include <cstdio>
#include <fstream>
#include <ctime>

namespace bc {

static void computeMods(const World& world, std::vector<uint32_t>& mods) {
    mods.clear();
    for (size_t i = 0; i < world.data.size(); i++)
        if (world.data[i] != world.baseline[i]) {
            mods.push_back((uint32_t)i);
            mods.push_back(world.data[i]);
        }
}

bool saveGameFile(const std::string& path, const World& world, const Player& player,
                  const std::vector<Sheep>& sheepList, const std::vector<DroppedItem>& drops,
                  const Inventory& inv, bool creative, const int* chot, int slot) {
    std::ofstream f(path);
    if (!f) return false;
    std::vector<uint32_t> mods;
    computeMods(world, mods);
    f << "BARCOSAVE1\n";
    f << "meta " << (int)SEED << " " << GEN_VERSION << " " << (long long)time(nullptr) << "\n";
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
    f << "mods " << mods.size() << "\n";
    for (size_t i = 0; i < mods.size(); i++) {
        f << mods[i];
        if ((i % 16) == 15 || i + 1 == mods.size()) f << "\n";
        else f << " ";
    }
    return (bool)f;
}

std::optional<SaveData> loadGameFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return std::nullopt;
    std::string tag;
    if (!(f >> tag) || tag != "BARCOSAVE1") return std::nullopt;
    SaveData sd;
    std::string tok;
    int seed = -1, gen = -1;
    if (!(f >> tok) || tok != "meta") return std::nullopt;
    if (!(f >> seed >> gen)) return std::nullopt;
    if (seed != (int)SEED || gen != GEN_VERSION) return std::nullopt; // другой мир/версия генерации
    long long savedAt = 0;
    f >> savedAt;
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
    if (!(f >> tok) || tok != "mods") return std::nullopt;
    size_t nm;
    if (!(f >> nm)) return std::nullopt;
    for (size_t i = 0; i < nm; i++) {
        uint32_t v;
        if (!(f >> v)) return std::nullopt;
        sd.mods.push_back(v);
    }
    sd.ok = true;
    return sd;
}

void applyMods(World& world, const std::vector<uint32_t>& mods) {
    for (size_t i = 0; i + 1 < mods.size(); i += 2) {
        uint32_t idx = mods[i], id = mods[i + 1];
        if (idx < world.data.size() && (id == 0 || id < B_COUNT)) world.data[idx] = (uint8_t)id;
    }
    world.relightAll();
}

void removeSaveFile(const std::string& path) { std::remove(path.c_str()); }

} // namespace bc
