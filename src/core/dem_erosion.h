#pragma once

#include "../math/fixed.h"
#include "../math/fixed_3d.h"
#include "../math/rng.h"
#include "death_infill_solver.h"
#include <vector>
#include <queue>
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace Erosion {

// ===== Particle-Based Hydraulic Droplet Erosion =====
// Simulates discrete raindrops/droplets flowing across the terrain with deterministic 16.16 fixed-point math.
// Transports sediment according to slope, velocity, and capacity factor, carving natural dendritic rills
// and depositing alluvial sediment in depressions and low-gradient flats.
struct DropletErosionConfig {
    int32_t droplet_count = 85000;
    int64_t inertia = 6554;          // 0.1 * ONE
    int64_t capacity_factor = 786432; // 12.0 * ONE
    int64_t min_slope = 655;         // 0.01 * ONE
    int64_t erosion_rate = 65536;    // 1.0 * ONE
    int64_t deposition_rate = 5243;  // 0.08 * ONE
    int64_t evaporation_rate = 1311; // 0.02 * ONE
    int64_t gravity = 1048576;       // 16.0 * ONE
    int32_t max_steps = 128;
    uint64_t seed = 1337;
    int64_t max_incision_depth = 4 * ONE; // Extra bed incision below downstream height (0 = clamped legacy, >0 = canyon depth budget)
    int32_t erode_radius = 2;             // Radial erosion brush radius in cells (<= 1 uses 2x2 bilinear)
    int64_t max_step_undercut = ONE / 4;  // Max single-step excavation below downstream n_h (prevents 1-cell leapfrog pits)

    // Lagrangian Water Depth & Flux calibration (16.16 fixed-point)
    int64_t flux_threshold = 220 * ONE;   // Minimum flux threshold to form standing water (e.g. 220 converging droplets)
    int64_t depth_scale = 10000;          // Hydraulic depth scaling factor (10000 / 65536 ~= 0.152)
    int64_t max_water_depth = 4 * ONE;    // Max river depth cap (4.0m)

    // Proof of Concept: Frozen read-only hydrology mode
    bool read_only = false;
    bool uniform_spawn = false; // Force uniform random spawning across all valid land cells
    bool lake_spillway_glide = false; // Overcome flat-lake kinetic traps via discrete spillway guidance
    bool supercover_hits = false; // Rasterize full step segment [pos, new_pos] with exact corner-touching supercover
    bool float_direction = false; // Diagnostic control: compute gradient & renormalize direction in double (no len_sq<=64 snap)
    bool spawn_full_map = false; // Spawn over full [0, w-1) x [0, h-1) domain instead of interior-only [1..w-2]

    // Coupled hydrology-erosion parameters (16.16 fixed-point, active when LakeErosionConstraint has Q_coupled)
    bool use_coupled_q = true;             // Couple capacity (Q^m_q) & symmetric rate (Q^m_er) with 3x3 widened Q_grid
    int64_t q_capacity_exp = 22938;        // 0.35 * ONE (m_q)
    int64_t q_erosion_exp = -32768;        // -0.5 * ONE (m_er)
    int64_t coupled_k_cap = 6554;          // 0.10 * ONE (K_cap scaled for v * Q^0.35 * slope)
};


// ===== Thermal / Gravitational Talus Relaxation =====
// Relaxes slopes exceeding the critical angle of repose (scree friction threshold).
// Uses 8-neighbor distance-weighted transfers with outflow clamping to prevent Jacobi inversion.
inline void apply_talus_relaxation(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t talus_threshold = 55705, // 0.85 * ONE (~40-42 degrees)
    int32_t iterations = 3,
    int64_t cell_size_fixed = 2 * ONE
) {
    if (w <= 2 || h <= 2 || elevation.size() != static_cast<size_t>(w) * h || cell_size_fixed <= 0) return;
    const int32_t dxs[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    const int32_t dys[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
    const int64_t dist8[8] = {92681, ONE, 92681, ONE, ONE, 92681, ONE, 92681};

    const int64_t max_stable_drop = mul_fixed(talus_threshold, cell_size_fixed);
    int64_t max_drop8[8];
    for (int i = 0; i < 8; ++i) {
        max_drop8[i] = mul_fixed(max_stable_drop, dist8[i]);
    }
    std::vector<int32_t> scratch = elevation;

    for (int32_t it = 0; it < iterations; ++it) {
        scratch = elevation;
        for (int32_t y = 1; y < h - 1; ++y) {
            for (int32_t x = 1; x < w - 1; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (elevation[idx] <= 0) continue;
                const int64_t c_elev = elevation[idx];

                int64_t reqs[8] = {0};
                int64_t total_req = 0;
                int64_t max_excess = 0;
                for (int i = 0; i < 8; ++i) {
                    const size_t n_idx = static_cast<size_t>(y + dys[i]) * w + (x + dxs[i]);
                    if (elevation[n_idx] <= 0) continue;
                    const int64_t raw_drop = c_elev - elevation[n_idx];
                    const int64_t excess = raw_drop - max_drop8[i];
                    if (excess > 0) {
                        const int64_t r = excess / 8;
                        reqs[i] = r;
                        total_req += r;
                        if (excess > max_excess) max_excess = excess;
                    }
                }
                if (total_req <= 0) continue;

                const int64_t cap_out = std::max<int64_t>(1, max_excess / 2);
                int64_t out_sum = 0;
                for (int i = 0; i < 8; ++i) {
                    if (reqs[i] <= 0) continue;
                    const int64_t transfer = (total_req > cap_out)
                        ? Hydrology::mul_div_i64(reqs[i], cap_out, total_req)
                        : reqs[i];
                    if (transfer > 0) {
                        const size_t n_idx = static_cast<size_t>(y + dys[i]) * w + (x + dxs[i]);
                        scratch[n_idx] += static_cast<int32_t>(transfer);
                        out_sum += transfer;
                    }
                }
                scratch[idx] -= static_cast<int32_t>(out_sum);
            }
        }
        elevation.swap(scratch);
    }
}


// ===== Wave-Cage Guided Coastal Shoreline Erosion (Jeschke & Wojtan 2020) =====
// Harnesses boundary-aware wave cage physics (ellipsoidal compression & vertical shoaling surge)
// as an analytic formulation of breaker dynamics to drive coastal geomorphology:
// 1. Identifies shoreline boundaries where water (H <= 0) meets land (H > 0).
// 2. Evaluates local wave cage parameters:
//    - a1: seaward shore normal vector pointing out to sea
//    - a2: along-shore tangent vector for littoral drift
//    - r3: bathymetric offshore water depth clearance
//    - Open-ocean fetch length & swell propagation alignment
// 3. Evaluates vertical wave breaker surge:
//    In shallow water, wave energy flux F = E * cg is compressed into ellipsoidal strain.
//    Where r3 drops rapidly close to shore (steep bathymetric gradient), vertical acceleration
//    spikes (|a_y| > g), driving plunging breakers and hydraulic quarrying:
//    - Exposed Headlands & Capes (High Wave Surge):
//      Excavates an intertidal wave-cut notch at H ~= 0, undercuts adjacent sea cliffs,
//      and forms a flat, intertidal rock platform (bench) at H in [-0.5m, 0.0m].
//    - Sheltered Bays & Estuaries (Low Wave Surge):
//      Wave energy dissipates over shallow shelves; eroded sediment transported down-drift
//      by littoral currents is deposited, building sandy beaches and protective sandbars.
// 4. Closed-loop sediment conservation: excavated rock is routed strictly through the littoral
//    drift budget into sheltered zones without spontaneous mass creation or leakage.
inline void apply_wave_cage_coastal_erosion(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t cell_size_fixed = 2 * ONE,
    int32_t iterations = 3,
    int64_t strength_fixed = 98304 // 1.5 * ONE
) {
    if (w <= 6 || h <= 6 || elevation.size() != static_cast<size_t>(w) * h || iterations <= 0 || strength_fixed <= 0) return;

    size_t total = static_cast<size_t>(w) * h;
    const int32_t dx8[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    const int32_t dy8[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

    // Prevailing ocean swell vector in 16.16: matches wave_compute_driver.gd [0.85, 0.52]
    const int64_t SWELL_DIR_X = 55705; // 0.85 * ONE
    const int64_t SWELL_DIR_Y = 34078; // 0.52 * ONE

    const int64_t WAVE_POWER_THRESH = 13107; // 0.20 * ONE

    for (int32_t it = 0; it < iterations; ++it) {
        std::vector<int32_t> next_elev = elevation;
        std::vector<int32_t> sediment_delta(total, 0);
        std::vector<int32_t> cell_pwave(total, 0);

        for (int32_t y = 3; y < h - 3; ++y) {
            for (int32_t x = 3; x < w - 3; ++x) {
                size_t idx = static_cast<size_t>(y) * w + x;
                int64_t h_curr = elevation[idx];

                // Focus on coastal zone: from shallow seabed (-4m) up to coastal bluff (+24m)
                if (h_curr < -4LL * ONE || h_curr > 24LL * ONE) continue;

                // 1. Detect coastal interface and compute shoreline normal vector
                int32_t water_count = 0;
                int64_t nx_sum = 0;
                int64_t ny_sum = 0;

                for (int i = 0; i < 8; ++i) {
                    size_t n_idx = static_cast<size_t>(y + dy8[i]) * w + (x + dx8[i]);
                    if (elevation[n_idx] <= 0) {
                        water_count++;
                        nx_sum += dx8[i] * ONE;
                        ny_sum += dy8[i] * ONE;
                    }
                }

                // If not adjacent to water (interior land or deep water), skip
                if (water_count == 0 || (h_curr <= 0 && water_count == 8)) continue;

                // Normalize coastal vector pointing toward water (seaward cage normal a1)
                int64_t len_sq = mul_fixed(nx_sum, nx_sum) + mul_fixed(ny_sum, ny_sum);
                if (len_sq <= 16) continue;
                int64_t inv_len = inv_sqrt_fixed(len_sq);
                int64_t nx = mul_fixed(nx_sum, inv_len);
                int64_t ny = mul_fixed(ny_sum, inv_len);

                // 2. Sub-pixel raymarching: sample offshore water depth r3 and fetch along a1
                int64_t rx = static_cast<int64_t>(x) * ONE + ONE / 2;
                int64_t ry = static_cast<int64_t>(y) * ONE + ONE / 2;

                int64_t r3 = 0;
                int32_t depth_samples = 0;
                int32_t fetch_steps = 0;

                for (int step = 1; step <= 20; ++step) {
                    rx += nx;
                    ry += ny;
                    int32_t gx = static_cast<int32_t>(rx >> 16);
                    int32_t gy = static_cast<int32_t>(ry >> 16);

                    if (gx < 0 || gx >= w || gy < 0 || gy >= h) {
                        fetch_steps += (20 - step + 1);
                        break;
                    }

                    size_t g_idx = static_cast<size_t>(gy) * w + gx;
                    int64_t gh = elevation[g_idx];

                    if (gh <= 0) {
                        fetch_steps++;
                        if (depth_samples < 5 && gh < 0) {
                            r3 += (-gh);
                            depth_samples++;
                        }
                    } else {
                        break; // Blocked by island, headland, or opposite coast
                    }
                }
                if (depth_samples > 0) r3 /= depth_samples;
                int64_t fetch_factor = div_fixed(fetch_steps * ONE, 20 * ONE);
                fetch_factor = std::clamp(fetch_factor, 13107LL, ONE); // [0.2, 1.0]

                // 3. Swell alignment & Jeschke vertical shoaling breaker surge
                int64_t swell_dot = -mul_fixed(nx, SWELL_DIR_X) - mul_fixed(ny, SWELL_DIR_Y);
                int64_t align = std::clamp(swell_dot, 0LL, ONE);
                int64_t e_swell = 22000 + mul_fixed(43536, align);

                int64_t depth_grad = div_fixed(r3, 2 * ONE);
                depth_grad = std::clamp(depth_grad, 16384LL, 2 * ONE);

                int64_t p_wave = mul_fixed(mul_fixed(e_swell, fetch_factor), depth_grad);
                cell_pwave[idx] = static_cast<int32_t>(p_wave);

                // 4. Geomorphological Carving & Breaker Penetration
                if (p_wave >= WAVE_POWER_THRESH && h_curr > 0) {
                    int64_t eroded_vol = 0;

                    // Breaker penetration reach: 1 to 4 cells inland based on wave power & strength
                    int32_t reach = 1 + static_cast<int32_t>(mul_fixed(p_wave, strength_fixed) >> 16);
                    reach = std::clamp(reach, 1, 4);

                    int64_t prev_h = -ONE / 4;
                    for (int32_t d = 0; d < reach; ++d) {
                        int32_t cx = x;
                        int32_t cy = y;
                        if (d > 0) {
                            int64_t step_fixed_x = nx * d;
                            int64_t step_fixed_y = ny * d;
                            int32_t step_x = (step_fixed_x >= 0) ? static_cast<int32_t>((step_fixed_x + 32768) >> 16)
                                                                 : static_cast<int32_t>((step_fixed_x - 32768) >> 16);
                            int32_t step_y = (step_fixed_y >= 0) ? static_cast<int32_t>((step_fixed_y + 32768) >> 16)
                                                                 : static_cast<int32_t>((step_fixed_y - 32768) >> 16);
                            cx = x - step_x;
                            cy = y - step_y;
                        }
                        if (cx < 0 || cx >= w || cy < 0 || cy >= h) continue;

                        size_t c_idx = static_cast<size_t>(cy) * w + cx;
                        int64_t ch = next_elev[c_idx];
                        if (ch <= -ONE) continue;

                        // Shoreline cell (d=0) planes down to wave-cut rock bench (-0.25m)
                        // Inland cells (d>0) undercut cliff face down to low intertidal platform
                        int64_t target_platform = (d == 0) ? (-ONE / 4) : ((d * ONE) / 2);
                        int64_t base_carve = mul_fixed(p_wave, (ONE * 3) / 4);
                        int64_t carve = mul_fixed(base_carve, strength_fixed) / (d + 1);

                        // Cliff failure / mass wasting: upper cliff collapses when base is notched
                        const int64_t MAX_STABLE_CLIFF = 3 * ONE; // 3m cliff stability limit
                        if (ch > prev_h + MAX_STABLE_CLIFF) {
                            int64_t collapse = mul_fixed(ch - (prev_h + MAX_STABLE_CLIFF), ONE / 2);
                            carve += collapse;
                        }

                        int64_t new_ch = std::max(target_platform, ch - carve);
                        if (new_ch < ch) {
                            eroded_vol += (ch - new_ch);
                            next_elev[c_idx] = static_cast<int32_t>(new_ch);
                        }
                        prev_h = new_ch;
                    }

                    // 5. Littoral Drift: multi-cell longshore current transport
                    if (eroded_vol > 0) {
                        int64_t cross_prod = mul_fixed(nx, SWELL_DIR_Y) - mul_fixed(ny, SWELL_DIR_X);
                        int32_t drift_dir = (cross_prod >= 0) ? 1 : -1;
                        int64_t tx = -ny * drift_dir;
                        int64_t ty = nx * drift_dir;

                        int32_t drift_steps = 2 + static_cast<int32_t>(mul_fixed(p_wave, strength_fixed) >> 16);
                        drift_steps = std::clamp(drift_steps, 2, 6);

                        int64_t sed_per_step = eroded_vol / drift_steps;
                        int64_t cur_tx = static_cast<int64_t>(x) * ONE + ONE / 2;
                        int64_t cur_ty = static_cast<int64_t>(y) * ONE + ONE / 2;

                        for (int32_t s = 1; s <= drift_steps; ++s) {
                            cur_tx += tx;
                            cur_ty += ty;
                            int32_t sx = static_cast<int32_t>(cur_tx >> 16);
                            int32_t sy = static_cast<int32_t>(cur_ty >> 16);
                            if (sx >= 0 && sx < w && sy >= 0 && sy < h) {
                                size_t s_idx = static_cast<size_t>(sy) * w + sx;
                                sediment_delta[s_idx] += static_cast<int32_t>(sed_per_step);
                            }
                        }
                    }
                }
            }
        }

        // 6. Closed-Loop Deposition: deposit sediment strictly in sheltered shallows & calm embayments
        for (size_t i = 0; i < total; ++i) {
            int64_t sed = sediment_delta[i];
            if (sed <= 0) continue;

            // Only deposit in sheltered bays/embayments; prevent dumping sand onto exposed erosive headlands
            if (cell_pwave[i] >= WAVE_POWER_THRESH) continue;

            int64_t eh = next_elev[i];
            // Intertidal & beach berm deposition [-3.0m, +2.5m]
            if (eh >= -3 * ONE && eh <= (5 * ONE) / 2) {
                int64_t max_dep = mul_fixed(ONE, strength_fixed);
                int64_t target_beach = (5 * ONE) / 2; // +2.5m beach crest
                int64_t deposit = std::min(sed, max_dep);
                deposit = std::min(deposit, target_beach - eh);
                if (deposit > 0) {
                    next_elev[i] += static_cast<int32_t>(deposit);
                    sed -= deposit;
                }
            }
            // Subtidal bar deposition [-4.0m, -3.0m]
            if (sed > 0 && eh >= -4 * ONE && eh < -3 * ONE) {
                int64_t sub_deposit = std::min(sed, mul_fixed(ONE / 2, strength_fixed));
                next_elev[i] += static_cast<int32_t>(sub_deposit);
            }
        }

        elevation = next_elev;
    }
}

namespace detail {

inline int64_t exp_neg_fixed(int64_t u) {
    if (u <= 0) return ONE;
    if (u >= 12 * ONE) return 0;
    const int64_t p = mul_fixed(u, 94548LL); // 1 / ln(2) ~= 1.442695
    const int32_t k = static_cast<int32_t>(p >> 16);
    const int64_t f = p & 0xFFFF;
    const int64_t x = mul_fixed(f, 45426LL); // f * ln(2)
    const int64_t x2 = mul_fixed(x, x);
    const int64_t x3 = mul_fixed(x2, x);
    const int64_t x4 = mul_fixed(x3, x);
    const int64_t val = ONE - x + (x2 >> 1) - (x3 / 6) + (x4 / 24);
    if (val <= 0) return 0;
    return (k >= 16) ? 0 : (val >> k);
}

inline int64_t self_atten_fixed(int64_t u) {
    if (u <= 0) return ONE;
    if (u < 64) return ONE - (u >> 1);
    return div_fixed(ONE - exp_neg_fixed(u), u);
}

inline int64_t bilin_fixed_i32(const std::vector<int32_t>& arr, int32_t w, int32_t h, int64_t px, int64_t py) {
    const int64_t cx = std::clamp(px, 0LL, static_cast<int64_t>(w - 1) * ONE);
    const int64_t cy = std::clamp(py, 0LL, static_cast<int64_t>(h - 1) * ONE);
    const int32_t x0 = std::min(w - 2, static_cast<int32_t>(cx >> 16));
    const int32_t y0 = std::min(h - 2, static_cast<int32_t>(cy >> 16));
    const int64_t fx = cx - (static_cast<int64_t>(x0) << 16);
    const int64_t fy = cy - (static_cast<int64_t>(y0) << 16);
    const size_t idx = static_cast<size_t>(y0) * w + x0;
    const int64_t a = arr[idx];
    const int64_t b = arr[idx + 1];
    const int64_t c = arr[idx + w];
    const int64_t d = arr[idx + w + 1];
    const int64_t top = a + (((b - a) * fx) >> 16);
    const int64_t bot = c + (((d - c) * fx) >> 16);
    return top + (((bot - top) * fy) >> 16);
}

inline int64_t bilin_fixed_i64(const std::vector<int64_t>& arr, int32_t w, int32_t h, int64_t px, int64_t py) {
    const int64_t cx = std::clamp(px, 0LL, static_cast<int64_t>(w - 1) * ONE);
    const int64_t cy = std::clamp(py, 0LL, static_cast<int64_t>(h - 1) * ONE);
    const int32_t x0 = std::min(w - 2, static_cast<int32_t>(cx >> 16));
    const int32_t y0 = std::min(h - 2, static_cast<int32_t>(cy >> 16));
    const int64_t fx = cx - (static_cast<int64_t>(x0) << 16);
    const int64_t fy = cy - (static_cast<int64_t>(y0) << 16);
    const size_t idx = static_cast<size_t>(y0) * w + x0;
    const int64_t a = arr[idx];
    const int64_t b = arr[idx + 1];
    const int64_t c = arr[idx + w];
    const int64_t d = arr[idx + w + 1];
    const int64_t top = a + mul_fixed(b - a, fx);
    const int64_t bot = c + mul_fixed(d - c, fx);
    return top + mul_fixed(bot - top, fy);
}

inline int64_t ray_stepsize_pixel_center_fixed(int64_t px, int64_t py, int64_t hx, int64_t hy, int64_t max_step = 92682LL) {
    auto wall_x = [](int64_t p, int64_t dir) -> int64_t {
        if (dir >= 0) {
            const int64_t cell = (p + (ONE >> 1)) >> 16;
            return (cell << 16) + (ONE >> 1);
        } else {
            const int64_t shifted = p - (ONE >> 1);
            const int64_t cell = (shifted + 0xFFFF) >> 16;
            return (cell << 16) - (ONE >> 1);
        }
    };
    const int64_t wx = wall_x(px, hx);
    const int64_t wy = wall_x(py, hy);

    int64_t tx = max_step;
    if (std::abs(hx) > 8) {
        tx = std::clamp(div_fixed(wx - px, hx), 1LL, max_step);
    }
    int64_t ty = max_step;
    if (std::abs(hy) > 8) {
        ty = std::clamp(div_fixed(wy - py, hy), 1LL, max_step);
    }
    return std::clamp(std::min(tx, ty) + 7LL, 1LL, max_step);
}

inline void upwind_downhill_grad_fixed(
    const std::vector<int64_t>& z_micro,
    int32_t w, int32_t h,
    int64_t cell_size_fixed,
    const std::vector<uint8_t>& outlet_mask,
    std::vector<int64_t>& out_gx,
    std::vector<int64_t>& out_gy
) {
    const size_t n = static_cast<size_t>(w) * h;
    out_gx.assign(n, 0);
    out_gy.assign(n, 0);
    const int64_t inv_dx = (cell_size_fixed > 0) ? div_fixed(ONE, cell_size_fixed) : ONE;

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            if (outlet_mask[idx]) continue;
            const int64_t zc = z_micro[idx] >> 8;

            const int64_t zl = (c > 0) ? (z_micro[idx - 1] >> 8) : zc;
            const int64_t zr = (c + 1 < w) ? (z_micro[idx + 1] >> 8) : zc;
            const int64_t dx_left = zc - zl;
            const int64_t dx_right = zr - zc;
            int64_t gx = 0;
            if (dx_left > 0 && -dx_right > 0) {
                gx = (dx_left >= -dx_right) ? dx_left : dx_right;
            } else if (dx_left > 0) {
                gx = dx_left;
            } else if (-dx_right > 0) {
                gx = dx_right;
            }

            const int64_t zu = (r > 0) ? (z_micro[idx - w] >> 8) : zc;
            const int64_t zd = (r + 1 < h) ? (z_micro[idx + w] >> 8) : zc;
            const int64_t dy_up = zc - zu;
            const int64_t dy_dn = zd - zc;
            int64_t gy = 0;
            if (dy_up > 0 && -dy_dn > 0) {
                gy = (dy_up >= -dy_dn) ? dy_up : dy_dn;
            } else if (dy_up > 0) {
                gy = dy_up;
            } else if (-dy_dn > 0) {
                gy = dy_dn;
            }

            out_gx[idx] = mul_fixed(gx, inv_dx);
            out_gy[idx] = mul_fixed(gy, inv_dx);
        }
    }
}

inline std::vector<int32_t> stratified_spawn_indices(int32_t n_land, int32_t n_samples, SplitMix64& rng) {
    std::vector<int32_t> out(static_cast<size_t>(n_samples));
    if (n_land <= 0 || n_samples <= 0) return out;
    if (n_samples >= n_land) {
        for (int32_t i = 0; i < n_samples; ++i) {
            out[i] = (i < n_land) ? i : static_cast<int32_t>(rng.next() % n_land);
        }
        return out;
    }
    const int64_t stride = (static_cast<int64_t>(n_land) << 16) / n_samples;
    for (int32_t i = 0; i < n_samples; ++i) {
        const int32_t lo = static_cast<int32_t>((static_cast<int64_t>(i) * stride) >> 16);
        const int32_t hi = std::max(lo + 1, static_cast<int32_t>((static_cast<int64_t>(i + 1) * stride) >> 16));
        const int32_t span = std::max(1, hi - lo);
        out[i] = std::min(n_land - 1, lo + static_cast<int32_t>(rng.next() % span));
    }
    return out;
}

} // namespace detail

struct HybridHydroSnapshot {
    int32_t w = 0;
    int32_t h = 0;
    Hydrology::DepressionTree tree;
    Hydrology::AridityEquilibriumResult eq;
    Hydrology::DeathInformedSurface surface;
    std::vector<int32_t> vx_eff;
    std::vector<int32_t> vy_eff;
    std::vector<int32_t> d8x_eff;
    std::vector<int32_t> d8y_eff;
    std::vector<uint8_t> outlet_mask;
    std::vector<std::vector<int32_t>> basin_pixels;
    std::vector<int64_t> basin_h_spill;
    std::vector<int64_t> basin_alpha;
    std::vector<int64_t> basin_eta_trap;
    std::vector<int64_t> basin_spill_x;
    std::vector<int64_t> basin_spill_y;
    std::vector<int32_t> basin_spill_rc_r;
    std::vector<int32_t> basin_spill_rc_c;
};

inline HybridHydroSnapshot build_hybrid_hydro_snapshot(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t aridity_k_fixed,
    int64_t brune_c_fixed,
    uint64_t seed,
    bool use_ocean_level
) {
    HybridHydroSnapshot snap;
    snap.w = w;
    snap.h = h;
    const size_t n_cells = static_cast<size_t>(w) * h;

    snap.tree = Hydrology::build_depression_tree(elevation, w, h, use_ocean_level, 0);
    Hydrology::HillslopeRouting routing = Hydrology::compute_hillslope_and_spill_links(
        elevation, w, h, snap.tree, seed, nullptr, ONE, 4
    );
    snap.eq = Hydrology::solve_aridity_equilibrium(snap.tree, routing, aridity_k_fixed, ONE);
    snap.surface = Hydrology::build_death_informed_surface(elevation, w, h, snap.tree, snap.eq);

    Hydrology::detail::compute_mfd_and_d8_fields(
        snap.surface.z_micro, w, h, nullptr,
        snap.vx_eff, snap.vy_eff, snap.d8x_eff, snap.d8y_eff
    );

    snap.outlet_mask.assign(n_cells, 0);
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            if (r == 0 || r == h - 1 || c == 0 || c == w - 1 || (use_ocean_level && elevation[idx] <= 0)) {
                snap.outlet_mask[idx] = 1;
            }
        }
    }

    const size_t n_nodes = snap.tree.nodes.size();
    snap.basin_pixels.resize(n_nodes);
    snap.basin_h_spill.assign(n_nodes, 0);
    snap.basin_alpha.assign(n_nodes, ONE);
    snap.basin_eta_trap.assign(n_nodes, 0);
    snap.basin_spill_x.assign(n_nodes, 0);
    snap.basin_spill_y.assign(n_nodes, 0);
    snap.basin_spill_rc_r.assign(n_nodes, -1);
    snap.basin_spill_rc_c.assign(n_nodes, -1);

    for (size_t nid = 0; nid < n_nodes; ++nid) {
        Hydrology::detail::collect_subtree_pixels(snap.tree, static_cast<int32_t>(nid), snap.basin_pixels[nid]);
        const auto& nd = snap.tree.nodes[nid];
        snap.basin_h_spill[nid] = nd.h_spill;
        const int32_t sr = (nd.spill_out_r >= 0) ? nd.spill_out_r : nd.spill_r;
        const int32_t sc = (nd.spill_out_c >= 0) ? nd.spill_out_c : nd.spill_c;
        snap.basin_spill_rc_r[nid] = sr;
        snap.basin_spill_rc_c[nid] = sc;
        snap.basin_spill_x[nid] = (sc >= 0) ? (static_cast<int64_t>(sc) * ONE) : 0;
        snap.basin_spill_y[nid] = (sr >= 0) ? (static_cast<int64_t>(sr) * ONE) : 0;

        if (nid < snap.eq.node_state.size()) {
            const auto& st = snap.eq.node_state[nid];
            snap.basin_alpha[nid] = (st.Q_in > 0) ? std::clamp(div_fixed(st.Q_out, st.Q_in), 0LL, ONE) : ONE;
            if (st.Q_in > 0 && nd.V_exact_spill > 0) {
                const int64_t tau = div_fixed(nd.V_exact_spill, st.Q_in);
                const int64_t denom = tau + std::max<int64_t>(1, brune_c_fixed);
                snap.basin_eta_trap[nid] = std::clamp(div_fixed(tau, denom), 0LL, ONE);
            } else if (st.active_mode == Hydrology::BasinActiveMode::DRY ||
                       st.active_mode == Hydrology::BasinActiveMode::EQ_LAKE ||
                       st.active_mode == Hydrology::BasinActiveMode::MERGED_CLOSED) {
                snap.basin_eta_trap[nid] = ONE;
            }
        }
    }
    return snap;
}

template <int K>
inline void solve_quasi_static_transport_fixed(
    const std::vector<int64_t>& vx_flow,
    const std::vector<int64_t>& vy_flow,
    const std::vector<int64_t>* source_k,
    const std::vector<int64_t>& decay,
    const HybridHydroSnapshot& hydro,
    const std::vector<int32_t>& elevation,
    int64_t cell_spacing_fixed,
    int64_t sample_ratio_fixed,
    int64_t v_floor_fixed,
    uint64_t seed,
    std::vector<int64_t>* out_phi_k
) {
    const int32_t w = hydro.w;
    const int32_t h = hydro.h;
    const size_t n_cells = static_cast<size_t>(w) * h;
    const int64_t dx_m = (cell_spacing_fixed > 0) ? cell_spacing_fixed : ONE;
    const int64_t area_cell = mul_fixed(dx_m, dx_m);

    std::vector<int64_t> hx_grid(n_cells, 0);
    std::vector<int64_t> hy_grid(n_cells, 0);
    std::vector<int64_t> norm_grid(n_cells, ONE);
    std::vector<int64_t> self_att(n_cells, ONE);
    std::vector<int32_t> land_cells;
    land_cells.reserve(n_cells);

    for (size_t idx = 0; idx < n_cells; ++idx) {
        if (!hydro.outlet_mask[idx]) {
            land_cells.push_back(static_cast<int32_t>(idx));
        }
        const int64_t vx = vx_flow[idx];
        const int64_t vy = vy_flow[idx];
        const int64_t vmag = sqrt_fixed(mul_fixed(vx, vx) + mul_fixed(vy, vy));
        int64_t hx = 0, hy = 0;
        if (vmag < v_floor_fixed) {
            hx = hydro.vx_eff[idx];
            hy = hydro.vy_eff[idx];
        } else {
            hx = div_fixed(vx, vmag);
            hy = div_fixed(vy, vmag);
        }
        const int64_t hm = sqrt_fixed(mul_fixed(hx, hx) + mul_fixed(hy, hy));
        if (hm > 64) {
            hx = div_fixed(hx, hm);
            hy = div_fixed(hy, hm);
        } else {
            hx = hydro.d8x_eff[idx];
            hy = hydro.d8y_eff[idx];
        }
        hx_grid[idx] = hx;
        hy_grid[idx] = hy;

        const int64_t v_eff = std::max(vmag, v_floor_fixed);
        const int64_t aniso = std::max<int64_t>(std::abs(hx) + std::abs(hy), ONE);
        norm_grid[idx] = std::max<int64_t>(1, mul_fixed(mul_fixed(v_eff, aniso), dx_m));
        const int64_t mean_chord = div_fixed(dx_m, aniso);
        const int64_t u = mul_fixed(std::max<int64_t>(0, decay[idx]), div_fixed(mean_chord, v_eff));
        self_att[idx] = detail::self_atten_fixed(u);
    }

    std::vector<int64_t> flux_flat[K];
    for (int k = 0; k < K; ++k) {
        flux_flat[k].assign(n_cells, 0);
        for (int32_t lc : land_cells) {
            flux_flat[k][lc] = mul_fixed(source_k[k][lc], mul_fixed(area_cell, self_att[lc]));
        }
    }

    const int32_t n_land = static_cast<int32_t>(land_cells.size());
    if (n_land == 0) {
        for (int k = 0; k < K; ++k) out_phi_k[k].assign(n_cells, 0);
        return;
    }

    SplitMix64 rng(seed ^ 0xA5A5A5A5A5A5A5A5ULL);
    const int32_t n_samples = std::max<int32_t>(1, static_cast<int32_t>((static_cast<int64_t>(n_land) * sample_ratio_fixed + (ONE >> 1)) >> 16));
    std::vector<int32_t> picks = detail::stratified_spawn_indices(n_land, n_samples, rng);
    const int64_t sample_weight = (static_cast<int64_t>(area_cell) * n_land) / n_samples;
    const int64_t max_px = static_cast<int64_t>(w - 1) * ONE;
    const int64_t max_py = static_cast<int64_t>(h - 1) * ONE;
    const int32_t maxsteps = 2 * (w + h);
    const int32_t S_sub = 4;
    const int32_t sw = w * S_sub;
    const int32_t sh = h * S_sub;

    for (int32_t si = 0; si < n_samples; ++si) {
        const int32_t cell0 = land_cells[picks[si]];
        const int32_t r0 = cell0 / w;
        const int32_t c0 = cell0 % w;
        const int64_t jx = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
        const int64_t jy = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
        int64_t px = std::clamp(static_cast<int64_t>(c0) * ONE + jx, 0LL, max_px);
        int64_t py = std::clamp(static_cast<int64_t>(r0) * ONE + jy, 0LL, max_py);

        int32_t rc_r = 0, rc_c = 0;
        Hydrology::detail::to_nearest_grid_rc(px, py, w, h, rc_r, rc_c);
        int32_t c_cur = rc_r * w + rc_c;

        int64_t S_vec[K];
        bool any_nz = false;
        for (int k = 0; k < K; ++k) {
            S_vec[k] = mul_fixed(source_k[k][c_cur], sample_weight);
            if (std::abs(S_vec[k]) > 1) any_nz = true;
        }
        if (!any_nz) continue;

        int64_t att = ONE;
        int32_t last_cell = c_cur;
        int32_t last_sp = -1;
        bool can_acc = false;
        int64_t cell_att_int = 0;
        int64_t cell_dt_sum = 0;
        int32_t cell_hist[32];
        for (int i = 0; i < 32; ++i) cell_hist[i] = -1;
        cell_hist[0] = c_cur;
        int32_t cell_hist_ptr = 1;

        int32_t sub_hist[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        sub_hist[0] = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
        int32_t sub_hist_ptr = 1;

        for (int32_t step = 0; step < maxsteps && att > 64; ++step) {
            Hydrology::detail::to_nearest_grid_rc(px, py, w, h, rc_r, rc_c);
            c_cur = rc_r * w + rc_c;

            if (c_cur != last_cell) {
                if (can_acc && cell_dt_sum > 0) {
                    const int64_t w_cell = div_fixed(cell_att_int, cell_dt_sum);
                    for (int k = 0; k < K; ++k) {
                        flux_flat[k][last_cell] += mul_fixed(S_vec[k], mul_fixed(w_cell, dx_m));
                    }
                }
                bool seen = false;
                for (int i = 0; i < 32; ++i) {
                    if (cell_hist[i] == c_cur) { seen = true; break; }
                }
                can_acc = !seen;
                if (!seen) {
                    cell_hist[cell_hist_ptr & 31] = c_cur;
                    cell_hist_ptr++;
                }
                last_cell = c_cur;
                cell_att_int = 0;
                cell_dt_sum = 0;
            }

            if (hydro.outlet_mask[c_cur]) break;
            if (hydro.surface.sink_basin[c_cur] >= 0) break;

            const int32_t sp_id = hydro.surface.spill_mask_id[c_cur];
            if (sp_id >= 0 && sp_id != last_sp &&
                elevation[c_cur] <= hydro.basin_h_spill[sp_id]) {
                const int64_t alpha = hydro.basin_alpha[sp_id];
                if (alpha <= 64) break;
                att = mul_fixed(att, alpha);
                px = std::clamp(hydro.basin_spill_x[sp_id], 0LL, max_px);
                py = std::clamp(hydro.basin_spill_y[sp_id], 0LL, max_py);
                last_sp = sp_id;
                can_acc = false;
                cell_att_int = 0;
                cell_dt_sum = 0;
                const int32_t sc_new = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
                for (int i = 0; i < 8; ++i) sub_hist[i] = -1;
                sub_hist[0] = sc_new;
                sub_hist_ptr = 1;
                continue;
            }

            int64_t vx = detail::bilin_fixed_i64(vx_flow, w, h, px, py);
            int64_t vy = detail::bilin_fixed_i64(vy_flow, w, h, px, py);
            int64_t vm = sqrt_fixed(mul_fixed(vx, vx) + mul_fixed(vy, vy));
            if (vm < v_floor_fixed) {
                Vec2Fixed mfd_v = Hydrology::detail::sample_bilinear_vec(hydro.vx_eff, hydro.vy_eff, w, h, px, py);
                vx = mfd_v.x;
                vy = mfd_v.y;
                vm = sqrt_fixed(mul_fixed(vx, vx) + mul_fixed(vy, vy));
            }
            if (vm < 64) break;

            int64_t hx = div_fixed(vx, vm);
            int64_t hy = div_fixed(vy, vm);
            int64_t dt = detail::ray_stepsize_pixel_center_fixed(px, py, hx, hy);
            const int64_t try_x = std::clamp(px + mul_fixed(dt, hx), 0LL, max_px);
            const int64_t try_y = std::clamp(py + mul_fixed(dt, hy), 0LL, max_py);
            const int32_t sc_try = Hydrology::detail::to_subgrid_cell(try_x, try_y, sw, sh, S_sub);
            bool revisit = false;
            for (int i = 0; i < 8; ++i) {
                if (sub_hist[i] == sc_try) { revisit = true; break; }
            }
            if (revisit) {
                vx = hydro.d8x_eff[c_cur];
                vy = hydro.d8y_eff[c_cur];
                vm = sqrt_fixed(mul_fixed(vx, vx) + mul_fixed(vy, vy));
                if (vm < 64) break;
                hx = div_fixed(vx, vm);
                hy = div_fixed(vy, vm);
                dt = detail::ray_stepsize_pixel_center_fixed(px, py, hx, hy);
            }

            const int64_t nx = std::clamp(px + mul_fixed(dt, hx), 0LL, max_px);
            const int64_t ny = std::clamp(py + mul_fixed(dt, hy), 0LL, max_py);
            const int64_t dec_c = std::max<int64_t>(0, decay[c_cur]);
            const int64_t v_eff_c = std::max(vm, v_floor_fixed);
            const int64_t step_u = mul_fixed(dec_c, div_fixed(mul_fixed(dt, dx_m), v_eff_c));
            const int64_t step_surv = detail::exp_neg_fixed(step_u);
            const int64_t step_avg = mul_fixed(att, detail::self_atten_fixed(step_u));

            if (can_acc) {
                cell_att_int += mul_fixed(step_avg, dt);
                cell_dt_sum += dt;
            }
            att = mul_fixed(att, step_surv);

            px = nx;
            py = ny;
            const int32_t sc_new = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
            if (sc_new != sub_hist[(sub_hist_ptr - 1) & 7]) {
                sub_hist[sub_hist_ptr & 7] = sc_new;
                sub_hist_ptr++;
            }
        }

        if (can_acc && cell_dt_sum > 0) {
            const int64_t w_cell = div_fixed(cell_att_int, cell_dt_sum);
            for (int k = 0; k < K; ++k) {
                flux_flat[k][last_cell] += mul_fixed(S_vec[k], mul_fixed(w_cell, dx_m));
            }
        }
    }

    for (int k = 0; k < K; ++k) {
        out_phi_k[k].resize(n_cells);
        for (size_t idx = 0; idx < n_cells; ++idx) {
            out_phi_k[k][idx] = div_fixed(flux_flat[k][idx], norm_grid[idx]);
        }
    }
}

inline void update_hydrodynamics_step_fixed(
    const std::vector<int32_t>& elevation,
    const HybridHydroSnapshot& hydro,
    std::vector<int64_t>& vx_f,
    std::vector<int64_t>& vy_f,
    std::vector<int64_t>& h_f,
    std::vector<int64_t>& q_new,
    int64_t cell_spacing_fixed,
    int64_t ema_beta_fixed,
    int64_t sample_ratio_fixed,
    uint64_t seed
) {
    const int32_t w = hydro.w;
    const int32_t h = hydro.h;
    const size_t n_cells = static_cast<size_t>(w) * h;
    const int64_t dx_m = (cell_spacing_fixed > 0) ? cell_spacing_fixed : ONE;
    const int64_t gravity = 642908LL;       // 9.81 * ONE
    const int64_t friction_factor = 3932LL; // 0.06 * ONE
    const int64_t inv_dx2 = div_fixed(ONE, mul_fixed(dx_m, dx_m));
    const int64_t nu_inv_dx2 = std::max<int64_t>(1, mul_fixed(1LL, inv_dx2));

    std::vector<int64_t> gx, gy;
    detail::upwind_downhill_grad_fixed(hydro.surface.z_micro, w, h, dx_m, hydro.outlet_mask, gx, gy);

    std::vector<int64_t> slope_mag(n_cells, 0);
    std::vector<int64_t> vmag(n_cells, 0);
    bool all_zero = true;
    for (size_t idx = 0; idx < n_cells; ++idx) {
        slope_mag[idx] = sqrt_fixed(mul_fixed(gx[idx], gx[idx]) + mul_fixed(gy[idx], gy[idx]));
        vmag[idx] = sqrt_fixed(mul_fixed(vx_f[idx], vx_f[idx]) + mul_fixed(vy_f[idx], vy_f[idx]));
        if (vmag[idx] >= 64) all_zero = false;
    }

    if (all_zero) {
        for (size_t idx = 0; idx < n_cells; ++idx) {
            if (hydro.outlet_mask[idx]) {
                vx_f[idx] = 0;
                vy_f[idx] = 0;
                vmag[idx] = 0;
                continue;
            }
            const int64_t h0 = std::max<int64_t>(h_f[idx], 655LL);
            const int64_t s_cl = std::max<int64_t>(slope_mag[idx], 64LL);
            const int64_t spd0 = sqrt_fixed(div_fixed(mul_fixed(8 * gravity, mul_fixed(h0, s_cl)), friction_factor));
            const int64_t ux0 = (slope_mag[idx] > 64) ? -div_fixed(gx[idx], slope_mag[idx]) : hydro.vx_eff[idx];
            const int64_t uy0 = (slope_mag[idx] > 64) ? -div_fixed(gy[idx], slope_mag[idx]) : hydro.vy_eff[idx];
            vx_f[idx] = mul_fixed(spd0, ux0);
            vy_f[idx] = mul_fixed(spd0, uy0);
            vmag[idx] = spd0;
        }
    }

    std::vector<int64_t> src_v[2];
    src_v[0].assign(n_cells, 0);
    src_v[1].assign(n_cells, 0);
    std::vector<int64_t> decay_v(n_cells, 0);
    std::vector<int64_t> v_eq_loc(n_cells, 0);

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            int64_t vnx = 0, vny = 0;
            if (r > 0) { vnx += vx_f[idx - w]; vny += vy_f[idx - w]; }
            if (r + 1 < h) { vnx += vx_f[idx + w]; vny += vy_f[idx + w]; }
            if (c > 0) { vnx += vx_f[idx - 1]; vny += vy_f[idx - 1]; }
            if (c + 1 < w) { vnx += vx_f[idx + 1]; vny += vy_f[idx + 1]; }
            src_v[0][idx] = -mul_fixed(gravity, gx[idx]) + mul_fixed(nu_inv_dx2, vnx);
            src_v[1][idx] = -mul_fixed(gravity, gy[idx]) + mul_fixed(nu_inv_dx2, vny);

            const int64_t h_eff = std::max<int64_t>(h_f[idx], 65LL);
            const int64_t s_cl = std::max<int64_t>(slope_mag[idx], 64LL);
            v_eq_loc[idx] = sqrt_fixed(div_fixed(mul_fixed(8 * gravity, mul_fixed(h_eff, s_cl)), friction_factor));
            const int64_t v_damp = std::max(vmag[idx], v_eq_loc[idx] >> 1);
            decay_v[idx] = div_fixed(mul_fixed(8192LL, mul_fixed(friction_factor, v_damp)), h_eff) + 4 * nu_inv_dx2;
        }
    }

    std::vector<int64_t> v_new[2];
    solve_quasi_static_transport_fixed<2>(
        vx_f, vy_f, src_v, decay_v, hydro, elevation, dx_m, sample_ratio_fixed, 655LL, seed, v_new
    );

    for (size_t idx = 0; idx < n_cells; ++idx) {
        if (hydro.outlet_mask[idx]) {
            vx_f[idx] = 0;
            vy_f[idx] = 0;
            continue;
        }
        int64_t vnx = v_new[0][idx];
        int64_t vny = v_new[1][idx];
        const int64_t vn_mag = sqrt_fixed(mul_fixed(vnx, vnx) + mul_fixed(vny, vny));
        const int64_t v_cap = std::max<int64_t>(2 * v_eq_loc[idx], 10 * ONE);
        if (vn_mag > v_cap && vn_mag > 0) {
            vnx = mul_fixed(vnx, div_fixed(v_cap, vn_mag));
            vny = mul_fixed(vny, div_fixed(v_cap, vn_mag));
        }
        vx_f[idx] = mul_fixed(ema_beta_fixed, vnx) + mul_fixed(ONE - ema_beta_fixed, vx_f[idx]);
        vy_f[idx] = mul_fixed(ema_beta_fixed, vny) + mul_fixed(ONE - ema_beta_fixed, vy_f[idx]);
    }

    std::vector<int64_t> src_w[1];
    src_w[0].assign(n_cells, ONE);
    for (size_t idx = 0; idx < n_cells; ++idx) {
        if (hydro.outlet_mask[idx]) src_w[0][idx] = 0;
    }
    std::vector<int64_t> decay_w(n_cells, 0);
    std::vector<int64_t> h_new_unit[1];
    const int64_t v_floor_h = 6554LL;
    solve_quasi_static_transport_fixed<1>(
        vx_f, vy_f, src_w, decay_w, hydro, elevation, dx_m, sample_ratio_fixed, v_floor_h, seed + 1000, h_new_unit
    );

    q_new.assign(n_cells, 0);
    for (size_t idx = 0; idx < n_cells; ++idx) {
        if (hydro.outlet_mask[idx]) {
            h_f[idx] = mul_fixed(ONE - ema_beta_fixed, h_f[idx]);
            continue;
        }
        const int64_t h_phys = h_new_unit[0][idx] / 1000;
        h_f[idx] = mul_fixed(ema_beta_fixed, h_phys) + mul_fixed(ONE - ema_beta_fixed, h_f[idx]);
        const int64_t vm_next = std::max(sqrt_fixed(mul_fixed(vx_f[idx], vx_f[idx]) + mul_fixed(vy_f[idx], vy_f[idx])), v_floor_h);
        q_new[idx] = mul_fixed(h_new_unit[0][idx], vm_next);
    }
}

