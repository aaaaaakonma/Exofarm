#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

// --- Farming Pipeline ---
bool SimWorld::till_soil(int32_t x, int32_t y) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    int32_t idx = y * _map_width + x;

    if (!_elevation.empty() && _elevation[idx] <= 0) return false;
    if (!_rivers.empty() && _rivers[idx] != 0) return false;
    if (!_lakes.empty() && _lakes[idx] != 0) return false;
    if (!_structure_type.empty() && _structure_type[idx] != 0) return false;
    if (has_alive_tree_at(x, y)) return false;

    uint8_t st = _surface_type[idx];
    if (st == static_cast<uint8_t>(Generation::SurfaceType::WATER_DEEP) ||
        st == static_cast<uint8_t>(Generation::SurfaceType::ROCK_CLIFF)) {
        return false;
    }

    _surface_type[idx] = static_cast<uint8_t>(Generation::SurfaceType::TILLED_SOIL);

    int64_t new_comp = static_cast<int64_t>(_soil_compactness[idx]) - 30LL * ONE;
    if (new_comp < 10LL * ONE) new_comp = 10LL * ONE;
    _soil_compactness[idx] = static_cast<int32_t>(new_comp);
    return true;
}

bool SimWorld::water_soil(int32_t x, int32_t y, int64_t amount) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    int32_t idx = y * _map_width + x;

    int64_t amt = amount;
    if (amt <= 0) {
        amt = 30LL * ONE;
    } else if (amt > 0 && amt <= 100) {
        amt = amt * ONE;
    }

    int64_t new_w = static_cast<int64_t>(_water_table[idx]) + amt;
    if (new_w > 100LL * ONE) new_w = 100LL * ONE;
    _water_table[idx] = static_cast<int32_t>(new_w);
    return true;
}

bool SimWorld::plant_crop(int32_t x, int32_t y, uint8_t crop_type, uint8_t prefix, uint8_t suffix, uint8_t implicit) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    if (crop_type == 0) return false;
    int32_t idx = y * _map_width + x;

    // Check tilled soil
    if (_surface_type[idx] != static_cast<uint8_t>(Generation::SurfaceType::TILLED_SOIL)) {
        return false;
    }

    if (_crop_type[idx] == 0) {
        _planted_tile_indices.push_back(idx);
        std::sort(_planted_tile_indices.begin(), _planted_tile_indices.end());
    }
    _crop_type[idx] = crop_type;
    _crop_growth[idx] = 0;
    _crop_health[idx] = static_cast<int32_t>(100 * ONE);
    _crop_prefix[idx] = prefix;
    _crop_suffix[idx] = suffix;
    _crop_implicit[idx] = implicit;
    return true;
}

bool SimWorld::harvest_crop(int32_t x, int32_t y) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    int32_t idx = y * _map_width + x;
    if (_crop_type[idx] == 0) return false;

    // Verify crop maturity (crop_growth >= 100 * ONE)
    if (_crop_growth[idx] < 100 * ONE) return false;

    uint8_t c_type = _crop_type[idx];
    uint8_t c_pre = _crop_prefix[idx];

    // Clear the crop tile
    _crop_type[idx] = 0;
    _crop_growth[idx] = 0;
    _crop_health[idx] = 0;
    _crop_prefix[idx] = 0;
    _crop_suffix[idx] = 0;
    _crop_implicit[idx] = 0;

    auto it = std::lower_bound(_planted_tile_indices.begin(), _planted_tile_indices.end(), idx);
    if (it != _planted_tile_indices.end() && *it == idx) {
        _planted_tile_indices.erase(it);
    }

    // Produce deterministic harvest item drops
    int64_t cell_sz = _cell_size_fixed > 0 ? _cell_size_fixed : 64LL * ONE;
    int64_t drop_x = static_cast<int64_t>(x) * cell_sz + (cell_sz / 2);
    int64_t drop_y = static_cast<int64_t>(y) * cell_sz + (cell_sz / 2);

    uint64_t harvest_seed = (static_cast<uint64_t>(idx) * 73856093ULL) ^
                            (static_cast<uint64_t>(c_type) * 19349663ULL) ^
                            (static_cast<uint64_t>(_tick) * 83492791ULL) ^
                            0x43524F50ULL; // "CROP"
    if (harvest_seed == 0) harvest_seed = 1;
    ItemData crop_item = ItemData::generate(harvest_seed);

    uint64_t drop_item_id = crop_to_item_id(c_type);
    if (drop_item_id == 0) drop_item_id = harvest_seed;

    EntityID drop_id = spawn_entity(EntityType::ITEM, drop_x, drop_y, 16 * ONE, 1, 0);
    equip_item(drop_id, 0, drop_item_id);
    _last_dropped_item = drop_id;
    _last_generated_item = crop_item;

    if (c_pre == static_cast<uint8_t>(CropPrefix::SUCCULENT_FRUIT)) {
        EntityID bonus_id = spawn_entity(EntityType::ITEM, drop_x + (4 * ONE), drop_y + (4 * ONE), 16 * ONE, 1, 0);
        equip_item(bonus_id, 0, drop_item_id);
    }

    return true;
}

