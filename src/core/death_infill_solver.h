#pragma once

#include "depression_tree.h"
#include "../math/fixed.h"
#include "../math/fixed_3d.h"
#include "../math/rng.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <queue>
#include <vector>

namespace Hydrology {

// Causal droplet termination fate codes matching the death-informed Lagrangian framework.
enum class DropletFate : uint8_t {
    OUTLET = 0,      // Exited domain border or open ocean sea level
    PLAYA_DRY = 1,   // Died on dry playa floor (Q_in <= k * A_floor)
    LAKE_EQ = 2,     // Died inside closed equilibrium lake (h_floor < h_eq < h_spill)
    EVAP_SPILL = 3,  // Evaporative fraction lost in spilling lake
    STALL = 4        // Numerical stall diagnostic (target ~0)
};

enum class BasinActiveMode : uint8_t {
    DRY = 0,
    EQ_LAKE = 1,
    SPILLING = 2,
    MERGED_SPILLING = 3,
    MERGED_CLOSED = 4,
    MERGED_UNDER_PARENT = 5,
    SADDLE_BORDERLINE = 6,
    SADDLE_SPILL = 7,
    SEPARATE = 8
};

struct BasinEquilibriumState {
    int32_t node_id = -1;
    int32_t merged_parent = -1;
    int64_t h_eq = 0;         // 16.16 fixed-point meters
    int64_t A_eq_fixed = 0;   // 16.16 fixed-point cell count
    int64_t Q_in = 0;         // 16.16 fixed-point [cell * rain]
    int64_t Q_evap = 0;       // 16.16 fixed-point [cell * rain]
    int64_t Q_out = 0;        // 16.16 fixed-point [cell * rain]
    bool overtop = false;
    BasinActiveMode status = BasinActiveMode::DRY;
    BasinActiveMode active_mode = BasinActiveMode::DRY;
};

struct HillslopeRouting {
    std::vector<int64_t> A_local;         // Local hillslope inflow per leaf node (16.16 cell*rain)
    int64_t hillslope_outlet = 0;         // Uncaptured hillslope runoff directly exiting border/ocean
    int32_t hillslope_stalls = 0;
    std::vector<int32_t> downstream_leaf; // Exterior spill target leaf ID for each node (-1 -> edge/ocean)
    std::vector<int32_t> vx;              // Raw MFD p=2 unit vector X (16.16)
    std::vector<int32_t> vy;              // Raw MFD p=2 unit vector Y (16.16)
    std::vector<int32_t> d8x;             // D8 steepest descent fallback X (16.16)
    std::vector<int32_t> d8y;             // D8 steepest descent fallback Y (16.16)
    std::vector<int32_t> droplet_leaf;    // Captured leaf basin per cell (-1 if exterior/ocean)
    std::vector<uint8_t> droplet_fate;    // 1=exit, 2=leaf, 3=stall
};

struct AridityEquilibriumResult {
    int64_t aridity_k = ONE;
    int64_t rain = ONE;
    std::vector<BasinEquilibriumState> node_state;
    std::vector<uint8_t> has_node_state;
    std::vector<int64_t> leaf_q_total;
    int64_t total_evap = 0;
    int64_t outlet_from_spills = 0;
    int64_t outlet_total = 0;
};

struct DeathInformedSurface {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<int64_t> z_micro;          // ((int64_t)elev << 16) + micro-eps ramps
    std::vector<int32_t> sink_basin;       // Terminal closed/dry lake basin ID >= 0, -1 elsewhere
    std::vector<int32_t> spill_mask_id;    // Spilling lake basin ID >= 0, -1 elsewhere
    std::vector<int64_t> spill_node_q_in;  // Exact Q_in per node
    std::vector<int64_t> spill_node_q_out; // Exact Q_out per node
};

struct DeathAttenuatedDag {
    int32_t width = 0;
    int32_t height = 0;
    int32_t subgrid_scale = 4;
    int32_t n_nodes = 0;
    int32_t n_cycles = 0;
    int32_t n_stalls = 0;

    std::vector<int64_t> node_x;      // Pixel coordinate in [0, W-1] (16.16)
    std::vector<int64_t> node_y;      // Pixel coordinate in [0, H-1] (16.16)
    std::vector<int32_t> node_hx;     // Unit vector X (16.16)
    std::vector<int32_t> node_hy;     // Unit vector Y (16.16)
    std::vector<int32_t> node_next;   // Downstream DAG edge (-1 if terminal)
    std::vector<int64_t> node_w;      // Local node source runoff weight (16.16)
    std::vector<int64_t> node_Q;      // Conserved attenuated topological discharge Q (16.16)
    std::vector<uint8_t> node_edge;   // 1 if terminal exits domain edge or ocean
    std::vector<int32_t> node_sink;   // Basin node ID >= 0 if terminal dies in equilibrium/dry lake
    std::vector<uint8_t> is_final_exit;
    std::vector<int32_t> topo_order;  // Upstream-to-downstream Kahn topological order of DAG nodes

    std::vector<int32_t> droplet_root;
    std::vector<DropletFate> droplet_fate;

    int64_t Q_outlet_dag = 0;
    int64_t Q_sink_dag = 0;
    int64_t Q_evap_spill_dag = 0;

    DeathInformedSurface surface;
};

namespace detail {

// Neighbor table in identical order to depression_tree::detail::kNB8_*
constexpr int64_t kNB8_DIST[8] = {92681, ONE, 92681, ONE, ONE, 92681, ONE, 92681};
constexpr int64_t kNB8_UX[8]   = {-46341, 0, 46341, -ONE, ONE, -46341, 0, 46341};
constexpr int64_t kNB8_UY[8]   = {-46341, -ONE, -46341, 0, 0, 46341, ONE, 46341};

// Computes downhill-only MFD (p=2) field and steepest-descent D8 fallback field on z_micro.
// Break open-terrace ties cleanly via open_terrace_dist (when provided).
inline void compute_mfd_and_d8_fields(
    const std::vector<int64_t>& z_micro,
    int32_t w, int32_t h,
    const std::vector<int32_t>* open_terrace_dist,
    std::vector<int32_t>& out_vx,
    std::vector<int32_t>& out_vy,
    std::vector<int32_t>& out_d8x,
    std::vector<int32_t>& out_d8y
) {
    const size_t total = static_cast<size_t>(w) * h;
    out_vx.assign(total, 0);
    out_vy.assign(total, 0);
    out_d8x.assign(total, 0);
    out_d8y.assign(total, 0);
    if (w <= 0 || h <= 0 || z_micro.size() < total) return;

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            const int64_t zc = z_micro[idx];

            int64_t drops[8] = {0};
            int64_t max_drop = 0;
            for (int k = 0; k < 8; ++k) {
                const int32_t rr = r + Hydrology::detail::kNB8_R[k];
                const int32_t cc = c + Hydrology::detail::kNB8_C[k];
                if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                    const int64_t dr = zc - z_micro[static_cast<size_t>(rr) * w + cc];
                    if (dr > 0) {
                        drops[k] = dr;
                        if (dr > max_drop) max_drop = dr;
                    }
                }
            }