inline int64_t deposit_lake_pool_horizontal(
    std::vector<int32_t>& elevation,
    const HybridHydroSnapshot& hydro,
    const std::vector<int64_t>& basin_sed_pool,
    std::vector<int64_t>& out_overflow_by_nid,
    std::vector<uint8_t>& out_full_nids
) {
    const size_t n_nodes = hydro.tree.nodes.size();
    out_overflow_by_nid.assign(n_nodes, 0);
    out_full_nids.assign(n_nodes, 0);
    int64_t total_deposited = 0;

    for (size_t nid = 0; nid < n_nodes; ++nid) {
        const int64_t vol = basin_sed_pool[nid];
        if (vol <= 0) continue;
        const auto& pxs = hydro.basin_pixels[nid];
        if (pxs.empty()) {
            out_overflow_by_nid[nid] += vol;
            out_full_nids[nid] = 1;
            continue;
        }
        const int64_t h_sp = hydro.basin_h_spill[nid];
        int64_t cap = 0;
        for (int32_t u : pxs) {
            if (elevation[u] < h_sp) cap += (h_sp - elevation[u]);
        }
        if (cap <= 0) {
            out_overflow_by_nid[nid] += vol;
            out_full_nids[nid] = 1;
            continue;
        }
        const int64_t dep = std::min(vol, cap);
        int64_t actual_dep = 0;
        if (dep >= cap) {
            for (int32_t u : pxs) {
                if (elevation[u] < h_sp) {
                    actual_dep += (h_sp - elevation[u]);
                    elevation[u] = static_cast<int32_t>(h_sp);
                }
            }
            out_full_nids[nid] = 1;
        } else {
            std::vector<int32_t> sorted_z;
            sorted_z.reserve(pxs.size());
            for (int32_t u : pxs) sorted_z.push_back(elevation[u]);
            std::sort(sorted_z.begin(), sorted_z.end());

            int64_t rem = dep;
            int64_t water_z = sorted_z[0];
            size_t i = 0;
            while (i < sorted_z.size() && rem > 0) {
                while (i < sorted_z.size() && sorted_z[i] <= water_z) i++;
                const int64_t next_z = (i < sorted_z.size()) ? std::min<int64_t>(sorted_z[i], h_sp) : h_sp;
                const int64_t dz = next_z - water_z;
                if (dz <= 0) break;
                const int64_t layer_cap = dz * static_cast<int64_t>(i);
                if (rem >= layer_cap) {
                    rem -= layer_cap;
                    water_z = next_z;
                } else {
                    water_z += rem / static_cast<int64_t>(i);
                    rem = 0;
                    break;
                }
            }
            water_z = std::min(water_z, h_sp);
            for (int32_t u : pxs) {
                if (elevation[u] < water_z) {
                    actual_dep += (water_z - elevation[u]);
                    elevation[u] = static_cast<int32_t>(water_z);
                }
            }
            if (actual_dep >= cap) out_full_nids[nid] = 1;
        }
        total_deposited += actual_dep;
        if (vol > actual_dep) {
            out_overflow_by_nid[nid] += (vol - actual_dep);
        }
    }
    return total_deposited;
}

