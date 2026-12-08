#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

enum class WeatherState : uint8_t {
    CLEAR = 0,
    RAIN = 1,
    ACID_RAIN = 2,
    STORM = 3,
    FLOOD = 4,
};

enum class VoxelBlock : uint8_t {
    AIR      = 0,
    SEABED   = 1,
    SAND     = 2,
    GRASS    = 3,
    FOREST   = 4,
    DIRT     = 5,
    ROCK     = 6,
    SNOW     = 7,
    RIVERBED = 8,
    ORE      = 9,
    BEDROCK  = 10,
    WOOD     = 11,
    RAMP_NX  = 12,
    RAMP_PX  = 13,
    RAMP_NZ  = 14,
    RAMP_PZ  = 15,
};

// Returns 0 for full/flat blocks, or cardinal high-edge direction: 1=-X, 2=+X, 3=-Z, 4=+Z.
inline uint8_t voxel_ramp_dir(uint8_t btype) {
    switch (static_cast<VoxelBlock>(btype)) {
        case VoxelBlock::RAMP_NX: return 1;
        case VoxelBlock::RAMP_PX: return 2;
        case VoxelBlock::RAMP_NZ: return 3;
        case VoxelBlock::RAMP_PZ: return 4;
        default: return 0;
    }
}

inline bool is_voxel_ramp(uint8_t btype) {
    return voxel_ramp_dir(btype) != 0;
}

inline uint64_t pack_voxel_key(int32_t gx, int32_t gy, int32_t gz) {
    const uint64_t ux = static_cast<uint64_t>(gx & 0xFFFFF);
    const uint64_t uy = static_cast<uint64_t>(gy & 0xFFFFF);
    const uint64_t uz = static_cast<uint64_t>((gz + 32768) & 0xFFFF);
    return (ux << 36) | (uy << 16) | uz;
}

inline void unpack_voxel_key(uint64_t key, int32_t& gx, int32_t& gy, int32_t& gz) {
    gx = static_cast<int32_t>((key >> 36) & 0xFFFFF);
    gy = static_cast<int32_t>((key >> 16) & 0xFFFFF);
    gz = static_cast<int32_t>(key & 0xFFFF) - 32768;
}

static constexpr uint64_t ITEM_VOXEL_BASE = 1000ULL;
static constexpr uint64_t ITEM_WOOD       = 2001ULL;
static constexpr uint64_t ITEM_CROP_BASE  = 2100ULL;

inline uint64_t voxel_to_item_id(VoxelBlock b) {
    return (b == VoxelBlock::AIR) ? 0ULL : (ITEM_VOXEL_BASE + static_cast<uint64_t>(b));
}

inline VoxelBlock item_id_to_voxel(uint64_t item_id) {
    if (item_id > ITEM_VOXEL_BASE && item_id <= ITEM_VOXEL_BASE + static_cast<uint64_t>(VoxelBlock::RAMP_PZ)) {
        return static_cast<VoxelBlock>(item_id - ITEM_VOXEL_BASE);
    }
    return VoxelBlock::AIR;
}

inline uint64_t crop_to_item_id(uint8_t crop_type) {
    return (crop_type >= 1 && crop_type <= 5) ? (ITEM_CROP_BASE + static_cast<uint64_t>(crop_type)) : 0ULL;
}

inline uint8_t item_id_to_crop(uint64_t item_id) {
    if (item_id > ITEM_CROP_BASE && item_id <= ITEM_CROP_BASE + 5ULL) {
        return static_cast<uint8_t>(item_id - ITEM_CROP_BASE);
    }
    return 0;
}

struct GenHitSet {
    struct Entry {
        uint64_t pair;
        uint32_t gen;
    };
    std::vector<Entry> table;
    uint32_t current_gen = 1;
    std::vector<uint64_t> items;

    void clear() {
        current_gen++;
        if (current_gen == 0) { // overflow
            std::memset(table.data(), 0, table.size() * sizeof(Entry));
            current_gen = 1;
        }
        items.clear();
    }

    void reserve(size_t capacity) {
        size_t cap = 256;
        while (cap < capacity * 2) cap <<= 1;
        table.resize(cap, {0, 0});
        items.reserve(capacity);
    }

    bool contains(uint64_t pair) const {
        if (table.empty()) return false;
        size_t mask = table.size() - 1;
        // Simple fast hash
        uint64_t h = pair * 11400714819323198485ULL;
        size_t idx = (h ^ (h >> 32)) & mask;
        while (table[idx].gen == current_gen) {
            if (table[idx].pair == pair) return true;
            idx = (idx + 1) & mask;
        }
        return false;
    }

    void insert(uint64_t pair) {
        if (items.size() * 2 >= table.size()) {
            size_t new_cap = table.empty() ? 256 : table.size() * 2;
            std::vector<Entry> new_table(new_cap, {0, 0});
            size_t mask = new_cap - 1;
            for (uint64_t k : items) {
                uint64_t h = k * 11400714819323198485ULL;
                size_t idx = (h ^ (h >> 32)) & mask;
                while (new_table[idx].gen == current_gen) idx = (idx + 1) & mask;
                new_table[idx] = {k, current_gen};
            }
            table = std::move(new_table);
        }
        size_t mask = table.size() - 1;
        uint64_t h = pair * 11400714819323198485ULL;
        size_t idx = (h ^ (h >> 32)) & mask;
        while (table[idx].gen == current_gen) {
            if (table[idx].pair == pair) return;
            idx = (idx + 1) & mask;
        }
        table[idx] = {pair, current_gen};
        items.push_back(pair);
    }
};
