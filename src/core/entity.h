#pragma once
#include "fixed.h"
#include "hydrology_graph.h"
#include <vector>
#include <map>
#include <cstdint>

namespace Generation {
enum class SurfaceType : uint8_t {
    DRY_SOIL        = 0,
    TILLED_SOIL     = 1,
    MUD_BANK        = 2,
    WATER_SHALLOW   = 3, // Wadeable, movement speed reduced
    WATER_DEEP      = 4, // Impassable wall, requires bridge
    ROCK_CLIFF      = 5, // Impassable cliff wall
    MINERAL_N       = 6, // Nitrogen deposit
    MINERAL_P       = 7, // Phosphorus deposit
    MINERAL_K       = 8, // Potassium deposit
};
using MicroSurfaceType = SurfaceType;
}

typedef uint32_t EntityID;
constexpr EntityID INVALID_ENTITY = 0;

enum class EntityType : uint8_t {
    PLAYER     = 0,
    ENEMY      = 1,
    ITEM       = 2,
    TRIGGER    = 3,
    PROJECTILE = 4,
    BOT        = 5,
};

enum class EntityFlags : uint8_t {
    NONE    = 0,
    DIRTY   = 1 << 0,   // diverged from map-generated default
    DEAD    = 1 << 1,   // tombstoned
    SOLID   = 1 << 2,
    ACTIVE  = 1 << 3,   // currently participating in simulation
    HIBERNATE = 1 << 4, // checking for active entities in radius
};

enum class CropImplicit : uint8_t {
    NONE = 0,
    WILD = 1,          // -20% growth rate, fixes Nitrogen to soil, higher mutation rate
    DOMESTICATED = 2,  // +20% growth rate, but requires 20% more nutrients
    HEIRLOOM = 3,      // +10% health, double seed/breeding rate
    ORGANIC = 4,       // gets double benefits from water/moisture factors, less decay
    COUNT = 5
};

enum class CropPrefix : uint8_t {
    NONE = 0,
    THICK_STEM = 1,      // +30% crop health/robustness
    BROAD_LEAF = 2,      // +20% growth rate from photosynthesis
    SUCCULENT_FRUIT = 3, // +50% crop yield / harvest value
    THORNY_STEM = 4,     // reduces health decay rate by 30%
    VARIEGATED_LEAF = 5, // higher mutation rate
    COUNT = 6
};

enum class CropSuffix : uint8_t {
    NONE = 0,
    TAP_ROOT = 1,        // completely ignores soil compactness penalties (deep-rooted)
    FIBROUS_ROOT = 2,    // +30% nutrient absorption efficiency (reduces consumption by 30%)
    TUBEROUS_ROOT = 3,   // stores water, drought-resistant (halves low moisture penalty)
    ADVENTITIOUS_ROOT = 4,// flood-resistant (halves high moisture penalty)
    MYCORRHIZAL_ROOT = 5,// symbiote: slowly generates Phosphorus (+1 * ONE / 1000 per tick update)
    COUNT = 6
};

enum class StructureType : uint8_t {
    NONE = 0,
    WELL = 1,
    PUMP = 2,
    CHANNEL = 3,
    SPRINKLER_SMALL = 4,
    SPRINKLER_PIVOT = 5,
    BRIDGE = 6,
    SOLAR_PANEL = 7,
    HYDRO_TURBINE = 8,
    BATTERY = 9,
    POWER_POLE = 10,
    FARMHOUSE = 11,
    FENCE = 12,
    CHEST = 13,
    WATER_CISTERN = 14,
    WIND_TURBINE = 15,
};

enum class BotType : uint8_t {
    HUMANOID = 0,
    DRONE    = 1,
    COMBINE  = 2,
    IOT_NODE = 3,
};

#pragma pack(push, 1)
struct BotState {
    EntityID entity_id = 0;
    uint8_t  bot_type = 0; // 0=HUMANOID, 1=DRONE, 2=COMBINE, 3=IOT_NODE
    uint8_t  current_job = 0; // 0=IDLE, 1=PLANT, 2=HARVEST, 3=WATER
    int32_t  target_x = 0;
    int32_t  target_y = 0;
    uint8_t  seed_type = 0;
    
    // IoT VM registers and state
    int32_t  registers[4] = {0, 0, 0, 0};
    uint16_t program[32] = {0};
    uint16_t program_size = 0;
    uint16_t pc = 0;
    int32_t  cmp_result = 0;

    int32_t  sensor_x = -1;
    int32_t  sensor_y = -1;
    int32_t  actuator_x = -1;
    int32_t  actuator_y = -1;