inline void deposit_pit_fill_neighborhood(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    const std::vector<uint8_t>& erodible_mask,
    int32_t r0, int32_t c0,
    int64_t amt
) {
    if (amt <= 0) return;
    std::vector<int32_t> cells;
    const int32_t radii[3] = {3, 7, 15};
    for (int ri = 0; ri < 3 && cells.empty(); ++ri) {
        const int32_t rad = radii[ri];
        const int32_t ra = std::max(1, r0 - rad);
        const int32_t rb = std::min(h - 1, r0 + rad + 1);
        const int32_t ca = std::max(1, c0 - rad);
        const int32_t cb = std::min(w - 1, c0 + rad + 1);
        for (int32_t r = ra; r < rb; ++r) {
            for (int32_t c = ca; c < cb; ++c) {
                const int32_t u = r * w + c;
                if (erodible_mask[u]) cells.push_back(u);
            }
        }
    }
    if (cells.empty()) {
        for (int32_t u = 0; u < w * h; ++u) {
            if (erodible_mask[u]) { cells.push_back(u); break; }
        }
        if (cells.empty()) return;
    }

    int32_t h_rim = elevation[cells[0]];
    for (int32_t u : cells) {
        if (elevation[u] > h_rim) h_rim = elevation[u];
    }
    int64_t cap_rim = 0;
    for (int32_t u : cells) {
        if (elevation[u] < h_rim) cap_rim += (h_rim - elevation[u]);
    }

    if (amt <= cap_rim && cap_rim > 0) {
        std::vector<int32_t> sorted_z;
        sorted_z.reserve(cells.size());
        for (int32_t u : cells) sorted_z.push_back(elevation[u]);
        std::sort(sorted_z.begin(), sorted_z.end());
        int64_t rem = amt;
        int64_t water_z = sorted_z[0];
        size_t i = 0;
        while (i < sorted_z.size() && rem > 0) {
            while (i < sorted_z.size() && sorted_z[i] <= water_z) i++;
            const int64_t next_z = (i < sorted_z.size()) ? std::min<int64_t>(sorted_z[i], h_rim) : h_rim;
            const int64_t dz = next_z - water_z;
            if (dz <= 0) break;
            const int64_t layer_cap = dz * static_cast<int64_t>(i);
            if (rem >= layer_cap) {
                rem -= layer_cap;
                water_z = next_z;
            } else {
                water_z += rem / static_cast<int64_t>(i);
                rem = 0;
                break;
            }
        }
        for (int32_t u : cells) {
            if (elevation[u] < water_z) elevation[u] = static_cast<int32_t>(water_z);
        }
    } else {
        const int64_t extra = (amt - cap_rim) / static_cast<int64_t>(cells.size());
        for (int32_t u : cells) {
            elevation[u] = static_cast<int32_t>(h_rim + extra);
        }
    }
}