bool SimWorld::is_crop_mature(int32_t x, int32_t y) const {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    int32_t idx = y * _map_width + x;
    return (_crop_type[idx] != 0 && _crop_growth[idx] >= 100 * ONE);
}

int32_t SimWorld::get_soil_moisture(int32_t x, int32_t y) const {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return 0;
    return _water_table[y * _map_width + x];
}

int32_t SimWorld::get_soil_compactness(int32_t x, int32_t y) const {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return 0;
    return _soil_compactness[y * _map_width + x];
}

void SimWorld::tick_crops() {
    if (_map_width <= 0 || _map_height <= 0) return;
    
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (chunk_w <= 0 || chunk_h <= 0 || _chunk_tiers.size() < (size_t)chunk_w * chunk_h) return;
    size_t total_cells = (size_t)_map_width * _map_height;
    
    // Determine whether to use sparse iteration or dense scan
    // Threshold is 10% of total map cells
    bool use_sparse = (_planted_tile_indices.size() * 10 < total_cells);
    std::vector<int32_t> new_crops;
    
    auto update_crop_cell = [&](int32_t idx) {
        if (_crop_type[idx] == 0) return;
        
        int32_t x = idx % _map_width;
        int32_t y = idx / _map_width;
        int32_t cx = x / CHUNK_SIZE;
        int32_t cy = y / CHUNK_SIZE;
        
        if (cx < 0 || cx >= chunk_w || cy < 0 || cy >= chunk_h) return;
        
        uint8_t tier = _chunk_tiers[cy * chunk_w + cx];
        if (tier == TIER_FROZEN) return;
        
        int32_t dt = 0;
        if (tier == TIER_ACTIVE) {
            // Temporal interleaving: update 1/60th of the active crops on each frame
            if (idx % 60 == static_cast<int32_t>(_tick % 60)) {
                dt = 60;
            }
        } else if (tier == TIER_SLOW) {
            // Update TIER_SLOW crops less frequently
            if (_tick % 600 == 0) {
                dt = 600;
            }
        }
        
        if (dt > 0) {
            int64_t G_base = (ONE * dt) / 20; // grows fully in 20 seconds
            
            CropImplicit implicit = static_cast<CropImplicit>(_crop_implicit[idx]);
            CropPrefix prefix = static_cast<CropPrefix>(_crop_prefix[idx]);
            CropSuffix suffix = static_cast<CropSuffix>(_crop_suffix[idx]);

            // Apply Implicit growth rate modifiers
            if (implicit == CropImplicit::WILD) {
                G_base = (G_base * 80) / 100; // -20%
                
                // Wild fixes Nitrogen to soil
                int64_t n_fixed = (1LL * dt * ONE) / 1000;
                int64_t val = (int64_t)_soil_nitrogen[idx] + n_fixed;
                if (val > 100 * ONE) val = 100 * ONE;
                _soil_nitrogen[idx] = static_cast<int32_t>(val);
            } else if (implicit == CropImplicit::DOMESTICATED) {
                G_base = (G_base * 120) / 100; // +20%
            }

            // Apply Prefix growth rate modifiers
            if (prefix == CropPrefix::BROAD_LEAF) {
                G_base = (G_base * 120) / 100; // +20% from photosynthesis
            } else if (prefix == CropPrefix::SUCCULENT_FRUIT) {
                G_base = (G_base * 110) / 100; // +10% growth rate, +50% scion yield factor
            }

            // Apply Suffix growth modifiers
            if (suffix == CropSuffix::MYCORRHIZAL_ROOT) {
                // Symbiote generates Phosphorus
                int64_t p_fixed = (1LL * dt * ONE) / 1000;
                int64_t val = (int64_t)_soil_phosphorus[idx] + p_fixed;
                if (val > 100 * ONE) val = 100 * ONE;
                _soil_phosphorus[idx] = static_cast<int32_t>(val);
            }

            // Moisture Factor (optimal range 50% to 80%)
            int64_t moisture = _water_table[idx];
            int64_t M_factor = ONE;
            if (moisture < 50 * ONE) {
                int64_t penalty = ONE - div_fixed(moisture, 50 * ONE);
                // TUBEROUS_ROOT stores water, halves low moisture penalty
                if (suffix == CropSuffix::TUBEROUS_ROOT) {
                    penalty /= 2;
                }
                M_factor = ONE - penalty;
            } else if (moisture > 80 * ONE) {
                int64_t penalty = div_fixed(moisture - 80 * ONE, 20 * ONE);
                // ADVENTITIOUS_ROOT halves high moisture penalty
                if (suffix == CropSuffix::ADVENTITIOUS_ROOT) {
                    penalty /= 2;
                }
                M_factor = ONE - penalty;
                if (M_factor < 0) M_factor = 0;
            }

            // Organic gets half water penalty (double water resiliency)
            if (implicit == CropImplicit::ORGANIC && M_factor < ONE) {
                M_factor = ONE - (ONE - M_factor) / 2;
            }
            
            // Nutrient requirements & consumption rates per Crop Type
            int64_t req_n = 10 * ONE;
            int64_t req_p = 10 * ONE;
            int64_t req_k = 10 * ONE;
            int64_t req_ca = 5 * ONE;
            int64_t req_mg = 5 * ONE;
            int64_t req_s = 5 * ONE;

            int64_t consume_n = (2LL * dt * ONE) / 1000;
            int64_t consume_p = (2LL * dt * ONE) / 1000;
            int64_t consume_k = (2LL * dt * ONE) / 1000;
            int64_t consume_ca = (1LL * dt * ONE) / 1000;
            int64_t consume_mg = (1LL * dt * ONE) / 1000;
            int64_t consume_s = (1LL * dt * ONE) / 1000;

            uint8_t type = _crop_type[idx];
            if (type == 1) { // Wheat
                req_n = 15 * ONE; req_k = 15 * ONE; req_ca = 8 * ONE;
                consume_n *= 2; consume_k *= 2; consume_ca *= 2;
            } else if (type == 2) { // Corn
                req_n = 20 * ONE; req_p = 15 * ONE; req_mg = 8 * ONE;
                consume_n = (consume_n * 5) / 2; consume_p *= 2; consume_mg *= 2;
            } else if (type == 3) { // Soy
                req_n = 4 * ONE; req_p = 18 * ONE; req_k = 12 * ONE; req_s = 10 * ONE;
                consume_n /= 2; consume_p = (consume_p * 5) / 2; consume_k = (consume_k * 3) / 2; consume_s *= 3;
            } else if (type == 4) { // Carrot
                req_n = 12 * ONE; req_p = 14 * ONE; req_k = 18 * ONE; req_ca = 10 * ONE;
                consume_k *= 2; consume_ca *= 2;
            } else if (type == 5) { // Potato
                req_n = 14 * ONE; req_p = 18 * ONE; req_k = 20 * ONE; req_mg = 8 * ONE;
                consume_p *= 2; consume_k = (consume_k * 5) / 2; consume_mg *= 2;
            }

            // Apply Implicit nutrient requirement modifiers
            if (implicit == CropImplicit::DOMESTICATED) {
                req_n = (req_n * 120) / 100;
                req_p = (req_p * 120) / 100;
                req_k = (req_k * 120) / 100;
                req_ca = (req_ca * 120) / 100;
                req_mg = (req_mg * 120) / 100;
                req_s = (req_s * 120) / 100;
                
                consume_n = (consume_n * 120) / 100;
                consume_p = (consume_p * 120) / 100;
                consume_k = (consume_k * 120) / 100;
                consume_ca = (consume_ca * 120) / 100;
                consume_mg = (consume_mg * 120) / 100;
                consume_s = (consume_s * 120) / 100;
            }

            // Apply Suffix root nutrient absorption modifiers
            if (suffix == CropSuffix::FIBROUS_ROOT) {
                consume_n = (consume_n * 70) / 100;
                consume_p = (consume_p * 70) / 100;
                consume_k = (consume_k * 70) / 100;
                consume_ca = (consume_ca * 70) / 100;
                consume_mg = (consume_mg * 70) / 100;
                consume_s = (consume_s * 70) / 100;
            }

            // Calculate factors for N, P, K, Ca, Mg, S
            auto calc_factor = [](int32_t val, int64_t req) {
                if (req <= 0) return ONE;
                if (val >= req) return ONE;
                return div_fixed(val, req);
            };

            int64_t N_factor = calc_factor(_soil_nitrogen[idx], req_n);
            int64_t P_factor = calc_factor(_soil_phosphorus[idx], req_p);
            int64_t K_factor = calc_factor(_soil_potassium[idx], req_k);
            int64_t Ca_factor = calc_factor(_soil_calcium[idx], req_ca);
            int64_t Mg_factor = calc_factor(_soil_magnesium[idx], req_mg);
            int64_t S_factor = calc_factor(_soil_sulfur[idx], req_s);
            
            // Compactness Factor (hinders above 50%)
            int64_t compactness = _soil_compactness[idx];
            int64_t C_factor = ONE;
            if (suffix != CropSuffix::TAP_ROOT) {
                if (compactness > 50 * ONE) {
                    C_factor = ONE - div_fixed(compactness - 50 * ONE, 100 * ONE);
                    if (C_factor < 13107) C_factor = 13107; // root growth clamped to min 20%
                }
            }
            
            // Calculate final growth rate
            int64_t growth_rate = mul_fixed(G_base, M_factor);
            growth_rate = mul_fixed(growth_rate, N_factor);
            growth_rate = mul_fixed(growth_rate, P_factor);
            growth_rate = mul_fixed(growth_rate, K_factor);
            growth_rate = mul_fixed(growth_rate, Ca_factor);
            growth_rate = mul_fixed(growth_rate, Mg_factor);
            growth_rate = mul_fixed(growth_rate, S_factor);
            growth_rate = mul_fixed(growth_rate, C_factor);
            
            _crop_growth[idx] += static_cast<int32_t>(growth_rate);
            if (_crop_growth[idx] > 100 * ONE) {
                _crop_growth[idx] = static_cast<int32_t>(100 * ONE);
            }
            
            // Consume nutrients from soil
            auto consume_nutrient = [](int32_t& current, int64_t amount) {
                int64_t val = (int64_t)current - amount;
                current = static_cast<int32_t>(val < 0 ? 0 : val);
            };

            consume_nutrient(_soil_nitrogen[idx], consume_n);
            consume_nutrient(_soil_phosphorus[idx], consume_p);
            consume_nutrient(_soil_potassium[idx], consume_k);
            consume_nutrient(_soil_calcium[idx], consume_ca);
            consume_nutrient(_soil_magnesium[idx], consume_mg);
            consume_nutrient(_soil_sulfur[idx], consume_s);
            
            // Health simulation (decay if too dry/flooded)
            int64_t health_decay = (dt * ONE) / 200;
            int64_t health_regen = (dt * ONE) / 500;
            
            if (prefix == CropPrefix::THICK_STEM) {
                health_decay = (health_decay * 70) / 100;
                health_regen = (health_regen * 130) / 100;
            }
            if (prefix == CropPrefix::THORNY_STEM) {
                health_decay = (health_decay * 70) / 100;
            }
            if (implicit == CropImplicit::HEIRLOOM) {
                health_decay = (health_decay * 90) / 100;
                health_regen = (health_regen * 110) / 100;
            }
            if (implicit == CropImplicit::ORGANIC) {
                health_decay = (health_decay * 70) / 100;
            }

            if (moisture < 10 * ONE || moisture > 95 * ONE) {
                _crop_health[idx] -= static_cast<int32_t>(health_decay);
            } else {
                _crop_health[idx] += static_cast<int32_t>(health_regen);
            }
            
            if (_crop_health[idx] < 0) {
                _crop_health[idx] = 0;
                // Crop dies: clear it
                _crop_type[idx] = 0;
                _crop_growth[idx] = 0;
                _crop_prefix[idx] = 0;
                _crop_suffix[idx] = 0;
                _crop_implicit[idx] = 0;
            } else if (_crop_health[idx] > 100 * ONE) {
                _crop_health[idx] = static_cast<int32_t>(100 * ONE);
            }

            // --- Breeding / Mutation Logic ---
            if (_crop_type[idx] != 0 && _crop_growth[idx] >= 100 * ONE) {
                SplitMix64 cell_rng(_crit_seed + _tick + idx);
                
                int32_t breed_check = (implicit == CropImplicit::HEIRLOOM) ? 150 : 300;
                
                if (cell_rng.next() % breed_check == 0) {
                    int32_t dx[4] = {-1, 1, 0, 0};
                    int32_t dy[4] = {0, 0, -1, 1};
                    int dir = cell_rng.next_range(0, 3);
                    int32_t nx = x + dx[dir];
                    int32_t ny = y + dy[dir];
                    
                    if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                        int32_t n_idx = ny * _map_width + nx;
                        if (_crop_type[n_idx] == 0) {
                            // Find partner adjacent to n_idx
                            int32_t partner_idx = -1;
                            for (int p_dir = 0; p_dir < 4; ++p_dir) {
                                int32_t px = nx + dx[p_dir];
                                int32_t py = ny + dy[p_dir];
                                if (px >= 0 && px < _map_width && py >= 0 && py < _map_height) {
                                    int32_t p_idx = py * _map_width + px;
                                    if (p_idx != idx && _crop_type[p_idx] != 0 && _crop_growth[p_idx] >= 100 * ONE) {
                                        partner_idx = p_idx;
                                        break;
                                    }
                                }
                            }

                            // If we have a partner, breed. Otherwise, 20% chance to self-pollinate.
                            bool should_breed = (partner_idx != -1) || (cell_rng.next() % 5 == 0);
                            if (should_breed) {
                                int32_t p_idx = (partner_idx != -1) ? partner_idx : idx;
                                
                                // Child crop type
                                uint8_t child_type = (cell_rng.next() % 2 == 0) ? _crop_type[idx] : _crop_type[p_idx];
                                
                                // Base mutation chance: 20%. Increased by WILD implicit and VARIEGATED_LEAF prefix.
                                uint32_t mutation_chance = 20;
                                if (_crop_implicit[idx] == static_cast<uint8_t>(CropImplicit::WILD)) {
                                    mutation_chance += 15;
                                }
                                if (_crop_implicit[p_idx] == static_cast<uint8_t>(CropImplicit::WILD)) {
                                    mutation_chance += 15;
                                }
                                if (_crop_prefix[idx] == static_cast<uint8_t>(CropPrefix::VARIEGATED_LEAF)) {
                                    mutation_chance += 15;
                                }
                                if (_crop_prefix[p_idx] == static_cast<uint8_t>(CropPrefix::VARIEGATED_LEAF)) {
                                    mutation_chance += 15;
                                }

                                // Implicit inheritance vs mutation
                                uint8_t child_implicit = 0;
                                if ((cell_rng.next() % 100) < mutation_chance) {
                                    child_implicit = static_cast<uint8_t>(cell_rng.next_range(1, static_cast<int>(CropImplicit::COUNT) - 1));
                                } else {
                                    child_implicit = (cell_rng.next() % 2 == 0) ? _crop_implicit[idx] : _crop_implicit[p_idx];
                                }

                                // Prefix inheritance vs mutation
                                uint8_t child_prefix = 0;
                                if ((cell_rng.next() % 100) < mutation_chance) {
                                    child_prefix = static_cast<uint8_t>(cell_rng.next_range(1, static_cast<int>(CropPrefix::COUNT) - 1));
                                } else {
                                    child_prefix = (cell_rng.next() % 2 == 0) ? _crop_prefix[idx] : _crop_prefix[p_idx];
                                }

                                // Suffix inheritance vs mutation
                                uint8_t child_suffix = 0;
                                if ((cell_rng.next() % 100) < mutation_chance) {
                                    child_suffix = static_cast<uint8_t>(cell_rng.next_range(1, static_cast<int>(CropSuffix::COUNT) - 1));
                                } else {
                                    child_suffix = (cell_rng.next() % 2 == 0) ? _crop_suffix[idx] : _crop_suffix[p_idx];
                                }

                                // Spawn the new hybrid seed
                                _crop_type[n_idx] = child_type;
                                _crop_growth[n_idx] = 0;
                                _crop_health[n_idx] = static_cast<int32_t>(100 * ONE);
                                _crop_prefix[n_idx] = child_prefix;
                                _crop_suffix[n_idx] = child_suffix;
                                _crop_implicit[n_idx] = child_implicit;
                                
                                new_crops.push_back(n_idx);
                            }
                        }
                    }
                }
            }
        }
    };
    
    if (use_sparse) {
        // Iterate only over planted tiles.
        size_t original_size = _planted_tile_indices.size();
        for (size_t i = 0; i < original_size; ++i) {
            update_crop_cell(_planted_tile_indices[i]);
        }
        // Clean up dead crops from _planted_tile_indices
        auto it = std::remove_if(_planted_tile_indices.begin(), _planted_tile_indices.end(), [&](int32_t idx) {
            return _crop_type[idx] == 0;
        });
        if (it != _planted_tile_indices.end()) {
            _planted_tile_indices.erase(it, _planted_tile_indices.end());
        }
    } else {
        // Dense scan
        for (size_t i = 0; i < total_cells; ++i) {
            update_crop_cell(static_cast<int32_t>(i));
        }
    }

    if (!new_crops.empty()) {
        for (int32_t n_idx : new_crops) {
            _planted_tile_indices.push_back(n_idx);
        }
        std::sort(_planted_tile_indices.begin(), _planted_tile_indices.end());
        _planted_tile_indices.erase(std::unique(_planted_tile_indices.begin(), _planted_tile_indices.end()), _planted_tile_indices.end());
    }
}