            if (max_drop > 0) {
                // Uniformly normalize shift across all 8 neighbors to keep exact slope ratios
                int32_t right_shift = 0;
                int64_t probe = max_drop;
                while (probe > (1LL << 38)) {
                    probe >>= 1;
                    ++right_shift;
                }

                int64_t slopes[8] = {0};
                int64_t best_slope = 0;
                int32_t best_k = -1;
                for (int k = 0; k < 8; ++k) {
                    if (drops[k] > 0) {
                        const int64_t d_scaled = (right_shift > 0) ? (drops[k] >> right_shift) : drops[k];
                        const int64_t s = ((d_scaled << 16) / kNB8_DIST[k]);
                        const int64_t eff_s = (s > 0) ? s : 1;
                        slopes[k] = eff_s;
                        if (eff_s > best_slope) {
                            best_slope = eff_s;
                            best_k = k;
                        }
                    }
                }

                if (best_k >= 0) {
                    out_d8x[idx] = static_cast<int32_t>(kNB8_UX[best_k]);
                    out_d8y[idx] = static_cast<int32_t>(kNB8_UY[best_k]);

                    int64_t sum_vx = 0;
                    int64_t sum_vy = 0;
                    int64_t w_sum = 0;
                    for (int k = 0; k < 8; ++k) {
                        if (slopes[k] > 0) {
                            const int64_t rel = div_fixed(slopes[k], best_slope);
                            const int64_t w2 = mul_fixed(rel, rel); // MFD p = 2
                            sum_vx += mul_fixed(w2, kNB8_UX[k]);
                            sum_vy += mul_fixed(w2, kNB8_UY[k]);
                            w_sum += w2;
                        }
                    }
                    if (w_sum > 0) {
                        Vec2Fixed vn = Vec2Fixed(div_fixed(sum_vx, w_sum), div_fixed(sum_vy, w_sum)).normalized();
                        out_vx[idx] = static_cast<int32_t>(vn.x);
                        out_vy[idx] = static_cast<int32_t>(vn.y);
                    }
                }
            } else if (open_terrace_dist && (*open_terrace_dist)[idx] > 0) {
                const int32_t tc = (*open_terrace_dist)[idx];
                int64_t best_ts = 0;
                int32_t best_tk = -1;
                int64_t t_sum_x = 0;
                int64_t t_sum_y = 0;
                int64_t t_w_sum = 0;
                for (int k = 0; k < 8; ++k) {
                    const int32_t rr = r + Hydrology::detail::kNB8_R[k];
                    const int32_t cc = c + Hydrology::detail::kNB8_C[k];
                    if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                        const size_t n_idx = static_cast<size_t>(rr) * w + cc;
                        if (z_micro[n_idx] <= zc && tc > (*open_terrace_dist)[n_idx]) {
                            const int64_t td = static_cast<int64_t>(tc - (*open_terrace_dist)[n_idx]);
                            const int64_t ts = div_fixed(td * ONE, kNB8_DIST[k]);
                            if (ts > 0) {
                                t_sum_x += mul_fixed(ts, kNB8_UX[k]);
                                t_sum_y += mul_fixed(ts, kNB8_UY[k]);
                                t_w_sum += ts;
                                if (ts > best_ts) {
                                    best_ts = ts;
                                    best_tk = k;
                                }
                            }
                        }
                    }
                }
                if (best_tk >= 0) {
                    out_d8x[idx] = static_cast<int32_t>(kNB8_UX[best_tk]);
                    out_d8y[idx] = static_cast<int32_t>(kNB8_UY[best_tk]);
                }
                if (t_w_sum > 0) {
                    Vec2Fixed vn = Vec2Fixed(div_fixed(t_sum_x, t_w_sum), div_fixed(t_sum_y, t_w_sum)).normalized();
                    out_vx[idx] = static_cast<int32_t>(vn.x);
                    out_vy[idx] = static_cast<int32_t>(vn.y);
                }
            }
        }
    }
}

inline Vec2Fixed sample_bilinear_vec(
    const std::vector<int32_t>& vx,
    const std::vector<int32_t>& vy,
    int32_t w, int32_t h,
    int64_t px, int64_t py
) {
    if (w < 2 || h < 2) return Vec2Fixed(0, 0);
    const int32_t gx = std::clamp(static_cast<int32_t>(px >> 16), 0, w - 2);
    const int32_t gy = std::clamp(static_cast<int32_t>(py >> 16), 0, h - 2);
    const int64_t fx = std::clamp(px - static_cast<int64_t>(gx) * ONE, 0LL, ONE);
    const int64_t fy = std::clamp(py - static_cast<int64_t>(gy) * ONE, 0LL, ONE);

    const int64_t w00 = mul_fixed(ONE - fx, ONE - fy);
    const int64_t w10 = mul_fixed(fx, ONE - fy);
    const int64_t w01 = mul_fixed(ONE - fx, fy);
    const int64_t w11 = ONE - w00 - w10 - w01;

    const size_t i00 = static_cast<size_t>(gy) * w + gx;
    const int64_t bx = mul_fixed(vx[i00], w00) + mul_fixed(vx[i00 + 1], w10) +
                       mul_fixed(vx[i00 + w], w01) + mul_fixed(vx[i00 + w + 1], w11);
    const int64_t by = mul_fixed(vy[i00], w00) + mul_fixed(vy[i00 + 1], w10) +
                       mul_fixed(vy[i00 + w], w01) + mul_fixed(vy[i00 + w + 1], w11);
    return Vec2Fixed(bx, by);
}

inline int64_t pt_seg_dist_sq_fixed(
    int64_t px, int64_t py,
    int64_t ax, int64_t ay,
    int64_t bx, int64_t by
) {
    const int64_t abx = bx - ax;
    const int64_t aby = by - ay;
    const int64_t apx = px - ax;
    const int64_t apy = py - ay;
    const int64_t ab2 = mul_fixed(abx, abx) + mul_fixed(aby, aby);
    if (ab2 <= 0) {
        return mul_fixed(apx, apx) + mul_fixed(apy, apy);
    }
    const int64_t dot = mul_fixed(apx, abx) + mul_fixed(apy, aby);
    int64_t t = 0;
    if (dot > 0) {
        t = (dot >= ab2) ? ONE : div_fixed(dot, ab2);
    }
    const int64_t qx = ax + mul_fixed(t, abx) - px;
    const int64_t qy = ay + mul_fixed(t, aby) - py;
    return mul_fixed(qx, qx) + mul_fixed(qy, qy);
}

inline int64_t seg_seg_dist_sq_fixed(
    int64_t ax, int64_t ay, int64_t bx, int64_t by,
    int64_t cx, int64_t cy, int64_t dx, int64_t dy
) {
    // Bounding-box early out check not needed since callers are in 3x3 subcells (< 2 cells apart),
    // so coordinate differences fit safely in int64_t without overflow.
    auto orient = [](int64_t px, int64_t py, int64_t qx, int64_t qy, int64_t rx, int64_t ry) -> int64_t {
        return mul_fixed(qx - px, ry - py) - mul_fixed(qy - py, rx - px);
    };
    const int64_t o1 = orient(ax, ay, bx, by, cx, cy);
    const int64_t o2 = orient(ax, ay, bx, by, dx, dy);
    const int64_t o3 = orient(cx, cy, dx, dy, ax, ay);
    const int64_t o4 = orient(cx, cy, dx, dy, bx, by);
    if (((o1 > 0 && o2 < 0) || (o1 < 0 && o2 > 0)) &&
        ((o3 > 0 && o4 < 0) || (o3 < 0 && o4 > 0))) {
        return 0;
    }
    int64_t best = pt_seg_dist_sq_fixed(ax, ay, cx, cy, dx, dy);
    best = std::min(best, pt_seg_dist_sq_fixed(bx, by, cx, cy, dx, dy));
    best = std::min(best, pt_seg_dist_sq_fixed(cx, cy, ax, ay, bx, by));
    best = std::min(best, pt_seg_dist_sq_fixed(dx, dy, ax, ay, bx, by));
    return best;
}

inline void to_subgrid_rc(int64_t px, int64_t py, int32_t sw, int32_t sh, int32_t S, int32_t& out_sr, int32_t& out_sc) {
    out_sc = std::clamp(static_cast<int32_t>(((px + ONE / 2) * S) >> 16), 0, sw - 1);
    out_sr = std::clamp(static_cast<int32_t>(((py + ONE / 2) * S) >> 16), 0, sh - 1);
}

inline int32_t to_subgrid_cell(int64_t px, int64_t py, int32_t sw, int32_t sh, int32_t S) {
    int32_t sr = 0, sc = 0;
    to_subgrid_rc(px, py, sw, sh, S, sr, sc);
    return sr * sw + sc;
}

inline void to_nearest_grid_rc(int64_t px, int64_t py, int32_t w, int32_t h, int32_t& out_r, int32_t& out_c) {
    out_c = std::clamp(static_cast<int32_t>((px + ONE / 2) >> 16), 0, w - 1);
    out_r = std::clamp(static_cast<int32_t>((py + ONE / 2) >> 16), 0, h - 1);
}

// Unified S=4 MFD step with 8-subcell repeat history D8 fallback (`sec4_repeat`).
inline bool step_mfd_sec4_repeat(
    const std::vector<int32_t>& vx,
    const std::vector<int32_t>& vy,
    const std::vector<int32_t>& d8x,
    const std::vector<int32_t>& d8y,
    int32_t w, int32_t h,
    int32_t S,
    int64_t step_size,
    const int32_t hist[8],
    int64_t px, int64_t py,
    Vec2Fixed& out_dir
) {
    const int32_t sw = w * S;
    const int32_t sh = h * S;
    Vec2Fixed b = sample_bilinear_vec(vx, vy, w, h, px, py);
    Vec2Fixed h_try = b.normalized();
    bool need_fb = (h_try.x == 0 && h_try.y == 0);

    if (!need_fb) {
        const int32_t alast = to_subgrid_cell(px, py, sw, sh, S);
        const int64_t try_x = std::clamp(px + mul_fixed(step_size, h_try.x), 0LL, static_cast<int64_t>(w - 1) * ONE);
        const int64_t try_y = std::clamp(py + mul_fixed(step_size, h_try.y), 0LL, static_cast<int64_t>(h - 1) * ONE);
        const int32_t c_try = to_subgrid_cell(try_x, try_y, sw, sh, S);
        if (c_try != alast) {
            for (int i = 0; i < 8; ++i) {
                if (hist[i] == c_try) {
                    need_fb = true;
                    break;
                }
            }
        }
    }

    if (need_fb) {
        int32_t r = 0, c = 0;
        to_nearest_grid_rc(px, py, w, h, r, c);
        const size_t idx = static_cast<size_t>(r) * w + c;
        h_try = Vec2Fixed(d8x[idx], d8y[idx]).normalized();
    }

    if (h_try.x == 0 && h_try.y == 0) {
        out_dir = Vec2Fixed(0, 0);
        return false;
    }
    out_dir = h_try;
    return true;
}