struct StagedErosionStats {
    int32_t search_droplets = 0;
    int32_t equilibrium_droplets = 0;
    int32_t deepening_droplets = 0;

    int64_t stream_power_eroded_volume = 0;
    int64_t eroded_volume = 0;
    int64_t hillslope_deposited = 0;
    int64_t lake_deposited = 0;
    int64_t coastal_deposited = 0;
    int64_t exited_sediment = 0;
};

struct StagedErosionConfig {
    DropletErosionConfig droplet;
    bool apply_droplets = true;
    bool apply_coastal = true;
    bool apply_stream_power = false;
    bool single_pass = true;
    bool preserve_macro_basins = true;
    bool use_death_model = true;
    int32_t stream_power_epochs = 4;
    int32_t stream_power_substeps = 4;
    int32_t river_min_area = 40;
    int64_t stream_power_K = 983LL;     // ~0.015 * ONE erodibility * dt_geo per substep
    int64_t stream_power_m = 32768LL;   // 0.50 * ONE area exponent (m/n = 0.5)
    int32_t coupled_epochs = 5;
    int32_t dag_subgrid_scale = 2;
    int64_t aridity_k = ONE / 2;
    int64_t brune_c = ONE;
    int64_t micropit_depth_thresh = 2 * ONE;
    int32_t coastal_iterations = 12;
    int64_t coastal_strength = ONE;
    int64_t talus_threshold = 55705;
    int32_t talus_iterations = 3;
};

