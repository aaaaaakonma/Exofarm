#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

void SimWorld::_do_spawn_bot(EntityID bot_id, uint8_t bot_type, int64_t x, int64_t y) {
    int64_t radius = 20LL * ONE;
    int32_t health = 100;
    _entities.spawn(bot_id, EntityType::BOT, x, y, radius, health, 0);
    uint32_t idx = _entities.get_dense_idx(bot_id);
    _entities.get_chaos().flags[idx] |= (uint8_t)EntityFlags::ACTIVE;

    _sync_node_aabb(idx);

    BotState b;
    b.entity_id = bot_id;
    b.bot_type = bot_type;
    b.current_job = 0;
    b.target_x = 0;
    b.target_y = 0;
    b.seed_type = 0;
    _bot_states.push_back(b);
}

void SimWorld::_do_set_bot_job(EntityID bot_id, uint8_t job, int32_t tx, int32_t ty, uint8_t seed_type) {
    for (auto& b : _bot_states) {
        if (b.entity_id == bot_id) {
            b.current_job = job;
            b.target_x = tx;
            b.target_y = ty;
            b.seed_type = seed_type;
            break;
        }
    }
}

void SimWorld::_do_upload_bot_program(EntityID bot_id, const uint16_t* opcodes, uint16_t size) {
    for (auto& b : _bot_states) {
        if (b.entity_id == bot_id) {
            b.program_size = size > 32 ? 32 : size;
            for (uint16_t i = 0; i < b.program_size; ++i) {
                b.program[i] = opcodes[i];
            }
            b.pc = 0;
            break;
        }
    }
}

void SimWorld::_do_wire_bot_ports(EntityID bot_id, int32_t sx, int32_t sy, int32_t ax, int32_t ay) {
    for (auto& b : _bot_states) {
        if (b.entity_id == bot_id) {
            b.sensor_x = sx;
            b.sensor_y = sy;
            b.actuator_x = ax;
            b.actuator_y = ay;
            break;
        }
    }
}

EntityID SimWorld::spawn_bot(uint8_t bot_type, int64_t x, int64_t y) {
    EntityID id = _next_id++;
    _do_spawn_bot(id, bot_type, x, y);
    return id;
}

void SimWorld::set_bot_job(EntityID bot_id, uint8_t job, int32_t tx, int32_t ty, uint8_t seed_type) {
    _do_set_bot_job(bot_id, job, tx, ty, seed_type);
}

void SimWorld::upload_bot_program(EntityID bot_id, const std::vector<uint16_t>& opcodes) {
    _do_upload_bot_program(bot_id, opcodes.data(), (uint16_t)opcodes.size());
}

void SimWorld::wire_bot_ports(EntityID bot_id, int32_t sx, int32_t sy, int32_t ax, int32_t ay) {
    _do_wire_bot_ports(bot_id, sx, sy, ax, ay);
}