void SimWorld::apply_fertilizer(int32_t x, int32_t y, int64_t n, int64_t p, int64_t k, int64_t ca, int64_t mg, int64_t s) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return;
    int32_t idx = y * _map_width + x;

    auto add_clamp = [](int32_t& current, int64_t amount) {
        int64_t val = (int64_t)current + amount;
        if (val < 0) val = 0;
        if (val > 100 * ONE) val = 100 * ONE;
        current = static_cast<int32_t>(val);
    };

    add_clamp(_soil_nitrogen[idx], n);
    add_clamp(_soil_phosphorus[idx], p);
    add_clamp(_soil_potassium[idx], k);
    add_clamp(_soil_calcium[idx], ca);
    add_clamp(_soil_magnesium[idx], mg);
    add_clamp(_soil_sulfur[idx], s);
}

void SimWorld::_do_place_structure(int32_t x, int32_t y, uint8_t structure_type) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return;
    if (structure_type == (uint8_t)StructureType::NONE) {
        _do_remove_structure(x, y);
        return;
    }
    int32_t idx = y * _map_width + x;
    if (_crop_type[idx] != 0) return; // Cannot place on top of crop

    if (_structure_type[idx] == (uint8_t)StructureType::PUMP && structure_type != (uint8_t)StructureType::PUMP) {
        _hydraulic_graph.remove_pump(idx);
    }

    _structure_type[idx] = structure_type;
    _water_pressure[idx] = 0;
    if (!_water_stored.empty()) _water_stored[idx] = 0;
    if (!_power_stored.empty()) _power_stored[idx] = 0;

    auto it = std::lower_bound(_placed_structures.begin(), _placed_structures.end(), idx);
    if (it == _placed_structures.end() || *it != idx) {
        _placed_structures.insert(it, idx);
    }

    if (structure_type == (uint8_t)StructureType::PUMP) {
        // Register pump extraction with hydraulic graph (1.5 units/tick)
        _hydraulic_graph.add_pump(idx, 15LL * ONE / 10);
    }

    tick_power(false);
}