inline void run_hybrid_eroder(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t cell_size_fixed,
    const StagedErosionConfig& cfg,
    std::vector<int32_t>* out_sediment = nullptr,
    StagedErosionStats* out_stats = nullptr
) {
    if (w <= 2 || h <= 2 || elevation.size() != static_cast<size_t>(w) * h) return;
    const size_t n_cells = static_cast<size_t>(w) * h;
    const int64_t dx_m = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
    if (out_sediment) out_sediment->assign(n_cells, 0);

    const int32_t total_droplets = std::max(0, cfg.droplet.droplet_count);
    if (total_droplets <= 0) return;

    const int32_t n_epochs = std::max(1, cfg.coupled_epochs);
    const int32_t batches_per_epoch = 8;
    const int32_t total_batches = n_epochs * batches_per_epoch;
    const int32_t batch_size = std::max(1, total_droplets / total_batches);
    const int32_t max_particle_steps = 2 * (w + h);

    const int64_t ema_beta = 16384LL; // 0.25 * ONE
    const int64_t sample_ratio = ONE / 2;
    const int64_t K_cap = 1966LL;     // 0.03 * ONE
    const int64_t m_q = cfg.droplet.q_capacity_exp;
    const int64_t m_er = cfg.droplet.q_erosion_exp;
    const int64_t shear_weight = 16384LL; // 0.25 * ONE
    const int64_t min_slope = 328LL;      // 0.005 * ONE
    const int64_t erode_rate = 16384LL;   // 0.25 * ONE
    const int64_t dep_rate = 9830LL;      // 0.15 * ONE
    const int64_t max_erode_step = 2621LL; // 0.04 * ONE

    std::vector<int64_t> vx_f(n_cells, 0);
    std::vector<int64_t> vy_f(n_cells, 0);
    std::vector<int64_t> h_f(n_cells, 655LL);
    std::vector<int64_t> q_f(n_cells, 0);
    bool has_qf = false;

    SplitMix64 rng(cfg.droplet.seed ^ 0x517CC1B727220A95ULL);
    const int64_t max_px = static_cast<int64_t>(w - 1) * ONE;
    const int64_t max_py = static_cast<int64_t>(h - 1) * ONE;
    const int32_t S_sub = 4;
    const int32_t sw = w * S_sub;
    const int32_t sh = h * S_sub;

    for (int32_t epoch = 0; epoch < n_epochs; ++epoch) {
        HybridHydroSnapshot hydro = build_hybrid_hydro_snapshot(
            elevation, w, h, cfg.aridity_k, cfg.brune_c,
            cfg.droplet.seed + static_cast<uint64_t>(epoch), true
        );

        std::vector<uint8_t> erodible_mask(n_cells, 0);
        std::vector<int32_t> land_cells;
        land_cells.reserve(n_cells);
        for (int32_t r = 1; r < h - 1; ++r) {
            for (int32_t c = 1; c < w - 1; ++c) {
                const int32_t u = r * w + c;
                if (!hydro.outlet_mask[u]) {
                    erodible_mask[u] = 1;
                    land_cells.push_back(u);
                }
            }
        }
        if (land_cells.empty()) break;

        std::vector<int64_t> q_pow(n_cells, ONE);
        std::vector<int64_t> q_er(n_cells, ONE);
        std::vector<int64_t> tau_scale(n_cells, ONE);

        auto compute_erosion_fields = [&](int64_t& tau_ref_io, bool init_tau) {
            std::vector<int64_t> q_mom(n_cells, ONE);
            std::vector<int64_t> tau_f(n_cells, 0);
            std::vector<int64_t> land_taus;
            if (init_tau) land_taus.reserve(land_cells.size());

            for (size_t idx = 0; idx < n_cells; ++idx) {
                q_mom[idx] = std::max<int64_t>(ONE, div_fixed(q_f[idx], dx_m));
                const int64_t v2 = mul_fixed(vx_f[idx], vx_f[idx]) + mul_fixed(vy_f[idx], vy_f[idx]);
                tau_f[idx] = mul_fixed(491520LL, v2);
                if (init_tau && erodible_mask[idx]) {
                    land_taus.push_back(tau_f[idx]);
                }
            }
            if (init_tau && !land_taus.empty()) {
                std::sort(land_taus.begin(), land_taus.end());
                tau_ref_io = std::max<int64_t>(1, land_taus[(land_taus.size() * 3) / 4]);
            }

            for (int32_t r = 0; r < h; ++r) {
                for (int32_t c = 0; c < w; ++c) {
                    const size_t idx = static_cast<size_t>(r) * w + c;
                    int64_t q_eff = q_mom[idx];
                    if (!hydro.outlet_mask[idx]) {
                        for (int32_t dr = -1; dr <= 1; ++dr) {
                            const int32_t rr = r + dr;
                            if (rr < 0 || rr >= h) continue;
                            for (int32_t dc = -1; dc <= 1; ++dc) {
                                const int32_t cc = c + dc;
                                if (cc < 0 || cc >= w) continue;
                                q_eff = std::max(q_eff, q_mom[static_cast<size_t>(rr) * w + cc]);
                            }
                        }
                    }
                    q_pow[idx] = pow_fixed(q_eff, m_q);
                    q_er[idx] = pow_fixed(q_eff, m_er);
                    const int64_t ratio = (tau_ref_io > 0) ? div_fixed(tau_f[idx], tau_ref_io) : ONE;
                    tau_scale[idx] = std::clamp(sqrt_fixed(std::max<int64_t>(0, ratio)), ONE >> 2, 4 * ONE);
                }
            }
        };

        const int32_t n_warmup = (epoch == 0) ? 2 : 1;
        for (int32_t wi = 0; wi < n_warmup; ++wi) {
            const int64_t beta_w = (epoch == 0 && wi == 0) ? (ONE >> 1) : ema_beta;
            std::vector<int64_t> q_new;
            update_hydrodynamics_step_fixed(
                elevation, hydro, vx_f, vy_f, h_f, q_new, dx_m, beta_w, sample_ratio,
                cfg.droplet.seed + static_cast<uint64_t>(epoch) * 100ULL + static_cast<uint64_t>(wi) * 10ULL
            );
            if (!has_qf) {
                q_f = std::move(q_new);
                has_qf = true;
            } else {
                for (size_t i = 0; i < n_cells; ++i) {
                    q_f[i] = mul_fixed(beta_w, q_new[i]) + mul_fixed(ONE - beta_w, q_f[i]);
                }
            }
        }

        int64_t tau_ref = ONE;
        compute_erosion_fields(tau_ref, true);

        std::vector<uint8_t> basin_full(hydro.tree.nodes.size(), 0);
        bool need_hydro_refresh = false;
        int32_t mid_hydro_rebuilds = 0;

        for (int32_t b_idx = 0; b_idx < batches_per_epoch; ++b_idx) {
            if (land_cells.empty()) break;

            if (need_hydro_refresh && mid_hydro_rebuilds < 2) {
                hydro = build_hybrid_hydro_snapshot(
                    elevation, w, h, cfg.aridity_k, cfg.brune_c,
                    cfg.droplet.seed + static_cast<uint64_t>(epoch) * 1000ULL + b_idx, true
                );
                erodible_mask.assign(n_cells, 0);
                land_cells.clear();
                for (int32_t r = 1; r < h - 1; ++r) {
                    for (int32_t c = 1; c < w - 1; ++c) {
                        const int32_t u = r * w + c;
                        if (!hydro.outlet_mask[u]) {
                            erodible_mask[u] = 1;
                            land_cells.push_back(u);
                        }
                    }
                }
                if (land_cells.empty()) break;
                basin_full.assign(hydro.tree.nodes.size(), 0);
                need_hydro_refresh = false;
                mid_hydro_rebuilds++;

                std::vector<int64_t> q_new;
                update_hydrodynamics_step_fixed(
                    elevation, hydro, vx_f, vy_f, h_f, q_new, dx_m, ema_beta, sample_ratio,
                    cfg.droplet.seed + static_cast<uint64_t>(epoch) * 100ULL + b_idx
                );
                for (size_t i = 0; i < n_cells; ++i) {
                    q_f[i] = mul_fixed(ema_beta, q_new[i]) + mul_fixed(ONE - ema_beta, q_f[i]);
                }
                compute_erosion_fields(tau_ref, false);
            } else if (b_idx > 0 && (b_idx % 4 == 0)) {
                need_hydro_refresh = false;
                std::vector<int64_t> q_new;
                update_hydrodynamics_step_fixed(
                    elevation, hydro, vx_f, vy_f, h_f, q_new, dx_m, ema_beta, sample_ratio,
                    cfg.droplet.seed + static_cast<uint64_t>(epoch) * 100ULL + b_idx
                );
                for (size_t i = 0; i < n_cells; ++i) {
                    q_f[i] = mul_fixed(ema_beta, q_new[i]) + mul_fixed(ONE - ema_beta, q_f[i]);
                }
                compute_erosion_fields(tau_ref, false);
            }

            std::vector<int32_t> pick = detail::stratified_spawn_indices(static_cast<int32_t>(land_cells.size()), batch_size, rng);
            std::vector<int64_t> basin_sed_pool(hydro.tree.nodes.size(), 0);

            auto find_unfilled_basin = [&](int32_t nid_start) -> int32_t {
                int32_t cur = nid_start;
                while (cur >= 0) {
                    if (cur < static_cast<int32_t>(basin_full.size()) && !basin_full[cur] && !hydro.basin_pixels[cur].empty()) {
                        return cur;
                    }
                    cur = hydro.tree.nodes[cur].parent;
                }
                return -1;
            };

            auto exit_domain_particle = [&](int64_t& sed, int32_t rr, int32_t cc) {
                if (sed <= 0) return;
                const int32_t u = rr * w + cc;
                if (hydro.outlet_mask[u] && elevation[u] < 0) {
                    const int64_t hr = std::max<int64_t>(0, -static_cast<int64_t>(elevation[u]));
                    const int64_t d_c = std::min(sed, hr);
                    if (d_c > 0) {
                        elevation[u] += static_cast<int32_t>(d_c);
                        if (out_sediment) (*out_sediment)[u] += static_cast<int32_t>(d_c);
                        if (out_stats) out_stats->coastal_deposited += d_c;
                        sed -= d_c;
                    }
                }
                if (out_stats) out_stats->exited_sediment += sed;
                sed = 0;
            };

            for (int32_t p_idx = 0; p_idx < batch_size; ++p_idx) {
                const int32_t u0 = land_cells[pick[p_idx]];
                const int64_t jx = ((static_cast<int64_t>(rng.next() & 0xFFFF) * 58982LL) >> 16) - 29491LL;
                const int64_t jy = ((static_cast<int64_t>(rng.next() & 0xFFFF) * 58982LL) >> 16) - 29491LL;
                int64_t px = std::clamp(static_cast<int64_t>(u0 % w) * ONE + jx, ONE >> 1, max_px - (ONE >> 1));
                int64_t py = std::clamp(static_cast<int64_t>(u0 / w) * ONE + jy, ONE >> 1, max_py - (ONE >> 1));
                int64_t sed = 0;
                bool alive = true;
                int32_t last_sp_nid = -1;

                int32_t hist[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
                hist[0] = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
                int32_t hist_ptr = 1;

                for (int32_t step = 0; step < max_particle_steps && alive; ++step) {
                    int32_t ri = 0, ci = 0;
                    Hydrology::detail::to_nearest_grid_rc(px, py, w, h, ri, ci);
                    const int32_t c_idx = ri * w + ci;

                    if (ri <= 0 || ri >= h - 1 || ci <= 0 || ci >= w - 1 || hydro.outlet_mask[c_idx]) {
                        exit_domain_particle(sed, ri, ci);
                        alive = false;
                        break;
                    }

                    if (!hydro.basin_h_spill.empty()) {
                        const int32_t snk_id = hydro.surface.sink_basin[c_idx];
                        if (snk_id >= 0) {
                            if (!basin_full[snk_id] && elevation[c_idx] <= hydro.basin_h_spill[snk_id]) {
                                if (sed > 0) {
                                    basin_sed_pool[snk_id] += sed;
                                    sed = 0;
                                }
                                alive = false;
                                break;
                            } else if (snk_id != last_sp_nid) {
                                const int32_t sr = hydro.basin_spill_rc_r[snk_id];
                                const int32_t sc = hydro.basin_spill_rc_c[snk_id];
                                if (sr >= 0 && sc >= 0) {
                                    px = std::clamp(static_cast<int64_t>(sc) * ONE, 0LL, max_px);
                                    py = std::clamp(static_cast<int64_t>(sr) * ONE, 0LL, max_py);
                                    last_sp_nid = snk_id;
                                    for (int i = 0; i < 8; ++i) hist[i] = -1;
                                    hist[0] = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
                                    hist_ptr = 1;
                                    Hydrology::detail::to_nearest_grid_rc(px, py, w, h, ri, ci);
                                    if (ri <= 0 || ri >= h - 1 || ci <= 0 || ci >= w - 1 || hydro.outlet_mask[ri * w + ci]) {
                                        exit_domain_particle(sed, ri, ci);
                                        alive = false;
                                        break;
                                    }
                                }
                            }
                        }

                        const int32_t sp_id = hydro.surface.spill_mask_id[c_idx];
                        if (sp_id >= 0 && sp_id != last_sp_nid && elevation[c_idx] <= hydro.basin_h_spill[sp_id]) {
                            const int64_t eta = basin_full[sp_id] ? 0 : hydro.basin_eta_trap[sp_id];
                            const int64_t alpha = hydro.basin_alpha[sp_id];
                            int64_t trapped = mul_fixed(eta, sed);
                            int64_t rem_s = sed - trapped;
                            if (alpha <= 64) {
                                trapped += rem_s;
                                rem_s = 0;
                                alive = false;
                            } else {
                                px = std::clamp(hydro.basin_spill_x[sp_id], 0LL, max_px);
                                py = std::clamp(hydro.basin_spill_y[sp_id], 0LL, max_py);
                                last_sp_nid = sp_id;
                                for (int i = 0; i < 8; ++i) hist[i] = -1;
                                hist[0] = Hydrology::detail::to_subgrid_cell(px, py, sw, sh, S_sub);
                                hist_ptr = 1;
                                Hydrology::detail::to_nearest_grid_rc(px, py, w, h, ri, ci);
                                if (ri <= 0 || ri >= h - 1 || ci <= 0 || ci >= w - 1 || hydro.outlet_mask[ri * w + ci]) {
                                    sed = rem_s;
                                    exit_domain_particle(sed, ri, ci);
                                    rem_s = 0;
                                    alive = false;
                                }
                            }
                            sed = rem_s;
                            if (trapped > 0) basin_sed_pool[sp_id] += trapped;
                            if (!alive) break;
                        }
                    }

                    int64_t vfx = detail::bilin_fixed_i64(vx_f, w, h, px, py);
                    int64_t vfy = detail::bilin_fixed_i64(vy_f, w, h, px, py);
                    int64_t vfm = sqrt_fixed(mul_fixed(vfx, vfx) + mul_fixed(vfy, vfy));
                    if (vfm < 8) {
                        Vec2Fixed mfd = Hydrology::detail::sample_bilinear_vec(hydro.vx_eff, hydro.vy_eff, w, h, px, py);
                        vfx = mfd.x;
                        vfy = mfd.y;
                        vfm = sqrt_fixed(mul_fixed(vfx, vfx) + mul_fixed(vfy, vfy));
                    }

                    bool need_fb = (vfm < 64);
                    int64_t hx = 0, hy = 0;
                    if (!need_fb) {
                        hx = div_fixed(vfx, vfm);
                        hy = div_fixed(vfy, vfm);
                        const int64_t dt_try = detail::ray_stepsize_pixel_center_fixed(px, py, hx, hy);
                        const int32_t sc_try = Hydrology::detail::to_subgrid_cell(
                            std::clamp(px + mul_fixed(dt_try, hx), 0LL, max_px),
                            std::clamp(py + mul_fixed(dt_try, hy), 0LL, max_py),
                            sw, sh, S_sub
                        );
                        for (int i = 0; i < 8; ++i) {
                            if (hist[i] == sc_try) { need_fb = true; break; }
                        }
                    }
                    if (need_fb) {
                        Hydrology::detail::to_nearest_grid_rc(px, py, w, h, ri, ci);
                        const size_t rc_i = static_cast<size_t>(ri) * w + ci;
                        vfx = hydro.d8x_eff[rc_i];
                        vfy = hydro.d8y_eff[rc_i];
                        vfm = sqrt_fixed(mul_fixed(vfx, vfx) + mul_fixed(vfy, vfy));
                    }
                    if (vfm < 64) break;

                    hx = div_fixed(vfx, vfm);
                    hy = div_fixed(vfy, vfm);
                    int64_t dt_step = detail::ray_stepsize_pixel_center_fixed(px, py, hx, hy);
                    int64_t nx = std::clamp(px + mul_fixed(dt_step, hx), 0LL, max_px);
                    int64_t ny = std::clamp(py + mul_fixed(dt_step, hy), 0LL, max_py);

                    const int64_t z_old = detail::bilin_fixed_i32(elevation, w, h, px, py);
                    int64_t z_new = detail::bilin_fixed_i32(elevation, w, h, nx, ny);
                    int64_t dz = z_new - z_old;

                    if (dz > 0) {
                        Vec2Fixed mfd_u = Hydrology::detail::sample_bilinear_vec(hydro.vx_eff, hydro.vy_eff, w, h, px, py);
                        const int64_t vm_u = mfd_u.length();
                        if (vm_u >= 64) {
                            hx = div_fixed(mfd_u.x, vm_u);
                            hy = div_fixed(mfd_u.y, vm_u);
                            dt_step = detail::ray_stepsize_pixel_center_fixed(px, py, hx, hy);
                            nx = std::clamp(px + mul_fixed(dt_step, hx), 0LL, max_px);
                            ny = std::clamp(py + mul_fixed(dt_step, hy), 0LL, max_py);
                            z_new = detail::bilin_fixed_i32(elevation, w, h, nx, ny);
                            dz = z_new - z_old;
                        }
                    }

                    const int32_t sc_new = Hydrology::detail::to_subgrid_cell(nx, ny, sw, sh, S_sub);
                    if (sc_new != hist[(hist_ptr - 1) & 7]) {
                        hist[hist_ptr & 7] = sc_new;
                        hist_ptr++;
                    }

                    const int64_t ds_phys = std::max<int64_t>(1, mul_fixed(dt_step, dx_m));
                    const int64_t q_p = detail::bilin_fixed_i64(q_pow, w, h, px, py);
                    const int64_t q_e = detail::bilin_fixed_i64(q_er, w, h, px, py);
                    const int64_t tau_loc = detail::bilin_fixed_i64(tau_scale, w, h, px, py);
                    const int64_t s_loc = std::max<int64_t>(-div_fixed(dz, ds_phys), min_slope);
                    const int64_t shear_blend = mul_fixed(ONE - shear_weight, s_loc) + mul_fixed(shear_weight, mul_fixed(s_loc, tau_loc));
                    const int64_t cap = mul_fixed(K_cap, mul_fixed(q_p, shear_blend));

                    const int32_t x0 = std::min(w - 2, static_cast<int32_t>(px >> 16));
                    const int32_t y0 = std::min(h - 2, static_cast<int32_t>(py >> 16));
                    const int64_t fx_w = std::clamp(px - (static_cast<int64_t>(x0) << 16), 0LL, ONE);
                    const int64_t fy_w = std::clamp(py - (static_cast<int64_t>(y0) << 16), 0LL, ONE);
                    const int32_t c_idx4[4] = {y0 * w + x0, y0 * w + x0 + 1, (y0 + 1) * w + x0, (y0 + 1) * w + x0 + 1};
                    const int64_t w4[4] = {
                        mul_fixed(ONE - fx_w, ONE - fy_w),
                        mul_fixed(fx_w, ONE - fy_w),
                        mul_fixed(ONE - fx_w, fy_w),
                        mul_fixed(fx_w, fy_w)
                    };

                    if (sed > cap) {
                        const int64_t raw_dep = mul_fixed(sed - cap, mul_fixed(dep_rate, mul_fixed(q_e, dt_step)));
                        const int64_t dep_amt = std::min(std::max<int64_t>(0, raw_dep), sed);
                        if (dep_amt > 0) {
                            int64_t wsum = 0;
                            for (int k = 0; k < 4; ++k) {
                                if (erodible_mask[c_idx4[k]]) wsum += w4[k];
                            }
                            if (wsum > 64) {
                                int64_t applied = 0;
                                for (int k = 0; k < 4; ++k) {
                                    if (erodible_mask[c_idx4[k]]) {
                                        const int64_t d_k = mul_fixed(dep_amt, div_fixed(w4[k], wsum));
                                        elevation[c_idx4[k]] += static_cast<int32_t>(d_k);
                                        if (out_sediment) (*out_sediment)[c_idx4[k]] += static_cast<int32_t>(d_k);
                                        applied += d_k;
                                    }
                                }
                                sed -= std::min(sed, applied);
                                if (out_stats) out_stats->hillslope_deposited += applied;
                            }
                        }
                    } else {
                        int64_t er_amt = mul_fixed(cap - sed, mul_fixed(erode_rate, mul_fixed(q_e, dt_step)));
                        er_amt = std::min(std::max<int64_t>(0, er_amt), max_erode_step);
                        er_amt = std::min(er_amt, std::max<int64_t>(0, z_old));
                        if (er_amt > 0) {
                            int64_t actual_er = 0;
                            for (int k = 0; k < 4; ++k) {
                                const int32_t uk = c_idx4[k];
                                if (erodible_mask[uk] && elevation[uk] > 0) {
                                    const int64_t req = mul_fixed(er_amt, w4[k]);
                                    const int64_t take = std::min<int64_t>(req, elevation[uk]);
                                    elevation[uk] -= static_cast<int32_t>(take);
                                    actual_er += take;
                                }
                            }
                            sed += actual_er;
                            if (out_stats) out_stats->eroded_volume += actual_er;
                        }
                    }

                    px = nx;
                    py = ny;
                }

                if (alive && sed > 0) {
                    int32_t ri = 0, ci = 0;
                    Hydrology::detail::to_nearest_grid_rc(px, py, w, h, ri, ci);
                    const int32_t c_idx = ri * w + ci;
                    if (ri <= 0 || ri >= h - 1 || ci <= 0 || ci >= w - 1 || hydro.outlet_mask[c_idx]) {
                        exit_domain_particle(sed, ri, ci);
                    } else {
                        int32_t nid_hit = -1;
                        if (!hydro.basin_h_spill.empty()) {
                            const int32_t cand = (hydro.surface.sink_basin[c_idx] >= 0)
                                                     ? hydro.surface.sink_basin[c_idx]
                                                     : hydro.surface.spill_mask_id[c_idx];
                            if (cand >= 0) {
                                const int32_t anc = find_unfilled_basin(cand);
                                if (anc >= 0 && elevation[c_idx] <= hydro.basin_h_spill[anc]) {
                                    nid_hit = anc;
                                }
                            }
                        }
                        if (nid_hit >= 0) {
                            basin_sed_pool[nid_hit] += sed;
                        } else {
                            deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, ri, ci, sed);
                            if (out_stats) out_stats->hillslope_deposited += sed;
                        }
                    }
                }
            }

            std::vector<int64_t> ov_by_nid;
            std::vector<uint8_t> full_nids;
            const int64_t l_dep = deposit_lake_pool_horizontal(elevation, hydro, basin_sed_pool, ov_by_nid, full_nids);
            if (out_stats) out_stats->lake_deposited += l_dep;
            for (size_t nid = 0; nid < full_nids.size(); ++nid) {
                if (full_nids[nid]) {
                    basin_full[nid] = 1;
                    if (hydro.basin_pixels[nid].size() >= 8) need_hydro_refresh = true;
                }
            }

            std::vector<int64_t> parent_pool(hydro.tree.nodes.size(), 0);
            bool has_parent_pool = false;
            for (size_t nid_o = 0; nid_o < ov_by_nid.size(); ++nid_o) {
                int64_t ov_amt = ov_by_nid[nid_o];
                if (ov_amt <= 0) continue;
                const int32_t anc = find_unfilled_basin(hydro.tree.nodes[nid_o].parent);
                if (anc >= 0) {
                    parent_pool[anc] += ov_amt;
                    has_parent_pool = true;
                    continue;
                }
                const int32_t sr = hydro.basin_spill_rc_r[nid_o];
                const int32_t sc = hydro.basin_spill_rc_c[nid_o];
                if (sr >= 0 && sc >= 0) {
                    const int32_t u_sp = sr * w + sc;
                    if (sr <= 0 || sr >= h - 1 || sc <= 0 || sc >= w - 1 || hydro.outlet_mask[u_sp]) {
                        exit_domain_particle(ov_amt, sr, sc);
                    } else {
                        deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, sr, sc, ov_amt);
                        if (out_stats) out_stats->hillslope_deposited += ov_amt;
                    }
                } else {
                    deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, h / 2, w / 2, ov_amt);
                    if (out_stats) out_stats->hillslope_deposited += ov_amt;
                }
            }
            if (has_parent_pool) {
                std::vector<int64_t> p_ov;
                std::vector<uint8_t> p_full;
                const int64_t p_dep = deposit_lake_pool_horizontal(elevation, hydro, parent_pool, p_ov, p_full);
                if (out_stats) out_stats->lake_deposited += p_dep;
                for (size_t nid = 0; nid < p_full.size(); ++nid) {
                    if (p_full[nid]) {
                        basin_full[nid] = 1;
                        if (hydro.basin_pixels[nid].size() >= 8) need_hydro_refresh = true;
                    }
                }
                for (size_t nid_po = 0; nid_po < p_ov.size(); ++nid_po) {
                    int64_t ov_amt = p_ov[nid_po];
                    if (ov_amt <= 0) continue;
                    const int32_t sr = (hydro.basin_spill_rc_r[nid_po] >= 0) ? hydro.basin_spill_rc_r[nid_po] : (h / 2);
                    const int32_t sc = (hydro.basin_spill_rc_c[nid_po] >= 0) ? hydro.basin_spill_rc_c[nid_po] : (w / 2);
                    if (sr <= 0 || sr >= h - 1 || sc <= 0 || sc >= w - 1 || hydro.outlet_mask[sr * w + sc]) {
                        exit_domain_particle(ov_amt, sr, sc);
                    } else {
                        deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, sr, sc, ov_amt);
                        if (out_stats) out_stats->hillslope_deposited += ov_amt;
                    }
                }
            }
        }
    }

    if (out_stats) {
        out_stats->equilibrium_droplets = total_droplets;
    }
}