void SimWorld::tick_bots() {
    auto& chaos = _entities.get_chaos();
    
    // Clear dynamic actuator signals at start of tick
    std::fill(_actuator_activated.begin(), _actuator_activated.end(), 0);

    for (auto& b : _bot_states) {
        uint32_t idx = _entities.get_dense_idx(b.entity_id);
        if (idx == (uint32_t)-1) continue;
        if (chaos.flags[idx] & (uint8_t)EntityFlags::DEAD) continue;

        // 1. Run IoT Node Scripting VM (stationary processor)
        if (b.bot_type == (uint8_t)BotType::IOT_NODE) {
            b.pc = 0;
            int instructions_executed = 0;
            while (b.pc < b.program_size && instructions_executed < 16) {
                uint16_t instr = b.program[b.pc];
                uint8_t opcode = (instr >> 8) & 0xFF;
                uint8_t arg = instr & 0xFF;
                
                b.pc++;
                instructions_executed++;

                switch (opcode) {
                    case 0: // HALT
                        b.pc = b.program_size;
                        break;
                    case 1: { // LOAD reg, val
                        uint8_t reg = (arg >> 6) & 0x3;
                        int32_t val = arg & 0x3F;
                        b.registers[reg] = val;
                        break;
                    }
                    case 2: { // READ_MOISTURE reg
                        uint8_t reg = arg & 0x3;
                        if (b.sensor_x >= 0 && b.sensor_x < _map_width && b.sensor_y >= 0 && b.sensor_y < _map_height) {
                            int32_t s_idx = b.sensor_y * _map_width + b.sensor_x;
                            b.registers[reg] = _water_table[s_idx] / ONE;
                        } else {
                            b.registers[reg] = 0;
                        }
                        break;
                    }
                    case 3: { // READ_CROP_GROWTH reg
                        uint8_t reg = arg & 0x3;
                        if (b.sensor_x >= 0 && b.sensor_x < _map_width && b.sensor_y >= 0 && b.sensor_y < _map_height) {
                            int32_t s_idx = b.sensor_y * _map_width + b.sensor_x;
                            b.registers[reg] = _crop_growth[s_idx] / ONE;
                        } else {
                            b.registers[reg] = 0;
                        }
                        break;
                    }
                    case 4: { // WRITE_ACTUATOR reg/val
                        uint8_t is_reg = (arg >> 7) & 0x1;
                        int32_t val = 0;
                        if (is_reg) {
                            uint8_t reg = (arg >> 5) & 0x3;
                            val = b.registers[reg];
                        } else {
                            val = arg & 0x7F;
                        }
                        if (b.actuator_x >= 0 && b.actuator_x < _map_width && b.actuator_y >= 0 && b.actuator_y < _map_height) {
                            int32_t a_idx = b.actuator_y * _map_width + b.actuator_x;
                            _actuator_activated[a_idx] = (val > 0) ? 1 : 0;
                        }
                        break;
                    }
                    case 5: { // CMP reg, val
                        uint8_t reg = (arg >> 6) & 0x3;
                        int32_t val = arg & 0x3F;
                        if (b.registers[reg] < val) b.cmp_result = -1;
                        else if (b.registers[reg] > val) b.cmp_result = 1;
                        else b.cmp_result = 0;
                        break;
                    }
                    case 6: { // JMP addr
                        b.pc = arg;
                        break;
                    }
                    case 7: { // JLT addr
                        if (b.cmp_result < 0) b.pc = arg;
                        break;
                    }
                    case 8: { // JGT addr
                        if (b.cmp_result > 0) b.pc = arg;
                        break;
                    }
                    case 9: { // ADD reg, val
                        uint8_t reg = (arg >> 6) & 0x3;
                        int32_t val = arg & 0x3F;
                        b.registers[reg] += val;
                        break;
                    }
                    case 10: { // SUB reg, val
                        uint8_t reg = (arg >> 6) & 0x3;
                        int32_t val = arg & 0x3F;
                        b.registers[reg] -= val;
                        break;
                    }
                    default:
                        break;
                }
            }
            continue; // Node bots are stationary and do not run job navigation
        }

        // 2. Job-Oriented Navigation for Mobile Bots (Humanoid, Drone, Combine)
        int64_t speed = 1LL * ONE; // Default Humanoid
        if (b.bot_type == (uint8_t)BotType::DRONE) speed = 4LL * ONE;
        else if (b.bot_type == (uint8_t)BotType::COMBINE) speed = 2LL * ONE;

        // Powered Grid Boost: 1.5x speed when operating within 10 tiles of a powered structure
        if (_cell_size_fixed > 0 && !_placed_structures.empty() && !_tile_powered.empty()) {
            int32_t bx = static_cast<int32_t>(chaos.positions_x[idx] / _cell_size_fixed);
            int32_t by = static_cast<int32_t>(chaos.positions_y[idx] / _cell_size_fixed);
            for (int32_t s_idx : _placed_structures) {
                if (s_idx >= 0 && s_idx < static_cast<int32_t>(_tile_powered.size()) && _tile_powered[s_idx] >= 50) {
                    int32_t sx = s_idx % _map_width;
                    int32_t sy = s_idx / _map_width;
                    int32_t ddx = sx - bx;
                    int32_t ddy = sy - by;
                    if (ddx * ddx + ddy * ddy <= 100) {
                        speed = (speed * 3) / 2;
                        break;
                    }
                }
            }
        }

        if (b.current_job == 0) { // IDLE
            chaos.velocities_x[idx] = 0;
            chaos.velocities_y[idx] = 0;
            continue;
        }

        // Target coordinates in world space (tile center)
        int64_t dest_x = b.target_x * _cell_size_fixed + _cell_size_fixed / 2;
        int64_t dest_y = b.target_y * _cell_size_fixed + _cell_size_fixed / 2;
        int64_t dx = dest_x - chaos.positions_x[idx];
        int64_t dy = dest_y - chaos.positions_y[idx];
        
        int64_t dist_sq = mul_fixed(dx, dx) + mul_fixed(dy, dy);
        int64_t dist = sqrt_fixed(dist_sq);
        
        if (dist > 10LL * ONE) {
            // Move toward target
            int64_t dir_x = div_fixed(dx, dist);
            int64_t dir_y = div_fixed(dy, dist);
            chaos.velocities_x[idx] = mul_fixed(dir_x, speed);
            chaos.velocities_y[idx] = mul_fixed(dir_y, speed);
            
            // Integrate position manually to ensure they update for this tick
            chaos.positions_x[idx] += chaos.velocities_x[idx];
            chaos.positions_y[idx] += chaos.velocities_y[idx];
            _sync_node_aabb(idx);
        } else {
            // Arrived! Do job
            chaos.velocities_x[idx] = 0;
            chaos.velocities_y[idx] = 0;
            
            int32_t tile_idx = b.target_y * _map_width + b.target_x;
            if (tile_idx >= 0 && tile_idx < _map_width * _map_height) {
                if (b.current_job == 1) { // PLANT
                    if (_crop_type[tile_idx] == 0 && _structure_type[tile_idx] == 0) {
                        plant_crop(b.target_x, b.target_y, b.seed_type);
                    }
                    b.current_job = 0; // Back to IDLE
                } else if (b.current_job == 2) { // HARVEST
                    if (_crop_type[tile_idx] != 0 && _crop_growth[tile_idx] >= 100 * ONE) {
                        harvest_crop(b.target_x, b.target_y);
                    }
                    b.current_job = 0;
                } else if (b.current_job == 3) { // WATER
                    // Apply low-level watering
                    int64_t new_w = _water_table[tile_idx] + 30LL * ONE;
                    if (new_w > 95LL * ONE) new_w = 95LL * ONE;
                    _water_table[tile_idx] = static_cast<int32_t>(new_w);
                    b.current_job = 0;
                }
            }
        }
    }
}