    bool operator==(const BotState& o) const {
        if (entity_id != o.entity_id || bot_type != o.bot_type || current_job != o.current_job ||
            target_x != o.target_x || target_y != o.target_y || seed_type != o.seed_type ||
            program_size != o.program_size || pc != o.pc || cmp_result != o.cmp_result ||
            sensor_x != o.sensor_x || sensor_y != o.sensor_y ||
            actuator_x != o.actuator_x || actuator_y != o.actuator_y) {
            return false;
        }
        for (int i = 0; i < 4; ++i) {
            if (registers[i] != o.registers[i]) return false;
        }
        for (int i = 0; i < 32; ++i) {
            if (program[i] != o.program[i]) return false;
        }
        return true;
    }
};
#pragma pack(pop)

enum TerrainTreeFlags : uint8_t {
    TREE_DEAD   = 0,
    TREE_ALIVE  = 1 << 0,
    TREE_FELLED = 1 << 1,
};

#pragma pack(push, 1)
struct TerrainTree {
    uint32_t id = 0;
    int32_t  chunk_x = 0;
    int32_t  chunk_y = 0;
    int64_t  x = 0;          // World X (16.16)
    int64_t  z = 0;          // World Z (16.16)
    int64_t  elevation = 0;  // Ground elevation Y (16.16)
    int64_t  normal_x = 0;   // Ground normal X (16.16)
    int64_t  normal_y = ONE; // Ground normal Y (16.16)
    int64_t  normal_z = 0;   // Ground normal Z (16.16)
    uint8_t  species = 0;    // 0: Conifer, 1: Oak, 2: Birch, 3: Dead Snag
    int64_t  age_growth = ONE; // 16.16 [0..ONE] (current growth / maturity)
    int64_t  max_scale = ONE;  // 16.16 [0.75..1.25]
    uint64_t seed = 0;
    uint32_t last_sim_tick = 0;
    uint8_t  flags = 1;      // 1: Alive, 2: Felled
    int32_t  health = 100;
    int32_t  max_health = 100;

    bool is_alive() const { return (flags & 1) != 0 && health > 0; }
    bool is_felled() const { return (flags & 2) != 0 || health <= 0 || (flags & 1) == 0; }

    bool operator==(const TerrainTree& o) const {
        return id == o.id && chunk_x == o.chunk_x && chunk_y == o.chunk_y &&
               x == o.x && z == o.z && elevation == o.elevation &&
               normal_x == o.normal_x && normal_y == o.normal_y && normal_z == o.normal_z &&
               species == o.species && age_growth == o.age_growth &&
               max_scale == o.max_scale && seed == o.seed &&
               last_sim_tick == o.last_sim_tick && flags == o.flags &&
               health == o.health && max_health == o.max_health;
    }
};
#pragma pack(pop)

enum class TerrainPropType : uint8_t {
    BUSH = 0,
    ROCK = 1,
};

#pragma pack(push, 1)
struct TerrainProp {
    uint32_t id = 0;
    int32_t  chunk_x = 0;
    int32_t  chunk_y = 0;
    int64_t  x = 0;          // World X (16.16)
    int64_t  z = 0;          // World Z (16.16)
    int64_t  elevation = 0;  // Ground elevation Y (16.16)
    int64_t  normal_x = 0;   // Ground normal X (16.16)
    int64_t  normal_y = ONE; // Ground normal Y (16.16)
    int64_t  normal_z = 0;   // Ground normal Z (16.16)
    uint8_t  prop_type = 0;  // 0: Bush, 1: Rock
    uint8_t  variant = 0;    // 0..2 mesh variant
    int64_t  scale = ONE;    // 16.16 [0.75..1.35]
    int64_t  yaw = 0;        // 16.16 radians [0..2*PI]
    uint64_t seed = 0;
    uint8_t  flags = 1;      // 1: Alive, 2: Harvested
    int32_t  health = 50;
    int32_t  max_health = 50;

    bool is_alive() const { return (flags & 1) != 0 && health > 0; }

    bool operator==(const TerrainProp& o) const {
        return id == o.id && chunk_x == o.chunk_x && chunk_y == o.chunk_y &&
               x == o.x && z == o.z && elevation == o.elevation &&
               normal_x == o.normal_x && normal_y == o.normal_y && normal_z == o.normal_z &&
               prop_type == o.prop_type && variant == o.variant &&
               scale == o.scale && yaw == o.yaw && seed == o.seed &&
               flags == o.flags && health == o.health && max_health == o.max_health;
    }
};
#pragma pack(pop)

