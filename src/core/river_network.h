#pragma once

#include "../math/fixed.h"
#include "../math/fixed_3d.h"
#include "../math/bicubic.h"
#include "dem_erosion.h"
#include "death_infill_solver.h"
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace Hydrology {

// ===== Equilibrium Lake Basin Record =====
// Closed/terminal basin resolved by death-informed aridity equilibrium (k = E/P).
struct ParametricLakeBasin {
    uint32_t id = 0;
    int32_t  tree_node_id = -1;
    int64_t  water_level_fixed = 0;  // Equilibrium h_eq (16.16 meters)
    int64_t  max_capacity = 0;       // Spillway capacity [cell * 16.16 m]
    int64_t  current_volume = 0;     // Equilibrium volume [cell * 16.16 m]
    int64_t  inflow_q = 0;           // Steady Q_in (16.16)
    int64_t  evap_q = 0;             // Steady Q_evap (16.16)
    bool     is_dry = false;         // True if playa dried out (h_eq <= h_floor)
    std::vector<int32_t> tile_indices;
};

struct CrossSectionSample {
    int64_t thalweg_z = 0;
    int64_t bankfull_width = 0;
    int64_t bankfull_depth = 0;
};

// Samples terrain elevation perpendicular to the river centerline to measure local thalweg,
// bankfull width (left + right bank-break / stage intersection), and bankfull depth.
inline CrossSectionSample sample_terrain_cross_section(
    const Vec2Fixed& pos,
    const Vec2Fixed& tangent,
    int64_t q_local,
    int64_t bed_z,
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    int64_t cell_size_fixed
) {
    CrossSectionSample res;
    const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
    const int64_t w_hyd = ONE + mul_fixed(sqrt_fixed(std::max<int64_t>(0, q_local)), 13107LL);
    const int64_t d_ref = std::clamp(13107LL + mul_fixed(w_hyd, 3277LL), 13107LL, 2 * ONE);
    res.thalweg_z = bed_z;
    res.bankfull_width = w_hyd;
    res.bankfull_depth = d_ref;

    Vec2Fixed t = tangent.normalized();
    if (t.x == 0 && t.y == 0) t = {ONE, 0};
    const Vec2Fixed normal(-t.y, t.x);

    auto sample_z_world = [&](const Vec2Fixed& p) -> int64_t {
        const int64_t gx = std::clamp(div_fixed(p.x, cs), 0LL, static_cast<int64_t>(w - 1) * ONE);
        const int64_t gy = std::clamp(div_fixed(p.y, cs), 0LL, static_cast<int64_t>(h - 1) * ONE);
        const int32_t x0 = std::min(w - 2, static_cast<int32_t>(gx >> 16));
        const int32_t y0 = std::min(h - 2, static_cast<int32_t>(gy >> 16));
        const int64_t fx = gx - (static_cast<int64_t>(x0) << 16);
        const int64_t fy = gy - (static_cast<int64_t>(y0) << 16);
        const size_t idx = static_cast<size_t>(y0) * w + x0;
        const int64_t z00 = elevation[idx];
        const int64_t z10 = elevation[idx + 1];
        const int64_t z01 = elevation[idx + w];
        const int64_t z11 = elevation[idx + w + 1];
        const int64_t z0 = z00 + mul_fixed(z10 - z00, fx);
        const int64_t z1 = z01 + mul_fixed(z11 - z01, fx);
        return z0 + mul_fixed(z1 - z0, fy);
    };

    const int64_t step = std::max<int64_t>(ONE / 2, cs >> 1);
    const int64_t r_max = std::clamp(std::max(4 * cs, 2 * w_hyd), 4 * cs, 24 * cs);
    const int32_t n_steps = std::max(4, static_cast<int32_t>(div_fixed(r_max, step) >> 16));
    const int32_t thalweg_search = std::max(1, static_cast<int32_t>(div_fixed((cs * 3) / 2, step) >> 16));

    // Locate local thalweg within +/- 1.5 cells of centerline
    int64_t thalweg_z = sample_z_world(pos);
    int32_t thalweg_off = 0;
    for (int32_t s = -thalweg_search; s <= thalweg_search; ++s) {
        const int64_t dist = static_cast<int64_t>(s) * step;
        const Vec2Fixed p = {pos.x + mul_fixed(normal.x, dist), pos.y + mul_fixed(normal.y, dist)};
        const int64_t zs = sample_z_world(p);
        if (zs < thalweg_z) {
            thalweg_z = zs;
            thalweg_off = s;
        }
    }
    res.thalweg_z = thalweg_z;
    const int64_t stage_z = thalweg_z + d_ref;

    auto scan_side = [&](int32_t dir) -> int64_t {
        int64_t prev_z = thalweg_z;
        int64_t prev_d = 0;
        for (int32_t k = 1; k <= n_steps; ++k) {
            const int64_t dist_from_center = static_cast<int64_t>(thalweg_off + dir * k) * step;
            const int64_t d_side = static_cast<int64_t>(k) * step;
            const Vec2Fixed p = {
                pos.x + mul_fixed(normal.x, dist_from_center),
                pos.y + mul_fixed(normal.y, dist_from_center)
            };
            const int64_t cur_z = sample_z_world(p);
            if (cur_z >= stage_z) {
                const int64_t dz = cur_z - prev_z;
                if (dz > 0) {
                    const int64_t frac = std::clamp(div_fixed(stage_z - prev_z, dz), 0LL, ONE);
                    return prev_d + mul_fixed(step, frac);
                }
                return d_side;
            }
            // Also detect bank-break crest/floodplain terrace after rising >= 0.25 * d_ref
            if (k >= 2 && (prev_z - thalweg_z) >= (d_ref >> 2) && (cur_z - prev_z) <= mul_fixed(step, 1311LL)) {
                return prev_d;
            }
            prev_z = cur_z;
            prev_d = d_side;
        }
        return w_hyd >> 1;
    };

    const int64_t d_left = scan_side(-1);
    const int64_t d_right = scan_side(1);
    const int64_t w_xs = std::clamp(d_left + d_right, w_hyd >> 1, (w_hyd * 5) >> 1);
    res.bankfull_width = mul_fixed(w_xs, 39322LL) + mul_fixed(w_hyd, 26214LL); // 0.6 * w_xs + 0.4 * w_hyd
    res.bankfull_depth = d_ref;
    return res;
}

// ===== Continuous Parameterized River Reach =====
// 1D Parametric curve C(s) representing a non-chunked continuous river channel.
struct ParametricRiverReach {
    uint32_t id = 0;
    uint8_t  tier = 1;                    // 1 = Brook, 2 = River, 3 = Trunk River
    std::vector<Vec2Fixed> waypoints;     // Centerline coordinates (16.16 fixed-point)
    std::vector<int64_t>   arc_lengths;   // Cumulative length s along reach (16.16)
    std::vector<int64_t>   widths;        // Channel width W(s) along reach (16.16)
    std::vector<int64_t>   bed_elevations;// Centerline bed elevation Zb(s) (16.16)
    std::vector<int64_t>   water_elevations; // Monotonic downstream water surface elevation Zw(s) (16.16)
    
    int64_t  total_length = 0;            // Total reach length L (16.16)
    int64_t  base_width = 2 * ONE;        // Default width (16.16)
    int64_t  flow_rate = 0;               // Effective conserved DAG discharge Q (16.16)
    int64_t  max_capacity = 0;            // Flow capacity (16.16)
    int64_t  water_level = 100 * ONE;     // 100% full (16.16)
    int64_t  pump_rate = 0;               // Total active extractions (16.16)
    bool     is_dry = false;

    uint32_t upstream_reach_id = 0;
    uint32_t downstream_reach_id = 0;
    uint32_t downstream_lake_id = 0;      // 1-based terminal ParametricLakeBasin ID (0 if ocean/edge)
    std::vector<uint32_t> upstream_reach_ids;

    // Evaluates continuous Catmull-Rom point and tangent at normalized parameter t in [0, 1]
    void evaluate_at(int64_t t_fixed, Vec2Fixed& out_pos, Vec2Fixed& out_tangent, int64_t& out_width, int64_t& out_bed) const {
        if (waypoints.empty()) {
            out_pos = {0, 0};
            out_tangent = {ONE, 0};
            out_width = base_width;
            out_bed = 0;
            return;
        }
        if (waypoints.size() == 1) {
            out_pos = waypoints[0];
            out_tangent = {ONE, 0};
            out_width = widths.empty() ? base_width : widths[0];
            out_bed = bed_elevations.empty() ? 0 : bed_elevations[0];
            return;
        }

        int32_t n = static_cast<int32_t>(waypoints.size());
        int64_t clamped_t = std::clamp(t_fixed, 0LL, ONE);
        int64_t scaled = clamped_t * (n - 1);
        int32_t idx = static_cast<int32_t>(scaled >> 16);
        if (idx >= n - 1) idx = n - 2;
        int64_t frac = scaled & 0xFFFF;

        int32_t i0 = std::max(0, idx - 1);
        int32_t i1 = idx;
        int32_t i2 = std::min(n - 1, idx + 1);
        int32_t i3 = std::min(n - 1, idx + 2);

        out_pos.x = SimMath::cubic_catmull_rom(waypoints[i0].x, waypoints[i1].x, waypoints[i2].x, waypoints[i3].x, frac);
        out_pos.y = SimMath::cubic_catmull_rom(waypoints[i0].y, waypoints[i1].y, waypoints[i2].y, waypoints[i3].y, frac);

        int64_t dx = SimMath::cubic_derivative(waypoints[i0].x, waypoints[i1].x, waypoints[i2].x, waypoints[i3].x, frac);
        int64_t dy = SimMath::cubic_derivative(waypoints[i0].y, waypoints[i1].y, waypoints[i2].y, waypoints[i3].y, frac);
        out_tangent = Vec2Fixed(dx, dy).normalized();

        if (!widths.empty() && widths.size() >= waypoints.size()) {
            out_width = SimMath::cubic_catmull_rom(widths[i0], widths[i1], widths[i2], widths[i3], frac);
        } else if (!widths.empty()) {
            out_width = widths[std::min<size_t>(idx, widths.size() - 1)];
        } else {
            out_width = base_width;
        }

        if (!bed_elevations.empty() && bed_elevations.size() >= waypoints.size()) {
            out_bed = SimMath::cubic_catmull_rom(bed_elevations[i0], bed_elevations[i1], bed_elevations[i2], bed_elevations[i3], frac);
        } else if (!bed_elevations.empty()) {
            out_bed = bed_elevations[std::min<size_t>(idx, bed_elevations.size() - 1)];
        } else {
            out_bed = 0;
        }
    }

    // Evaluates continuous Catmull-Rom point, tangent, width, bed elevation, and water surface elevation
    void evaluate_at(int64_t t_fixed, Vec2Fixed& out_pos, Vec2Fixed& out_tangent, int64_t& out_width, int64_t& out_bed, int64_t& out_water) const {
        evaluate_at(t_fixed, out_pos, out_tangent, out_width, out_bed);
        if (water_elevations.empty()) {
            out_water = out_bed + 22938LL; // +0.35m nominal
            return;
        }
        int32_t n = static_cast<int32_t>(water_elevations.size());
        if (n == 1) {
            out_water = water_elevations[0];
            return;
        }
        int64_t clamped_t = std::clamp(t_fixed, 0LL, ONE);
        int64_t scaled = clamped_t * (n - 1);
        int32_t idx = static_cast<int32_t>(scaled >> 16);
        if (idx >= n - 1) idx = n - 2;
        int64_t frac = scaled & 0xFFFF;

        int32_t i0 = std::max(0, idx - 1);
        int32_t i1 = idx;
        int32_t i2 = std::min(n - 1, idx + 1);
        int32_t i3 = std::min(n - 1, idx + 2);

        out_water = SimMath::cubic_catmull_rom(water_elevations[i0], water_elevations[i1], water_elevations[i2], water_elevations[i3], frac);
    }
};

// ===== Estuary Mouth Terminal =====
// Geometric and hydrodynamic transition boundary where an inland river reach discharges into the ocean.
struct EstuaryMouth {
    uint32_t reach_id = 0;
    Vec2Fixed position;          // Coordinates of mouth (16.16)
    Vec2Fixed outflow_direction; // Tangent unit vector pointing into the sea (16.16)
    int64_t width = 4 * ONE;     // Channel width at mouth (16.16)
    int64_t discharge_velocity = 2 * ONE; // Outflow velocity in m/s (16.16)
};

// ===== Non-Chunked Continuous River Network =====
class ParameterizedRiverNetwork {
public:
    std::vector<ParametricRiverReach> reaches;
    std::vector<ParametricLakeBasin> lakes;
    AridityEquilibriumResult last_equilibrium;
    int64_t last_q_outlet_dag = 0;
    int64_t last_q_sink_dag = 0;
    int64_t last_q_evap_dag = 0;
    int32_t last_dag_cycles = 0;
    int32_t last_dag_stalls = 0;

    void clear() {
        reaches.clear();
        lakes.clear();
        last_equilibrium = AridityEquilibriumResult{};
        last_q_outlet_dag = 0;
        last_q_sink_dag = 0;
        last_q_evap_dag = 0;
        last_dag_cycles = 0;
        last_dag_stalls = 0;
    }

    void burn_lakes_to_grid(std::vector<uint8_t>& out_lakes, int32_t w, int32_t h) const {
        if (w <= 0 || h <= 0) return;
        out_lakes.assign(static_cast<size_t>(w) * h, 0);
        for (const auto& lake : lakes) {
            if (lake.is_dry) continue;
            for (int32_t tidx : lake.tile_indices) {
                if (tidx >= 0 && tidx < w * h) {
                    out_lakes[static_cast<size_t>(tidx)] = 1;
                }
            }
        }
    }

    void add_reach(const ParametricRiverReach& r) {
        reaches.push_back(r);
    }

    // Queries nearest river reach to point p.
    // Returns perpendicular distance d_perp, local channel width, flow vector, and bathymetric depth.
    bool sample_nearest_river(
        const Vec2Fixed& p,
        int64_t& out_dist_to_center,
        int64_t& out_width,
        Vec2Fixed& out_flow_vector,
        int64_t& out_depth,
        uint32_t& out_reach_id
    ) const {
        if (reaches.empty()) return false;

        int64_t min_dist_sq = 0x7FFFFFFFFFFFFFFF;
        bool found = false;

        for (const auto& r : reaches) {
            if (r.waypoints.size() < 2) continue;
            for (size_t i = 0; i + 1 < r.waypoints.size(); ++i) {
                Vec2Fixed a = r.waypoints[i];
                Vec2Fixed b = r.waypoints[i + 1];
                Vec2Fixed ab = b - a;
                int64_t ab_len_sq = ab.length_sq();
                if (ab_len_sq <= 16) continue;

                Vec2Fixed ap = p - a;
                int64_t proj = div_fixed(ap.dot(ab), ab_len_sq);
                int64_t t = std::clamp(proj, 0LL, ONE);

                Vec2Fixed closest = a + (ab * t);
                Vec2Fixed diff = p - closest;
                int64_t dist_sq = diff.length_sq();

                if (dist_sq < min_dist_sq) {
                    min_dist_sq = dist_sq;
                    found = true;
                    out_reach_id = r.id;
                    out_dist_to_center = sqrt_fixed(dist_sq);

                    int64_t w_a = i < r.widths.size() ? r.widths[i] : r.base_width;
                    int64_t w_b = (i + 1) < r.widths.size() ? r.widths[i + 1] : r.base_width;
                    out_width = w_a + mul_fixed(t, w_b - w_a);

                    Vec2Fixed tangent = ab.normalized();
                    int64_t speed = r.is_dry ? 0 : std::clamp(r.flow_rate / 20, ONE / 4, 3 * ONE);
                    out_flow_vector = tangent * speed;

                    // Parabolic depth: max ~1.5m to 3.5m depth at centerline
                    int64_t max_depth = 2 * ONE + mul_fixed(out_width, ONE / 8);
                    if (out_width > 0 && out_dist_to_center < out_width / 2) {
                        int64_t u = div_fixed(out_dist_to_center, out_width / 2);
                        int64_t u_sq = mul_fixed(u, u);
                        out_depth = mul_fixed(max_depth, ONE - u_sq);
                    } else {
                        out_depth = 0;
                    }
                }
            }
        }
        return found;
    }

    // Carves the continuous parabolic riverbed into the elevation field
    void carve_riverbeds(std::vector<int32_t>& elevation, int32_t w, int32_t h, int64_t cell_size_fixed, int64_t carve_depth_fixed = (9 * ONE) / 2) const {
        if (reaches.empty() || w <= 0 || h <= 0 || cell_size_fixed <= 0) return;
        size_t total = static_cast<size_t>(w) * h;
        if (elevation.size() < total) return;

        for (const auto& r : reaches) {
            if (r.waypoints.size() < 2) continue;
            for (size_t i = 0; i + 1 < r.waypoints.size(); ++i) {
                Vec2Fixed a = r.waypoints[i];
                Vec2Fixed b = r.waypoints[i + 1];
                int64_t w_a = i < r.widths.size() ? r.widths[i] : r.base_width;
                int64_t w_b = (i + 1) < r.widths.size() ? r.widths[i + 1] : r.base_width;
                int64_t bed_a = i < r.bed_elevations.size() ? r.bed_elevations[i] : 0;
                int64_t bed_b = (i + 1) < r.bed_elevations.size() ? r.bed_elevations[i + 1] : 0;

                int64_t max_w = std::max(w_a, w_b);
                int64_t aabb_min_x = (std::min(a.x, b.x) - max_w) / cell_size_fixed;
                int64_t aabb_max_x = (std::max(a.x, b.x) + max_w) / cell_size_fixed + 1;
                int64_t aabb_min_y = (std::min(a.y, b.y) - max_w) / cell_size_fixed;
                int64_t aabb_max_y = (std::max(a.y, b.y) + max_w) / cell_size_fixed + 1;

                int32_t x0 = std::clamp(static_cast<int32_t>(aabb_min_x), 0, w - 1);
                int32_t x1 = std::clamp(static_cast<int32_t>(aabb_max_x), 0, w - 1);
                int32_t y0 = std::clamp(static_cast<int32_t>(aabb_min_y), 0, h - 1);
                int32_t y1 = std::clamp(static_cast<int32_t>(aabb_max_y), 0, h - 1);

                Vec2Fixed ab = b - a;
                int64_t ab_len_sq = ab.length_sq();
                if (ab_len_sq <= 16) continue;

                for (int32_t gy = y0; gy <= y1; ++gy) {
                    int64_t py = static_cast<int64_t>(gy) * cell_size_fixed;
                    for (int32_t gx = x0; gx <= x1; ++gx) {
                        int64_t px = static_cast<int64_t>(gx) * cell_size_fixed;
                        Vec2Fixed p(px, py);

                        Vec2Fixed ap = p - a;
                        int64_t t = std::clamp(div_fixed(ap.dot(ab), ab_len_sq), 0LL, ONE);
                        Vec2Fixed closest = a + (ab * t);
                        int64_t dist = (p - closest).length();

                        int64_t local_w = w_a + mul_fixed(t, w_b - w_a);
                        int64_t radius = local_w / 2;
                        if (dist < radius && radius > 0) {
                            int64_t local_bed = bed_a + mul_fixed(t, bed_b - bed_a);

                            // Depth incision: smoothly taper headwater spring origin (i == 0) to avoid abrupt cuts
                            int64_t seg_max_depth = carve_depth_fixed;
                            if (i == 0) {
                                // Taper from 20% incision at t=0 to 100% incision at t=1
                                int64_t taper = 13107LL + mul_fixed(t, 52429LL); // 0.20 + t * 0.80
                                seg_max_depth = mul_fixed(carve_depth_fixed, taper);
                            }

                            int64_t u = div_fixed(dist, radius);
                            int64_t depth = mul_fixed(seg_max_depth, ONE - mul_fixed(u, u));
                            int64_t target_elev = local_bed - depth;

                            size_t idx = static_cast<size_t>(gy) * w + gx;
                            if (target_elev < elevation[idx]) {
                                elevation[idx] = static_cast<int32_t>(target_elev);
                            }
                        }
                    }
                }
            }
        }
    }

    // Burns river presence and flow directions into the 2D grid buffers across the widened channel
    void burn_to_grid(
        std::vector<uint8_t>& out_rivers,
        std::vector<int32_t>& out_flow_targets,
        int32_t w, int32_t h,
        int64_t cell_size_fixed
    ) const {
        if (w <= 0 || h <= 0 || cell_size_fixed <= 0) return;
        size_t total = static_cast<size_t>(w) * h;
        out_rivers.assign(total, 0);
        if (out_flow_targets.size() < total) {
            out_flow_targets.assign(total, -1);
        }
        if (reaches.empty()) return;

        for (const auto& r : reaches) {
            if (r.waypoints.empty()) continue;

            // Mark centerline waypoints first
            for (size_t i = 0; i < r.waypoints.size(); ++i) {
                int32_t gx = static_cast<int32_t>(r.waypoints[i].x / cell_size_fixed);
                int32_t gy = static_cast<int32_t>(r.waypoints[i].y / cell_size_fixed);
                if (gx >= 0 && gx < w && gy >= 0 && gy < h) {
                    size_t idx = static_cast<size_t>(gy) * w + gx;
                    if (idx < total) {
                        out_rivers[idx] = std::max(out_rivers[idx], r.tier);
                    }

                    if (i + 1 < r.waypoints.size()) {
                        int32_t nx = static_cast<int32_t>(r.waypoints[i + 1].x / cell_size_fixed);
                        int32_t ny = static_cast<int32_t>(r.waypoints[i + 1].y / cell_size_fixed);
                        if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                            size_t n_idx = static_cast<size_t>(ny) * w + nx;
                            if (idx < out_flow_targets.size() && n_idx < total) {
                                out_flow_targets[idx] = static_cast<int32_t>(n_idx);
                            }
                        }
                    }
                }
            }

            // Burn widened channel across reach segments
            for (size_t i = 0; i + 1 < r.waypoints.size(); ++i) {
                Vec2Fixed a = r.waypoints[i];
                Vec2Fixed b = r.waypoints[i + 1];
                int64_t w_a = i < r.widths.size() ? r.widths[i] : r.base_width;
                int64_t w_b = (i + 1) < r.widths.size() ? r.widths[i + 1] : r.base_width;
                int64_t max_w = std::max(w_a, w_b);

                int64_t min_x = (std::min(a.x, b.x) - max_w / 2) / cell_size_fixed;
                int64_t max_x = (std::max(a.x, b.x) + max_w / 2) / cell_size_fixed + 1;
                int64_t min_y = (std::min(a.y, b.y) - max_w / 2) / cell_size_fixed;
                int64_t max_y = (std::max(a.y, b.y) + max_w / 2) / cell_size_fixed + 1;

                int32_t x0 = std::clamp(static_cast<int32_t>(min_x), 0, w - 1);
                int32_t x1 = std::clamp(static_cast<int32_t>(max_x), 0, w - 1);
                int32_t y0 = std::clamp(static_cast<int32_t>(min_y), 0, h - 1);
                int32_t y1 = std::clamp(static_cast<int32_t>(max_y), 0, h - 1);

                Vec2Fixed ab = b - a;
                int64_t ab_len_sq = ab.length_sq();
                if (ab_len_sq <= 16) continue;

                int32_t tgt_gx = std::clamp(static_cast<int32_t>(b.x / cell_size_fixed), 0, w - 1);
                int32_t tgt_gy = std::clamp(static_cast<int32_t>(b.y / cell_size_fixed), 0, h - 1);
                int32_t seg_target = tgt_gy * w + tgt_gx;

                for (int32_t gy = y0; gy <= y1; ++gy) {
                    int64_t py = static_cast<int64_t>(gy) * cell_size_fixed;
                    for (int32_t gx = x0; gx <= x1; ++gx) {
                        int64_t px = static_cast<int64_t>(gx) * cell_size_fixed;
                        Vec2Fixed p(px, py);
                        Vec2Fixed ap = p - a;
                        int64_t t = std::clamp(div_fixed(ap.dot(ab), ab_len_sq), 0LL, ONE);
                        Vec2Fixed closest = a + (ab * t);
                        int64_t dist = (p - closest).length();

                        int64_t local_w = w_a + mul_fixed(t, w_b - w_a);
                        if (dist <= local_w / 2) {
                            size_t idx = static_cast<size_t>(gy) * w + gx;
                            out_rivers[idx] = std::max(out_rivers[idx], r.tier);
                            if (out_flow_targets[idx] == -1 && static_cast<int32_t>(idx) != seg_target) {
                                out_flow_targets[idx] = seg_target;
                            }
                        }
                    }
                }
            }
        }
    }

    // Extracts continuous sub-cell river centerlines & equilibrium lake basins directly using the
    // novel Death-Informed Infill Solver & S=4 Vector DAG Extractor:
    //   1. O(N log N) depression merge/spill tree (exact A(h), V(h), open-terrace classification)
    //   2. Hillslope & spillway routing (MFD p=2 + sec4_repeat D8 fallback)
    //   3. Exact aridity-coupled equilibrium (k = E/P) breaking infinite-water pit-fill assumption
    //   4. Death-informed partial infill surface (closed/dry sinks frozen at h_eq)
    //   5. S=4 direct vector DAG merging + single-exit DFS evaporative attenuation + Kahn Q
    void extract_from_subgrid_droplets(
        const std::vector<int32_t>& elevation,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        int32_t min_area = 100,
        int64_t width_multiplier = ONE,
        uint64_t seed = 1337,
        int64_t aridity_k_fixed = ONE / 2
    ) {
        clear();
        if (w <= 2 || h <= 2 || cell_size_fixed <= 0) return;
        const size_t total = static_cast<size_t>(w) * h;
        if (elevation.size() < total) return;

        // 1. Depression tree -> Hillslope & spill routing -> Aridity equilibrium -> S=4 Death-Attenuated Vector DAG
        DepressionTree tree = build_depression_tree(elevation, w, h, true, 0);
        HillslopeRouting routing = compute_hillslope_and_spill_links(elevation, w, h, tree, seed, nullptr, ONE, 4);
        last_equilibrium = solve_aridity_equilibrium(tree, routing, aridity_k_fixed, ONE);
        DeathAttenuatedDag dag = build_death_attenuated_dag(
            elevation, w, h, tree, last_equilibrium, 4, 45875, 20000, seed
        );

        last_q_outlet_dag = dag.Q_outlet_dag;
        last_q_sink_dag = dag.Q_sink_dag;
        last_q_evap_dag = dag.Q_evap_spill_dag;
        last_dag_cycles = dag.n_cycles;
        last_dag_stalls = dag.n_stalls;

        // 2. Register equilibrium, closed, AND spilling lake basins from sink_basin & spill_mask_id
        std::unordered_map<int32_t, uint32_t> tree_node_to_lake_id;
        {
            std::unordered_map<int32_t, std::vector<int32_t>> sink_tiles;
            std::vector<int32_t> sink_keys;
            for (size_t idx = 0; idx < total; ++idx) {
                int32_t sid = dag.surface.sink_basin[idx];
                if (sid < 0) sid = dag.surface.spill_mask_id[idx];
                if (sid >= 0) {
                    auto it = sink_tiles.find(sid);
                    if (it == sink_tiles.end()) sink_keys.push_back(sid);
                    sink_tiles[sid].push_back(static_cast<int32_t>(idx));
                }
            }
            std::sort(sink_keys.begin(), sink_keys.end());
            uint32_t next_lake_id = 1;
            for (int32_t sid : sink_keys) {
                const auto& st = last_equilibrium.node_state[sid];
                const auto& tnode = tree.nodes[sid];
                const bool is_dry_playa = (st.active_mode == BasinActiveMode::DRY) || (st.h_eq <= tnode.h_floor);
                std::vector<int32_t> wet_tiles;
                if (!is_dry_playa) {
                    for (int32_t tidx : sink_tiles[sid]) {
                        if (elevation[tidx] > 0 && elevation[tidx] < st.h_eq) {
                            wet_tiles.push_back(tidx);
                        }
                    }
                }
                if (wet_tiles.size() < 2) continue;

                ParametricLakeBasin lake;
                lake.id = next_lake_id++;
                lake.tree_node_id = sid;
                lake.water_level_fixed = st.h_eq;
                lake.max_capacity = std::max<int64_t>(tnode.V_exact_spill, 1000LL * ONE);
                int64_t eq_vol = 0;
                for (int32_t tidx : wet_tiles) {
                    eq_vol += (st.h_eq - static_cast<int64_t>(elevation[tidx]));
                }
                lake.current_volume = eq_vol;
                lake.inflow_q = st.Q_in;
                lake.evap_q = st.Q_evap;
                lake.is_dry = false;
                lake.tile_indices = std::move(wet_tiles);
                tree_node_to_lake_id[sid] = lake.id;
                lakes.push_back(std::move(lake));
            }
        }

        if (dag.n_nodes < 3) return;

        // 3. Filter active channel nodes (Q >= gated threshold) directly from conserved DAG discharge Q
        const int32_t eff_min = std::max(4, min_area);
        const int32_t domain_min = std::min(w, h);
        const int32_t gated_min = (domain_min >= 256)
            ? std::max(eff_min, (eff_min * domain_min) / 256)
            : eff_min;
        const int64_t q_thresh = std::max<int64_t>(4 * ONE, (static_cast<int64_t>(gated_min) * ONE * 3) / 4);

        std::vector<int32_t> remap(static_cast<size_t>(dag.n_nodes), -1);
        std::vector<int32_t> kept_orig;
        kept_orig.reserve(static_cast<size_t>(dag.n_nodes) / 4);
        for (int32_t u = 0; u < dag.n_nodes; ++u) {
            if (dag.node_Q[u] >= q_thresh) {
                remap[u] = static_cast<int32_t>(kept_orig.size());
                kept_orig.push_back(u);
            }
        }
        const int32_t n_kept = static_cast<int32_t>(kept_orig.size());
        if (n_kept < 3) return;

        auto dag_to_world = [&](int32_t orig_u) -> Vec2Fixed {
            int64_t gx_fp = std::clamp(dag.node_x[orig_u], 0LL, static_cast<int64_t>(w - 1) * ONE);
            int64_t gy_fp = std::clamp(dag.node_y[orig_u], 0LL, static_cast<int64_t>(h - 1) * ONE);
            return Vec2Fixed(mul_fixed(gx_fp, cell_size_fixed), mul_fixed(gy_fp, cell_size_fixed));
        };

        auto sample_bed_elev = [&](const Vec2Fixed& wp) -> int64_t {
            int64_t gx_fp = std::clamp(div_fixed(wp.x, cell_size_fixed), 0LL, static_cast<int64_t>(w - 1) * ONE);
            int64_t gy_fp = std::clamp(div_fixed(wp.y, cell_size_fixed), 0LL, static_cast<int64_t>(h - 1) * ONE);
            int32_t gx = std::min(w - 2, static_cast<int32_t>(gx_fp >> 16));
            int32_t gy = std::min(h - 2, static_cast<int32_t>(gy_fp >> 16));
            int64_t fx = gx_fp - static_cast<int64_t>(gx) * ONE;
            int64_t fy = gy_fp - static_cast<int64_t>(gy) * ONE;
            int64_t w00 = mul_fixed(ONE - fx, ONE - fy);
            int64_t w10 = mul_fixed(fx, ONE - fy);
            int64_t w01 = mul_fixed(ONE - fx, fy);
            int64_t w11 = ONE - w00 - w10 - w01;
            size_t b_idx = static_cast<size_t>(gy) * w + gx;
            return mul_fixed(elevation[b_idx], w00) + mul_fixed(elevation[b_idx + 1], w10) +
                   mul_fixed(elevation[b_idx + w], w01) + mul_fixed(elevation[b_idx + w + 1], w11);
        };

        std::vector<int32_t> dn(static_cast<size_t>(n_kept), -1);
        for (int32_t k = 0; k < n_kept; ++k) {
            const int32_t d = dag.node_next[kept_orig[k]];
            if (d >= 0) dn[k] = remap[d];
        }

        // Defensive 3-color acyclic safeguard (the Kahn-verified DAG already guarantees 0 cycles)
        std::vector<uint8_t> color(static_cast<size_t>(n_kept), 0);
        std::vector<int32_t> trace_stack;
        for (int32_t start = 0; start < n_kept; ++start) {
            if (color[start] != 0) continue;
            trace_stack.clear();
            int32_t cur = start;
            while (cur >= 0 && color[cur] == 0) {
                color[cur] = 1;
                trace_stack.push_back(cur);
                cur = dn[cur];
            }
            if (cur >= 0 && color[cur] == 1 && !trace_stack.empty()) {
                dn[trace_stack.back()] = -1;
            }
            for (int32_t node : trace_stack) color[node] = 2;
        }

        std::vector<int32_t> in_deg(static_cast<size_t>(n_kept), 0);
        for (int32_t k = 0; k < n_kept; ++k) {
            if (dn[k] >= 0) in_deg[dn[k]]++;
        }

        std::vector<int32_t> springs;
        for (int32_t k = 0; k < n_kept; ++k) {
            if (in_deg[k] == 0 && dn[k] >= 0) {
                springs.push_back(k);
            }
        }
        std::vector<int64_t> spring_z(static_cast<size_t>(n_kept), 0);
        for (int32_t s : springs) {
            const int32_t os = kept_orig[s];
            int32_t rs = 0, cs = 0;
            detail::to_nearest_grid_rc(dag.node_x[os], dag.node_y[os], w, h, rs, cs);
            spring_z[s] = dag.surface.z_micro[static_cast<size_t>(rs) * w + cs];
        }

        std::sort(springs.begin(), springs.end(), [&](int32_t a, int32_t b) {
            if (spring_z[a] != spring_z[b]) return spring_z[a] > spring_z[b];
            return a < b;
        });

        // 4. Trace continuous splines & extract conserved DAG Q and equilibrium lake links
        std::vector<uint32_t> node_to_reach(static_cast<size_t>(n_kept), 0);
        std::vector<int64_t> node_water_elev(static_cast<size_t>(n_kept), 0);
        uint32_t next_id = 1;

        for (int32_t spring_k : springs) {
            if (node_to_reach[spring_k] != 0) continue;

            std::vector<int32_t> raw_nodes;
            int32_t cur = spring_k;
            uint32_t down_reach = 0;
            int32_t conf_node = -1;

            while (cur >= 0) {
                raw_nodes.push_back(cur);
                int32_t nxt = dn[cur];
                if (nxt < 0) break;
                if (node_to_reach[nxt] != 0) {
                    down_reach = node_to_reach[nxt];
                    conf_node = nxt;
                    raw_nodes.push_back(nxt);
                    break;
                }
                cur = nxt;
            }
            const size_t min_raw_nodes = (domain_min >= 256) ? 14 : ((w >= 32 && h >= 32) ? 8 : 3);
            if (raw_nodes.size() < min_raw_nodes) continue;

            // Decimate dense S=4 nodes (~every 2 sub-steps = 0.5 cell) preserving unique endpoints
            std::vector<Vec2Fixed> pts;
            std::vector<int64_t> qs;
            std::vector<int32_t> kept_raw;
            for (size_t i = 0; i < raw_nodes.size(); ++i) {
                if (i == 0 || i + 1 == raw_nodes.size() || (i % 2 == 0)) {
                    int32_t orig = kept_orig[raw_nodes[i]];
                    Vec2Fixed wpt = dag_to_world(orig);
                    if (!pts.empty() && (wpt - pts.back()).length_sq() <= 16) {
                        if (i + 1 == raw_nodes.size() && pts.size() >= 2) {
                            pts.back() = wpt;
                            qs.back() = dag.node_Q[orig];
                            kept_raw.back() = raw_nodes[i];
                        }
                        continue;
                    }
                    pts.push_back(wpt);
                    qs.push_back(dag.node_Q[orig]);
                    kept_raw.push_back(raw_nodes[i]);
                }
            }

            // Detect terminal sink lake or continue terminal coastal reach down to ocean (elevation <= 0)
            uint32_t term_lake_id = 0;
            int64_t term_lake_water_z = 0;
            if (down_reach == 0 && !raw_nodes.empty()) {
                int32_t end_orig = kept_orig[raw_nodes.back()];
                int32_t sink_sid = dag.node_sink[end_orig];
                if (sink_sid < 0 && dag.node_next[end_orig] >= 0) {
                    sink_sid = dag.node_sink[dag.node_next[end_orig]];
                }
                if (sink_sid >= 0) {
                    auto it_l = tree_node_to_lake_id.find(sink_sid);
                    if (it_l != tree_node_to_lake_id.end()) {
                        term_lake_id = it_l->second;
                        term_lake_water_z = last_equilibrium.node_state[sink_sid].h_eq;
                    }
                }

                // Follow downstream DAG path past quantized shoreline (hg == 0) into deep ocean (el <= -1.5m)
                if (term_lake_id == 0 && !pts.empty() && sample_bed_elev(pts.back()) > -(ONE + ONE / 2)) {
                    std::vector<Vec2Fixed> tail_pts;
                    std::vector<int64_t> tail_qs;
                    std::vector<int32_t> tail_raw;
                    int32_t cur_orig = dag.node_next[end_orig];
                    bool hit_sea = false;
                    int32_t steps = 0;
                    const int64_t deep_sea_z = -(ONE + ONE / 2);
                    while (cur_orig >= 0 && steps < 64) {
                        steps++;
                        Vec2Fixed wpt = dag_to_world(cur_orig);
                        tail_pts.push_back(wpt);
                        tail_qs.push_back(std::max<int64_t>(qs.back(), dag.node_Q[cur_orig]));
                        tail_raw.push_back(-1);

                        int32_t gx = std::clamp(static_cast<int32_t>(div_fixed(wpt.x, cell_size_fixed) >> 16), 0, w - 1);
                        int32_t gy = std::clamp(static_cast<int32_t>(div_fixed(wpt.y, cell_size_fixed) >> 16), 0, h - 1);
                        if (elevation[static_cast<size_t>(gy) * w + gx] <= deep_sea_z || sample_bed_elev(wpt) <= deep_sea_z) {
                            hit_sea = true;
                            break;
                        }
                        if (elevation[static_cast<size_t>(gy) * w + gx] <= 0) {
                            hit_sea = true;
                        }
                        if (dag.node_sink[cur_orig] >= 0) {
                            auto it_l = tree_node_to_lake_id.find(dag.node_sink[cur_orig]);
                            if (it_l != tree_node_to_lake_id.end()) {
                                term_lake_id = it_l->second;
                                term_lake_water_z = last_equilibrium.node_state[dag.node_sink[cur_orig]].h_eq;
                            }
                            break;
                        }
                        if (remap[cur_orig] >= 0 && node_to_reach[remap[cur_orig]] != 0) {
                            down_reach = node_to_reach[remap[cur_orig]];
                            conf_node = remap[cur_orig];
                            break;
                        }
                        cur_orig = dag.node_next[cur_orig];
                    }

                    if (hit_sea || term_lake_id != 0 || down_reach != 0) {
                        for (size_t ti = 0; ti < tail_pts.size(); ++ti) {
                            if (ti == tail_pts.size() - 1 || (ti % 2 == 0)) {
                                if ((tail_pts[ti] - pts.back()).length_sq() > 16) {
                                    pts.push_back(tail_pts[ti]);
                                    qs.push_back(tail_qs[ti]);
                                    kept_raw.push_back(tail_raw[ti]);
                                }
                            }
                        }
                    }

                    // If reach touched sea level (el <= 0) or ended on coastal flat, probe up to 6 cells into hg < 0 ocean
                    if (term_lake_id == 0 && down_reach == 0 && pts.size() >= 2 && sample_bed_elev(pts.back()) > deep_sea_z) {
                        Vec2Fixed p_cur = pts.back();
                        Vec2Fixed p_prev = pts[pts.size() - 2];
                        Vec2Fixed tan = (p_cur - p_prev).normalized();
                        std::vector<Vec2Fixed> beach_pts;
                        bool reached_ocean = (sample_bed_elev(p_cur) <= 0);
                        for (int bstep = 0; bstep < 6; ++bstep) {
                            int32_t cgx = std::clamp(static_cast<int32_t>(div_fixed(p_cur.x, cell_size_fixed) >> 16), 0, w - 1);
                            int32_t cgy = std::clamp(static_cast<int32_t>(div_fixed(p_cur.y, cell_size_fixed) >> 16), 0, h - 1);
                            int32_t best_nx = -1, best_ny = -1;
                            int32_t best_el = elevation[static_cast<size_t>(cgy) * w + cgx];
                            for (int dy = -1; dy <= 1; ++dy) {
                                for (int dx = -1; dx <= 1; ++dx) {
                                    if (dx == 0 && dy == 0) continue;
                                    int32_t nx = cgx + dx, ny = cgy + dy;
                                    if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                                    int32_t nel = elevation[static_cast<size_t>(ny) * w + nx];
                                    if (nel < best_el) {
                                        best_el = nel;
                                        best_nx = nx;
                                        best_ny = ny;
                                    }
                                }
                            }
                            Vec2Fixed p_next = (best_nx >= 0)
                                ? Vec2Fixed((best_nx * ONE + ONE / 2) * cell_size_fixed / ONE, (best_ny * ONE + ONE / 2) * cell_size_fixed / ONE)
                                : (p_cur + tan * cell_size_fixed);
                            beach_pts.push_back(p_next);
                            int32_t ngx = std::clamp(static_cast<int32_t>(div_fixed(p_next.x, cell_size_fixed) >> 16), 0, w - 1);
                            int32_t ngy = std::clamp(static_cast<int32_t>(div_fixed(p_next.y, cell_size_fixed) >> 16), 0, h - 1);
                            int32_t nel = elevation[static_cast<size_t>(ngy) * w + ngx];
                            if (nel <= 0) reached_ocean = true;
                            if (nel <= deep_sea_z) {
                                break;
                            }
                            p_cur = p_next;
                        }
                        if (reached_ocean) {
                            for (const auto& bp : beach_pts) {
                                if ((bp - pts.back()).length_sq() > 16) {
                                    pts.push_back(bp);
                                    qs.push_back(qs.back());
                                    kept_raw.push_back(-1);
                                }
                            }
                        }
                    }
                }
            }
            if (pts.size() < 3) continue;

            // Light Laplacian smoothing on interior spline waypoints (anchors preserved)
            for (int pass = 0; pass < 2; ++pass) {
                std::vector<Vec2Fixed> sm = pts;
                for (size_t k = 1; k + 1 < pts.size(); ++k) {
                    sm[k].x = (pts[k - 1].x + pts[k].x * 2 + pts[k + 1].x) / 4;
                    sm[k].y = (pts[k - 1].y + pts[k].y * 2 + pts[k + 1].y) / 4;
                }
                pts = std::move(sm);
            }

            // Trim sheer high-elevation chute tails before spring ignition
            if (domain_min >= 128) {
                const int64_t steep_gate = (45 * ONE) / 100;
                const int64_t chute_q_gate = (q_thresh * 3) / 2;
                size_t trim_start = 0;
                while (trim_start + 4 < pts.size() && qs[trim_start] < chute_q_gate) {
                    int64_t b0 = sample_bed_elev(pts[trim_start]);
                    int64_t b1 = sample_bed_elev(pts[trim_start + 1]);
                    int64_t seg_l = (pts[trim_start + 1] - pts[trim_start]).length();
                    if (seg_l <= 0 || (b0 - b1) <= mul_fixed(seg_l, steep_gate)) break;
                    trim_start++;
                }
                if (trim_start > 0) {
                    pts.erase(pts.begin(), pts.begin() + static_cast<ptrdiff_t>(trim_start));
                    qs.erase(qs.begin(), qs.begin() + static_cast<ptrdiff_t>(trim_start));
                    kept_raw.erase(kept_raw.begin(), kept_raw.begin() + static_cast<ptrdiff_t>(trim_start));
                }
            }
            if (pts.size() < 3) continue;

            const size_t n_pts = pts.size();
            std::vector<int64_t> beds(n_pts, 0);
            std::vector<int64_t> widths(n_pts, 0);
            std::vector<int64_t> xs_depths(n_pts, 0);
            std::vector<int64_t> arc_lens(n_pts, 0);

            int64_t q_mono = 0;
            int64_t q_peak = 0;
            int64_t acc_len = 0;
            for (size_t k = 0; k < n_pts; ++k) {
                if (k > 0) acc_len += (pts[k] - pts[k - 1]).length();
                arc_lens[k] = acc_len;

                int64_t b_interp = sample_bed_elev(pts[k]);
                int64_t gx_fp = std::clamp(div_fixed(pts[k].x, cell_size_fixed), 0LL, static_cast<int64_t>(w - 1) * ONE);
                int64_t gy_fp = std::clamp(div_fixed(pts[k].y, cell_size_fixed), 0LL, static_cast<int64_t>(h - 1) * ONE);
                int32_t gx0 = std::min(w - 2, static_cast<int32_t>(gx_fp >> 16));
                int32_t gy0 = std::min(h - 2, static_cast<int32_t>(gy_fp >> 16));
                size_t c_idx = static_cast<size_t>(gy0) * w + gx0;
                int64_t b_corner_min = std::min({
                    static_cast<int64_t>(elevation[c_idx]),
                    static_cast<int64_t>(elevation[c_idx + 1]),
                    static_cast<int64_t>(elevation[c_idx + w]),
                    static_cast<int64_t>(elevation[c_idx + w + 1])
                });
                beds[k] = std::min(b_interp, (b_interp + b_corner_min) / 2);

                q_mono = std::max(q_mono, qs[k]);
                q_peak = std::max(q_peak, qs[k]);

                const size_t k_prev = (k > 0) ? (k - 1) : 0;
                const size_t k_next = (k + 1 < n_pts) ? (k + 1) : (n_pts - 1);
                const Vec2Fixed tangent = (pts[k_next] - pts[k_prev]).normalized();
                const CrossSectionSample xs = sample_terrain_cross_section(
                    pts[k], tangent, q_mono, beds[k], elevation, w, h, cell_size_fixed
                );
                int64_t scaled_w = mul_fixed(xs.bankfull_width, width_multiplier);
                widths[k] = std::clamp(scaled_w, ONE, 20 * ONE);
                xs_depths[k] = xs.bankfull_depth;
            }

            if (n_pts >= 3) {
                std::vector<int64_t> smoothed_w = widths;
                for (size_t k = 1; k + 1 < n_pts; ++k) {
                    smoothed_w[k] = (widths[k - 1] + 2 * widths[k] + widths[k + 1]) >> 2;
                }
                widths.swap(smoothed_w);
            }

            if (domain_min >= 64) {
                const int64_t min_isolated_len = ((domain_min >= 256) ? 24 : 10) * cell_size_fixed;
                const int64_t min_trib_len = ((domain_min >= 256) ? 14 : 6) * cell_size_fixed;
                if (down_reach == 0 && term_lake_id == 0 && beds.back() > 3 * ONE && acc_len < min_isolated_len) continue;
                if (down_reach != 0 && acc_len < min_trib_len && q_peak < q_thresh * 3) continue;
            }

            uint32_t rid = next_id++;
            for (size_t i = 0; i < raw_nodes.size(); ++i) {
                if (raw_nodes[i] != conf_node) {
                    node_to_reach[raw_nodes[i]] = rid;
                }
            }

            // Smooth spring headwater taper
            widths[0] = std::max(ONE / 2, mul_fixed(widths[0], 16384LL));
            widths[1] = std::max(ONE, mul_fixed(widths[1], 36045LL));
            if (n_pts > 2) widths[2] = std::max((ONE * 3) / 2, mul_fixed(widths[2], 52429LL));

            // Eulerian Infill & Spill along centerline spline
            std::vector<int64_t> water_elevs(n_pts, 0);
            const int64_t MIN_WATER_DEPTH = 13107LL; // 0.20m
            const int64_t MAX_WATER_DEPTH = 2 * ONE; // 2.00m

            for (size_t k = 0; k < n_pts; ++k) {
                int64_t d = MIN_WATER_DEPTH + mul_fixed(widths[k], 3277LL);
                d = std::clamp(d, MIN_WATER_DEPTH, MAX_WATER_DEPTH);
                water_elevs[k] = (beds[k] <= 0) ? 0 : (beds[k] + d);
            }
            if (conf_node >= 0 && down_reach != 0) {
                water_elevs.back() = std::max(beds.back() + MIN_WATER_DEPTH, node_water_elev[conf_node]);
            } else if (term_lake_id != 0) {
                water_elevs.back() = std::max(beds.back() + MIN_WATER_DEPTH, term_lake_water_z);
            } else if (beds.back() <= 0) {
                water_elevs.back() = 0;
            }

            // Backward infill pass (level slackwater pools behind downstream sills)
            for (int32_t k = static_cast<int32_t>(n_pts) - 2; k >= 0; --k) {
                if (beds[k] <= 0) {
                    water_elevs[k] = 0;
                } else {
                    if (water_elevs[k] < water_elevs[k + 1]) {
                        water_elevs[k] = water_elevs[k + 1];
                    }
                    int64_t min_h = beds[k] + MIN_WATER_DEPTH;
                    if (water_elevs[k] < min_h) water_elevs[k] = min_h;
                }
            }

            // Forward spill pass (strictly monotonic downhill surface to outlet/confluence)
            for (size_t k = 0; k + 1 < n_pts; ++k) {
                if (water_elevs[k + 1] > water_elevs[k]) {
                    water_elevs[k + 1] = water_elevs[k];
                }
                if (beds[k + 1] <= 0) water_elevs[k + 1] = 0;
            }

            for (size_t k = 0; k < n_pts; ++k) {
                if (kept_raw[k] >= 0 && kept_raw[k] != conf_node) {
                    node_water_elev[kept_raw[k]] = water_elevs[k];
                }
            }

            // True physical discharge Q from death-attenuated DAG (no longer heuristic tier * 35)
            const int64_t reach_q = std::max<int64_t>(ONE, qs.back() > 0 ? qs.back() : q_peak);

            ParametricRiverReach reach;
            reach.id = rid;
            reach.downstream_reach_id = down_reach;
            reach.downstream_lake_id = term_lake_id;
            reach.waypoints = std::move(pts);
            reach.bed_elevations = std::move(beds);
            reach.widths = std::move(widths);
            reach.water_elevations = std::move(water_elevs);
            reach.arc_lengths = std::move(arc_lens);
            reach.total_length = acc_len;
            reach.tier = (q_peak >= 400 * ONE || acc_len > 120 * cell_size_fixed)
                             ? 3
                             : ((q_peak >= 120 * ONE || acc_len > 40 * cell_size_fixed) ? 2 : 1);
            reach.flow_rate = reach_q;
            reach.max_capacity = reach_q;
            reach.base_width = reach.widths[0];
            reaches.push_back(std::move(reach));
        }

        // Populate upstream_reach_ids back-links
        for (size_t i = 0; i < reaches.size(); ++i) {
            if (reaches[i].downstream_reach_id != 0) {
                for (size_t j = 0; j < reaches.size(); ++j) {
                    if (reaches[j].id == reaches[i].downstream_reach_id) {
                        reaches[j].upstream_reach_ids.push_back(reaches[i].id);
                        if (reaches[j].upstream_reach_id == 0) {
                            reaches[j].upstream_reach_id = reaches[i].id;
                        }
                        break;
                    }
                }
            }
        }
    }

    // Rasterizes continuous centerline reaches & Eulerian infill/spill depths onto 2D grid buffers
    void populate_water_fields(
        const std::vector<int32_t>& elevation,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        std::vector<int32_t>& out_water_depth,
        std::vector<int64_t>& out_water_flux,
        std::vector<int32_t>& out_flow_x,
        std::vector<int32_t>& out_flow_y,
        int64_t max_water_depth = 4 * ONE,
        std::vector<int32_t>* out_water_surface = nullptr,
        std::vector<int32_t>* out_water_sdf = nullptr
    ) const {
        if (w <= 0 || h <= 0 || cell_size_fixed <= 0) return;
        size_t total = static_cast<size_t>(w) * h;
        out_water_depth.assign(total, 0);
        out_water_flux.assign(total, 0);
        out_flow_x.assign(total, 0);
        out_flow_y.assign(total, 0);
        if (out_water_surface) {
            out_water_surface->assign(total, 0);
            for (size_t i = 0; i < total && i < elevation.size(); ++i) {
                (*out_water_surface)[i] = elevation[i];
            }
        }
        if (out_water_sdf) {
            out_water_sdf->assign(total, static_cast<int32_t>(-4 * cell_size_fixed));
        }
        if (elevation.size() < total) return;

        const int64_t sdf_pad = cell_size_fixed * 2;

        for (const auto& r : reaches) {
            if (r.waypoints.size() < 2) continue;
            for (size_t i = 0; i + 1 < r.waypoints.size(); ++i) {
                Vec2Fixed a = r.waypoints[i];
                Vec2Fixed b = r.waypoints[i + 1];
                Vec2Fixed ab = b - a;
                int64_t ab_len_sq = ab.length_sq();
                if (ab_len_sq <= 16) continue;

                Vec2Fixed tangent = ab.normalized();
                int64_t w_a = i < r.widths.size() ? r.widths[i] : r.base_width;
                int64_t w_b = (i + 1) < r.widths.size() ? r.widths[i + 1] : r.base_width;
                int64_t zw_a = i < r.water_elevations.size() ? r.water_elevations[i] : 0;
                int64_t zw_b = (i + 1) < r.water_elevations.size() ? r.water_elevations[i + 1] : 0;
                int64_t zb_a = i < r.bed_elevations.size() ? r.bed_elevations[i] : 0;
                int64_t zb_b = (i + 1) < r.bed_elevations.size() ? r.bed_elevations[i + 1] : 0;
                int64_t max_w = std::max(w_a, w_b);
                int64_t box_pad = max_w / 2 + ((out_water_sdf || out_water_surface) ? sdf_pad : 0);

                int32_t x0 = std::clamp(static_cast<int32_t>((std::min(a.x, b.x) - box_pad) / cell_size_fixed), 0, w - 1);
                int32_t x1 = std::clamp(static_cast<int32_t>((std::max(a.x, b.x) + box_pad) / cell_size_fixed + 1), 0, w - 1);
                int32_t y0 = std::clamp(static_cast<int32_t>((std::min(a.y, b.y) - box_pad) / cell_size_fixed), 0, h - 1);
                int32_t y1 = std::clamp(static_cast<int32_t>((std::max(a.y, b.y) + box_pad) / cell_size_fixed + 1), 0, h - 1);

                for (int32_t gy = y0; gy <= y1; ++gy) {
                    int64_t py = static_cast<int64_t>(gy) * cell_size_fixed;
                    for (int32_t gx = x0; gx <= x1; ++gx) {
                        size_t idx = static_cast<size_t>(gy) * w + gx;
                        if (elevation[idx] <= 0) continue;

                        int64_t px = static_cast<int64_t>(gx) * cell_size_fixed;
                        Vec2Fixed p(px, py);
                        Vec2Fixed ap = p - a;
                        int64_t t = std::clamp(div_fixed(ap.dot(ab), ab_len_sq), 0LL, ONE);
                        Vec2Fixed closest = a + (ab * t);
                        int64_t dist = (p - closest).length();

                        int64_t local_w = w_a + mul_fixed(t, w_b - w_a);
                        int64_t half_w = std::max(cell_size_fixed / 2, local_w / 2);
                        int64_t zw = zw_a + mul_fixed(t, zw_b - zw_a);
                        int64_t sdf = half_w - dist;

                        if (out_water_sdf && sdf > static_cast<int64_t>((*out_water_sdf)[idx])) {
                            (*out_water_sdf)[idx] = static_cast<int32_t>(std::max<int64_t>(sdf, -4 * cell_size_fixed));
                            if (out_water_surface) {
                                (*out_water_surface)[idx] = static_cast<int32_t>(zw);
                            }
                            if (out_water_depth[idx] == 0) {
                                out_flow_x[idx] = static_cast<int32_t>(tangent.x);
                                out_flow_y[idx] = static_cast<int32_t>(tangent.y);
                            }
                        }

                        if (dist <= half_w) {
                            int64_t zb = zb_a + mul_fixed(t, zb_b - zb_a);
                            int64_t center_depth = std::clamp(zw - zb, ONE / 4, max_water_depth);
                            int64_t u = div_fixed(dist, half_w);
                            int64_t profile = std::max(0LL, ONE - mul_fixed(u, u));
                            int64_t euler_d = zw - elevation[idx];
                            int64_t profile_d = mul_fixed(center_depth, profile);
                            int64_t d64 = (euler_d > 0)
                                ? std::min(max_water_depth, std::max(profile_d, mul_fixed(euler_d, profile)))
                                : ((dist <= (half_w * 3) / 4) ? profile_d : 0LL);
                            int32_t d = static_cast<int32_t>(std::clamp(d64, 0LL, max_water_depth));

                            if (d > out_water_depth[idx]) {
                                out_water_depth[idx] = d;
                                out_flow_x[idx] = static_cast<int32_t>(tangent.x);
                                out_flow_y[idx] = static_cast<int32_t>(tangent.y);
                                if (out_water_surface && !out_water_sdf) {
                                    (*out_water_surface)[idx] = static_cast<int32_t>(zw);
                                }
                            }
                            if (r.flow_rate > out_water_flux[idx]) {
                                out_water_flux[idx] = r.flow_rate;
                            }
                        }
                    }
                }
            }
        }

        // Populate closed & spilling lake surface depths with elevation-contour SDF
        for (const auto& lake : lakes) {
            if (lake.is_dry) continue;
            for (int32_t tidx : lake.tile_indices) {
                if (tidx < 0 || static_cast<size_t>(tidx) >= total) continue;
                const size_t idx = static_cast<size_t>(tidx);
                if (elevation[idx] <= 0) continue;
                const int64_t raw_diff = lake.water_level_fixed - static_cast<int64_t>(elevation[idx]);
                const int64_t lake_d = std::clamp(raw_diff, ONE / 4, max_water_depth);
                if (lake_d > out_water_depth[idx]) {
                    out_water_depth[idx] = static_cast<int32_t>(lake_d);
                }
                const int32_t lake_sdf_in = static_cast<int32_t>(std::clamp(raw_diff, ONE / 8, cell_size_fixed));
                if (out_water_sdf && lake_sdf_in > (*out_water_sdf)[idx]) {
                    (*out_water_sdf)[idx] = lake_sdf_in;
                    if (out_water_surface) {
                        (*out_water_surface)[idx] = static_cast<int32_t>(lake.water_level_fixed);
                    }
                }
                if (out_water_sdf || out_water_surface) {
                    const int32_t gx = tidx % w;
                    const int32_t gy = tidx / w;
                    for (int32_t dy = -1; dy <= 1; ++dy) {
                        const int32_t ny = gy + dy;
                        if (ny < 0 || ny >= h) continue;
                        for (int32_t dx = -1; dx <= 1; ++dx) {
                            const int32_t nx = gx + dx;
                            if (nx < 0 || nx >= w) continue;
                            const size_t nidx = static_cast<size_t>(ny) * w + nx;
                            if (elevation[nidx] < lake.water_level_fixed) continue;
                            const int64_t shore_diff = lake.water_level_fixed - static_cast<int64_t>(elevation[nidx]);
                            const int32_t lake_sdf_out = static_cast<int32_t>(std::clamp(shore_diff, -cell_size_fixed, -ONE / 8));
                            if (out_water_sdf && lake_sdf_out > (*out_water_sdf)[nidx]) {
                                (*out_water_sdf)[nidx] = lake_sdf_out;
                                if (out_water_surface) {
                                    (*out_water_surface)[nidx] = static_cast<int32_t>(lake.water_level_fixed);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Identifies all estuary mouth transition points where reaches terminate at sea level
    std::vector<EstuaryMouth> get_estuary_mouths(int64_t sea_level_fixed = 0) const {
        std::vector<EstuaryMouth> mouths;
        for (const auto& r : reaches) {
            if (r.waypoints.size() < 2) continue;
            const auto& p_last = r.waypoints.back();
            const auto& p_prev = r.waypoints[r.waypoints.size() - 2];
            int64_t bed_last = r.bed_elevations.empty() ? 0 : r.bed_elevations.back();

            if (bed_last <= sea_level_fixed + 3 * ONE) {
                Vec2Fixed dir = (p_last - p_prev).normalized();
                int64_t w_last = r.widths.empty() ? r.base_width : r.widths.back();
                int64_t speed = r.is_dry ? 0 : std::clamp(r.flow_rate / 20, ONE / 2, 4 * ONE);

                EstuaryMouth m;
                m.reach_id = r.id;
                m.position = p_last;
                m.outflow_direction = dir;
                m.width = w_last;
                m.discharge_velocity = speed;
                mouths.push_back(m);
            }
        }
        return mouths;
    }

    // Evaluates the 2D estuary boundary mask and plume velocity field across the grid.
    // - out_boundary_mask: 1.0 (ONE) inside inland carved channels and on land; 0 in open ocean.
    // - out_plume_vel: 2D velocity vector of the river outflow jet discharging into the ocean.
    void compute_estuary_fields(
        const std::vector<int32_t>& elevation,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        int64_t sea_level_fixed,
        std::vector<int64_t>& out_boundary_mask,
        std::vector<Vec2Fixed>& out_plume_vel
    ) const {
        size_t total = static_cast<size_t>(w) * h;
        out_boundary_mask.assign(total, 0);
        out_plume_vel.assign(total, Vec2Fixed(0, 0));
        if (w <= 0 || h <= 0 || cell_size_fixed <= 0) return;

        auto mouths = get_estuary_mouths(sea_level_fixed);

        // 1. Mark inland carved river channels as solid Dirichlet boundaries (boundary_mask = ONE)
        // This strictly prevents ocean wave cages from expanding into inland carved trenches!
        for (const auto& r : reaches) {
            if (r.waypoints.size() < 2) continue;
            for (size_t i = 0; i + 1 < r.waypoints.size(); ++i) {
                Vec2Fixed a = r.waypoints[i];
                Vec2Fixed b = r.waypoints[i + 1];
                Vec2Fixed ab = b - a;
                int64_t ab_len_sq = ab.length_sq();
                if (ab_len_sq <= 16) continue;

                int64_t w_a = i < r.widths.size() ? r.widths[i] : r.base_width;
                int64_t w_b = (i + 1) < r.widths.size() ? r.widths[i + 1] : r.base_width;
                int64_t max_w = std::max(w_a, w_b);

                int64_t min_x = (std::min(a.x, b.x) - max_w) / cell_size_fixed;
                int64_t max_x = (std::max(a.x, b.x) + max_w) / cell_size_fixed + 1;
                int64_t min_y = (std::min(a.y, b.y) - max_w) / cell_size_fixed;
                int64_t max_y = (std::max(a.y, b.y) + max_w) / cell_size_fixed + 1;

                int32_t x0 = std::clamp(static_cast<int32_t>(min_x), 0, w - 1);
                int32_t x1 = std::clamp(static_cast<int32_t>(max_x), 0, w - 1);
                int32_t y0 = std::clamp(static_cast<int32_t>(min_y), 0, h - 1);
                int32_t y1 = std::clamp(static_cast<int32_t>(max_y), 0, h - 1);

                for (int32_t gy = y0; gy <= y1; ++gy) {
                    int64_t py = static_cast<int64_t>(gy) * cell_size_fixed;
                    for (int32_t gx = x0; gx <= x1; ++gx) {
                        int64_t px = static_cast<int64_t>(gx) * cell_size_fixed;
                        Vec2Fixed p(px, py);
                        Vec2Fixed ap = p - a;
                        int64_t t = std::clamp(div_fixed(ap.dot(ab), ab_len_sq), 0LL, ONE);
                        Vec2Fixed closest = a + (ab * t);
                        int64_t dist = (p - closest).length();

                        int64_t local_w = w_a + mul_fixed(t, w_b - w_a);
                        size_t idx = static_cast<size_t>(gy) * w + gx;

                        // Inside river channel or bank
                        if (dist <= local_w) {
                            out_boundary_mask[idx] = ONE; // Pin as Dirichlet boundary
                        }
                    }
                }
            }
        }

        // 2. Compute Estuary Outflow Plume for Ocean Cells (Turbulent expanding jet into the sea)
        int64_t plume_reach_len = 35 * cell_size_fixed; // ~70m plume extent

        for (const auto& m : mouths) {
            int64_t min_x = (m.position.x - plume_reach_len) / cell_size_fixed;
            int64_t max_x = (m.position.x + plume_reach_len) / cell_size_fixed + 1;
            int64_t min_y = (m.position.y - plume_reach_len) / cell_size_fixed;
            int64_t max_y = (m.position.y + plume_reach_len) / cell_size_fixed + 1;

            int32_t x0 = std::clamp(static_cast<int32_t>(min_x), 0, w - 1);
            int32_t x1 = std::clamp(static_cast<int32_t>(max_x), 0, w - 1);
            int32_t y0 = std::clamp(static_cast<int32_t>(min_y), 0, h - 1);
            int32_t y1 = std::clamp(static_cast<int32_t>(max_y), 0, h - 1);

            for (int32_t gy = y0; gy <= y1; ++gy) {
                int64_t py = static_cast<int64_t>(gy) * cell_size_fixed;
                for (int32_t gx = x0; gx <= x1; ++gx) {
                    int64_t px = static_cast<int64_t>(gx) * cell_size_fixed;
                    Vec2Fixed p(px, py);
                    Vec2Fixed delta = p - m.position;
                    int64_t dist = delta.length();
                    if (dist == 0 || dist > plume_reach_len) continue;

                    int64_t cos_theta = div_fixed(delta.dot(m.outflow_direction), dist);
                    if (cos_theta > 0) { // Seaward outflow cone
                        int64_t cos_sq = mul_fixed(cos_theta, cos_theta);
                        int64_t rad_falloff = ONE - div_fixed(dist, plume_reach_len);
                        int64_t width_factor = div_fixed(m.width, m.width + dist / 4);

                        int64_t intensity = mul_fixed(mul_fixed(cos_sq, rad_falloff), width_factor);
                        int64_t cur_speed = mul_fixed(m.discharge_velocity, intensity);

                        size_t idx = static_cast<size_t>(gy) * w + gx;
                        Vec2Fixed jet = m.outflow_direction * cur_speed;
                        out_plume_vel[idx] = out_plume_vel[idx] + jet;

                        // Near mouth in the ocean plume, clear boundary_mask so wave particles can interact
                        if (dist > m.width / 2 && elevation[idx] < sea_level_fixed) {
                            out_boundary_mask[idx] = 0;
                        }
                    }
                }
            }
        }
    }
};

} // namespace Hydrology