// -----------------------------------------------------------------------------
// Geological-Time Implicit Stream Power Erosion on the Death-Attenuated DAG
// Solves FastScape implicit bedrock incision (z_u^{t+1} = (z_u^t + alpha * z_v^{t+1}) / (1 + alpha))
// in reverse topological order over multiple DAG rebuild epochs, strictly gated by river_min_area.
// -----------------------------------------------------------------------------
inline void apply_dag_stream_power_erosion(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t cell_size_fixed,
    const StagedErosionConfig& cfg,
    StagedErosionStats* out_stats = nullptr
) {
    if (w <= 2 || h <= 2 || elevation.size() != static_cast<size_t>(w) * h) return;
    if (!cfg.apply_stream_power || cfg.stream_power_epochs <= 0 || cfg.stream_power_substeps <= 0) return;

    const size_t n_cells = static_cast<size_t>(w) * h;
    const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
    const int32_t S_dag = std::clamp(cfg.dag_subgrid_scale, 1, 4);

    // Match the exact domain-scaled river threshold from ParameterizedRiverNetwork
    const int32_t eff_min = std::max(4, cfg.river_min_area);
    const int32_t domain_min = std::min(w, h);
    const int32_t gated_min = (domain_min >= 256)
        ? std::max(eff_min, (eff_min * domain_min) / 144)
        : eff_min;
    const int64_t q_thresh = std::max<int64_t>(4 * ONE, (static_cast<int64_t>(gated_min) * ONE * 3) / 4);

    const int32_t n_epochs = std::max(1, cfg.stream_power_epochs);
    const int32_t n_sub = std::max(1, cfg.stream_power_substeps);
    const int64_t min_ds = std::max<int64_t>(ONE, cs >> 2);

    for (int32_t epoch = 0; epoch < n_epochs; ++epoch) {
        const uint64_t ep_seed = cfg.droplet.seed ^ (0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(epoch + 1));
        Hydrology::DepressionTree tree = Hydrology::build_depression_tree(elevation, w, h, true, 0);
        Hydrology::HillslopeRouting routing = Hydrology::compute_hillslope_and_spill_links(
            elevation, w, h, tree, ep_seed, nullptr, ONE, S_dag
        );
        Hydrology::AridityEquilibriumResult eq = Hydrology::solve_aridity_equilibrium(
            tree, routing, cfg.aridity_k, ONE
        );
        Hydrology::DeathAttenuatedDag dag = Hydrology::build_death_attenuated_dag(
            elevation, w, h, tree, eq, S_dag, 45875, 20000, ep_seed
        );

        const int32_t N_dag = dag.n_nodes;
        if (N_dag < 3 || dag.topo_order.empty()) continue;

        std::vector<int64_t> z_init(static_cast<size_t>(N_dag), 0);
        std::vector<int64_t> z_cur(static_cast<size_t>(N_dag), 0);
        std::vector<int64_t> alpha(static_cast<size_t>(N_dag), 0);
        std::vector<uint8_t> is_base(static_cast<size_t>(N_dag), 0);

        for (int32_t u = 0; u < N_dag; ++u) {
            const int64_t zu = detail::bilin_fixed_i32(elevation, w, h, dag.node_x[u], dag.node_y[u]);
            z_init[u] = zu;
            z_cur[u] = zu;

            const int32_t v = dag.node_next[u];
            int32_t ur = 0, uc = 0;
            Hydrology::detail::to_nearest_grid_rc(dag.node_x[u], dag.node_y[u], w, h, ur, uc);
            const size_t u_idx = static_cast<size_t>(ur) * w + uc;
            const bool in_lake_basin = (dag.surface.sink_basin[u_idx] >= 0) || (dag.surface.spill_mask_id[u_idx] >= 0);
            if (dag.node_edge[u] || dag.node_sink[u] >= 0 || in_lake_basin || v < 0 || zu <= 0) {
                is_base[u] = 1;
                continue;
            }

            const int64_t q_u = dag.node_Q[u];
            if (q_u <= q_thresh) {
                continue; // Below river threshold: hillslopes do not incise via fluvial stream power
            }

            // Smooth ramp above q_thresh so channel heads feather naturally without a step discontinuity
            const int64_t q_excess = q_u - q_thresh;
            const int64_t ramp = std::min<int64_t>(ONE, div_fixed(q_excess, q_thresh));
            const int64_t q_eff = std::max<int64_t>(ONE, mul_fixed(q_u, ramp));
            const int64_t q_pow_u = pow_fixed(q_eff, cfg.stream_power_m);

            const int64_t dx_px = dag.node_x[v] - dag.node_x[u];
            const int64_t dy_px = dag.node_y[v] - dag.node_y[u];
            const int64_t d_px = sqrt_fixed(mul_fixed(dx_px, dx_px) + mul_fixed(dy_px, dy_px));
            const int64_t ds_m = std::max(min_ds, mul_fixed(d_px, cs));

            alpha[u] = std::clamp(div_fixed(mul_fixed(cfg.stream_power_K, q_pow_u), ds_m), 0LL, 32LL * ONE);
        }

        const int32_t n_topo = static_cast<int32_t>(dag.topo_order.size());
        for (int32_t sub = 0; sub < n_sub; ++sub) {
            for (int32_t ti = n_topo - 1; ti >= 0; --ti) {
                const int32_t u = dag.topo_order[ti];
                if (is_base[u] || alpha[u] <= 0) continue;
                const int32_t v = dag.node_next[u];
                if (v < 0) continue;

                const int64_t a_u = alpha[u];
                const int64_t z_v = std::max<int64_t>(0, z_cur[v]);
                const int64_t num = z_cur[u] + mul_fixed(a_u, z_v);
                const int64_t z_new = div_fixed(num, ONE + a_u);
                z_cur[u] = std::clamp(z_new, z_v, z_cur[u]);
            }
        }

        // Map incised DAG channel deltas back to grid cells via Q-weighted average
        std::vector<int64_t> cell_dz_sum(n_cells, 0);
        std::vector<int64_t> cell_w_sum(n_cells, 0);
        for (int32_t u = 0; u < N_dag; ++u) {
            if (is_base[u] || alpha[u] <= 0) continue;
            const int64_t dz = z_cur[u] - z_init[u];
            if (dz >= 0) continue;
            int32_t r = 0, c = 0;
            Hydrology::detail::to_nearest_grid_rc(dag.node_x[u], dag.node_y[u], w, h, r, c);
            if (r <= 0 || r >= h - 1 || c <= 0 || c >= w - 1) continue;
            const size_t idx = static_cast<size_t>(r) * w + c;
            const int64_t w_u = std::max<int64_t>(1, dag.node_Q[u] >> 8);
            cell_dz_sum[idx] += Hydrology::mul_div_i64(dz, w_u, 1);
            cell_w_sum[idx] += w_u;
        }

        for (size_t idx = 0; idx < n_cells; ++idx) {
            if (cell_w_sum[idx] <= 0 || elevation[idx] <= 0) continue;
            const int64_t avg_dz = cell_dz_sum[idx] / cell_w_sum[idx];
            if (avg_dz < 0) {
                const int64_t new_z = std::max<int64_t>(0, static_cast<int64_t>(elevation[idx]) + avg_dz);
                const int64_t incised = static_cast<int64_t>(elevation[idx]) - new_z;
                elevation[idx] = static_cast<int32_t>(new_z);
                if (out_stats && incised > 0) out_stats->stream_power_eroded_volume += incised;
            }
        }
    }
}