inline BasinEquilibriumState eval_single_basin_eq(const DepressionNode& node, int64_t q_in, int64_t k) {
    BasinEquilibriumState st;
    st.node_id = node.id;
    const int64_t h_fl = node.h_floor;
    const int64_t h_sp = node.h_spill;
    const int64_t a_fl = node.A_floor;
    const int64_t a_sp = node.A_spill;

    if (q_in <= 0) {
        st.h_eq = h_fl;
        st.A_eq_fixed = a_fl * ONE;
        st.Q_in = 0;
        st.Q_evap = 0;
        st.Q_out = 0;
        st.overtop = false;
        st.status = BasinActiveMode::DRY;
        st.active_mode = BasinActiveMode::DRY;
        return st;
    }

    const int64_t q_ev_fl = k * a_fl;
    if (q_in <= q_ev_fl) {
        st.h_eq = h_fl;
        st.A_eq_fixed = a_fl * ONE;
        st.Q_in = q_in;
        st.Q_evap = q_in;
        st.Q_out = 0;
        st.overtop = false;
        st.status = BasinActiveMode::DRY;
        st.active_mode = BasinActiveMode::DRY;
        return st;
    }

    const int64_t q_ev_sp = k * a_sp;
    if (q_in <= q_ev_sp) {
        int64_t h_eq = h_sp;
        if (!node.hs.empty() && h_sp > h_fl && k > 0) {
            // Exact step-function root inf{h : k * A_step(h) >= q_in}
            for (size_t j = 0; j < node.hs.size(); ++j) {
                if (k * node.A[j] >= q_in) {
                    h_eq = node.hs[j];
                    break;
                }
            }
        }
        st.h_eq = h_eq;
        st.A_eq_fixed = (k > 0) ? div_fixed(q_in, k) : (a_sp * ONE);
        st.Q_in = q_in;
        st.Q_evap = q_in;
        st.Q_out = 0;
        st.overtop = false;
        st.status = BasinActiveMode::EQ_LAKE;
        st.active_mode = BasinActiveMode::EQ_LAKE;
        return st;
    }

    st.h_eq = h_sp;
    st.A_eq_fixed = a_sp * ONE;
    st.Q_in = q_in;
    st.Q_evap = q_ev_sp;
    st.Q_out = std::max<int64_t>(0, q_in - q_ev_sp);
    st.overtop = true;
    st.status = BasinActiveMode::SPILLING;
    st.active_mode = BasinActiveMode::SPILLING;
    return st;
}

inline void collect_subtree_pixels(
    const DepressionTree& tree,
    int32_t nid,
    std::vector<int32_t>& out_pxs
) {
    out_pxs.clear();
    std::vector<int32_t> st;
    st.push_back(nid);
    while (!st.empty()) {
        const int32_t cur = st.back();
        st.pop_back();
        const auto& node = tree.nodes[cur];
        out_pxs.insert(out_pxs.end(), node.own_pixels.begin(), node.own_pixels.end());
        for (int32_t cid : node.children) {
            st.push_back(cid);
        }
    }
}

} // namespace detail

// Traces stratified hillslope droplets + spillway cascade links on raw unfilled terrain
// (mfd_field p=2 + sec4_repeat D8 fallback) to measure local leaf catchments and spill targets.
inline HillslopeRouting compute_hillslope_and_spill_links(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    const DepressionTree& tree,
    uint64_t seed = 0,
    const std::vector<int32_t>* cell_rain_fixed = nullptr,
    int32_t rain_default_fixed = ONE,
    int32_t S = 4
) {
    HillslopeRouting routing;
    const size_t n_cells = static_cast<size_t>(w) * h;
    const size_t n_nodes = tree.nodes.size();
    routing.A_local.assign(n_nodes, 0);
    routing.downstream_leaf.assign(n_nodes, -1);
    routing.droplet_leaf.assign(n_cells, -1);
    routing.droplet_fate.assign(n_cells, 0);
    if (w < 2 || h < 2 || elevation.size() < n_cells) return routing;

    std::vector<int64_t> z_micro(n_cells);
    for (size_t i = 0; i < n_cells; ++i) {
        z_micro[i] = static_cast<int64_t>(elevation[i]) << 16;
    }
    detail::compute_mfd_and_d8_fields(
        z_micro, w, h, &tree.open_terrace_dist,
        routing.vx, routing.vy, routing.d8x, routing.d8y
    );

    const int32_t sw = w * S;
    const int32_t sh = h * S;
    const int64_t step_size = ONE / S;
    const int32_t max_steps = std::max(2048, (w + h) * 16);
    const int64_t max_px = static_cast<int64_t>(w - 1) * ONE;
    const int64_t max_py = static_cast<int64_t>(h - 1) * ONE;

    // Precompute each leaf's root spill elevation for spillway cascade exclusion
    std::vector<int64_t> leaf_root_h(n_nodes, 0);
    for (const auto& n : tree.nodes) {
        if (n.is_leaf) {
            int32_t cur = n.id;
            while (tree.nodes[cur].parent >= 0) {
                cur = tree.nodes[cur].parent;
            }
            leaf_root_h[n.id] = tree.nodes[cur].h_spill;
        }
    }

    SplitMix64 rng(seed ^ 0x9E3779B97F4A7C15ULL);

    auto trace_single = [&](int64_t px, int64_t py, int64_t forbid_min_h, bool use_forbid, int32_t& out_leaf) -> uint8_t {
        out_leaf = -1;
        int32_t hist[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        int32_t hist_ptr = 1;
        hist[0] = detail::to_subgrid_cell(px, py, sw, sh, S);

        for (int32_t step = 0; step < max_steps; ++step) {
            int32_t r = 0, c = 0;
            detail::to_nearest_grid_rc(px, py, w, h, r, c);
            const size_t rc_idx = static_cast<size_t>(r) * w + c;
            int32_t lf = tree.pixel_leaf[rc_idx];
            if (use_forbid && lf >= 0 && leaf_root_h[lf] >= forbid_min_h) {
                lf = -1;
            }
            if (lf >= 0) {
                out_leaf = lf;
                return 2;
            }
            if (r <= 0 || r >= h - 1 || c <= 0 || c >= w - 1 ||
                (tree.use_ocean_level && elevation[rc_idx] <= tree.ocean_level)) {
                return 1;
            }

            Vec2Fixed dir;
            if (!detail::step_mfd_sec4_repeat(
                    routing.vx, routing.vy, routing.d8x, routing.d8y,
                    w, h, S, step_size, hist, px, py, dir)) {
                return 3;
            }
            px = std::clamp(px + mul_fixed(step_size, dir.x), 0LL, max_px);
            py = std::clamp(py + mul_fixed(step_size, dir.y), 0LL, max_py);

            const int32_t c_new = detail::to_subgrid_cell(px, py, sw, sh, S);
            if (c_new != hist[(hist_ptr - 1) & 7]) {
                hist[hist_ptr & 7] = c_new;
                ++hist_ptr;
            }
        }
        return 3;
    };

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            const int64_t jx = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
            const int64_t jy = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
            if (tree.use_ocean_level && elevation[idx] <= tree.ocean_level) {
                routing.droplet_fate[idx] = 1;
                continue;
            }

            const int64_t px = std::clamp(static_cast<int64_t>(c) * ONE + jx, 0LL, max_px);
            const int64_t py = std::clamp(static_cast<int64_t>(r) * ONE + jy, 0LL, max_py);
            int32_t hit_leaf = -1;
            const uint8_t fate = trace_single(px, py, 0, false, hit_leaf);
            routing.droplet_fate[idx] = fate;
            routing.droplet_leaf[idx] = hit_leaf;

            const int64_t w_cell = (cell_rain_fixed && cell_rain_fixed->size() == n_cells)
                                       ? std::max<int64_t>(0, (*cell_rain_fixed)[idx])
                                       : static_cast<int64_t>(rain_default_fixed);
            if (fate == 2 && hit_leaf >= 0) {
                routing.A_local[hit_leaf] += w_cell;
            } else if (fate == 1) {
                routing.hillslope_outlet += w_cell;
            } else if (fate == 3) {
                routing.hillslope_stalls++;
            }
        }
    }

    for (const auto& node : tree.nodes) {
        if (node.spill_type == DepressionSpillType::OPEN && node.spill_out_r >= 0 && node.spill_out_c >= 0) {
            const int64_t sx = static_cast<int64_t>(node.spill_out_c) * ONE;
            const int64_t sy = static_cast<int64_t>(node.spill_out_r) * ONE;
            int32_t hit_leaf = -1;
            const uint8_t sfate = trace_single(sx, sy, node.h_spill, true, hit_leaf);
            if (sfate == 2 && hit_leaf >= 0) {
                routing.downstream_leaf[node.id] = hit_leaf;
            }
        }
    }

    return routing;
}

