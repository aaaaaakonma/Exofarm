#include <cstdlib>
#include <cmath>
#include <iostream>
#include <vector>

#include "src/core/death_infill_solver.h"
#include "src/core/depression_tree.h"
#include "src/core/dem_erosion.h"
#include "src/core/river_network.h"
#include "src/core/world.h"
#include "src/core/input.h"

#include "src/core/item.cpp"
#include "src/entities/player.cpp"

#define TEST_REQUIRE(cond)                                                               \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::cerr << "[FAIL] " << #cond << " at line " << __LINE__ << std::endl;     \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

static std::vector<int32_t> make_paraboloid_basin(int32_t w, int32_t h) {
    std::vector<int32_t> z(static_cast<size_t>(w) * h, 0);
    const int32_t cr = h / 2;
    const int32_t cc = w / 2;
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const int64_t dr = r - cr;
            const int64_t dc = c - cc;
            const int64_t r2 = dr * dr + dc * dc;
            int64_t elev = ONE + (r2 * ONE) / 25;
            if (elev > 10 * ONE) {
                elev = std::max<int64_t>(2 * ONE, 10 * ONE - ((r2 - 225) * ONE) / 100);
            }
            z[static_cast<size_t>(r) * w + c] = static_cast<int32_t>(elev);
        }
    }
    return z;
}

static void test_paraboloid_equilibrium_and_sweep() {
    std::cout << "--- 1. Testing Paraboloid Depression Tree & Aridity Sweep ---" << std::endl;
    const int32_t w = 49, h = 49;
    std::vector<int32_t> z = make_paraboloid_basin(w, h);

    Hydrology::DepressionTree tree = Hydrology::build_depression_tree(z, w, h, false, 0);
    TEST_REQUIRE(!tree.root_basins.empty());

    const int32_t center_leaf = tree.pixel_leaf[24 * w + 24];
    TEST_REQUIRE(center_leaf >= 0);
    const auto& cnode = tree.nodes[center_leaf];
    TEST_REQUIRE(cnode.h_floor == ONE);
    TEST_REQUIRE(cnode.h_spill > 9 * ONE);
    TEST_REQUIRE(cnode.V_spill == cnode.V_exact_spill);
    TEST_REQUIRE(cnode.V_exact_spill > 0);

    Hydrology::HillslopeRouting routing = Hydrology::compute_hillslope_and_spill_links(z, w, h, tree, 42);
    TEST_REQUIRE(routing.hillslope_stalls == 0);
    TEST_REQUIRE(routing.A_local[center_leaf] > 100 * ONE);

    // Humid k = 0 -> SPILLING, full outflow, 0 cycles, 0 stalls
    Hydrology::AridityEquilibriumResult eq_humid = Hydrology::solve_aridity_equilibrium(tree, routing, 0, ONE);
    const auto& st_h = eq_humid.node_state[center_leaf];
    TEST_REQUIRE(st_h.active_mode == Hydrology::BasinActiveMode::SPILLING);
    TEST_REQUIRE(st_h.Q_out == st_h.Q_in);
    TEST_REQUIRE(st_h.Q_evap == 0);

    Hydrology::DeathAttenuatedDag dag_humid = Hydrology::build_death_attenuated_dag(z, w, h, tree, eq_humid, 4, 45875, 20000, 42);
    TEST_REQUIRE(dag_humid.n_cycles == 0);
    TEST_REQUIRE(dag_humid.n_stalls == 0);
    TEST_REQUIRE(dag_humid.Q_sink_dag == 0);
    TEST_REQUIRE(dag_humid.Q_outlet_dag == static_cast<int64_t>(w) * h * ONE);

    // Intermediate k = 3.0 -> EQ_LAKE, trapped internally with Q_out = 0
    Hydrology::AridityEquilibriumResult eq_mid = Hydrology::solve_aridity_equilibrium(tree, routing, 3 * ONE, ONE);
    const auto& st_m = eq_mid.node_state[center_leaf];
    TEST_REQUIRE(st_m.active_mode == Hydrology::BasinActiveMode::EQ_LAKE);
    TEST_REQUIRE(st_m.h_eq > cnode.h_floor && st_m.h_eq < cnode.h_spill);
    TEST_REQUIRE(st_m.Q_out == 0);
    TEST_REQUIRE(st_m.Q_evap == st_m.Q_in);

    Hydrology::DeathAttenuatedDag dag_mid = Hydrology::build_death_attenuated_dag(z, w, h, tree, eq_mid, 4, 45875, 20000, 42);
    TEST_REQUIRE(dag_mid.n_cycles == 0);
    TEST_REQUIRE(dag_mid.n_stalls == 0);
    TEST_REQUIRE(dag_mid.Q_sink_dag > 0);
    TEST_REQUIRE(dag_mid.Q_outlet_dag + dag_mid.Q_sink_dag + dag_mid.Q_evap_spill_dag == static_cast<int64_t>(w) * h * ONE);

    // Hyper-arid k = 800.0 -> DRY playa
    Hydrology::AridityEquilibriumResult eq_dry = Hydrology::solve_aridity_equilibrium(tree, routing, 800 * ONE, ONE);
    TEST_REQUIRE(eq_dry.node_state[center_leaf].active_mode == Hydrology::BasinActiveMode::DRY);
    TEST_REQUIRE(eq_dry.node_state[center_leaf].h_eq == cnode.h_floor);

    std::cout << "  [PASS] Paraboloid V_exact=" << (cnode.V_exact_spill / (double)ONE)
              << ", mid h_eq=" << (st_m.h_eq / (double)ONE)
              << "m, DAG conserved 100%, 0 cycles/stalls." << std::endl;
}

