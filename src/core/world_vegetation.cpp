#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

void SimWorld::generate_vegetation(uint64_t seed, int32_t w, int32_t h, int64_t cell_size_fixed) {
    if (w <= 0 || h <= 0) return;

    int32_t chunk_w = (w + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (h + CHUNK_SIZE - 1) / CHUNK_SIZE;
    size_t total_chunks = static_cast<size_t>(chunk_w) * chunk_h;
    _chunk_trees.assign(total_chunks, {});
    _terrain_trees.clear();
    _terrain_trees.reserve(4096);
    _chunk_props.assign(total_chunks, {});
    _terrain_props.clear();
    _terrain_props.reserve(4096);

    for (int32_t cy = 0; cy < chunk_h; ++cy) {
        for (int32_t cx = 0; cx < chunk_w; ++cx) {
            uint64_t chunk_seed = seed ^ (static_cast<uint64_t>(cx) * 73856093ULL)
                                       ^ (static_cast<uint64_t>(cy) * 19349663ULL);
            SplitMix64 rng(chunk_seed);

            // Jittered 4x4 candidate slots within each 16x16 tile chunk
            for (int32_t sy = 0; sy < 4; ++sy) {
                for (int32_t sx = 0; sx < 4; ++sx) {
                    int32_t jx = static_cast<int32_t>(rng.next() % 4);
                    int32_t jy = static_cast<int32_t>(rng.next() % 4);
                    int32_t tx = cx * CHUNK_SIZE + sx * 4 + jx;
                    int32_t ty = cy * CHUNK_SIZE + sy * 4 + jy;

                    if (tx >= w || ty >= h) continue;
                    size_t idx = static_cast<size_t>(ty) * w + tx;

                    int64_t el = _elevation[idx];
                    if (el <= 0) continue; // Underwater / ocean

                    // Avoid water bodies, active river channels, and lakes
                    if (!_rivers.empty() && _rivers[idx] != 0) continue;
                    if (!_lakes.empty() && _lakes[idx] != 0) continue;

                    // Compute terrain normal & slope
                    int64_t el_e = (tx + 1 < w) ? _elevation[idx + 1] : el;
                    int64_t el_w = (tx > 0) ? _elevation[idx - 1] : el;
                    int64_t el_s = (ty + 1 < h) ? _elevation[idx + w] : el;
                    int64_t el_n = (ty > 0) ? _elevation[idx - w] : el;
                    int64_t slope_x = (el_e - el_w) / 2;
                    int64_t slope_z = (el_s - el_n) / 2;
                    int64_t slope_sq = mul_fixed(slope_x, slope_x) + mul_fixed(slope_z, slope_z);
                    if (slope_sq > (3LL * ONE * ONE)) continue; // Sheer cliff wall

                    // Clearance radius around starter spawn point
                    int32_t s_dx = tx - _starter_spawn_x;
                    int32_t s_dy = ty - _starter_spawn_y;
                    if (s_dx * s_dx + s_dy * s_dy < 64) continue; // ~16m clearing

                    uint8_t b = (!_biome.empty()) ? _biome[idx] : 0;
                    int chance_pct = 0;
                    uint8_t species = 0; // 0: Conifer, 1: Oak, 2: Birch, 3: Dead Snag

                    switch (b) {
                        case 1: { // Tundra
                            chance_pct = 35;
                            uint64_t r = rng.next() % 100;
                            species = (r < 85) ? 0 : 3; // 85% Conifer, 15% Dead Snag
                            break;
                        }
                        case 2: // Desert
                            chance_pct = 0;
                            break;
                        case 3: { // Grassland / Savanna
                            chance_pct = 18;
                            uint64_t r = rng.next() % 100;
                            species = (r < 50) ? 1 : 2; // 50% Oak, 50% Birch
                            break;
                        }
                        case 4: { // Continental Forest
                            chance_pct = 80;
                            uint64_t r = rng.next() % 100;
                            if (r < 45) species = 1;      // 45% Broadleaf Oak
                            else if (r < 85) species = 2; // 40% Slender Birch
                            else species = 0;            // 15% Conifer
                            break;
                        }
                        case 5: { // Tropical Rainforest
                            chance_pct = 85;
                            uint64_t r = rng.next() % 100;
                            species = (r < 60) ? 1 : 2; // 60% Oak, 40% Birch
                            break;
                        }
                        case 6: { // Swamp & Wetland
                            chance_pct = 45;
                            uint64_t r = rng.next() % 100;
                            if (r < 45) species = 3;      // 45% Dead Snag
                            else if (r < 80) species = 2; // 35% Slender Birch
                            else species = 1;            // 20% Oak
                            break;
                        }
                        case 7: { // High Mountain
                            if (el > (38LL * ONE)) {
                                chance_pct = 0; // Above alpine treeline
                            } else {
                                chance_pct = 15;
                                uint64_t r = rng.next() % 100;
                                species = (r < 70) ? 0 : 3; // 70% Conifer, 30% Dead Snag
                            }
                            break;
                        }
                        default:
                            chance_pct = 0;
                            break;
                    }

                    if (chance_pct <= 0 || (rng.next() % 100) >= static_cast<uint64_t>(chance_pct)) {
                        continue;
                    }

                    // Precise world position within the cell
                    int64_t j_off_x = (static_cast<int64_t>(rng.next() % 32768) - 16384) * (cell_size_fixed / ONE);
                    int64_t j_off_z = (static_cast<int64_t>(rng.next() % 32768) - 16384) * (cell_size_fixed / ONE);
                    int64_t wx = static_cast<int64_t>(tx) * cell_size_fixed + (cell_size_fixed / 2) + (j_off_x / 65536);
                    int64_t wz = static_cast<int64_t>(ty) * cell_size_fixed + (cell_size_fixed / 2) + (j_off_z / 65536);
                    int64_t wy = el;

                    Vec3Fixed norm(-slope_x, ONE, -slope_z);
                    norm = norm.normalized();

                    // Randomized Initial Age & Scale
                    int64_t init_age;
                    if (species == 3) {
                        init_age = (85LL * ONE) / 100 + ((rng.next() % 15) * ONE) / 100; // Snags are old
                    } else {
                        init_age = (25LL * ONE) / 100 + ((rng.next() % 75) * ONE) / 100; // Sapling to mature
                    }
                    int64_t max_scale = (80LL * ONE) / 100 + ((rng.next() % 40) * ONE) / 100; // [0.80..1.20]

                    TerrainTree tree;
                    tree.id = static_cast<uint32_t>(_terrain_trees.size() + 1);
                    tree.chunk_x = cx;
                    tree.chunk_y = cy;
                    tree.x = wx;
                    tree.z = wz;
                    tree.elevation = wy;
                    tree.normal_x = norm.x;
                    tree.normal_y = norm.y;
                    tree.normal_z = norm.z;
                    tree.species = species;
                    tree.age_growth = init_age;
                    tree.max_scale = max_scale;
                    tree.seed = rng.next();
                    tree.last_sim_tick = 0;
                    tree.flags = 1; // Alive
                    tree.health = 100;
                    tree.max_health = 100;

                    uint32_t tree_idx = static_cast<uint32_t>(_terrain_trees.size());
                    _terrain_trees.push_back(tree);
                    _chunk_trees[static_cast<size_t>(cy) * chunk_w + cx].push_back(tree_idx);
                }
            }
        }
    }

    // --- Offline Simulation / Warm-Up Pass ---
    // Let the generator run offline to establish initial stand competition and aged equilibrium
    for (size_t c_idx = 0; c_idx < total_chunks; ++c_idx) {
        auto& c_trees = _chunk_trees[c_idx];
        if (c_trees.size() <= 1) continue;

        // Mutual crown spacing and competition check
        for (size_t i = 0; i < c_trees.size(); ++i) {
            TerrainTree& t1 = _terrain_trees[c_trees[i]];
            for (size_t j = i + 1; j < c_trees.size(); ++j) {
                TerrainTree& t2 = _terrain_trees[c_trees[j]];
                int64_t dx = t1.x - t2.x;
                int64_t dz = t1.z - t2.z;
                int64_t dist_sq = mul_fixed(dx, dx) + mul_fixed(dz, dz);

                // If trees are within 3.5m spacing (3.5 * ONE)^2 = ~12.25 * ONE
                if (dist_sq < (12LL * ONE)) {
                    // Larger tree suppresses smaller tree
                    if (t1.age_growth >= t2.age_growth) {
                        t2.age_growth = std::max((20LL * ONE) / 100, t2.age_growth - (10LL * ONE) / 100);
                        if (dist_sq < (4LL * ONE)) t2.species = 3; // Extreme shade turns into dead snag
                    } else {
                        t1.age_growth = std::max((20LL * ONE) / 100, t1.age_growth - (10LL * ONE) / 100);
                        if (dist_sq < (4LL * ONE)) t1.species = 3;
                    }
                }
            }
        }
    }

    // --- Deterministic Rocks & Bushes Pass ---
    for (int32_t cy = 0; cy < chunk_h; ++cy) {
        for (int32_t cx = 0; cx < chunk_w; ++cx) {
            uint64_t prop_seed = seed ^ (static_cast<uint64_t>(cx) * 83492791ULL)
                                      ^ (static_cast<uint64_t>(cy) * 2971215073ULL)
                                      ^ 0x50524F5053ULL;
            SplitMix64 rng(prop_seed);
            size_t c_idx = static_cast<size_t>(cy) * chunk_w + cx;
            const auto& c_trees = _chunk_trees[c_idx];

            for (int32_t sy = 0; sy < 4; ++sy) {
                for (int32_t sx = 0; sx < 4; ++sx) {
                    int32_t jx = static_cast<int32_t>(rng.next() % 4);
                    int32_t jy = static_cast<int32_t>(rng.next() % 4);
                    int32_t tx = cx * CHUNK_SIZE + sx * 4 + jx;
                    int32_t ty = cy * CHUNK_SIZE + sy * 4 + jy;

                    if (tx >= w || ty >= h) continue;
                    size_t idx = static_cast<size_t>(ty) * w + tx;

                    int64_t el = _elevation[idx];
                    if (el <= 0) continue;
                    if (!_rivers.empty() && _rivers[idx] != 0) continue;
                    if (!_lakes.empty() && _lakes[idx] != 0) continue;

                    int64_t el_e = (tx + 1 < w) ? _elevation[idx + 1] : el;
                    int64_t el_w = (tx > 0) ? _elevation[idx - 1] : el;
                    int64_t el_s = (ty + 1 < h) ? _elevation[idx + w] : el;
                    int64_t el_n = (ty > 0) ? _elevation[idx - w] : el;
                    int64_t slope_x = (el_e - el_w) / 2;
                    int64_t slope_z = (el_s - el_n) / 2;
                    int64_t slope_sq = mul_fixed(slope_x, slope_x) + mul_fixed(slope_z, slope_z);
                    if (slope_sq > (3LL * ONE * ONE)) continue;

                    int32_t s_dx = tx - _starter_spawn_x;
                    int32_t s_dy = ty - _starter_spawn_y;
                    if (s_dx * s_dx + s_dy * s_dy < 36) continue;

                    uint8_t b = (!_biome.empty()) ? _biome[idx] : 0;
                    int bush_pct = 20;
                    int rock_pct = 18;
                    switch (b) {
                        case 1: bush_pct = 14; rock_pct = 26; break; // Tundra
                        case 2: bush_pct = 8;  rock_pct = 30; break; // Desert
                        case 3: bush_pct = 30; rock_pct = 20; break; // Grassland
                        case 4: bush_pct = 36; rock_pct = 18; break; // Forest
                        case 5: bush_pct = 40; rock_pct = 12; break; // Rainforest
                        case 6: bush_pct = 28; rock_pct = 15; break; // Swamp
                        case 7: bush_pct = (el > 38LL * ONE) ? 4 : 12; rock_pct = 45; break; // Mountain
                        default: break;
                    }

                    uint64_t roll = rng.next() % 100;
                    uint8_t ptype = 0;
                    if (roll < static_cast<uint64_t>(bush_pct)) {
                        ptype = static_cast<uint8_t>(TerrainPropType::BUSH);
                    } else if (roll < static_cast<uint64_t>(bush_pct + rock_pct)) {
                        ptype = static_cast<uint8_t>(TerrainPropType::ROCK);
                    } else {
                        continue;
                    }

                    int64_t j_off_x = (static_cast<int64_t>(rng.next() % 32768) - 16384) * (cell_size_fixed / ONE);
                    int64_t j_off_z = (static_cast<int64_t>(rng.next() % 32768) - 16384) * (cell_size_fixed / ONE);
                    int64_t wx = static_cast<int64_t>(tx) * cell_size_fixed + (cell_size_fixed / 2) + (j_off_x / 65536);
                    int64_t wz = static_cast<int64_t>(ty) * cell_size_fixed + (cell_size_fixed / 2) + (j_off_z / 65536);

                    // Skip if too close to any tree in this chunk
                    bool near_tree = false;
                    for (uint32_t tid : c_trees) {
                        const auto& t = _terrain_trees[tid];
                        int64_t dx = t.x - wx;
                        int64_t dz = t.z - wz;
                        if (mul_fixed(dx, dx) + mul_fixed(dz, dz) < (5LL * ONE)) {
                            near_tree = true;
                            break;
                        }
                    }
                    if (near_tree) continue;

                    Vec3Fixed norm(-slope_x, ONE, -slope_z);
                    norm = norm.normalized();

                    TerrainProp prop;
                    prop.id = static_cast<uint32_t>(_terrain_props.size() + 1);
                    prop.chunk_x = cx;
                    prop.chunk_y = cy;
                    prop.x = wx;
                    prop.z = wz;
                    prop.elevation = el;
                    prop.normal_x = norm.x;
                    prop.normal_y = norm.y;
                    prop.normal_z = norm.z;
                    prop.prop_type = ptype;
                    prop.variant = static_cast<uint8_t>(rng.next() % 3);
                    prop.scale = (75LL * ONE) / 100 + ((rng.next() % 60) * ONE) / 100; // [0.75..1.35]
                    prop.yaw = static_cast<int64_t>(rng.next() % 628) * ONE / 100;
                    prop.seed = rng.next();
                    prop.flags = 1;
                    prop.health = (ptype == static_cast<uint8_t>(TerrainPropType::ROCK)) ? 60 : 40;
                    prop.max_health = prop.health;

                    uint32_t pidx = static_cast<uint32_t>(_terrain_props.size());
                    _terrain_props.push_back(prop);
                    _chunk_props[c_idx].push_back(pidx);
                }
            }
        }
    }
}

const std::vector<uint32_t>& SimWorld::get_trees_in_chunk(int32_t cx, int32_t cy) const {
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (cx < 0 || cx >= chunk_w || cy < 0 || cy >= chunk_h || _chunk_trees.empty()) {
        return _empty_chunk_trees;
    }
    size_t idx = static_cast<size_t>(cy) * chunk_w + cx;
    if (idx >= _chunk_trees.size()) return _empty_chunk_trees;
    return _chunk_trees[idx];
}

const std::vector<uint32_t>& SimWorld::get_props_in_chunk(int32_t cx, int32_t cy) const {
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (cx < 0 || cx >= chunk_w || cy < 0 || cy >= chunk_h || _chunk_props.empty()) {
        return _empty_chunk_trees;
    }
    size_t idx = static_cast<size_t>(cy) * chunk_w + cx;
    if (idx >= _chunk_props.size()) return _empty_chunk_trees;
    return _chunk_props[idx];
}

bool SimWorld::harvest_prop(int64_t world_x, int64_t world_z, int32_t damage, int64_t max_reach) {
    int32_t dmg = (damage >= 65536) ? (damage / 65536) : damage;
    if (dmg <= 0) dmg = 25;

    int64_t reach = (max_reach > 0) ? max_reach : ((_cell_size_fixed > 0) ? _cell_size_fixed * 2 : 128LL * ONE);
    int64_t reach_sq = mul_fixed(reach, reach);

    int64_t min_dist_sq = INT64_MAX;
    int32_t best_idx = -1;

    for (size_t i = 0; i < _terrain_props.size(); ++i) {
        const auto& p = _terrain_props[i];
        if (!p.is_alive()) continue;
        int64_t dx = p.x - world_x;
        int64_t dz = p.z - world_z;
        if (std::abs(dx) > reach || std::abs(dz) > reach) continue;
        int64_t dist_sq = mul_fixed(dx, dx) + mul_fixed(dz, dz);
        if (dist_sq <= reach_sq && dist_sq < min_dist_sq) {
            min_dist_sq = dist_sq;
            best_idx = static_cast<int32_t>(i);
        }
    }

    if (best_idx < 0) return false;

    TerrainProp& prop = _terrain_props[best_idx];
    prop.health -= dmg;

    if (prop.health <= 0) {
        prop.health = 0;
        prop.flags = 2; // Harvested

        int32_t chunk_w = get_chunk_grid_w();
        int32_t chunk_h = get_chunk_grid_h();
        if (prop.chunk_x >= 0 && prop.chunk_x < chunk_w && prop.chunk_y >= 0 && prop.chunk_y < chunk_h) {
            size_t c_idx = static_cast<size_t>(prop.chunk_y) * chunk_w + prop.chunk_x;
            if (c_idx < _chunk_props.size()) {
                auto& cprops = _chunk_props[c_idx];
                auto it = std::find(cprops.begin(), cprops.end(), static_cast<uint32_t>(best_idx));
                if (it != cprops.end()) {
                    cprops.erase(it);
                }
            }
        }

        const uint64_t drop_item = (prop.prop_type == static_cast<uint8_t>(TerrainPropType::ROCK))
            ? voxel_to_item_id(VoxelBlock::ROCK)
            : ITEM_WOOD;
        EntityID drop_id = spawn_entity(EntityType::ITEM, prop.x, prop.z, 16 * ONE, 1, 0);
        equip_item(drop_id, 0, drop_item);
        _last_dropped_item = drop_id;
    }

    return true;
}

void SimWorld::fast_forward_chunk_trees(int32_t cx, int32_t cy, uint32_t target_tick) {
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (cx < 0 || cx >= chunk_w || cy < 0 || cy >= chunk_h || _chunk_trees.empty()) {
        return;
    }
    size_t c_idx = static_cast<size_t>(cy) * chunk_w + cx;
    if (c_idx >= _chunk_trees.size()) return;

    for (uint32_t tid : _chunk_trees[c_idx]) {
        if (tid >= _terrain_trees.size()) continue;
        TerrainTree& tree = _terrain_trees[tid];
        if (target_tick > tree.last_sim_tick) {
            uint32_t dt = target_tick - tree.last_sim_tick;
            // Tree grows gradually with simulation time (e.g. 1.0 growth over ~6000 ticks)
            int64_t growth_inc = (static_cast<int64_t>(dt) * ONE) / 6000;
            tree.age_growth = std::min(ONE, tree.age_growth + growth_inc);
            tree.last_sim_tick = target_tick;
        }
    }
}



// --- Wood Chopping & Tree Interactions ---
bool SimWorld::chop_tree(int64_t world_x, int64_t world_z, int32_t damage, int64_t max_reach) {
    int32_t dmg = (damage >= 65536) ? (damage / 65536) : damage;
    if (dmg <= 0) dmg = 25;

    int64_t reach = (max_reach > 0) ? max_reach : ((_cell_size_fixed > 0) ? _cell_size_fixed * 2 : 128LL * ONE);
    int64_t reach_sq = mul_fixed(reach, reach);

    int64_t min_dist_sq = INT64_MAX;
    int32_t best_idx = -1;

    for (size_t i = 0; i < _terrain_trees.size(); ++i) {
        const auto& t = _terrain_trees[i];
        if (!t.is_alive()) continue;
        int64_t dx = t.x - world_x;
        int64_t dz = t.z - world_z;
        if (std::abs(dx) > reach || std::abs(dz) > reach) continue;
        int64_t dist_sq = mul_fixed(dx, dx) + mul_fixed(dz, dz);
        if (dist_sq <= reach_sq && dist_sq < min_dist_sq) {
            min_dist_sq = dist_sq;
            best_idx = static_cast<int32_t>(i);
        }
    }

    if (best_idx < 0) return false;

    TerrainTree& tree = _terrain_trees[best_idx];
    tree.health -= dmg;

    if (tree.health <= 0) {
        tree.health = 0;
        tree.flags &= ~static_cast<uint8_t>(TerrainTreeFlags::TREE_ALIVE);
        tree.flags |= static_cast<uint8_t>(TerrainTreeFlags::TREE_FELLED);

        // Remove from chunk tree spatial lookup
        int32_t chunk_w = get_chunk_grid_w();
        int32_t chunk_h = get_chunk_grid_h();
        if (tree.chunk_x >= 0 && tree.chunk_x < chunk_w && tree.chunk_y >= 0 && tree.chunk_y < chunk_h) {
            size_t c_idx = static_cast<size_t>(tree.chunk_y) * chunk_w + tree.chunk_x;
            if (c_idx < _chunk_trees.size()) {
                auto& ctrees = _chunk_trees[c_idx];
                auto it = std::find(ctrees.begin(), ctrees.end(), static_cast<uint32_t>(best_idx));
                if (it != ctrees.end()) {
                    ctrees.erase(it);
                }
            }
        }

        // Deterministic wood drop using ItemData
        uint64_t wood_seed = tree.seed ^ 0x574F4F44ULL ^ (static_cast<uint64_t>(_tick) * 2654435761ULL);
        if (wood_seed == 0) wood_seed = 1;
        ItemData wood_item = ItemData::generate(wood_seed);

        EntityID drop_id = spawn_entity(EntityType::ITEM, tree.x, tree.z, 16 * ONE, 1, 0);
        equip_item(drop_id, 0, ITEM_WOOD);
        _last_dropped_item = drop_id;
        _last_generated_item = wood_item;
    }

    return true;
}

int32_t SimWorld::get_tree_health(uint32_t tree_id) const {
    for (const auto& t : _terrain_trees) {
        if (t.id == tree_id) return t.health;
    }
    return 0;
}

bool SimWorld::is_tree_alive(uint32_t tree_id) const {
    for (const auto& t : _terrain_trees) {
        if (t.id == tree_id) return t.is_alive();
    }
    return false;
}

const TerrainTree* SimWorld::get_tree_by_id(uint32_t tree_id) const {
    for (const auto& t : _terrain_trees) {
        if (t.id == tree_id) return &t;
    }
    return nullptr;
}

const TerrainTree* SimWorld::get_nearest_tree(int64_t world_x, int64_t world_z, int64_t max_reach) const {
    int64_t reach = (max_reach > 0) ? max_reach : ((_cell_size_fixed > 0) ? _cell_size_fixed * 2 : 128LL * ONE);
    int64_t reach_sq = mul_fixed(reach, reach);

    int64_t min_dist_sq = INT64_MAX;
    const TerrainTree* best_tree = nullptr;

    for (const auto& t : _terrain_trees) {
        if (!t.is_alive()) continue;
        int64_t dx = t.x - world_x;
        int64_t dz = t.z - world_z;
        if (std::abs(dx) > reach || std::abs(dz) > reach) continue;
        int64_t dist_sq = mul_fixed(dx, dx) + mul_fixed(dz, dz);
        if (dist_sq <= reach_sq && dist_sq < min_dist_sq) {
            min_dist_sq = dist_sq;
            best_tree = &t;
        }
    }
    return best_tree;
}


bool SimWorld::has_alive_tree_at(int32_t x, int32_t y) const {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height || _cell_size_fixed <= 0) {
        return false;
    }
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t cx = x / CHUNK_SIZE;
    int32_t cy = y / CHUNK_SIZE;

    auto check_tree = [&](const TerrainTree& tree) {
        if (!tree.is_alive()) return false;
        int32_t tree_cell_x = static_cast<int32_t>(tree.x / _cell_size_fixed);
        if (tree.x < 0 && tree.x % _cell_size_fixed != 0) tree_cell_x--;
        int32_t tree_cell_y = static_cast<int32_t>(tree.z / _cell_size_fixed);
        if (tree.z < 0 && tree.z % _cell_size_fixed != 0) tree_cell_y--;
        return tree_cell_x == x && tree_cell_y == y;
    };

    if (!_chunk_trees.empty() && cx >= 0 && cx < chunk_w && cy >= 0 && cy < chunk_h) {
        const auto& tree_indices = get_trees_in_chunk(cx, cy);
        for (uint32_t tid : tree_indices) {
            if (tid < _terrain_trees.size() && check_tree(_terrain_trees[tid])) {
                return true;
            }
        }
        return false;
    }

    for (const auto& tree : _terrain_trees) {
        if (check_tree(tree)) return true;
    }
    return false;
}


