#include "../../src/core/world.h"
#include "src/core/item.cpp"
#include "src/entities/player.cpp"
#include <cassert>
#include <iostream>
#include <vector>

int main() {
    std::cout << "Running test_inventory..." << std::endl;

    SimWorld world;
    const int32_t W = 16;
    const int32_t H = 16;
    world.set_map_dimensions(W, H, 64 * ONE);
    std::vector<int32_t> elev(W * H, 10 * ONE);
    world.set_elevation(elev);
    world.init_voxel_water();

    // 1. Add, stack, move, remove inventory items
    const uint64_t rock_id = voxel_to_item_id(VoxelBlock::ROCK);
    const uint64_t dirt_id = voxel_to_item_id(VoxelBlock::DIRT);
    assert(world.add_inventory_item(rock_id, 50));
    assert(world.add_inventory_item(rock_id, 60)); // overflows slot 0 (99) into slot 1 (11)
    assert(world.get_inventory_count(rock_id) == 110);
    assert(world.get_player_inventory().slots[0].count == 99);
    assert(world.get_player_inventory().slots[1].count == 11);

    // Move slot 1 -> slot 2 (empty), then add dirt
    assert(world.move_inventory_slot(1, 2));
    assert(world.get_player_inventory().slots[1].item_id == 0);
    assert(world.get_player_inventory().slots[2].count == 11);
    assert(world.add_inventory_item(dirt_id, 5));
    assert(world.get_player_inventory().slots[1].item_id == dirt_id);

    // Remove more than owned fails cleanly without mutating
    assert(!world.remove_inventory_item(dirt_id, 10));
    assert(world.get_inventory_count(dirt_id) == 5);
    assert(world.remove_inventory_item(dirt_id, 5));
    assert(world.get_inventory_count(dirt_id) == 0);

    // 2. Voxel dig -> adds to inventory, place_voxel_from_inventory -> consumes & places
    const int32_t hg = world.get_voxel_ground_y(5, 5);
    assert(!world.dig_voxel(5, 5, SimWorld::VOXEL_MIN_Z)); // Bedrock cannot be dug
    assert(world.dig_voxel(5, 5, hg - 1)); // Subsurface DIRT
    assert(world.get_voxel(5, 5, hg - 1) == static_cast<uint8_t>(VoxelBlock::AIR));
    assert(world.get_inventory_count(dirt_id) == 1);

    assert(world.place_voxel_from_inventory(5, 5, hg - 1, dirt_id));
    assert(world.get_voxel(5, 5, hg - 1) == static_cast<uint8_t>(VoxelBlock::DIRT));
    assert(world.get_inventory_count(dirt_id) == 0);
    assert(!world.place_voxel_from_inventory(5, 5, hg + 1, dirt_id)); // Out of dirt

    // 2b. Player-placeable ramp blocks (RAMP_NX..RAMP_PZ)
    assert(!is_voxel_ramp(static_cast<uint8_t>(VoxelBlock::ROCK)));
    assert(voxel_ramp_dir(static_cast<uint8_t>(VoxelBlock::RAMP_NX)) == 1);
    assert(voxel_ramp_dir(static_cast<uint8_t>(VoxelBlock::RAMP_PX)) == 2);
    assert(voxel_ramp_dir(static_cast<uint8_t>(VoxelBlock::RAMP_NZ)) == 3);
    assert(voxel_ramp_dir(static_cast<uint8_t>(VoxelBlock::RAMP_PZ)) == 4);
    const uint64_t ramp_px_id = voxel_to_item_id(VoxelBlock::RAMP_PX);
    assert(item_id_to_voxel(ramp_px_id) == VoxelBlock::RAMP_PX);
    assert(world.add_inventory_item(ramp_px_id, 2));
    assert(world.place_voxel_from_inventory(5, 5, hg + 1, ramp_px_id));
    assert(world.get_voxel(5, 5, hg + 1) == static_cast<uint8_t>(VoxelBlock::RAMP_PX));
    assert(world.get_inventory_count(ramp_px_id) == 1);
    assert(world.dig_voxel(5, 5, hg + 1));
    assert(world.get_voxel(5, 5, hg + 1) == static_cast<uint8_t>(VoxelBlock::AIR));
    assert(world.get_inventory_count(ramp_px_id) == 2);
    assert(world.place_voxel_from_inventory(5, 5, hg + 1, ramp_px_id));

    // 3. Auto-pickup nearby ITEM_DROP in SimWorld::tick() + snapshot/restore determinism
    EntityID pid = world.spawn_entity(EntityType::PLAYER, 5 * 64 * ONE, 5 * 64 * ONE, 16 * ONE, 100 * ONE);
    (void)pid;
    EntityID drop_id = world.spawn_entity(EntityType::ITEM, 5 * 64 * ONE + 10 * ONE, 5 * 64 * ONE, 8 * ONE, 1 * ONE);
    world.equip_item(drop_id, 0, 7777ULL);

    BisectSnapshot snap = world.snapshot();
    InputFrame empty_input{};
    empty_input.kind = InputFrame::Kind::PlayerInput;
    world.tick(empty_input);
    assert(world.get_inventory_count(7777ULL) == 1);
    const uint64_t hash_after_pickup = world.get_state_hash();

    world.restore(snap);
    assert(world.get_inventory_count(7777ULL) == 0);
    world.tick(empty_input);
    assert(world.get_state_hash() == hash_after_pickup);

    // 4. Binary serialize_snapshot / deserialize_snapshot round-trip for inventory, voxel overrides & voxel water
    assert(world.dig_voxel(5, 5, hg - 2)); // leave AIR override in map
    world.place_voxel_water(6, 6, true);
    world.tick_voxel_water(64);
    const uint64_t expected_hash = world.get_state_hash();

    std::vector<uint8_t> bin = SimWorld::serialize_snapshot(world.snapshot());
    BisectSnapshot parsed;
    assert(SimWorld::deserialize_snapshot(parsed, bin.data(), bin.size()) != nullptr);

    SimWorld w2;
    w2.restore(parsed);
    assert(w2.get_inventory_count(7777ULL) == 1);
    assert(w2.get_inventory_count(rock_id) == 110);
    assert(w2.get_inventory_count(dirt_id) == 1);
    assert(w2.get_voxel(5, 5, hg - 2) == static_cast<uint8_t>(VoxelBlock::AIR));
    assert(w2.get_voxel_water_source()[6 * W + 6] == 1);
    assert(w2.get_voxel_water_vol() == world.get_voxel_water_vol());
    assert(w2.get_state_hash() == expected_hash);

    world.tick(empty_input);
    w2.tick(empty_input);
    assert(w2.get_state_hash() == world.get_state_hash());

    std::cout << "[PASS] test_inventory passed!" << std::endl;
    return 0;
}
