#include "world.h"
#include <algorithm>

namespace {
inline int32_t quantize_half_voxel_v(int32_t el_fixed, int64_t elev_scale_fixed, int64_t half_vh_fixed) {
    if (half_vh_fixed <= 0) return 0;
    const int64_t scaled = (static_cast<int64_t>(el_fixed) * elev_scale_fixed) >> 16;
    if (scaled >= 0) {
        return static_cast<int32_t>((scaled + (half_vh_fixed >> 1)) / half_vh_fixed);
    }
    return static_cast<int32_t>((scaled - (half_vh_fixed >> 1)) / half_vh_fixed);
}

inline uint8_t classify_surface_voxel(int32_t el_fixed, uint8_t biome_id, uint8_t river_val) {
    const float el = static_cast<float>(el_fixed) / 65536.0f;
    if (el <= 0.0f) return static_cast<uint8_t>(VoxelBlock::SEABED);
    if (river_val > 0) return static_cast<uint8_t>(VoxelBlock::RIVERBED);
    if (el < 2.2f) return static_cast<uint8_t>(VoxelBlock::SAND);
    if (el > 42.0f) return static_cast<uint8_t>(VoxelBlock::SNOW);
    if (el > 28.0f) return static_cast<uint8_t>(VoxelBlock::ROCK);
    if (biome_id == 2 || biome_id == 4) return static_cast<uint8_t>(VoxelBlock::FOREST);
    if (biome_id == 1) return static_cast<uint8_t>(VoxelBlock::SAND);
    return static_cast<uint8_t>(VoxelBlock::GRASS);
}

inline void mark_terrain_chunk_flag(
    std::vector<uint8_t>& flags, int32_t gx, int32_t gy, int32_t w, int32_t h, int32_t csize, bool include_seams) {
    if (flags.empty() || csize <= 0) return;
    const int32_t cw = (w + csize - 1) / csize;
    const int32_t ch = (h + csize - 1) / csize;
    auto mark = [&](int32_t cx, int32_t cy) {
        if (cx >= 0 && cx < cw && cy >= 0 && cy < ch) {
            flags[static_cast<size_t>(cy) * cw + cx] = 1;
        }
    };
    const int32_t cx = gx / csize;
    const int32_t cy = gy / csize;
    mark(cx, cy);
    if (include_seams) {
        const int32_t lx = gx % csize;
        const int32_t ly = gy % csize;
        if (lx == 0) mark(cx - 1, cy);
        if (lx == csize - 1) mark(cx + 1, cy);
        if (ly == 0) mark(cx, cy - 1);
        if (ly == csize - 1) mark(cx, cy + 1);
    }
}
} // namespace

int32_t SimWorld::get_voxel_ground_y(int32_t gx, int32_t gy) const {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return 0;
    const size_t idx = static_cast<size_t>(gy) * _map_width + gx;
    if (idx < _elevation.size()) {
        const int64_t half_vh_fixed = std::max<int64_t>(1, _voxel_height_fixed >> 1);
        return quantize_half_voxel_v(_elevation[idx], _voxel_elev_scale_fixed, half_vh_fixed);
    }
    if (idx < _voxel_water_ground_y.size()) {
        return _voxel_water_ground_y[idx];
    }
    return 0;
}

uint8_t SimWorld::get_voxel(int32_t gx, int32_t gy, int32_t gz) const {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) {
        return static_cast<uint8_t>(VoxelBlock::AIR);
    }
    if (gz <= VOXEL_MIN_Z) {
        return static_cast<uint8_t>(VoxelBlock::BEDROCK);
    }

    if (!_voxel_overrides.empty()) {
        const auto it = _voxel_overrides.find(pack_voxel_key(gx, gy, gz));
        if (it != _voxel_overrides.end()) {
            return it->second;
        }
    }

    const size_t idx = static_cast<size_t>(gy) * _map_width + gx;
    const int32_t hg = get_voxel_ground_y(gx, gy);
    if (gz > hg) {
        return static_cast<uint8_t>(VoxelBlock::AIR);
    }

    const int32_t el_fixed = (idx < _elevation.size()) ? _elevation[idx] : 0;
    const uint8_t biome_id = (idx < _biome.size()) ? _biome[idx] : 0;
    const uint8_t river_val = (idx < _rivers.size()) ? _rivers[idx] : 0;
    const uint8_t surf = classify_surface_voxel(el_fixed, biome_id, river_val);

    if (gz == hg) {
        return surf;
    }

    // Subsurface topsoil/subsoil strata (2m = 4 half-voxels)
    if (gz >= hg - 4) {
        if (surf == static_cast<uint8_t>(VoxelBlock::SAND) ||
            surf == static_cast<uint8_t>(VoxelBlock::SEABED)) {
            return static_cast<uint8_t>(VoxelBlock::SAND);
        }
        return static_cast<uint8_t>(VoxelBlock::DIRT);
    }

    // Deep rock + deterministic mineral ore pockets
    if (idx < _mineral_type.size() && _mineral_type[idx] != 0) {
        const uint32_t h = (static_cast<uint32_t>(gx) * 73856093u) ^
                           (static_cast<uint32_t>(gy) * 19349663u) ^
                           (static_cast<uint32_t>(gz + 32768) * 83492791u);
        if ((h & 7u) == 0u) {
            return static_cast<uint8_t>(VoxelBlock::ORE);
        }
    }

    return static_cast<uint8_t>(VoxelBlock::ROCK);
}

