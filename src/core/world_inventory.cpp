#include "world.h"
#include <algorithm>
#include <vector>

bool SimWorld::add_inventory_item(uint64_t item_id, uint32_t count) {
    if (item_id == 0 || count == 0) return false;

    uint32_t remaining = count;
    // 1. Stack onto existing matching slots
    for (int i = 0; i < Inventory::MAX_SLOTS && remaining > 0; ++i) {
        InventorySlot& s = _player_inventory.slots[i];
        if (s.item_id == item_id && s.count < Inventory::MAX_STACK) {
            const uint32_t space = Inventory::MAX_STACK - s.count;
            const uint32_t add = std::min(space, remaining);
            s.count += add;
            remaining -= add;
        }
    }
    // 2. Fill empty slots
    for (int i = 0; i < Inventory::MAX_SLOTS && remaining > 0; ++i) {
        InventorySlot& s = _player_inventory.slots[i];
        if (s.item_id == 0 || s.count == 0) {
            const uint32_t add = std::min(Inventory::MAX_STACK, remaining);
            s.item_id = item_id;
            s.count = add;
            remaining -= add;
        }
    }
    return remaining == 0;
}

uint32_t SimWorld::get_inventory_count(uint64_t item_id) const {
    if (item_id == 0) return 0;
    uint32_t total = 0;
    for (int i = 0; i < Inventory::MAX_SLOTS; ++i) {
        const InventorySlot& s = _player_inventory.slots[i];
        if (s.item_id == item_id) total += s.count;
    }
    return total;
}

bool SimWorld::remove_inventory_item(uint64_t item_id, uint32_t count) {
    if (item_id == 0 || count == 0) return false;
    if (get_inventory_count(item_id) < count) return false;

    uint32_t remaining = count;
    for (int i = 0; i < Inventory::MAX_SLOTS && remaining > 0; ++i) {
        InventorySlot& s = _player_inventory.slots[i];
        if (s.item_id == item_id && s.count > 0) {
            const uint32_t take = std::min(s.count, remaining);
            s.count -= take;
            remaining -= take;
            if (s.count == 0) {
                s.item_id = 0;
            }
        }
    }
    return true;
}

bool SimWorld::move_inventory_slot(int32_t from_slot, int32_t to_slot) {
    if (from_slot < 0 || from_slot >= Inventory::MAX_SLOTS ||
        to_slot < 0 || to_slot >= Inventory::MAX_SLOTS ||
        from_slot == to_slot) {
        return false;
    }
    InventorySlot& src = _player_inventory.slots[from_slot];
    InventorySlot& dst = _player_inventory.slots[to_slot];
    if (src.item_id == 0 || src.count == 0) return false;

    if (dst.item_id == src.item_id && dst.count < Inventory::MAX_STACK) {
        const uint32_t space = Inventory::MAX_STACK - dst.count;
        const uint32_t move = std::min(space, src.count);
        dst.count += move;
        src.count -= move;
        if (src.count == 0) src.item_id = 0;
        return true;
    }

    std::swap(src, dst);
    return true;
}

void SimWorld::pickup_nearby_items() {
    ChaosState& chaos = _entities.get_chaos();
    int64_t px = 0, py = 0;
    bool found_player = false;
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (chaos.types[i] == EntityType::PLAYER && !(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
            px = chaos.positions_x[i];
            py = chaos.positions_y[i];
            found_player = true;
            break;
        }
    }
    if (!found_player) return;

    const int64_t pickup_r = (_cell_size_fixed > 0) ? (_cell_size_fixed * 2) : (128LL * ONE);
    const int64_t pickup_sq = mul_fixed(pickup_r, pickup_r);

    std::vector<EntityID> to_kill;
    const auto& equips = _entities.get_heavy_equip();
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (chaos.types[i] != EntityType::ITEM || (chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) continue;
        const int64_t dx = chaos.positions_x[i] - px;
        const int64_t dy = chaos.positions_y[i] - py;
        if (mul_fixed(dx, dx) + mul_fixed(dy, dy) <= pickup_sq) {
            const uint64_t item_id = (i < equips.size() && equips[i].slots[0] != 0)
                ? equips[i].slots[0]
                : static_cast<uint64_t>(chaos.dense_ids[i]);
            if (add_inventory_item(item_id, 1)) {
                to_kill.push_back(chaos.dense_ids[i]);
            }
        }
    }
    for (EntityID drop_id : to_kill) {
        kill_entity(drop_id);
    }
}