enum class EntityTag : uint32_t {
    NONE       = 0,
    ATTACK     = 1 << 0,
    PROJECTILE = 1 << 1,
    MELEE      = 1 << 2,
    AOE        = 1 << 3,
    MAGIC      = 1 << 4,
    TORNADO    = 1 << 5,
    CHAIN_LIGHTNING = 1 << 6,
    PIERCE_ALL = 1 << 7,

    // Enemy Types
    ENEMY_CHASER = 1 << 8,
    ENEMY_RANGER = 1 << 9,

    CONE         = 1 << 10,
    PLAYER_OWNED = 1 << 11,
    ENEMY_OWNED  = 1 << 12,
};

#pragma pack(push, 1)

struct EntityStats {
    int32_t base_hp = 0;
    int32_t base_damage = 0;
    int64_t base_speed = 0; // fixed point

    int32_t flat_hp = 0;
    int32_t pct_hp = 0; // % e.g., 10 for +10%

    int32_t flat_damage = 0;
    int32_t pct_damage = 0; // %
    int32_t more_damage = 0; // % multiplicative

    int64_t flat_speed = 0; // fixed point
    int32_t pct_speed = 0; // %

    int32_t flat_armor = 0;
    int32_t pct_armor = 0;

    int32_t flat_attack_speed = 0;
    int32_t pct_attack_speed = 0;

    int32_t flat_pierce = 0;

    int32_t crit_chance = 5; // 5% base
    int32_t crit_multiplier = 150; // 150% base (1.5x)

    int32_t get_max_hp() const {
        int32_t base = base_hp + flat_hp;
        return base + (base * pct_hp) / 100;
    }

    int32_t get_damage() const {
        int32_t base = base_damage + flat_damage;
        int32_t increased = base + (base * pct_damage) / 100;
        return increased + (increased * more_damage) / 100;
    }

    int64_t get_speed() const {
        int64_t base = base_speed + flat_speed;
        return base + (base * pct_speed) / 100;
    }
};

struct Equipment {
    uint64_t slots[3] = {0, 0, 0}; // [0]=Weapon, [1]=Armor, [2]=Accessory. item IDs (seed)
};

struct InventorySlot {
    uint64_t item_id = 0;
    uint32_t count = 0;
};

struct Inventory {
    static constexpr int MAX_SLOTS = 24;
    static constexpr uint32_t MAX_STACK = 99;
    InventorySlot slots[MAX_SLOTS]{};
};

#pragma pack(pop)

// The Hot Path SoA for active/dirty entities
struct ChaosState {
    std::vector<EntityID>   dense_ids;
    std::vector<int32_t>    node_ids;       // Dynamic AABB Tree node handles
    std::vector<int64_t>    tree_min_x;
    std::vector<int64_t>    tree_min_y;
    std::vector<int64_t>    tree_max_x;
    std::vector<int64_t>    tree_max_y;
    
    // Physics & Movement
    std::vector<int64_t>    positions_x;
    std::vector<int64_t>    positions_y;
    std::vector<int64_t>    velocities_x;
    std::vector<int64_t>    velocities_y;
    std::vector<int64_t>    radii;
    std::vector<int64_t>    frictions;
    
    // Combat State
    std::vector<int32_t>    healths;
    std::vector<int32_t>    pierces;
    
    // Identity & Flags
    std::vector<EntityType> types;
    std::vector<uint32_t>   tags;
    std::vector<uint8_t>    flags;

    void clear() {
        dense_ids.clear();
        node_ids.clear();
        positions_x.clear(); positions_y.clear();
        velocities_x.clear(); velocities_y.clear();
        radii.clear(); frictions.clear();
        healths.clear(); pierces.clear();
        types.clear(); tags.clear(); flags.clear();
    }
    
    size_t size() const { return dense_ids.size(); }

    struct RestrictedView {
        EntityID* __restrict dense_ids;
        int32_t* __restrict node_ids;
        int64_t* __restrict positions_x;
        int64_t* __restrict positions_y;
        int64_t* __restrict velocities_x;
        int64_t* __restrict velocities_y;
        int64_t* __restrict radii;
        int64_t* __restrict frictions;
        int32_t* __restrict healths;
        int32_t* __restrict pierces;
        EntityType* __restrict types;
        uint32_t* __restrict tags;
        uint8_t* __restrict flags;
    };

    RestrictedView get_restricted_view() {
        return {
            dense_ids.data(),
            node_ids.data(),
            positions_x.data(), positions_y.data(),
            velocities_x.data(), velocities_y.data(),
            radii.data(), frictions.data(),
            healths.data(), pierces.data(),
            types.data(), tags.data(), flags.data()
        };
    }
};

// Snapshot of dirty + tombstoned entities at a bisection boundary
struct BisectSnapshot {
    uint32_t              tick = 0;
    EntityID              next_id = 1;
    