// Solves exact steady-state aridity equilibrium (k = E / P in 16.16 fixed-point)
// across all nested depression basins, merges, one-way saddle spills, and cascades.
inline AridityEquilibriumResult solve_aridity_equilibrium(
    const DepressionTree& tree,
    const HillslopeRouting& routing,
    int64_t k_fixed,
    int64_t rain_fixed = ONE
) {
    AridityEquilibriumResult eq;
    eq.aridity_k = std::max<int64_t>(0, k_fixed);
    eq.rain = rain_fixed;
    const size_t n_nodes = tree.nodes.size();
    eq.node_state.resize(n_nodes);
    eq.has_node_state.assign(n_nodes, 0);
    eq.leaf_q_total.assign(n_nodes, 0);

    for (size_t i = 0; i < n_nodes; ++i) {
        if (tree.nodes[i].is_leaf) {
            eq.leaf_q_total[i] = mul_fixed(rain_fixed, routing.A_local[i]);
        }
    }

    // Roots sorted strictly descending by h_spill (guarantees acyclic top-down cascade evaluation)
    std::vector<int32_t> roots_desc = tree.root_basins;
    std::sort(roots_desc.begin(), roots_desc.end(), [&](int32_t a, int32_t b) {
        if (tree.nodes[a].h_spill != tree.nodes[b].h_spill) {
            return tree.nodes[a].h_spill > tree.nodes[b].h_spill;
        }
        return a < b;
    });

    auto solve_subtree = [&](auto& self, int32_t nid, int64_t extra_q, std::vector<int32_t>& out_leaves) -> BasinEquilibriumState {
        const auto& node = tree.nodes[nid];
        if (node.is_leaf) {
            const int64_t q_in = eq.leaf_q_total[nid] + extra_q;
            BasinEquilibriumState st = detail::eval_single_basin_eq(node, q_in, eq.aridity_k);
            eq.node_state[nid] = st;
            eq.has_node_state[nid] = 1;
            out_leaves.push_back(nid);
            return st;
        }

        const auto& children = node.children;
        std::vector<int64_t> child_extra(children.size(), 0);
        if (extra_q > 0 && !children.empty()) {
            size_t best_c = 0;
            int64_t best_floor = tree.nodes[children[0]].h_floor;
            for (size_t i = 1; i < children.size(); ++i) {
                if (tree.nodes[children[i]].h_floor < best_floor) {
                    best_floor = tree.nodes[children[i]].h_floor;
                    best_c = i;
                }
            }
            child_extra[best_c] = extra_q;
        }

        std::vector<BasinEquilibriumState> c_res(children.size());
        std::vector<std::vector<int32_t>> c_leaves(children.size());
        int64_t q_tot = 0;
        for (size_t i = 0; i < children.size(); ++i) {
            c_res[i] = self(self, children[i], child_extra[i], c_leaves[i]);
            q_tot += c_res[i].Q_in;
        }

        auto mark_children_merged = [&](int64_t merged_h_eq) {
            for (size_t i = 0; i < children.size(); ++i) {
                for (int32_t lid : c_leaves[i]) {
                    eq.node_state[lid].active_mode = BasinActiveMode::MERGED_UNDER_PARENT;
                    eq.node_state[lid].merged_parent = nid;
                    eq.node_state[lid].h_eq = merged_h_eq;
                    out_leaves.push_back(lid);
                }
            }

            std::vector<int32_t> stack = children;
            while (!stack.empty()) {
                const int32_t sub = stack.back();
                stack.pop_back();
                if (!tree.nodes[sub].is_leaf) {
                    if (eq.has_node_state[sub]) {
                        eq.node_state[sub].active_mode = BasinActiveMode::MERGED_UNDER_PARENT;
                        eq.node_state[sub].merged_parent = nid;
                        eq.node_state[sub].h_eq = merged_h_eq;
                    }
                    for (int32_t scid : tree.nodes[sub].children) {
                        stack.push_back(scid);
                    }
                }
            }
        };

        if (q_tot >= eq.aridity_k * node.A_floor) {
            BasinEquilibriumState st_m = detail::eval_single_basin_eq(node, q_tot, eq.aridity_k);
            st_m.active_mode = st_m.overtop ? BasinActiveMode::MERGED_SPILLING : BasinActiveMode::MERGED_CLOSED;
            eq.node_state[nid] = st_m;
            eq.has_node_state[nid] = 1;
            mark_children_merged(st_m.h_eq);
            return st_m;
        }

        int64_t sum_k_asp = 0;
        for (int32_t cid : children) {
            sum_k_asp += eq.aridity_k * tree.nodes[cid].A_spill;
        }
        if (q_tot >= sum_k_asp) {
            BasinEquilibriumState st_m;
            st_m.node_id = nid;
            st_m.h_eq = node.h_floor;
            st_m.A_eq_fixed = (eq.aridity_k > 0) ? div_fixed(q_tot, eq.aridity_k) : (node.A_spill * ONE);
            st_m.Q_in = q_tot;
            st_m.Q_evap = q_tot;
            st_m.Q_out = 0;
            st_m.overtop = false;
            st_m.status = BasinActiveMode::SADDLE_BORDERLINE;
            st_m.active_mode = BasinActiveMode::SADDLE_BORDERLINE;
            eq.node_state[nid] = st_m;
            eq.has_node_state[nid] = 1;
            mark_children_merged(st_m.h_eq);
            return st_m;
        }

        std::vector<size_t> over_idx;
        std::vector<size_t> under_idx;
        for (size_t i = 0; i < children.size(); ++i) {
            if (c_res[i].overtop) over_idx.push_back(i);
            else under_idx.push_back(i);
        }

        if (!over_idx.empty() && !under_idx.empty()) {
            int64_t e_tot = 0;
            for (size_t oi : over_idx) e_tot += c_res[oi].Q_out;

            std::vector<int64_t> deficits(under_idx.size(), 0);
            int64_t d_sum = 0;
            for (size_t p = 0; p < under_idx.size(); ++p) {
                const size_t ui = under_idx[p];
                const int64_t cap_u = eq.aridity_k * tree.nodes[children[ui]].A_spill;
                deficits[p] = std::max<int64_t>(0, cap_u - c_res[ui].Q_in);
                d_sum += deficits[p];
            }
            if (d_sum > 0 && e_tot > 0) {
                for (size_t p = 0; p < under_idx.size(); ++p) {
                    const size_t ui = under_idx[p];
                    const int64_t add_q = mul_div_i64(e_tot, deficits[p], d_sum);
                    c_leaves[ui].clear();
                    c_res[ui] = self(self, children[ui], child_extra[ui] + add_q, c_leaves[ui]);
                }
            }
            for (size_t oi : over_idx) {
                c_res[oi].active_mode = BasinActiveMode::SADDLE_SPILL;
                eq.node_state[children[oi]].active_mode = BasinActiveMode::SADDLE_SPILL;
            }
        }

        BasinEquilibriumState st_m;
        st_m.node_id = nid;
        st_m.h_eq = c_res.empty() ? node.h_floor : c_res[0].h_eq;
        int64_t a_sum = 0;
        int64_t q_ev_sum = 0;
        for (const auto& cr : c_res) {
            if (cr.h_eq > st_m.h_eq) st_m.h_eq = cr.h_eq;
            a_sum += cr.A_eq_fixed;
            q_ev_sum += cr.Q_evap;
        }
        st_m.A_eq_fixed = a_sum;
        st_m.Q_in = q_tot;
        st_m.Q_evap = q_ev_sum;
        st_m.Q_out = 0;
        st_m.overtop = false;
        st_m.status = BasinActiveMode::SEPARATE;
        st_m.active_mode = BasinActiveMode::SEPARATE;
        eq.node_state[nid] = st_m;
        eq.has_node_state[nid] = 1;
        for (const auto& lm : c_leaves) {
            out_leaves.insert(out_leaves.end(), lm.begin(), lm.end());
        }
        return st_m;
    };

    for (int32_t rid : roots_desc) {
        std::vector<int32_t> leaves;
        BasinEquilibriumState st_r = solve_subtree(solve_subtree, rid, 0, leaves);
        eq.total_evap += st_r.Q_evap;
        if (st_r.Q_out > 0) {
            const int32_t dl = routing.downstream_leaf[rid];
            if (dl >= 0) {
                eq.leaf_q_total[dl] += st_r.Q_out;
            } else {
                eq.outlet_from_spills += st_r.Q_out;
            }
        }
    }

    eq.outlet_total = mul_fixed(rain_fixed, routing.hillslope_outlet) + eq.outlet_from_spills;
    return eq;
}