void SimWorld::_do_remove_structure(int32_t x, int32_t y) {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return;
    int32_t idx = y * _map_width + x;
    if (_structure_type[idx] == (uint8_t)StructureType::PUMP) {
        _hydraulic_graph.remove_pump(idx);
    }
    _structure_type[idx] = 0;
    _water_pressure[idx] = 0;
    if (!_water_stored.empty()) _water_stored[idx] = 0;
    if (!_power_grid_id.empty()) _power_grid_id[idx] = -1;
    if (!_power_generated.empty()) _power_generated[idx] = 0;
    if (!_power_consumed.empty()) _power_consumed[idx] = 0;
    if (!_power_stored.empty()) _power_stored[idx] = 0;
    if (!_tile_powered.empty()) _tile_powered[idx] = 0;

    auto it = std::lower_bound(_placed_structures.begin(), _placed_structures.end(), idx);
    if (it != _placed_structures.end() && *it == idx) {
        _placed_structures.erase(it);
    }

    tick_power(false);
}

void SimWorld::place_structure(int32_t x, int32_t y, uint8_t structure_type) {
    _do_place_structure(x, y, structure_type);
}

void SimWorld::remove_structure(int32_t x, int32_t y) {
    _do_remove_structure(x, y);
}


bool SimWorld::can_place_structure(int32_t x, int32_t y, uint8_t structure_type) const {
    if (x < 0 || x >= _map_width || y < 0 || y >= _map_height) return false;
    if (structure_type == (uint8_t)StructureType::NONE) return false;
    int32_t idx = y * _map_width + x;

    if (!_structure_type.empty() && _structure_type[idx] != 0) return false;
    if (!_crop_type.empty() && _crop_type[idx] != 0) return false;
    if (has_alive_tree_at(x, y)) return false;

    uint8_t surf = _surface_type.empty() ? 0 : _surface_type[idx];
    int32_t elev = _elevation.empty() ? ONE : _elevation[idx];

    if (structure_type == (uint8_t)StructureType::BRIDGE) {
        return elev <= 0 ||
               surf == (uint8_t)Generation::SurfaceType::WATER_DEEP ||
               surf == (uint8_t)Generation::SurfaceType::WATER_SHALLOW ||
               (!_rivers.empty() && _rivers[idx] != 0) ||
               (!_lakes.empty() && _lakes[idx] != 0);
    }

    if (structure_type == (uint8_t)StructureType::HYDRO_TURBINE) {
        if (surf == (uint8_t)Generation::SurfaceType::ROCK_CLIFF) return false;
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                int32_t nx = x + dx;
                int32_t ny = y + dy;
                if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                    int32_t n_idx = ny * _map_width + nx;
                    if ((!_rivers.empty() && _rivers[n_idx] != 0) ||
                        (!_water_depth.empty() && _water_depth[n_idx] > 0)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    if (structure_type == (uint8_t)StructureType::PUMP) {
        if (surf == (uint8_t)Generation::SurfaceType::ROCK_CLIFF) return false;
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                int32_t nx = x + dx;
                int32_t ny = y + dy;
                if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                    int32_t n_idx = ny * _map_width + nx;
                    if ((!_rivers.empty() && _rivers[n_idx] != 0) ||
                        (!_lakes.empty() && _lakes[n_idx] != 0) ||
                        (!_water_depth.empty() && _water_depth[n_idx] > 0) ||
                        (!_elevation.empty() && _elevation[n_idx] <= 0)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    // Standard land structures (Well, Channel, Sprinklers, Solar Panel, Battery, Power Pole)
    if (elev <= 0) return false;
    if (!_rivers.empty() && _rivers[idx] != 0) return false;
    if (!_lakes.empty() && _lakes[idx] != 0) return false;
    if (surf == (uint8_t)Generation::SurfaceType::WATER_DEEP ||
        surf == (uint8_t)Generation::SurfaceType::WATER_SHALLOW ||
        surf == (uint8_t)Generation::SurfaceType::ROCK_CLIFF) {
        return false;
    }
    return true;
}

bool SimWorld::try_place_structure(int32_t x, int32_t y, uint8_t structure_type) {
    if (!can_place_structure(x, y, structure_type)) return false;
    _do_place_structure(x, y, structure_type);
    return true;
}


void SimWorld::damage_crop(int32_t idx, int32_t amount) {
    if (idx < 0 || idx >= (int32_t)_crop_health.size()) return;
    if (_crop_type[idx] == 0) return;
    
    int64_t val = (int64_t)_crop_health[idx] - amount;
    if (val <= 0) {
        _crop_type[idx] = 0;
        _crop_growth[idx] = 0;
        _crop_health[idx] = 0;
        _crop_prefix[idx] = 0;
        _crop_suffix[idx] = 0;
        _crop_implicit[idx] = 0;
        auto it = std::lower_bound(_planted_tile_indices.begin(), _planted_tile_indices.end(), idx);
        if (it != _planted_tile_indices.end() && *it == idx) {
            _planted_tile_indices.erase(it);
        }
    } else {
        _crop_health[idx] = static_cast<int32_t>(val);
    }
}