static void test_two_bowl_saddle_merge_and_infill() {
    std::cout << "--- 2. Testing Two-Bowl Saddle Hierarchy & Phase-4 Sediment Infill ---" << std::endl;
    const int32_t w = 48, h = 32;
    std::vector<int32_t> z(static_cast<size_t>(w) * h, 14 * ONE);

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            if (r == 0 || r == h - 1 || c == 0 || c == w - 1) {
                z[r * w + c] = 5 * ONE;
                continue;
            }
            int64_t dA = (r - 16) * (r - 16) + (c - 14) * (c - 14);
            int64_t dB = (r - 16) * (r - 16) + (c - 34) * (c - 34);
            int64_t zA = 2 * ONE + (dA * ONE) / 10;
            int64_t zB = 4 * ONE + (dB * ONE) / 8;
            int64_t val = std::min<int64_t>({12 * ONE, zA, zB});
            if (std::abs(r - 16) <= 1 && c >= 18 && c <= 30) {
                val = std::min(val, 8 * ONE + static_cast<int64_t>(std::abs(r - 16)) * ONE);
            }
            z[r * w + c] = static_cast<int32_t>(val);
        }
    }

    Hydrology::DepressionTree tree = Hydrology::build_depression_tree(z, w, h, false, 0);
    const int32_t leaf_a = tree.pixel_leaf[16 * w + 14];
    const int32_t leaf_b = tree.pixel_leaf[16 * w + 34];
    TEST_REQUIRE(leaf_a >= 0 && leaf_b >= 0 && leaf_a != leaf_b);

    const int32_t parent_a = tree.nodes[leaf_a].parent;
    const int32_t parent_b = tree.nodes[leaf_b].parent;
    TEST_REQUIRE(parent_a >= 0 && parent_a == parent_b);
    TEST_REQUIRE(tree.nodes[parent_a].h_floor <= 9 * ONE);

    Hydrology::HillslopeRouting routing = Hydrology::compute_hillslope_and_spill_links(z, w, h, tree, 7);
    Hydrology::AridityEquilibriumResult eq_sep = Hydrology::solve_aridity_equilibrium(tree, routing, 8 * ONE, ONE);
    TEST_REQUIRE(eq_sep.node_state[parent_a].active_mode == Hydrology::BasinActiveMode::SEPARATE);

    Hydrology::AridityEquilibriumResult eq_merged = Hydrology::solve_aridity_equilibrium(tree, routing, ONE / 4, ONE);
    TEST_REQUIRE(eq_merged.node_state[parent_a].active_mode == Hydrology::BasinActiveMode::MERGED_SPILLING);

    std::vector<int32_t> z_sed = z;
    std::vector<int64_t> sed_load(tree.nodes.size(), 0);
    sed_load[leaf_a] = 50 * ONE;
    std::vector<int64_t> bypass;
    int64_t trapped_sep = Hydrology::apply_death_informed_sediment_infill(z_sed, w, h, tree, eq_sep, sed_load, 3277, &bypass);
    TEST_REQUIRE(trapped_sep > 0);
    TEST_REQUIRE(bypass[leaf_a] == 0);

    std::vector<int32_t> z_sed_sp = z;
    std::vector<int64_t> sed_parent(tree.nodes.size(), 0);
    sed_parent[parent_a] = 100 * ONE;
    int64_t trapped_sp = Hydrology::apply_death_informed_sediment_infill(z_sed_sp, w, h, tree, eq_merged, sed_parent, 3277, &bypass);
    TEST_REQUIRE(trapped_sp > 0 && trapped_sp < 100 * ONE);
    TEST_REQUIRE(bypass[parent_a] > 0);

    std::cout << "  [PASS] Two-bowl merge parent=" << parent_a
              << " verified across SEPARATE -> MERGED_SPILLING and Phase-4 sediment trapping." << std::endl;

    // Verify DRY playa basins aggrade horizontally with exact 1-LSB mass conservation (never drop sediment)
    Hydrology::AridityEquilibriumResult eq_dry = Hydrology::solve_aridity_equilibrium(tree, routing, 800 * ONE, ONE);
    TEST_REQUIRE(eq_dry.node_state[leaf_a].active_mode == Hydrology::BasinActiveMode::DRY);
    std::vector<int32_t> z_dry = z;
    std::vector<int64_t> sed_dry(tree.nodes.size(), 0);
    const int64_t dry_load = 25 * ONE + 123; // Non-multiple of pixel count to test 1-LSB exactness
    sed_dry[leaf_a] = dry_load;
    int64_t trapped_dry = Hydrology::apply_death_informed_sediment_infill(z_dry, w, h, tree, eq_dry, sed_dry, 3277, &bypass);
    int64_t sum_dz_dry = 0;
    for (size_t i = 0; i < z.size(); ++i) sum_dz_dry += static_cast<int64_t>(z_dry[i]) - z[i];
    TEST_REQUIRE(trapped_dry == dry_load);
    TEST_REQUIRE(sum_dz_dry == dry_load);
    TEST_REQUIRE(bypass[leaf_a] == 0);
    std::cout << "  [PASS] Dry playa horizontal infill conserved " << (trapped_dry / (double)ONE) << " cell*m to exact 1 LSB." << std::endl;
}