// Builds the death-informed hydrologic surface z_micro (`(int64_t)elev << 16`, eps = 1)
// where closed/dry lakes stay frozen at h_eq as terminal sink_basins (no fake rim spill)
// and spilling lakes route cleanly toward their spill_rc.
inline DeathInformedSurface build_death_informed_surface(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    const DepressionTree& tree,
    const AridityEquilibriumResult& eq
) {
    DeathInformedSurface surf;
    surf.width = w;
    surf.height = h;
    const size_t n_cells = static_cast<size_t>(w) * h;
    const size_t n_nodes = tree.nodes.size();
    surf.z_micro.resize(n_cells);
    for (size_t i = 0; i < n_cells; ++i) {
        surf.z_micro[i] = static_cast<int64_t>(elevation[i]) << 16;
    }
    surf.sink_basin.assign(n_cells, -1);
    surf.spill_mask_id.assign(n_cells, -1);
    surf.spill_node_q_in.assign(n_nodes, ONE);
    surf.spill_node_q_out.assign(n_nodes, ONE);

    std::vector<int32_t> spilling_nodes;
    std::vector<int32_t> sub_px;

    auto mark_active = [&](auto& self, int32_t nid) -> void {
        if (!eq.has_node_state[nid]) return;
        const auto& st = eq.node_state[nid];
        const auto mode = st.active_mode;
        if (mode == BasinActiveMode::DRY || mode == BasinActiveMode::EQ_LAKE || mode == BasinActiveMode::MERGED_CLOSED || mode == BasinActiveMode::SADDLE_BORDERLINE) {
            const int64_t h_eq = st.h_eq;
            const int64_t h_eq_micro = h_eq << 16;
            const int64_t h_fl = tree.nodes[nid].h_floor;
            detail::collect_subtree_pixels(tree, nid, sub_px);
            for (int32_t px : sub_px) {
                const int64_t z_px = static_cast<int64_t>(elevation[px]);
                const bool wet = (z_px <= h_eq) || (mode == BasinActiveMode::DRY && z_px <= h_fl);
                if (wet) {
                    surf.sink_basin[px] = nid;
                    if (surf.z_micro[px] < h_eq_micro) {
                        surf.z_micro[px] = h_eq_micro;
                    }
                }
            }
        } else if (mode == BasinActiveMode::SPILLING || mode == BasinActiveMode::MERGED_SPILLING || mode == BasinActiveMode::SADDLE_SPILL) {
            surf.spill_node_q_in[nid] = std::max<int64_t>(1, st.Q_in);
            surf.spill_node_q_out[nid] = std::clamp(st.Q_out, 0LL, std::max<int64_t>(1, st.Q_in));
            detail::collect_subtree_pixels(tree, nid, sub_px);
            for (int32_t px : sub_px) {
                surf.spill_mask_id[px] = nid;
            }
            spilling_nodes.push_back(nid);
        } else if (mode == BasinActiveMode::SEPARATE) {
            for (int32_t cid : tree.nodes[nid].children) {
                self(self, cid);
            }
        }
    };

    for (int32_t rid : tree.root_basins) {
        mark_active(mark_active, rid);
    }

    // O(N) multi-source BFS across all spilling lakes simultaneously from each lake's spill_rc
    if (!spilling_nodes.empty()) {
        std::vector<int32_t> dist(n_cells, -1);
        struct BFSItem {
            int32_t r;
            int32_t c;
            int32_t nid;
        };
        std::deque<BFSItem> q;

        for (int32_t nid : spilling_nodes) {
            const int32_t sr = tree.nodes[nid].spill_r;
            const int32_t sc = tree.nodes[nid].spill_c;
            if (sr < 0 || sr >= h || sc < 0 || sc >= w) continue;
            const size_t sp_idx = static_cast<size_t>(sr) * w + sc;
            if (surf.spill_mask_id[sp_idx] == nid) {
                dist[sp_idx] = 0;
                q.push_back({sr, sc, nid});
            } else {
                for (int k = 0; k < 8; ++k) {
                    const int32_t rr = sr + Hydrology::detail::kNB8_R[k];
                    const int32_t cc = sc + Hydrology::detail::kNB8_C[k];
                    if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                        const size_t n_idx = static_cast<size_t>(rr) * w + cc;
                        if (surf.spill_mask_id[n_idx] == nid && dist[n_idx] < 0) {
                            dist[n_idx] = 1;
                            q.push_back({rr, cc, nid});
                        }
                    }
                }
            }
        }

        while (!q.empty()) {
            const auto cur = q.front();
            q.pop_front();
            const int32_t dnext = dist[static_cast<size_t>(cur.r) * w + cur.c] + 1;
            for (int k = 0; k < 8; ++k) {
                const int32_t rr = cur.r + Hydrology::detail::kNB8_R[k];
                const int32_t cc = cur.c + Hydrology::detail::kNB8_C[k];
                if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                    const size_t n_idx = static_cast<size_t>(rr) * w + cc;
                    if (surf.spill_mask_id[n_idx] == cur.nid && dist[n_idx] < 0) {
                        dist[n_idx] = dnext;
                        q.push_back({rr, cc, cur.nid});
                    }
                }
            }
        }

        std::vector<int32_t> max_d_per_node(n_nodes, 1);
        for (size_t idx = 0; idx < n_cells; ++idx) {
            const int32_t nid = surf.spill_mask_id[idx];
            if (nid >= 0 && dist[idx] > max_d_per_node[nid]) {
                max_d_per_node[nid] = dist[idx];
            }
        }
        for (size_t idx = 0; idx < n_cells; ++idx) {
            const int32_t nid = surf.spill_mask_id[idx];
            if (nid >= 0) {
                const int64_t h_sp_micro = tree.nodes[nid].h_spill << 16;
                const int64_t d_val = (dist[idx] >= 0) ? dist[idx] : (max_d_per_node[nid] + 1);
                const int64_t target = h_sp_micro + d_val;
                if (surf.z_micro[idx] < target) {
                    surf.z_micro[idx] = target;
                }
            }
        }
    }

    // Sink-seeded priority-flood with eps = 1 in 16.32 space (~1.5e-5 * 16.16 LSB):
    // terminal sink_basin pixels, borders, and ocean cells are seeded as frozen outlets.
    struct FloodCell {
        int64_t z;
        int32_t idx;
        bool operator>(const FloodCell& o) const {
            if (z != o.z) return z > o.z;
            return idx > o.idx;
        }
    };
    std::priority_queue<FloodCell, std::vector<FloodCell>, std::greater<FloodCell>> pq;
    std::vector<uint8_t> closed(n_cells, 0);

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * w + c;
            const bool is_seed =
                (surf.sink_basin[idx] >= 0) ||
                (r == 0 || r == h - 1 || c == 0 || c == w - 1) ||
                (tree.use_ocean_level && elevation[idx] <= tree.ocean_level);
            if (is_seed) {
                closed[idx] = 1;
                pq.push({surf.z_micro[idx], static_cast<int32_t>(idx)});
            }
        }
    }

    while (!pq.empty()) {
        const FloodCell cur = pq.top();
        pq.pop();
        const int32_t r = cur.idx / w;
        const int32_t c = cur.idx % w;
        for (int k = 0; k < 8; ++k) {
            const int32_t rr = r + Hydrology::detail::kNB8_R[k];
            const int32_t cc = c + Hydrology::detail::kNB8_C[k];
            if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                const size_t n_idx = static_cast<size_t>(rr) * w + cc;
                if (!closed[n_idx]) {
                    closed[n_idx] = 1;
                    if (surf.z_micro[n_idx] <= cur.z) {
                        surf.z_micro[n_idx] = cur.z + 1LL;
                    }
                    pq.push({surf.z_micro[n_idx], static_cast<int32_t>(n_idx)});
                }
            }
        }
    }

    return surf;
}