void SimWorld::set_voxel(int32_t gx, int32_t gy, int32_t gz, uint8_t block_type) {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return;
    if (gz <= VOXEL_MIN_Z || gz >= 32000) return;

    const int32_t w_chunks = (_map_width + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
    const int32_t h_chunks = (_map_height + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
    const size_t total_chunks = (w_chunks > 0 && h_chunks > 0) ? static_cast<size_t>(w_chunks) * h_chunks : 0;
    if (_voxel_chunk_has_overrides.size() != total_chunks) {
        _voxel_chunk_has_overrides.assign(total_chunks, 0);
    }
    if (_voxel_terrain_dirty_chunks.size() != total_chunks) {
        _voxel_terrain_dirty_chunks.assign(total_chunks, 0);
    }

    _voxel_overrides[pack_voxel_key(gx, gy, gz)] = block_type;
    mark_terrain_chunk_flag(_voxel_chunk_has_overrides, gx, gy, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE, false);
    mark_terrain_chunk_flag(_voxel_terrain_dirty_chunks, gx, gy, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE, true);

    const size_t total = static_cast<size_t>(_map_width) * static_cast<size_t>(_map_height);
    const size_t i = static_cast<size_t>(gy) * _map_width + gx;
    const uint8_t air = static_cast<uint8_t>(VoxelBlock::AIR);

    // Keep effective water ground height in sync when digging canals or building dams/blocks
    if (_voxel_water_ground_y.size() == total) {
        const int32_t old_hg = _voxel_water_ground_y[i];
        if (block_type == air && gz == old_hg) {
            int32_t floor_z = gz - 1;
            while (floor_z > VOXEL_MIN_Z && get_voxel(gx, gy, floor_z) == air) {
                floor_z--;
            }
            _voxel_water_ground_y[i] = floor_z;
        } else if (block_type != air && gz == old_hg + 1) {
            int32_t top_z = gz;
            while (top_z + 1 < 32000 && get_voxel(gx, gy, top_z + 1) != air) {
                top_z++;
            }
            _voxel_water_ground_y[i] = top_z;

            // Displace water occupied by the placed solid block into an adjacent open cell
            if (_voxel_water_vol.size() == total && _voxel_water_vol[i] > 0) {
                const int64_t disp_cap = static_cast<int64_t>(top_z - old_hg) * ONE;
                const int32_t disp = static_cast<int32_t>(std::min<int64_t>(_voxel_water_vol[i], disp_cap));
                _voxel_water_vol[i] -= disp;
                if (_voxel_water_vol[i] <= 0) {
                    _voxel_water_vol[i] = 0;
                    if (i < _voxel_water_level.size()) _voxel_water_level[i] = 0;
                    if (i < _voxel_water_y.size()) _voxel_water_y[i] = 0;
                } else if (i < _voxel_water_level.size() && i < _voxel_water_y.size()) {
                    const int64_t top_fixed = (static_cast<int64_t>(top_z) << 16) + _voxel_water_vol[i];
                    int32_t wy = static_cast<int32_t>((top_fixed + (ONE >> 1)) >> 16);
                    if (wy <= top_z) wy = top_z + 1;
                    _voxel_water_y[i] = wy;
                    _voxel_water_level[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>((static_cast<int64_t>(_voxel_water_vol[i]) * 8 + (ONE >> 1)) / ONE), 1, 8));
                }
                if (!_voxel_water_dirty_chunks.empty()) {
                    mark_terrain_chunk_flag(_voxel_water_dirty_chunks, gx, gy, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE, true);
                }
                const int32_t dx[4] = {-1, 1, 0, 0};
                const int32_t dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; ++k) {
                    const int32_t nx = gx + dx[k], ny = gy + dy[k];
                    if (nx < 0 || nx >= _map_width || ny < 0 || ny >= _map_height) continue;
                    const size_t ni = static_cast<size_t>(ny) * _map_width + nx;
                    if (_voxel_water_ground_y[ni] <= old_hg && (_elevation.empty() || _elevation[ni] > 0)) {
                        _voxel_water_vol[ni] += disp;
                        if (ni < _voxel_water_level.size() && ni < _voxel_water_y.size()) {
                            const int32_t nhg = _voxel_water_ground_y[ni];
                            const int64_t top_fixed = (static_cast<int64_t>(nhg) << 16) + _voxel_water_vol[ni];
                            int32_t wy = static_cast<int32_t>((top_fixed + (ONE >> 1)) >> 16);
                            if (wy <= nhg) wy = nhg + 1;
                            _voxel_water_y[ni] = wy;
                            _voxel_water_level[ni] = static_cast<uint8_t>(std::clamp<int32_t>(
                                static_cast<int32_t>((static_cast<int64_t>(_voxel_water_vol[ni]) * 8 + (ONE >> 1)) / ONE), 1, 8));
                        }
                        if (!_voxel_water_dirty_chunks.empty()) {
                            mark_terrain_chunk_flag(_voxel_water_dirty_chunks, nx, ny, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE, true);
                        }
                        break;
                    }
                }
            }
        }
    }

    // Wake 8-neighborhood voxel water cells (rivers can step diagonally via _flow_targets)
    if (!_voxel_water_queued.empty()) {
        auto wake = [&](size_t idx) {
            if (idx < _voxel_water_queued.size() && !_voxel_water_queued[idx]) {
                _voxel_water_queued[idx] = 1;
                _voxel_water_active.push_back(idx);
            }
        };
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                const int32_t nx = gx + dx;
                const int32_t ny = gy + dy;
                if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                    wake(static_cast<size_t>(ny) * _map_width + nx);
                }
            }
        }
    }
}