    // Master RNG Seeds
    uint64_t              shotgun_seed = 0;
    uint64_t              tornado_seed = 0;
    uint64_t              crit_seed = 0;

    ChaosState            chaos;            // Contiguous hot data
    std::vector<EntityStats> heavy_stats;   // Dense heavy data
    std::vector<Equipment>   heavy_equip;   // Dense equipment data
    std::vector<EntityID> entity_recycle_bin; // Non-projectile IDs available for reuse



    // Map state for farming game
    int32_t               map_width = 0;
    int32_t               map_height = 0;
    int64_t               cell_size_fixed = 0;
    std::vector<int32_t>  water_table;
    std::vector<uint8_t>  aquifers;
    std::vector<uint8_t>  rivers;
    std::vector<int32_t>  flow_targets;   // Snapshot fix: was missing, caused hydrology divergence on rollback
    std::vector<uint8_t>  lakes;
    std::vector<uint8_t>  structure_type;
    std::vector<int32_t>  water_pressure;
    std::vector<uint8_t>  chunk_tiers;

    std::vector<int32_t>  soil_nitrogen;
    std::vector<int32_t>  soil_phosphorus;
    std::vector<int32_t>  soil_potassium;
    std::vector<int32_t>  soil_calcium;
    std::vector<int32_t>  soil_magnesium;
    std::vector<int32_t>  soil_sulfur;
    std::vector<int32_t>  soil_compactness;
    std::vector<uint8_t>  crop_type;
    std::vector<int32_t>  crop_growth;
    std::vector<int32_t>  crop_health;
    std::vector<uint8_t>  crop_prefix;
    std::vector<uint8_t>  crop_suffix;
    std::vector<uint8_t>  crop_implicit;
    std::vector<int32_t>  planted_tile_indices;
    std::vector<BotState> bot_states;
    std::vector<uint8_t>  actuator_activated;
    uint8_t               weather_state;
    int32_t               weather_timer;
    int32_t               co2_level;
    std::vector<int32_t>  elevation;
    std::vector<uint8_t>  biome;
    std::vector<uint8_t>  surface_type;
    std::vector<uint8_t>  mineral_type;
    int32_t               starter_spawn_x = 0;
    int32_t               starter_spawn_y = 0;
    int64_t               starter_pond_volume = 0;
    int64_t               starter_pond_max = 0;
    std::vector<Hydrology::ReservoirNode> hydraulic_reservoirs;
    std::vector<Hydrology::RiverBelt>     hydraulic_river_belts;
    std::vector<std::pair<int32_t, int64_t>> pump_extractions;
    std::vector<TerrainTree>              terrain_trees;
    std::vector<TerrainProp>              terrain_props;
    std::vector<int32_t>                  water_depth;
    std::vector<int32_t>                  water_surface_elev;
    std::vector<uint8_t>                  is_ocean;

    // Electricity & Day-Night Solar Cycle
    int32_t                               time_of_day = 22938; // ~0.35 * ONE (08:24 AM)
    std::vector<int32_t>                  power_grid_id;
    std::vector<int32_t>                  power_generated;
    std::vector<int32_t>                  power_consumed;
    std::vector<int32_t>                  power_stored;
    std::vector<uint8_t>                  tile_powered;
    std::vector<int32_t>                  placed_structures;
    int64_t                               total_power_gen = 0;
    int64_t                               total_power_demand = 0;
    int64_t                               total_power_stored = 0;
    int64_t                               total_power_capacity = 0;
    int64_t                               solar_power_gen = 0;
    int64_t                               hydro_power_gen = 0;
    int64_t                               wind_power_gen = 0;
    std::vector<int32_t>                  water_stored;

    // Dynamic Minecraft-style voxel water state
    std::vector<uint8_t>                  voxel_water_level;
    std::vector<int32_t>                  voxel_water_y;
    std::vector<uint8_t>                  voxel_water_source;
    std::vector<int32_t>                  voxel_water_vol;
    std::vector<int32_t>                  voxel_water_rest_vol;
    std::vector<int32_t>                  voxel_water_ground_y;
    std::vector<uint8_t>                  voxel_water_queued;
    std::vector<size_t>                   voxel_water_active;
    std::vector<uint8_t>                  voxel_water_dirty_chunks;
    std::map<uint64_t, uint8_t>           voxel_overrides;
    std::vector<uint8_t>                  voxel_chunk_has_overrides;
    std::vector<uint8_t>                  voxel_terrain_dirty_chunks;
    Inventory                             player_inventory;
    int64_t                               voxel_elev_scale_fixed = 26214;
    int64_t                               voxel_height_fixed = 65536;
};