void SimWorld::set_terrain_trees(const std::vector<TerrainTree>& trees) {
    _terrain_trees = trees;
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (chunk_w > 0 && chunk_h > 0) {
        _chunk_trees.assign((size_t)chunk_w * chunk_h, {});
        for (size_t i = 0; i < _terrain_trees.size(); ++i) {
            const auto& t = _terrain_trees[i];
            int32_t cx = t.chunk_x;
            int32_t cy = t.chunk_y;
            if (_cell_size_fixed > 0 && cx == 0 && cy == 0 && (t.x != 0 || t.z != 0)) {
                int32_t cell_x = static_cast<int32_t>(t.x / _cell_size_fixed);
                int32_t cell_y = static_cast<int32_t>(t.z / _cell_size_fixed);
                cx = cell_x / CHUNK_SIZE;
                cy = cell_y / CHUNK_SIZE;
            }
            if (t.is_alive() && cx >= 0 && cx < chunk_w && cy >= 0 && cy < chunk_h) {
                _chunk_trees[cy * chunk_w + cx].push_back(static_cast<uint32_t>(i));
            }
        }
    }
}

void SimWorld::add_terrain_tree(const TerrainTree& tree) {
    uint32_t idx = static_cast<uint32_t>(_terrain_trees.size());
    _terrain_trees.push_back(tree);
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (chunk_w > 0 && chunk_h > 0) {
        if (_chunk_trees.size() < (size_t)chunk_w * chunk_h) {
            _chunk_trees.assign((size_t)chunk_w * chunk_h, {});
        }
        int32_t cx = tree.chunk_x;
        int32_t cy = tree.chunk_y;
        if (_cell_size_fixed > 0 && cx == 0 && cy == 0 && (tree.x != 0 || tree.z != 0)) {
            int32_t cell_x = static_cast<int32_t>(tree.x / _cell_size_fixed);
            int32_t cell_y = static_cast<int32_t>(tree.z / _cell_size_fixed);
            cx = cell_x / CHUNK_SIZE;
            cy = cell_y / CHUNK_SIZE;
        }
        if (tree.is_alive() && cx >= 0 && cx < chunk_w && cy >= 0 && cy < chunk_h) {
            _chunk_trees[cy * chunk_w + cx].push_back(idx);
        }
    }
}