bool SimWorld::is_voxel_column_passable(int32_t gx, int32_t gy, int64_t cur_elev_fixed, int64_t max_climb_fixed) const {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return false;
    const int64_t half_vh_fixed = std::max<int64_t>(1, _voxel_height_fixed >> 1);
    const int32_t cur_gz = quantize_half_voxel_v(static_cast<int32_t>(cur_elev_fixed), _voxel_elev_scale_fixed, half_vh_fixed);
    const int32_t max_climb_hv = std::max<int32_t>(1, quantize_half_voxel_v(static_cast<int32_t>(max_climb_fixed), _voxel_elev_scale_fixed, half_vh_fixed));

    const uint8_t air = static_cast<uint8_t>(VoxelBlock::AIR);
    for (int32_t z = cur_gz + max_climb_hv; z >= cur_gz - 6; --z) {
        if (get_voxel(gx, gy, z) != air &&
            get_voxel(gx, gy, z + 1) == air &&
            get_voxel(gx, gy, z + 2) == air) {
            return true;
        }
    }
    return false;
}

bool SimWorld::dig_voxel(int32_t gx, int32_t gy, int32_t gz) {
    const uint8_t raw = get_voxel(gx, gy, gz);
    const VoxelBlock bt = static_cast<VoxelBlock>(raw);
    if (bt == VoxelBlock::AIR || bt == VoxelBlock::BEDROCK) {
        return false;
    }
    set_voxel(gx, gy, gz, static_cast<uint8_t>(VoxelBlock::AIR));
    add_inventory_item(voxel_to_item_id(bt), 1);
    return true;
}

bool SimWorld::place_voxel_from_inventory(int32_t gx, int32_t gy, int32_t gz, uint64_t item_id) {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return false;
    if (gz <= VOXEL_MIN_Z || gz >= 32000) return false;
    const VoxelBlock bt = item_id_to_voxel(item_id);
    if (bt == VoxelBlock::AIR) return false;
    if (get_voxel(gx, gy, gz) != static_cast<uint8_t>(VoxelBlock::AIR)) return false;
    if (!remove_inventory_item(item_id, 1)) return false;
    set_voxel(gx, gy, gz, static_cast<uint8_t>(bt));
    return true;
}