inline void apply_staged_geomorphic_erosion(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t cell_size_fixed,
    const StagedErosionConfig& cfg,
    std::vector<int32_t>* out_sediment = nullptr,
    StagedErosionStats* out_stats = nullptr
) {
    if (w <= 2 || h <= 2 || elevation.size() != static_cast<size_t>(w) * h) return;
    const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
    if (out_stats) *out_stats = StagedErosionStats{};

    if (cfg.apply_stream_power && cfg.stream_power_epochs > 0) {
        apply_dag_stream_power_erosion(elevation, w, h, cs, cfg, out_stats);
    }

    if (cfg.apply_coastal && cfg.coastal_iterations > 0) {
        apply_wave_cage_coastal_erosion(elevation, w, h, cs, cfg.coastal_iterations, cfg.coastal_strength);
    }

    const int32_t total_droplets = cfg.apply_droplets ? std::max(0, cfg.droplet.droplet_count) : 0;
    if (total_droplets > 0) {
        run_hybrid_eroder(elevation, w, h, cs, cfg, out_sediment, out_stats);
    }

    if (cfg.talus_iterations > 0) {
        apply_talus_relaxation(elevation, w, h, cfg.talus_threshold, std::min(cfg.talus_iterations, 2), cs);
    }
}


} // namespace Erosion