// Extracts the direct S=4 vector DAG on the death-informed surface with:
// - mfd_field(p=2) + sec4_repeat D8 fallback
// - directional dot-product streamline merging (dot_thresh = 0.7)
// - single-exit DFS attenuation alpha = Q_out / Q_in on spilling lake exits
// - topological Kahn discharge accumulation Q
inline DeathAttenuatedDag build_death_attenuated_dag(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    const DepressionTree& tree,
    const AridityEquilibriumResult& eq,
    int32_t S = 4,
    int64_t dot_thresh_fixed = 45875, // 0.7 * ONE
    int32_t max_steps = 20000,
    uint64_t seed = 0,
    const std::vector<int32_t>* cell_rain_fixed = nullptr
) {
    DeathAttenuatedDag dag;
    dag.width = w;
    dag.height = h;
    dag.subgrid_scale = S;
    if (w < 2 || h < 2) return dag;

    const size_t n_cells = static_cast<size_t>(w) * h;
    if (elevation.size() < n_cells) return dag;

    dag.surface = build_death_informed_surface(elevation, w, h, tree, eq);
    const auto& sink_basin = dag.surface.sink_basin;

    std::vector<int32_t> vx, vy, d8x, d8y;
    detail::compute_mfd_and_d8_fields(dag.surface.z_micro, w, h, nullptr, vx, vy, d8x, d8y);

    const int32_t eff_S = std::max(1, S);
    const int32_t sw = w * eff_S;
    const int32_t sh = h * eff_S;
    const size_t sub_total = static_cast<size_t>(sw) * sh;
    const int64_t step_size = 9830LL; // 0.15 * ONE
    const int64_t r_merge = (14418LL * 4) / eff_S; // 0.22 * (4 / S)
    const int64_t r_merge_sq = mul_fixed(r_merge, r_merge);
    const int32_t max_stay = std::max(4, static_cast<int32_t>((2 * ONE) / std::max<int64_t>(1, eff_S * step_size)) + 2);
    const int64_t max_px = static_cast<int64_t>(w - 1) * ONE;
    const int64_t max_py = static_cast<int64_t>(h - 1) * ONE;

    auto at_edge_or_ocean = [&](int64_t px, int64_t py) -> bool {
        int32_t r = 0, c = 0;
        detail::to_nearest_grid_rc(px, py, w, h, r, c);
        if (r <= 0 || r >= h - 1 || c <= 0 || c >= w - 1) return true;
        if (tree.use_ocean_level && elevation[static_cast<size_t>(r) * w + c] <= tree.ocean_level) return true;
        return false;
    };

    auto at_sink = [&](int64_t px, int64_t py) -> int32_t {
        int32_t r = 0, c = 0;
        detail::to_nearest_grid_rc(px, py, w, h, r, c);
        return sink_basin[static_cast<size_t>(r) * w + c];
    };

    const size_t est_nodes = n_cells * 6 + 1024;
    dag.node_x.reserve(est_nodes);
    dag.node_y.reserve(est_nodes);
    dag.node_hx.reserve(est_nodes);
    dag.node_hy.reserve(est_nodes);
    dag.node_next.reserve(est_nodes);
    dag.node_w.reserve(est_nodes);
    dag.node_edge.reserve(est_nodes);
    dag.node_sink.reserve(est_nodes);

    std::vector<int64_t> node_px;
    std::vector<int64_t> node_py;
    std::vector<int32_t> node_stream;
    node_px.reserve(est_nodes);
    node_py.reserve(est_nodes);
    node_stream.reserve(est_nodes);

    auto alloc_node = [&](int64_t x, int64_t y, int64_t prev_x, int64_t prev_y,
                          int32_t hx, int32_t hy, bool is_edge, int32_t sink_id, int32_t stream_id) -> int32_t {
        const int32_t id = dag.n_nodes++;
        dag.node_x.push_back(x);
        dag.node_y.push_back(y);
        node_px.push_back(prev_x);
        node_py.push_back(prev_y);
        dag.node_hx.push_back(hx);
        dag.node_hy.push_back(hy);
        dag.node_next.push_back(-1);
        dag.node_w.push_back(0);
        dag.node_edge.push_back(is_edge ? 1 : 0);
        dag.node_sink.push_back(sink_id);
        node_stream.push_back(stream_id);
        return id;
    };

    // 2 slots per sub-cell bucket for 3x3 isotropic segment-to-segment lookup
    std::vector<int32_t> subgrid_slots(sub_total * 2, -1);
    dag.droplet_root.assign(n_cells, -1);

    struct ActiveWalker {
        int32_t cur_node = -1;
        int32_t stream_id = -1;
        int64_t px = 0;
        int64_t py = 0;
        int32_t last_sub = -1;
        int32_t stay_count = 0;
        int32_t hist[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        int32_t hist_ptr = 1;
    };
    std::vector<ActiveWalker> active;
    active.reserve(n_cells);

    SplitMix64 rng(seed ^ 0x9E3779B97F4A7C15ULL);

    // Shuffle cell spawn order so scanline order never biases simultaneous tie-breaking
    std::vector<int32_t> spawn_order(n_cells);
    std::iota(spawn_order.begin(), spawn_order.end(), 0);
    for (size_t i = n_cells - 1; i > 0; --i) {
        const size_t j = static_cast<size_t>(rng.next() % (i + 1));
        std::swap(spawn_order[i], spawn_order[j]);
    }

    std::vector<int32_t> uf_parent;
    uf_parent.reserve(n_cells);
    auto uf_find = [&](int32_t x) -> int32_t {
        while (uf_parent[x] != x) {
            uf_parent[x] = uf_parent[uf_parent[x]];
            x = uf_parent[x];
        }
        return x;
    };

    for (int32_t idx : spawn_order) {
        const int32_t r = idx / w;
        const int32_t c = idx % w;
        const int64_t jx = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
        const int64_t jy = static_cast<int64_t>(rng.next() & 0xFFFF) - (ONE / 2);
        const int64_t px = std::clamp(static_cast<int64_t>(c) * ONE + jx, 0LL, max_px);
        const int64_t py = std::clamp(static_cast<int64_t>(r) * ONE + jy, 0LL, max_py);

        const int32_t c0 = detail::to_subgrid_cell(px, py, sw, sh, eff_S);
        const int64_t w_cell = (cell_rain_fixed && cell_rain_fixed->size() == n_cells)
                                   ? std::max<int64_t>(0, (*cell_rain_fixed)[idx])
                                   : eq.rain;
        const bool is_ocean_spawn = (tree.use_ocean_level && elevation[idx] <= tree.ocean_level);

        const int32_t slot0 = subgrid_slots[static_cast<size_t>(c0) * 2];
        if (slot0 >= 0) {
            dag.droplet_root[idx] = slot0;
            if (!is_ocean_spawn) {
                dag.node_w[slot0] += w_cell;
            }
            continue;
        }

        Vec2Fixed h0 = detail::sample_bilinear_vec(vx, vy, w, h, px, py).normalized();
        const int32_t s0 = at_sink(px, py);
        const bool e0 = at_edge_or_ocean(px, py);
        const bool term0 = e0 || (s0 >= 0);

        const int32_t st_id = static_cast<int32_t>(uf_parent.size());
        uf_parent.push_back(st_id);
        const int32_t rid = alloc_node(
            px, py, px, py,
            static_cast<int32_t>(h0.x), static_cast<int32_t>(h0.y),
            e0 && (s0 < 0), s0, st_id
        );
        subgrid_slots[static_cast<size_t>(c0) * 2] = rid;
        dag.droplet_root[idx] = rid;
        if (!is_ocean_spawn) {
            dag.node_w[rid] += w_cell;
        }

        if (!term0) {
            ActiveWalker wlk;
            wlk.cur_node = rid;
            wlk.stream_id = st_id;
            wlk.px = px;
            wlk.py = py;
            wlk.last_sub = c0;
            wlk.stay_count = 0;
            wlk.hist[0] = c0;
            wlk.hist_ptr = 1;
            active.push_back(wlk);
        }
    }

    std::vector<ActiveWalker> next_active;
    next_active.reserve(active.size());
    const int32_t effective_max_steps = std::min(max_steps, std::max(2048, (w + h) * 16));

    for (int32_t step = 0; step < effective_max_steps && !active.empty(); ++step) {
        next_active.clear();
        for (auto& wlk : active) {
            const int64_t old_x = wlk.px;
            const int64_t old_y = wlk.py;

            Vec2Fixed dir;
            bool ok = false;
            if (wlk.stay_count >= max_stay) {
                int32_t r = 0, c_rc = 0;
                detail::to_nearest_grid_rc(wlk.px, wlk.py, w, h, r, c_rc);
                const size_t rc_idx = static_cast<size_t>(r) * w + c_rc;
                dir = Vec2Fixed(d8x[rc_idx], d8y[rc_idx]).normalized();
                ok = (dir.x != 0 || dir.y != 0);
            } else {
                ok = detail::step_mfd_sec4_repeat(
                    vx, vy, d8x, d8y, w, h, eff_S, step_size, wlk.hist, wlk.px, wlk.py, dir
                );
            }
            if (!ok) {
                dag.n_stalls++;
                continue;
            }

            wlk.px = std::clamp(wlk.px + mul_fixed(step_size, dir.x), 0LL, max_px);
            wlk.py = std::clamp(wlk.py + mul_fixed(step_size, dir.y), 0LL, max_py);

            const int32_t snk = at_sink(wlk.px, wlk.py);
            const bool out = at_edge_or_ocean(wlk.px, wlk.py) && (snk < 0);
            const bool term_hit = out || (snk >= 0);
            int32_t sr_m = 0, sc_m = 0;
            detail::to_subgrid_rc(wlk.px, wlk.py, sw, sh, eff_S, sr_m, sc_m);
            const int32_t c = sr_m * sw + sc_m;
            const bool moved = (c != wlk.last_sub);

            if (moved) {
                // Isotropic 3x3-bucketed segment-to-segment merging with Union-Find cycle prevention
                int32_t best_tgt = -1;
                int64_t best_d2 = r_merge_sq + 1;
                const int32_t s_cur = uf_find(wlk.stream_id);

                for (int32_t dr = -1; dr <= 1; ++dr) {
                    const int32_t rr = sr_m + dr;
                    if (rr < 0 || rr >= sh) continue;
                    for (int32_t dc = -1; dc <= 1; ++dc) {
                        const int32_t cc = sc_m + dc;
                        if (cc < 0 || cc >= sw) continue;
                        const size_t bucket = (static_cast<size_t>(rr) * sw + cc) * 2;
                        for (int slot = 0; slot < 2; ++slot) {
                            const int32_t tgt = subgrid_slots[bucket + slot];
                            if (tgt < 0 || tgt == wlk.cur_node) continue;
                            if (node_stream[tgt] == wlk.stream_id) continue;
                            const int64_t dot = mul_fixed(dir.x, dag.node_hx[tgt]) + mul_fixed(dir.y, dag.node_hy[tgt]);
                            if (dot <= dot_thresh_fixed) continue;
                            const int64_t d2 = detail::seg_seg_dist_sq_fixed(
                                old_x, old_y, wlk.px, wlk.py,
                                node_px[tgt], node_py[tgt], dag.node_x[tgt], dag.node_y[tgt]
                            );
                            if (d2 <= r_merge_sq && d2 < best_d2) {
                                if (uf_find(node_stream[tgt]) != s_cur) {
                                    best_d2 = d2;
                                    best_tgt = tgt;
                                }
                            }
                        }
                    }
                }

                if (best_tgt >= 0) {
                    uf_parent[s_cur] = uf_find(node_stream[best_tgt]);
                    dag.node_next[wlk.cur_node] = best_tgt;
                    continue; // Merged cleanly into existing vector streamline
                }

                const int32_t new_id = alloc_node(
                    wlk.px, wlk.py, old_x, old_y,
                    static_cast<int32_t>(dir.x), static_cast<int32_t>(dir.y),
                    out, snk, wlk.stream_id
                );
                const size_t bucket_c = static_cast<size_t>(c) * 2;
                if (subgrid_slots[bucket_c] < 0) {
                    subgrid_slots[bucket_c] = new_id;
                } else if (subgrid_slots[bucket_c + 1] < 0) {
                    subgrid_slots[bucket_c + 1] = new_id;
                }
                dag.node_next[wlk.cur_node] = new_id;

                if (!term_hit) {
                    wlk.cur_node = new_id;
                    wlk.last_sub = c;
                    wlk.stay_count = 0;
                    wlk.hist[wlk.hist_ptr & 7] = c;
                    wlk.hist_ptr++;
                    next_active.push_back(wlk);
                }
            } else {
                if (term_hit) {
                    dag.node_edge[wlk.cur_node] = out ? 1 : 0;
                    dag.node_sink[wlk.cur_node] = snk;
                } else {
                    wlk.stay_count++;
                    next_active.push_back(wlk);
                }
            }
        }
        active.swap(next_active);
    }

    const int32_t N_dag = dag.n_nodes;
    if (N_dag == 0) return dag;

    // Guarantee strictly cycle-free functional graph prior to DFS & Kahn propagation:
    // Any remaining cross-branch merge cycle is rerouted downhill along D8 to an existing DAG outlet or sink.
    {
        std::vector<uint8_t> color(static_cast<size_t>(N_dag), 0); // 0=unvisited, 1=visiting, 2=done
        std::vector<int32_t> path;
        path.reserve(256);
        for (int32_t start = 0; start < N_dag; ++start) {
            if (color[start] != 0) continue;
            path.clear();
            int32_t cur = start;
            while (cur >= 0 && color[cur] == 0) {
                color[cur] = 1;
                path.push_back(cur);
                cur = dag.node_next[cur];
            }
            if (cur >= 0 && color[cur] == 1 && !path.empty()) {
                int32_t u = path.back();
                dag.node_next[u] = -1;
                // Reroute u cleanly via steepest D8 descent until hitting an already-done (color==2) node, ocean/edge, or sink
                int64_t px = dag.node_x[u];
                int64_t py = dag.node_y[u];
                int32_t cur_u = u;
                for (int32_t step = 0; step < effective_max_steps; ++step) {
                    const int32_t snk = at_sink(px, py);
                    const bool out = at_edge_or_ocean(px, py) && (snk < 0);
                    if (out || snk >= 0) {
                        dag.node_edge[cur_u] = out ? 1 : 0;
                        dag.node_sink[cur_u] = snk;
                        break;
                    }
                    int32_t r = 0, c_rc = 0;
                    detail::to_nearest_grid_rc(px, py, w, h, r, c_rc);
                    const size_t rc_idx = static_cast<size_t>(r) * w + c_rc;
                    Vec2Fixed dir = Vec2Fixed(d8x[rc_idx], d8y[rc_idx]).normalized();
                    if (dir.x == 0 && dir.y == 0) break;
                    px = std::clamp(px + mul_fixed(step_size, dir.x), 0LL, max_px);
                    py = std::clamp(py + mul_fixed(step_size, dir.y), 0LL, max_py);
                    const int32_t sc = detail::to_subgrid_cell(px, py, sw, sh, eff_S);
                    const int32_t ex = subgrid_slots[static_cast<size_t>(sc) * 2];
                    if (ex >= 0 && color[ex] == 2) {
                        dag.node_next[cur_u] = ex;
                        break;
                    }
                }
            }
            for (int32_t p : path) color[p] = 2;
        }
    }

    // Identify single-exit spilling-lake nodes using O(N_dag) iterative post-order DFS
    std::vector<int32_t> node_sp_id(static_cast<size_t>(N_dag), -1);
    for (int32_t u = 0; u < N_dag; ++u) {
        int32_t r = 0, c = 0;
        detail::to_nearest_grid_rc(dag.node_x[u], dag.node_y[u], w, h, r, c);
        node_sp_id[u] = dag.surface.spill_mask_id[static_cast<size_t>(r) * w + c];
    }

    std::vector<int32_t> head(static_cast<size_t>(N_dag), -1);
    std::vector<int32_t> nxt_sib(static_cast<size_t>(N_dag), -1);
    std::vector<int32_t> term_nodes;
    for (int32_t u = 0; u < N_dag; ++u) {
        const int32_t v = dag.node_next[u];
        if (v >= 0) {
            nxt_sib[u] = head[v];
            head[v] = u;
        } else {
            term_nodes.push_back(u);
        }
    }

    dag.is_final_exit.assign(static_cast<size_t>(N_dag), 0);
    std::vector<int32_t> count_below(tree.nodes.size(), 0);
    struct DfsItem {
        int32_t u;
        uint8_t phase;
    };
    std::vector<DfsItem> dfs_stack;
    dfs_stack.reserve(N_dag * 2);
    for (int32_t tu : term_nodes) {
        dfs_stack.push_back({tu, 0});
    }
    while (!dfs_stack.empty()) {
        const DfsItem it = dfs_stack.back();
        dfs_stack.pop_back();
        const int32_t sp_u = node_sp_id[it.u];
        if (it.phase == 0) {
            if (sp_u >= 0) {
                if (count_below[sp_u] == 0) {
                    dag.is_final_exit[it.u] = 1;
                }
                count_below[sp_u]++;
            }
            dfs_stack.push_back({it.u, 1});
            for (int32_t ch = head[it.u]; ch >= 0; ch = nxt_sib[ch]) {
                dfs_stack.push_back({ch, 0});
            }
        } else {
            if (sp_u >= 0) {
                count_below[sp_u]--;
            }
        }
    }

    // Kahn topological Q propagation with exact single-exit evaporative attenuation alpha = Q_out / Q_in
    std::vector<int32_t> indeg(static_cast<size_t>(N_dag), 0);
    for (int32_t u = 0; u < N_dag; ++u) {
        const int32_t v = dag.node_next[u];
        if (v >= 0) indeg[v]++;
    }

    std::vector<int32_t> q;
    q.reserve(static_cast<size_t>(N_dag));
    for (int32_t u = 0; u < N_dag; ++u) {
        if (indeg[u] == 0) q.push_back(u);
    }

    dag.node_Q = dag.node_w;
    int32_t visited = 0;
    size_t q_head = 0;
    while (q_head < q.size()) {
        const int32_t u = q[q_head++];
        visited++;
        int64_t q_pass = dag.node_Q[u];
        if (dag.is_final_exit[u]) {
            const int32_t sp_u = node_sp_id[u];
            const int64_t q_in_sp = dag.surface.spill_node_q_in[sp_u];
            const int64_t q_out_sp = dag.surface.spill_node_q_out[sp_u];
            const int64_t q_next = mul_div_i64(q_pass, q_out_sp, std::max<int64_t>(1, q_in_sp));
            dag.Q_evap_spill_dag += (q_pass - q_next);
            q_pass = q_next;
        }
        const int32_t v = dag.node_next[u];
        if (v >= 0) {
            dag.node_Q[v] += q_pass;
            if (--indeg[v] == 0) {
                q.push_back(v);
            }
        }
    }
    dag.n_cycles = N_dag - visited;
    dag.topo_order = std::move(q);

    // Resolve terminal node for each DAG node in O(N_dag) over the reverse terminal forest
    std::vector<int32_t> term_end(static_cast<size_t>(N_dag), -1);
    std::vector<int32_t> rev_stk;
    rev_stk.reserve(static_cast<size_t>(N_dag) / 4 + 16);
    for (int32_t tu : term_nodes) {
        term_end[tu] = tu;
        rev_stk.push_back(tu);
        while (!rev_stk.empty()) {
            const int32_t cur = rev_stk.back();
            rev_stk.pop_back();
            for (int32_t ch = head[cur]; ch >= 0; ch = nxt_sib[ch]) {
                if (term_end[ch] < 0) {
                    term_end[ch] = tu;
                    rev_stk.push_back(ch);
                }
            }
        }
    }

    for (int32_t tu : term_nodes) {
        if (dag.node_edge[tu]) dag.Q_outlet_dag += dag.node_Q[tu];
        else if (dag.node_sink[tu] >= 0) dag.Q_sink_dag += dag.node_Q[tu];
    }

    dag.droplet_fate.assign(n_cells, DropletFate::STALL);
    for (size_t i = 0; i < n_cells; ++i) {
        const int32_t r_node = dag.droplet_root[i];
        if (r_node < 0) continue;
        const int32_t end_node = term_end[r_node];
        if (end_node < 0) continue;
        if (dag.node_edge[end_node]) {
            dag.droplet_fate[i] = DropletFate::OUTLET;
        } else if (dag.node_sink[end_node] >= 0) {
            const int32_t sid = dag.node_sink[end_node];
            const bool is_dry = eq.has_node_state[sid] && (eq.node_state[sid].active_mode == BasinActiveMode::DRY);
            dag.droplet_fate[i] = is_dry ? DropletFate::PLAYA_DRY : DropletFate::LAKE_EQ;
        }
    }

    return dag;
}

// Phase 4: Death-Informed Lacustrine Sediment Infill & Brune Hungry-Water Trapping (`sediment_infill.py`).
// Terminal/dry basins trap 100% of arriving sediment uniformly inside wetted z <= h_eq;
// spilling basins use Brune residence-time trap efficiency eta = 1 - 1 / (1 + c_brune * tau).
// All fixed-point volumes/rates are in [cell * 16.16 meters]. Returns total trapped sediment volume.
inline int64_t apply_death_informed_sediment_infill(
    std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    const DepressionTree& tree,
    const AridityEquilibriumResult& eq,
    const std::vector<int64_t>& node_sediment_load,
    int64_t c_brune_fixed = 3277, // 0.05 * ONE
    std::vector<int64_t>* out_bypass_sediment = nullptr
) {
    const size_t n_nodes = tree.nodes.size();
    if (out_bypass_sediment) out_bypass_sediment->assign(n_nodes, 0);
    if (elevation.size() < static_cast<size_t>(w) * h || node_sediment_load.size() < n_nodes) return 0;

    int64_t total_trapped = 0;
    std::vector<int32_t> pxs;
    std::vector<int32_t> fill_pxs;

    auto deposit_node = [&](auto& self, int32_t nid) -> void {
        if (!eq.has_node_state[nid]) return;
        const auto& node = tree.nodes[nid];
        const auto& st = eq.node_state[nid];
        const auto mode = st.active_mode;

        if (mode == BasinActiveMode::SEPARATE) {
            for (int32_t cid : node.children) self(self, cid);
            return;
        }
        if (mode == BasinActiveMode::MERGED_UNDER_PARENT) return;

        const int64_t s_in = node_sediment_load[nid];
        if (s_in <= 0) return;

        int64_t eta_fixed = ONE;
        if (mode == BasinActiveMode::SPILLING || mode == BasinActiveMode::MERGED_SPILLING || mode == BasinActiveMode::SADDLE_SPILL) {
            if (node.V_exact_spill <= 0 || st.Q_in <= 0) {
                eta_fixed = 0;
            } else {
                // tau = V_exact_spill / Q_in (scaled to 16.16)
                const int64_t tau_fixed = mul_div_i64(node.V_exact_spill, ONE, st.Q_in);
                const int64_t c_tau = mul_fixed(c_brune_fixed, tau_fixed);
                eta_fixed = div_fixed(c_tau, ONE + c_tau);
            }
        }

        const int64_t dV_want = mul_fixed(s_in, eta_fixed);
        if (dV_want <= 0) {
            if (out_bypass_sediment) (*out_bypass_sediment)[nid] = s_in;
            return;
        }

        detail::collect_subtree_pixels(tree, nid, pxs);
        if (pxs.empty()) {
            if (out_bypass_sediment) (*out_bypass_sediment)[nid] = s_in;
            return;
        }

        // Bottom-up horizontal bed infill capped at h_spill so dry playas, equilibrium lakes,
        // and spilling lakes aggrade smoothly from the floor upward without 3x3 inlet mounds.
        const int64_t h_cap = node.h_spill;
        fill_pxs.clear();
        int64_t max_cap = 0;
        for (int32_t px : pxs) {
            if (elevation[px] < h_cap) {
                fill_pxs.push_back(px);
                max_cap += (h_cap - elevation[px]);
            }
        }

        int64_t rem = std::min(dV_want, max_cap);
        if (out_bypass_sediment) {
            (*out_bypass_sediment)[nid] = std::max<int64_t>(0, s_in - rem);
        }
        if (rem <= 0 || fill_pxs.empty()) return;

        std::sort(fill_pxs.begin(), fill_pxs.end(), [&](int32_t a, int32_t b) {
            if (elevation[a] != elevation[b]) return elevation[a] < elevation[b];
            return a < b;
        });

        const size_t n_fill = fill_pxs.size();
        int64_t z_bed = elevation[fill_pxs[0]];
        int64_t rem_lsb = 0;
        size_t active_count = 0;
        size_t i = 0;
        while (i < n_fill && rem > 0) {
            const int64_t cur_z = elevation[fill_pxs[i]];
            while (i < n_fill && elevation[fill_pxs[i]] == cur_z) {
                ++i;
                ++active_count;
            }
            const int64_t next_z = (i < n_fill) ? static_cast<int64_t>(elevation[fill_pxs[i]]) : h_cap;
            const int64_t dz_step = next_z - cur_z;
            if (dz_step <= 0) continue;
            const int64_t slab_cap = static_cast<int64_t>(active_count) * dz_step;
            if (rem >= slab_cap) {
                rem -= slab_cap;
                z_bed = next_z;
            } else {
                const int64_t add_h = rem / static_cast<int64_t>(active_count);
                z_bed = cur_z + add_h;
                rem_lsb = rem % static_cast<int64_t>(active_count);
                rem = 0;
                break;
            }
        }

        int64_t applied = 0;
        for (size_t k = 0; k < active_count; ++k) {
            const int32_t px = fill_pxs[k];
            int64_t target = z_bed;
            if (rem_lsb > 0 && target < h_cap) {
                target += 1;
                --rem_lsb;
            }
            if (target > h_cap) target = h_cap;
            if (target > elevation[px]) {
                applied += (target - elevation[px]);
                elevation[px] = static_cast<int32_t>(target);
            }
        }
        total_trapped += applied;
    };

    for (int32_t rid : tree.root_basins) {
        deposit_node(deposit_node, rid);
    }
    return total_trapped;
}

} // namespace Hydrology