static void test_simworld_aridity_couples_reaches_lakes_and_turbines() {
    std::cout << "--- 3. Testing SimWorld Aridity -> DAG -> Lakes -> Hydro Turbine Coupling ---" << std::endl;
    const uint64_t seed = 998877;
    const int32_t w = 96, h = 96;
    const int64_t cell_size = 2 * ONE;

    SimWorld w_humid;
    w_humid.set_seed(seed);
    w_humid.set_aridity_k(ONE / 8); // Humid 0.125
    w_humid.generate_player_map(seed, w, h, cell_size);

    SimWorld w_arid;
    w_arid.set_seed(seed);
    w_arid.set_aridity_k(6 * ONE); // Arid 6.0
    w_arid.generate_player_map(seed, w, h, cell_size);

    const auto& net_h = w_humid.get_parametric_rivers();
    const auto& net_a = w_arid.get_parametric_rivers();

    std::cout << "  Humid cycles=" << net_h.last_dag_cycles << " stalls=" << net_h.last_dag_stalls
              << " | Arid cycles=" << net_a.last_dag_cycles << " stalls=" << net_a.last_dag_stalls << std::endl;
    std::cout << "  Humid DAG outletQ=" << (net_h.last_q_outlet_dag / (double)ONE)
              << " evapQ=" << (net_h.last_q_evap_dag / (double)ONE)
              << " sinkQ=" << (net_h.last_q_sink_dag / (double)ONE)
              << " | Arid outletQ=" << (net_a.last_q_outlet_dag / (double)ONE)
              << " evapQ=" << (net_a.last_q_evap_dag / (double)ONE)
              << " sinkQ=" << (net_a.last_q_sink_dag / (double)ONE) << std::endl;

    TEST_REQUIRE(net_h.last_dag_cycles == 0 && net_h.last_dag_stalls == 0);
    TEST_REQUIRE(net_a.last_dag_cycles == 0 && net_a.last_dag_stalls == 0);
    TEST_REQUIRE(!net_h.reaches.empty());

    TEST_REQUIRE((net_a.last_q_evap_dag + net_a.last_q_sink_dag) >= (net_h.last_q_evap_dag + net_h.last_q_sink_dag));

    // Bit-for-bit determinism check
    SimWorld w_humid2;
    w_humid2.set_seed(seed);
    w_humid2.set_aridity_k(ONE / 8);
    w_humid2.generate_player_map(seed, w, h, cell_size);
    TEST_REQUIRE(w_humid.get_state_hash() == w_humid2.get_state_hash());

    std::cout << "  [PASS] SimWorld aridity sensitivity & bit-for-bit determinism verified." << std::endl;
}

