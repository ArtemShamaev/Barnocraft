#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include "blocks.h"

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
    {{B_WOOD, 0, 0, 0}, 1, B_PLANKS, 4},
    {{B_COAL, B_PLANKS, 0, 0}, 2, B_TORCH, 4},
    {{B_STONE, B_STONE, B_STONE, B_STONE}, 4, B_BRICKS, 4},
    {{B_TORCH, B_GLASS, B_IRON, 0}, 3, B_LANTERN, 1},
};
inline const int RECIPE_COUNT = 4;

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
