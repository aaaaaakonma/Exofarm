#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

/**
 * SimWorld Constructor
 * Initializes tick counters, ID generators, and pre-allocates memory for core vectors
 * to minimize reallocations during the high-frequency simulation loop.
 */
const std::vector<uint32_t> SimWorld::_empty_chunk_trees;

SimWorld::SimWorld() : _tick(0), _next_id(1), _rng_shotgun(0), _rng_tornado(0), _rng_crit(0) {
}

/**
 * Sets the master seed for the simulation.
 * All subsequent PRNG states (shotgun spread, tornado patterns, crits) are branched
 * from this master seed to ensure 100% determinism.
 */
void SimWorld::set_seed(uint64_t seed) {
    _tectonic_config.seed = seed;
    SplitMix64 master(seed);
    _shotgun_seed = master.next();
    _tornado_seed = master.next();
    _crit_seed = master.next();
}

/**
 * Main Simulation Tick
 * This is the entry point for every logic frame. It handles entity hibernation (optimization),
 * movement, collision, bots, environment, and crops.
 */
void SimWorld::tick(const InputFrame &input) {
    // Process standard gameplay inputs
    if (input.kind == InputFrame::Kind::PlayerInput) {
        // Re-seed frame-local PRNGs with the tick offset to maintain determinism
        _rng_shotgun.state = _shotgun_seed + _tick;
        _rng_tornado.state = _tornado_seed + _tick;
        _rng_crit.state = _crit_seed + _tick;

        // --- Hibernation System ---
        // Optimization: Only run expensive AI and collision logic for entities near the player.
        
        // 1. Locate the player to establish the "Active Zone" center
        int64_t px = 0, py = 0;
        bool player_found = false;
        int64_t act_sq = mul_fixed(ACTIVATION_RADIUS, ACTIVATION_RADIUS);
        ChaosState& chaos = _entities.get_chaos();
        for (size_t i = 0; i < chaos.size(); ++i) {
            if (chaos.types[i] == EntityType::PLAYER && !(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
                px = chaos.positions_x[i];
                py = chaos.positions_y[i];
                chaos.flags[i] |= (uint8_t)EntityFlags::ACTIVE;
                player_found = true;
                break;
            }
        }

        // Update chunk tiers based on player locations
        update_chunk_tiers();

        int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
        int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;

        // Iterate through all entities to update their hibernation state based on their chunk tier
        for (size_t i = 0; i < chaos.size(); ++i) {
            if (chaos.types[i] == EntityType::PLAYER) {
                // Players are always exempt from hibernation
                chaos.flags[i] |= (uint8_t)EntityFlags::ACTIVE;
                chaos.flags[i] &= ~(uint8_t)EntityFlags::HIBERNATE;
                continue;
            }
            if (chaos.flags[i] & (uint8_t)EntityFlags::DEAD) continue;

            int64_t ex = chaos.positions_x[i];
            int64_t ey = chaos.positions_y[i];

            int32_t cell_x = static_cast<int32_t>(ex / _cell_size_fixed);
            if (ex < 0 && ex % _cell_size_fixed != 0) cell_x--;
            int32_t cell_y = static_cast<int32_t>(ey / _cell_size_fixed);
            if (ey < 0 && ey % _cell_size_fixed != 0) cell_y--;

            int32_t ecx = cell_x / CHUNK_SIZE;
            if (cell_x < 0 && cell_x % CHUNK_SIZE != 0) ecx--;
            int32_t ecy = cell_y / CHUNK_SIZE;
            if (cell_y < 0 && cell_y % CHUNK_SIZE != 0) ecy--;

            bool is_active_chunk = false;
            if (ecx >= 0 && ecx < chunk_w && ecy >= 0 && ecy < chunk_h && !_chunk_tiers.empty()) {
                is_active_chunk = (_chunk_tiers[ecy * chunk_w + ecx] == TIER_ACTIVE);
            }

            if (is_active_chunk) {
                chaos.flags[i] |= (uint8_t)EntityFlags::ACTIVE;
                chaos.flags[i] &= ~(uint8_t)EntityFlags::HIBERNATE;
            } else {
                chaos.flags[i] &= ~(uint8_t)EntityFlags::ACTIVE;
                chaos.flags[i] |= (uint8_t)EntityFlags::HIBERNATE;
                chaos.velocities_x[i] = 0;
                chaos.velocities_y[i] = 0;
            }
        }

        // Step 1: Resolve AI decisions and basic movement
        tick_movement(input, px, py, player_found);

        tick_bots();

        // Step 2: Resolve Physics and Combat collisions
        tick_collision(px, py, player_found, act_sq);

        // Auto-pickup nearby item drops into player inventory
        pickup_nearby_items();

        // Step 3: Finalize entity deaths and memory recycling
        tick_cleanup();
        
        // Step 5: Tick environment (soil moisture, aquifers, evaporation)
        tick_environment();

        // Step 6: Tick crops
        tick_crops();

        _tick++;
    } else if (input.kind == InputFrame::Kind::EquipItem) {
        // Handle equipment change events (stat recalculation)
        _do_equip(input.payload.event.event_entity, input.payload.event.event_slot, input.payload.event.event_item_id);
    } else if (input.kind == InputFrame::Kind::UnequipItem) {
        // Handle unequip events
        _do_equip(input.payload.event.event_entity, input.payload.event.event_slot, 0);
    } else if (input.kind == InputFrame::Kind::PlaceStructure) {
        _do_place_structure(input.payload.structure.x, input.payload.structure.y, input.payload.structure.structure_type);
    } else if (input.kind == InputFrame::Kind::RemoveStructure) {
        _do_remove_structure(input.payload.structure.x, input.payload.structure.y);
    } else if (input.kind == InputFrame::Kind::SpawnBot) {
        _do_spawn_bot(input.payload.bot.bot_id, input.payload.bot.bot_type, input.payload.bot.x, input.payload.bot.y);
    } else if (input.kind == InputFrame::Kind::SetBotJob) {
        _do_set_bot_job(input.payload.bot.bot_id, input.payload.bot.job, input.payload.bot.x, input.payload.bot.y, input.payload.bot.seed_type);
    } else if (input.kind == InputFrame::Kind::UploadBotProgram) {
        _do_upload_bot_program(input.payload.bot_program.bot_id, input.payload.bot_program.opcodes, input.payload.bot_program.program_size);
    } else if (input.kind == InputFrame::Kind::WireBotPorts) {
        _do_wire_bot_ports(input.payload.bot.bot_id, input.payload.bot.sensor_x, input.payload.bot.sensor_y, input.payload.bot.actuator_x, input.payload.bot.actuator_y);
    }
}

/**
 * Processes movement and AI logic for all active entities.
 */
void SimWorld::tick_movement(const InputFrame &input, int64_t px, int64_t py, bool player_found) {
    ChaosState& chaos = _entities.get_chaos();
    auto v = chaos.get_restricted_view();
    size_t count = chaos.size();
    size_t start_capacity = chaos.dense_ids.capacity();

    for (size_t i = 0; i < count; ++i) {
        if (!(v.flags[i] & (uint8_t)EntityFlags::ACTIVE)) continue;
        if (v.flags[i] & (uint8_t)EntityFlags::DEAD) continue;

        EntityType type = v.types[i];

        if (type == EntityType::PLAYER) {
            // Run Player control tick
            Player::tick(v.dense_ids[i], input, *this);
            if (chaos.dense_ids.capacity() != start_capacity) {
                v = chaos.get_restricted_view();
                start_capacity = chaos.dense_ids.capacity();
            }
        }
    }
}

/**
 * Resolves all collisions.
 */
void SimWorld::tick_collision(int64_t px, int64_t py, bool player_found, int64_t act_sq) {
}

/**
 * High-level Factory: Spawn a Generic Entity
 */
EntityID SimWorld::spawn_entity(EntityType type, int64_t x, int64_t y, int64_t radius, int32_t health, uint32_t tags) {
    EntityID id = _next_id++;
    _entities.spawn(id, type, x, y, radius, health, tags);
    uint32_t idx = _entities.get_dense_idx(id);
    _entities.get_chaos().flags[idx] |= (uint8_t)EntityFlags::ACTIVE;

    _sync_node_aabb(idx);

    return id;
}

/**
 * Removes dead entities from the simulation and cleans up cross-referenced hit records.
 */
void SimWorld::tick_cleanup() {
    ChaosState& chaos = _entities.get_chaos();
    auto v = chaos.get_restricted_view();
    
    std::vector<EntityID> dead_ids;
    dead_ids.reserve(chaos.size() / 4);

    // Process deaths from back to front to minimize SoA shift overhead
    for (int i = (int)chaos.size() - 1; i >= 0; --i) {
        if (v.flags[i] & (uint8_t)EntityFlags::DEAD) {
            dead_ids.push_back(v.dense_ids[i]);
            kill_entity(v.dense_ids[i]);
            v = chaos.get_restricted_view();
        }
    }
}

/**
 * Physical removal of an entity. Updates spatial trees and SoA indices.
 */
void SimWorld::kill_entity(EntityID id) {
    _entities.kill(id, _entity_recycle_bin);
}

// --- Basic Utility Accessors ---

bool SimWorld::has_entity(EntityID id) const {
    return _entities.has_entity(id);
}

uint32_t SimWorld::get_dense_idx(EntityID id) const {
    return _entities.get_dense_idx(id);
}

const EntityStats& SimWorld::get_stats(EntityID id) const {
    return _entities.get_heavy_stats()[_entities.get_dense_idx(id)];
}

EntityStats& SimWorld::get_stats_mut(EntityID id) {
    return _entities.get_heavy_stats()[_entities.get_dense_idx(id)];
}

const Equipment& SimWorld::get_equipment(EntityID id) const {
    return _entities.get_heavy_equip()[_entities.get_dense_idx(id)];
}

Equipment& SimWorld::get_equipment_mut(EntityID id) {
    return _entities.get_heavy_equip()[_entities.get_dense_idx(id)];
}

/**
 * Adds static geometry to the world.
 */

void SimWorld::clear_entities() {


    _entities.clear();
    _entity_recycle_bin.clear();
    _tick = 0;
    _next_id = 1;
}

/**
 * Updates an entity's composite stats by re-evaluating all equipped items.
 * Called whenever equipment changes.
 */
void SimWorld::recalculate_stats(EntityID id) {
    uint32_t idx = get_dense_idx(id);
    if (idx == 0xFFFFFFFF) return;

    EntityStats &stats = _entities.get_heavy_stats()[idx];
    Equipment &equip = _entities.get_heavy_equip()[idx];

    // Reset current modifiers
    stats.flat_hp = 0; stats.pct_hp = 0;
    stats.flat_damage = 0; stats.pct_damage = 0; stats.more_damage = 0;
    stats.flat_speed = 0; stats.pct_speed = 0;
    stats.flat_armor = 0; stats.pct_armor = 0;
    stats.flat_attack_speed = 0; stats.pct_attack_speed = 0;
    stats.flat_pierce = 0;

    // Aggregate affixes from all 3 slots
    for (int i = 0; i < 3; ++i) {
        if (equip.slots[i] != 0) {
            ItemData item = ItemData::generate(equip.slots[i]);

            auto apply_affix = [&](const ItemAffix &affix) {
                switch(affix.type) {
                    case 0: stats.flat_hp += affix.value; break;
                    case 1: stats.pct_hp += affix.value; break;
                    case 2: stats.flat_damage += affix.value; break;
                    case 3: stats.pct_damage += affix.value; break;
                    case 4: stats.flat_speed += ((int64_t)affix.value * 65536) / 10; break;
 
                    case 5: stats.pct_speed += affix.value; break;
                    case 6: stats.flat_armor += affix.value; break;
                    case 7: stats.pct_armor += affix.value; break;
                    case 8: stats.flat_attack_speed += affix.value; break;
                    case 9: stats.pct_attack_speed += affix.value; break;
                    case 10: stats.flat_pierce += affix.value; break;
                    default: break;
                }
            };
            for (int p = 0; p < item.prefix_count; ++p) apply_affix(item.prefixes[p]);
            for (int s = 0; s < item.suffix_count; ++s) apply_affix(item.suffixes[s]);
        }
    }
}

/**
 * Synchronizes the Spatial Tree bounds with the ChaosState SoA for a single entity.
 * This ensures that tree-related data is captured in snapshots and hashes incrementally.
 */
void SimWorld::_sync_node_aabb(uint32_t idx) {
    ChaosState& chaos = _entities.get_chaos();
    if (idx < chaos.size()) {
        int64_t x = chaos.positions_x[idx];
        int64_t y = chaos.positions_y[idx];
        int64_t r = chaos.radii[idx];
        chaos.tree_min_x[idx] = x - r;
        chaos.tree_min_y[idx] = y - r;
        chaos.tree_max_x[idx] = x + r;
        chaos.tree_max_y[idx] = y + r;
    }
}

/**
 * Internal: Apply equipment change and trigger side-effects (re-calcs, health clamping).
 */
void SimWorld::_do_equip(EntityID entity_id, int slot, uint64_t item_id) {
    if (slot < 0 || slot >= 3) return;
    uint32_t idx = get_dense_idx(entity_id);
    if (idx != 0xFFFFFFFF) {
        _entities.get_heavy_equip()[idx].slots[slot] = item_id;
        recalculate_stats(entity_id);
        
        int32_t max_hp = _entities.get_heavy_stats()[idx].get_max_hp();
        if (_entities.get_chaos().healths[idx] > max_hp) {
            _entities.get_chaos().healths[idx] = max_hp;
        }
        _entities.get_chaos().flags[idx] |= (uint8_t)EntityFlags::DIRTY;
    }
}

/**
 * Equips an item to an entity.
 */
void SimWorld::equip_item(EntityID entity_id, int slot, uint64_t item_id) {
    _do_equip(entity_id, slot, item_id);
}

void SimWorld::unequip_item(EntityID entity_id, int slot) {
    _do_equip(entity_id, slot, 0);
}

/**
 * Converts a BisectSnapshot into a compact binary buffer for storage.
 */

void SimWorld::update_chunk_tiers() {
    if (_map_width <= 0 || _map_height <= 0 || _cell_size_fixed <= 0) {
        return;
    }
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    size_t total_chunks = (size_t)chunk_w * chunk_h;
    
    if (_chunk_tiers.size() != total_chunks) {
        _chunk_tiers.assign(total_chunks, TIER_FROZEN);
    } else {
        std::fill(_chunk_tiers.begin(), _chunk_tiers.end(), TIER_FROZEN);
    }

    ChaosState& chaos = _entities.get_chaos();
    
    std::vector<std::pair<int32_t, int32_t>> player_chunks;
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (chaos.types[i] == EntityType::PLAYER && !(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
            int64_t px = chaos.positions_x[i];
            int64_t py = chaos.positions_y[i];
            
            int32_t cell_x = static_cast<int32_t>(px / _cell_size_fixed);
            if (px < 0 && px % _cell_size_fixed != 0) cell_x--;
            int32_t cell_y = static_cast<int32_t>(py / _cell_size_fixed);
            if (py < 0 && py % _cell_size_fixed != 0) cell_y--;
            
            int32_t pcx = cell_x / CHUNK_SIZE;
            if (cell_x < 0 && cell_x % CHUNK_SIZE != 0) pcx--;
            int32_t pcy = cell_y / CHUNK_SIZE;
            if (cell_y < 0 && cell_y % CHUNK_SIZE != 0) pcy--;
            
            player_chunks.push_back({pcx, pcy});
        }
    }

    if (player_chunks.empty()) {
        std::fill(_chunk_tiers.begin(), _chunk_tiers.end(), TIER_SLOW);
        return;
    }

    for (int32_t cy = 0; cy < chunk_h; ++cy) {
        for (int32_t cx = 0; cx < chunk_w; ++cx) {
            int32_t min_dist = 999999;
            for (const auto& pc : player_chunks) {
                int32_t dist = std::max(std::abs(cx - pc.first), std::abs(cy - pc.second));
                if (dist < min_dist) {
                    min_dist = dist;
                }
            }
            
            uint8_t tier = TIER_FROZEN;
            if (min_dist <= 1) {
                tier = TIER_ACTIVE;
            } else if (min_dist <= 5) {
                tier = TIER_SLOW;
            }
            
            _chunk_tiers[cy * chunk_w + cx] = tier;
        }
    }
}