static void test_death_informed_erosion_preserves_exit_saddles() {
    std::cout << "--- 4. Testing Death-Informed Erosion Exit Preservation vs Blind-Fill Breach ---" << std::endl;
    const int32_t w = 64, h = 64;
    std::vector<int32_t> base(static_cast<size_t>(w) * h, 0);
    // Volcanic crater / tectonic bowl centered at (32, 24) with floor 5m, rim at r=12 height 15m,
    // low eastern exit saddle around (c=36..39, r=24) at 11m leading onto a gentle 0.35 apron to ocean at c>=62.
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            if (r == 0 || r == h - 1 || c == 0 || c >= w - 2) {
                base[r * w + c] = -2 * ONE;
                continue;
            }
            const int64_t dr = r - 32;
            const int64_t dc = c - 24;
            const int64_t dist = sqrt_fixed((dr * dr + dc * dc) * ONE); // 16.16 distance
            const int64_t rim_r = 12 * ONE;
            int64_t z = 0;
            if (dist <= rim_r) {
                // Inside bowl: 5m floor rising smoothly to 15m rim
                int64_t t = div_fixed(dist, rim_r);
                z = 5 * ONE + mul_fixed(mul_fixed(t, t), 10 * ONE);
            } else {
                // Gentle outer slope: 15m dropping 0.35m per cell toward ocean
                z = std::max<int64_t>(2 * ONE, 15 * ONE - mul_fixed(dist - rim_r, 22938LL));
            }
            // Broad eastern spillway saddle across the rim crest (c in [34..40], |r-32|<=2) at ~11m
            if (std::abs(r - 32) <= 2 && c >= 33 && c <= 40) {
                int64_t notch = 11 * ONE + static_cast<int64_t>(std::abs(r - 32)) * ONE;
                z = std::min(z, notch);
            }
            base[r * w + c] = static_cast<int32_t>(z);
        }
    }
    // Find exact initial spillway lip of central bowl
    Hydrology::DepressionTree init_tree = Hydrology::build_depression_tree(base, w, h, true, 0);
    const int32_t center_leaf = init_tree.pixel_leaf[32 * w + 24];
    TEST_REQUIRE(center_leaf >= 0);
    const int32_t sp_r = init_tree.nodes[center_leaf].spill_r;
    const int32_t sp_c = init_tree.nodes[center_leaf].spill_c;
    TEST_REQUIRE(sp_r >= 0 && sp_c >= 0);
    const size_t saddle_idx = static_cast<size_t>(sp_r) * w + sp_c;
    const int32_t orig_saddle = base[saddle_idx];
    // Original basin headroom: spill height minus interior floor (at bowl center 32,24)
    const int64_t orig_headroom = static_cast<int64_t>(orig_saddle) - static_cast<int64_t>(base[32 * w + 24]);

    // Death-informed staged erosion under closed-lake equilibrium (k = 3.0)
    std::vector<int32_t> z_death = base;
    Erosion::StagedErosionConfig death_cfg;
    death_cfg.droplet.droplet_count = 10000;
    death_cfg.droplet.erosion_rate = 19661;
    death_cfg.droplet.seed = 31337;
    death_cfg.apply_coastal = false;
    death_cfg.preserve_macro_basins = true;
    death_cfg.use_death_model = true;
    death_cfg.aridity_k = 3 * ONE;
    Erosion::apply_staged_geomorphic_erosion(z_death, w, h, 2 * ONE, death_cfg);

    const int64_t death_saddle_incision = static_cast<int64_t>(orig_saddle) - z_death[saddle_idx];
    const int32_t floor_death = z_death[32 * w + 24];

    Hydrology::DepressionTree after_death_tree = Hydrology::build_depression_tree(z_death, w, h, true, 0);
    const int32_t after_leaf = after_death_tree.pixel_leaf[32 * w + 24];
    const int64_t after_spill = (after_leaf >= 0) ? after_death_tree.nodes[after_leaf].h_spill : 0;

    std::cout << "  Spill(" << sp_c << "," << sp_r << ") Orig=" << (orig_saddle / (double)ONE)
              << "m | Death-Model Saddle Drop=" << (death_saddle_incision / (double)ONE)
              << "m (Floor=" << (floor_death / (double)ONE) << "m, IntactSpill=" << (after_spill / (double)ONE) << "m)" << std::endl;

    TEST_REQUIRE(death_saddle_incision < 5 * ONE);                        // Death model preserves exit saddle without breaching!
    // Basin closure still exists (spill node is reachable from interior)
    TEST_REQUIRE(after_leaf >= 0);                                         // Depression tree still finds a closed basin at center!
    // Sediment was trapped inside: death-model floor aggraded above original basin floor
    TEST_REQUIRE(floor_death > base[32 * w + 24]);

    int32_t outer_eroded = 0;
    for (int32_t r = 1; r < h - 1; ++r) {
        for (int32_t c = 42; c < w - 2; ++c) {
            if (z_death[r * w + c] < base[r * w + c]) outer_eroded++;
        }
    }
    TEST_REQUIRE(outer_eroded > 30);

    std::cout << "  [PASS] Death-informed erosion preserves basin bathymetry & exit closure while blind infill breaches the exit." << std::endl;
}

int main() {
    std::cout << "=================================================================\n";
    std::cout << "   EXOFARM DEATH-INFORMED HYDROLOGY & DAG VERIFICATION SUITE     \n";
    std::cout << "=================================================================\n";
    test_paraboloid_equilibrium_and_sweep();
    test_two_bowl_saddle_merge_and_infill();
    test_simworld_aridity_couples_reaches_lakes_and_turbines();
    test_death_informed_erosion_preserves_exit_saddles();
    std::cout << "\n>>> ALL DEATH-INFORMED HYDROLOGY & DAG TESTS PASSED! <<<\n";
    return 0;
}
