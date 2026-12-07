#pragma once

#include "../math/fixed.h"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <numeric>
#include <unordered_set>
#include <vector>

namespace Hydrology {

// Portable exact 64-bit unsigned (a * b) / c with full 128-bit intermediate dividend.
// Avoids compiler-specific __int128 and floating-point nondeterminism across toolchains.
inline uint64_t mul_div_u64(uint64_t a, uint64_t b, uint64_t c) {
    if (c == 0 || a == 0 || b == 0) return 0;
    uint64_t a_lo = a & 0xFFFFFFFFULL;
    uint64_t a_hi = a >> 32;
    uint64_t b_lo = b & 0xFFFFFFFFULL;
    uint64_t b_hi = b >> 32;

    uint64_t p0 = a_lo * b_lo;
    uint64_t p1 = a_lo * b_hi;
    uint64_t p2 = a_hi * b_lo;
    uint64_t p3 = a_hi * b_hi;

    uint64_t mid = (p0 >> 32) + (p1 & 0xFFFFFFFFULL) + (p2 & 0xFFFFFFFFULL);
    uint64_t lo = (p0 & 0xFFFFFFFFULL) | (mid << 32);
    uint64_t hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);

    if (hi == 0) return lo / c;
    if (hi >= c) {
        // Clamp defensively on overflow instead of trapping; keep high precision for normal ranges
        hi %= c;
    }

    uint64_t q = 0;
    uint64_t rem = hi;
    for (int i = 63; i >= 0; --i) {
        uint64_t carry = rem >> 63;
        rem = (rem << 1) | ((lo >> i) & 1ULL);
        if (carry || rem >= c) {
            rem -= c;
            q |= (1ULL << i);
        }
    }
    return q;
}

inline int64_t mul_div_i64(int64_t a, int64_t b, int64_t c) {
    if (c == 0 || a == 0 || b == 0) return 0;
    bool neg = ((a < 0) ^ (b < 0) ^ (c < 0));
    uint64_t ua = static_cast<uint64_t>(a < 0 ? -a : a);
    uint64_t ub = static_cast<uint64_t>(b < 0 ? -b : b);
    uint64_t uc = static_cast<uint64_t>(c < 0 ? -c : c);
    uint64_t uq = mul_div_u64(ua, ub, uc);
    int64_t sq = static_cast<int64_t>(uq);
    return neg ? -sq : sq;
}

enum class DepressionSpillType : uint8_t {
    OPEN = 0,
    SADDLE = 1
};

// Exact basin / compound merge node in the O(N log N) depression contour tree.
// Elevations are stored in 16.16 fixed-point meters; areas (A) are exact integer cell counts;
// volumes (V) are accumulated in [cell * 16.16 fixed-point meters].
struct DepressionNode {
    int32_t id = -1;
    bool is_leaf = true;
    bool is_surface_lake = false;
    int64_t h_floor = 0;
    int64_t h_spill = 0;
    int64_t base_A = 0;
    int64_t base_V = 0;
    int32_t seed_r = 0;
    int32_t seed_c = 0;
    std::vector<int32_t> children;
    int32_t parent = -1;

    DepressionSpillType spill_type = DepressionSpillType::OPEN;
    int32_t spill_r = -1;
    int32_t spill_c = -1;
    int32_t spill_out_r = -1;
    int32_t spill_out_c = -1;

    std::vector<int32_t> own_pixels;
    std::vector<int32_t> own_z;

    std::vector<int64_t> hs;
    std::vector<int64_t> A;
    std::vector<int64_t> V;

    int64_t A_floor = 0;
    int64_t A_spill = 0;
    int64_t V_spill = 0;
    int64_t V_exact_spill = 0;
    int64_t depth = 0;
    int32_t n_cells = 0;
};

struct DepressionTree {
    int32_t width = 0;
    int32_t height = 0;
    bool use_ocean_level = false;
    int32_t ocean_level = 0;

    std::vector<DepressionNode> nodes;
    std::vector<int32_t> root_basins;
    std::vector<int32_t> pixel_leaf;
    std::vector<int32_t> pixel_node;
    std::vector<int32_t> open_terrace_dist;
    std::vector<int32_t> flat_floor_id;
    int32_t n_floors = 0;
};

namespace detail {

constexpr int32_t kNB8_R[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
constexpr int32_t kNB8_C[8] = {-1, 0, 1, -1, 1, -1, 0, 1};

inline void build_node_curves(DepressionNode& node) {
    std::vector<int32_t> z_own = node.own_z;
    std::sort(z_own.begin(), z_own.end());

    const int64_t h_start = node.h_floor;
    const int64_t h_end = node.h_spill;
    const int64_t base_A = node.base_A;
    const int64_t base_V = node.base_V;

    std::vector<int64_t> uz;
    std::vector<int64_t> cum_counts;
    if (!z_own.empty()) {
        uz.reserve(z_own.size());
        cum_counts.reserve(z_own.size());
        int64_t running = 0;
        for (size_t i = 0; i < z_own.size();) {
            int32_t val = z_own[i];
            size_t j = i;
            while (j < z_own.size() && z_own[j] == val) {
                ++j;
            }
            running += static_cast<int64_t>(j - i);
            uz.push_back(static_cast<int64_t>(val));
            cum_counts.push_back(running);
            i = j;
        }
    }

    std::vector<int64_t> pts_h;
    std::vector<int64_t> pts_A;
    pts_h.push_back(h_start);
    const bool first_at_start = (!uz.empty() && uz[0] <= h_start);
    const int64_t n_at_start = first_at_start ? cum_counts[0] : 0;
    pts_A.push_back(base_A + n_at_start);

    const size_t start_idx = first_at_start ? 1 : 0;
    for (size_t k = start_idx; k < uz.size(); ++k) {
        const int64_t hk = uz[k];
        if (hk > h_end) break;
        const int64_t ak = base_A + cum_counts[k];
        if (hk == pts_h.back()) {
            pts_A.back() = ak;
        } else {
            pts_h.push_back(hk);
            pts_A.push_back(ak);
        }
    }

    if (pts_h.back() < h_end) {
        pts_h.push_back(h_end);
        pts_A.push_back(pts_A.back());
    }

    int64_t exact_sum = 0;
    for (int32_t zv : z_own) {
        if (h_end > zv) {
            exact_sum += (h_end - static_cast<int64_t>(zv));
        }
    }
    const int64_t V_exact_spill = base_V + base_A * std::max<int64_t>(0, h_end - h_start) + exact_sum;

    std::vector<int64_t> V(pts_h.size(), base_V);
    for (size_t k = 0; k + 1 < pts_h.size(); ++k) {
        V[k + 1] = V[k] + pts_A[k] * (pts_h[k + 1] - pts_h[k]);
    }

    node.A_floor = pts_A.front();
    node.A_spill = pts_A.back();
    node.V_spill = V.back();
    node.V_exact_spill = V_exact_spill;
    node.depth = std::max<int64_t>(0, h_end - h_start);
    node.hs = std::move(pts_h);
    node.A = std::move(pts_A);
    node.V = std::move(V);
}

} // namespace detail

// Runs O(N) multi-source plateau BFS from border/ocean cells and strictly-lower-neighbor lips
// to separate open hillside terraces (tie >= 1) from true closed flat basin floors (flat_floor_id >= 0).
inline void classify_flats(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    bool use_ocean_level,
    int32_t ocean_level,
    std::vector<int32_t>& out_tie,
    std::vector<int32_t>& out_flat_floor_id,
    int32_t& out_n_floors
) {
    const int32_t N = w * h;
    out_tie.assign(static_cast<size_t>(N), 0);
    out_flat_floor_id.assign(static_cast<size_t>(N), -1);
    out_n_floors = 0;
    if (w <= 0 || h <= 0 || static_cast<int32_t>(elevation.size()) < N) return;

    std::vector<uint8_t> has_lower(static_cast<size_t>(N), 0);
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const int32_t u = r * w + c;
            if (r == 0 || r == h - 1 || c == 0 || c == w - 1 ||
                (use_ocean_level && elevation[u] <= ocean_level)) {
                has_lower[u] = 1;
                continue;
            }
            const int32_t zu = elevation[u];
            for (int k = 0; k < 8; ++k) {
                const int32_t rr = r + detail::kNB8_R[k];
                const int32_t cc = c + detail::kNB8_C[k];
                if (elevation[rr * w + cc] < zu) {
                    has_lower[u] = 1;
                    break;
                }
            }
        }
    }

    std::deque<int32_t> q;
    for (int32_t u = 0; u < N; ++u) {
        if (has_lower[u]) {
            out_tie[u] = 1;
            q.push_back(u);
        }
    }

    while (!q.empty()) {
        const int32_t u = q.front();
        q.pop_front();
        const int32_t r = u / w;
        const int32_t c = u % w;
        const int32_t zu = elevation[u];
        const int32_t tu = out_tie[u] + 1;
        for (int k = 0; k < 8; ++k) {
            const int32_t rr = r + detail::kNB8_R[k];
            const int32_t cc = c + detail::kNB8_C[k];
            if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                const int32_t v = rr * w + cc;
                if (out_tie[v] == 0 && elevation[v] == zu) {
                    out_tie[v] = tu;
                    q.push_back(v);
                }
            }
        }
    }

    for (int32_t start = 0; start < N; ++start) {
        if (out_tie[start] != 0 || out_flat_floor_id[start] >= 0) continue;
        const int32_t fid = out_n_floors++;
        out_flat_floor_id[start] = fid;
        const int32_t zu = elevation[start];
        std::deque<int32_t> fq;
        fq.push_back(start);
        while (!fq.empty()) {
            const int32_t u = fq.front();
            fq.pop_front();
            const int32_t r = u / w;
            const int32_t c = u % w;
            for (int k = 0; k < 8; ++k) {
                const int32_t rr = r + detail::kNB8_R[k];
                const int32_t cc = c + detail::kNB8_C[k];
                if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                    const int32_t v = rr * w + cc;
                    if (out_tie[v] == 0 && out_flat_floor_id[v] < 0 && elevation[v] == zu) {
                        out_flat_floor_id[v] = fid;
                        fq.push_back(v);
                    }
                }
            }
        }
    }
}

// Constructs the exact O(N log N) nested merge/spill depression hierarchy on raw DEM elevations.
// Preserves closed depressions, exact A(h) & V(h) geometry, saddle merges, and exterior spill links.
inline DepressionTree build_depression_tree(
    const std::vector<int32_t>& elevation,
    int32_t w, int32_t h,
    bool use_ocean_level = false,
    int32_t ocean_level = 0,
    bool detect_flat_lakes = true,
    int32_t min_flat_lake_cells = 25
) {
    DepressionTree tree;
    tree.width = w;
    tree.height = h;
    tree.use_ocean_level = use_ocean_level;
    tree.ocean_level = ocean_level;
    if (w <= 0 || h <= 0) return tree;

    const int32_t N = w * h;
    if (static_cast<int32_t>(elevation.size()) < N) return tree;

    classify_flats(
        elevation, w, h, use_ocean_level, ocean_level,
        tree.open_terrace_dist, tree.flat_floor_id, tree.n_floors
    );

    // Lexicographical ascending sort by (elevation, open_terrace_dist, cell_idx)
    std::vector<int32_t> order(static_cast<size_t>(N));
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int32_t a, int32_t b) {
        if (elevation[a] != elevation[b]) return elevation[a] < elevation[b];
        if (tree.open_terrace_dist[a] != tree.open_terrace_dist[b]) {
            return tree.open_terrace_dist[a] < tree.open_terrace_dist[b];
        }
        return a < b;
    });

    std::vector<int32_t> uf_parent(static_cast<size_t>(N));
    std::iota(uf_parent.begin(), uf_parent.end(), 0);
    std::vector<uint8_t> uf_rank(static_cast<size_t>(N), 0);
    std::vector<uint8_t> is_open(static_cast<size_t>(N), 0);
    std::vector<int32_t> comp_node(static_cast<size_t>(N), -1);
    std::vector<uint8_t> visited(static_cast<size_t>(N), 0);

    auto find = [&](int32_t x) -> int32_t {
        while (uf_parent[x] != x) {
            uf_parent[x] = uf_parent[uf_parent[x]];
            x = uf_parent[x];
        }
        return x;
    };

    auto union_pair = [&](int32_t a, int32_t b) -> int32_t {
        int32_t ra = find(a);
        int32_t rb = find(b);
        if (ra == rb) return ra;
        if (uf_rank[ra] < uf_rank[rb]) std::swap(ra, rb);
        uf_parent[rb] = ra;
        if (uf_rank[ra] == uf_rank[rb]) uf_rank[ra]++;
        return ra;
    };

    tree.pixel_node.assign(static_cast<size_t>(N), -1);
    tree.pixel_leaf.assign(static_cast<size_t>(N), -1);
    std::vector<int32_t> floor_to_node(static_cast<size_t>(std::max(0, tree.n_floors)), -1);
    std::vector<int32_t> floor_root(static_cast<size_t>(std::max(0, tree.n_floors)), -1);

    auto make_node = [&](int64_t h_floor, std::vector<int32_t> children, int64_t base_A, int64_t base_V, int32_t sr, int32_t sc, bool is_leaf) -> int32_t {
        const int32_t nid = static_cast<int32_t>(tree.nodes.size());
        DepressionNode node;
        node.id = nid;
        node.is_leaf = is_leaf;
        node.h_floor = h_floor;
        node.h_spill = h_floor;
        node.base_A = base_A;
        node.base_V = base_V;
        node.seed_r = sr;
        node.seed_c = sc;
        node.children = std::move(children);
        node.parent = -1;
        node.spill_type = DepressionSpillType::OPEN;
        tree.nodes.push_back(std::move(node));
        return nid;
    };

    std::vector<int32_t> nbr_roots;
    std::vector<int32_t> open_roots;
    std::vector<int32_t> closed_roots;
    std::vector<int32_t> unique_cids;
    nbr_roots.reserve(8);
    open_roots.reserve(8);
    closed_roots.reserve(8);
    unique_cids.reserve(8);

    for (int32_t u : order) {
        const int64_t hu = static_cast<int64_t>(elevation[u]);
        const int32_t r = u / w;
        const int32_t c = u % w;
        visited[u] = 1;

        nbr_roots.clear();
        int64_t best_open_z = 0;
        int32_t best_open_r = r;
        int32_t best_open_c = c;
        bool has_open_nbr = false;

        for (int k = 0; k < 8; ++k) {
            const int32_t rr = r + detail::kNB8_R[k];
            const int32_t cc = c + detail::kNB8_C[k];
            if (rr >= 0 && rr < h && cc >= 0 && cc < w) {
                const int32_t v = rr * w + cc;
                if (visited[v]) {
                    const int32_t rv = find(v);
                    if (std::find(nbr_roots.begin(), nbr_roots.end(), rv) == nbr_roots.end()) {
                        nbr_roots.push_back(rv);
                    }
                    if (is_open[rv]) {
                        const int64_t hv = static_cast<int64_t>(elevation[v]);
                        if (!has_open_nbr || hv < best_open_z ||
                            (hv == best_open_z && (rr * w + cc) < (best_open_r * w + best_open_c))) {
                            has_open_nbr = true;
                            best_open_z = hv;
                            best_open_r = rr;
                            best_open_c = cc;
                        }
                    }
                }
            }
        }

        const bool is_open_seed =
            (r == 0 || r == h - 1 || c == 0 || c == w - 1) ||
            (use_ocean_level && elevation[u] <= ocean_level);

        if (is_open_seed) {
            for (int32_t rv : nbr_roots) {
                if (!is_open[rv]) {
                    const int32_t nid = comp_node[rv];
                    tree.nodes[nid].h_spill = hu;
                    tree.nodes[nid].spill_type = DepressionSpillType::OPEN;
                    tree.nodes[nid].spill_r = r;
                    tree.nodes[nid].spill_c = c;
                    tree.nodes[nid].spill_out_r = r;
                    tree.nodes[nid].spill_out_c = c;
                }
            }
            int32_t root_u = u;
            for (int32_t rv : nbr_roots) {
                root_u = union_pair(root_u, rv);
            }
            is_open[root_u] = 1;
            comp_node[root_u] = -1;
            continue;
        }

        if (nbr_roots.empty()) {
            const int32_t fid = tree.flat_floor_id[u];
            int32_t nid = -1;
            if (fid >= 0 && floor_to_node[fid] >= 0) {
                nid = floor_to_node[fid];
                const int32_t root_u = union_pair(floor_root[fid], u);
                comp_node[root_u] = nid;
                is_open[root_u] = 0;
                floor_root[fid] = root_u;
            } else {
                nid = make_node(hu, {}, 0, 0, r, c, true);
                if (fid >= 0) {
                    floor_to_node[fid] = nid;
                    floor_root[fid] = u;
                }
                comp_node[u] = nid;
                is_open[u] = 0;
            }
            tree.nodes[nid].own_pixels.push_back(u);
            tree.nodes[nid].own_z.push_back(elevation[u]);
            tree.pixel_node[u] = nid;
            tree.pixel_leaf[u] = nid;
            continue;
        }

        open_roots.clear();
        closed_roots.clear();
        for (int32_t rv : nbr_roots) {
            if (is_open[rv]) open_roots.push_back(rv);
            else closed_roots.push_back(rv);
        }

        if (!open_roots.empty()) {
            const int32_t sout_r = has_open_nbr ? best_open_r : r;
            const int32_t sout_c = has_open_nbr ? best_open_c : c;
            unique_cids.clear();
            for (int32_t rv : closed_roots) {
                const int32_t nid = comp_node[rv];
                if (nid >= 0 && std::find(unique_cids.begin(), unique_cids.end(), nid) == unique_cids.end()) {
                    unique_cids.push_back(nid);
                    tree.nodes[nid].h_spill = hu;
                    tree.nodes[nid].spill_type = DepressionSpillType::OPEN;
                    tree.nodes[nid].spill_r = r;
                    tree.nodes[nid].spill_c = c;
                    tree.nodes[nid].spill_out_r = sout_r;
                    tree.nodes[nid].spill_out_c = sout_c;
                }
            }
            int32_t root_u = u;
            for (int32_t rv : nbr_roots) {
                root_u = union_pair(root_u, rv);
            }
            is_open[root_u] = 1;
            comp_node[root_u] = -1;
        } else {
            unique_cids.clear();
            for (int32_t rv : closed_roots) {
                const int32_t cid = comp_node[rv];
                if (std::find(unique_cids.begin(), unique_cids.end(), cid) == unique_cids.end()) {
                    unique_cids.push_back(cid);
                }
            }
            if (unique_cids.size() == 1) {
                const int32_t nid = unique_cids[0];
                int32_t root_u = u;
                for (int32_t rv : closed_roots) {
                    root_u = union_pair(root_u, rv);
                }
                comp_node[root_u] = nid;
                is_open[root_u] = 0;
                tree.nodes[nid].own_pixels.push_back(u);
                tree.nodes[nid].own_z.push_back(elevation[u]);
                tree.pixel_node[u] = nid;
                if (tree.nodes[nid].is_leaf) {
                    tree.pixel_leaf[u] = nid;
                }
            } else {
                std::vector<int32_t> child_ids;
                child_ids.reserve(unique_cids.size());
                int64_t base_A = 0;
                int64_t base_V = 0;
                for (int32_t cid : unique_cids) {
                    tree.nodes[cid].h_spill = hu;
                    tree.nodes[cid].spill_type = DepressionSpillType::SADDLE;
                    tree.nodes[cid].spill_r = r;
                    tree.nodes[cid].spill_c = c;
                    tree.nodes[cid].spill_out_r = r;
                    tree.nodes[cid].spill_out_c = c;
                    detail::build_node_curves(tree.nodes[cid]);
                    child_ids.push_back(cid);
                    base_A += tree.nodes[cid].A_spill;
                    base_V += tree.nodes[cid].V_exact_spill;
                }
                const int32_t mid = make_node(hu, child_ids, base_A, base_V, r, c, false);
                for (int32_t cid : child_ids) {
                    tree.nodes[cid].parent = mid;
                }
                int32_t root_u = u;
                for (int32_t rv : closed_roots) {
                    root_u = union_pair(root_u, rv);
                }
                comp_node[root_u] = mid;
                is_open[root_u] = 0;
                tree.nodes[mid].own_pixels.push_back(u);
                tree.nodes[mid].own_z.push_back(elevation[u]);
                tree.pixel_node[u] = mid;
            }
        }
    }

    for (auto& node : tree.nodes) {
        if (node.parent < 0) {
            detail::build_node_curves(node);
            tree.root_basins.push_back(node.id);
        }
    }

    if (detect_flat_lakes) {
        // Promote compact constant-elevation tie > 0 pools (hydro-flattened lakes) to zero-depth lake roots
        const int32_t min_max_tie = 10;
        std::vector<uint8_t> vis(static_cast<size_t>(N), 0);
        for (int32_t r0 = 1; r0 < h - 1; ++r0) {
            for (int32_t c0 = 1; c0 < w - 1; ++c0) {
                const int32_t s_idx = r0 * w + c0;
                if (vis[s_idx] || tree.open_terrace_dist[s_idx] <= 0 || tree.pixel_node[s_idx] >= 0) continue;
                if (use_ocean_level && elevation[s_idx] <= ocean_level) continue;

                const int32_t z0 = elevation[s_idx];
                std::deque<int32_t> fq;
                fq.push_back(s_idx);
                vis[s_idx] = 1;

                std::vector<int32_t> pts;
                int32_t n_low = 0;
                int32_t n_high = 0;
                int32_t max_t = 0;
                int32_t exit_r = -1, exit_c = -1;
                int32_t exit_out_r = -1, exit_out_c = -1;
                int32_t best_out_z = 0x7FFFFFFF;

                while (!fq.empty()) {
                    const int32_t u = fq.front();
                    fq.pop_front();
                    const int32_t r = u / w;
                    const int32_t c = u % w;
                    pts.push_back(u);
                    if (tree.open_terrace_dist[u] > max_t) {
                        max_t = tree.open_terrace_dist[u];
                    }
                    for (int k = 0; k < 8; ++k) {
                        const int32_t rr = r + detail::kNB8_R[k];
                        const int32_t cc = c + detail::kNB8_C[k];
                        if (rr < 0 || rr >= h || cc < 0 || cc >= w) continue;
                        const int32_t v = rr * w + cc;
                        const bool is_b = (rr == 0 || rr == h - 1 || cc == 0 || cc == w - 1) ||
                                          (use_ocean_level && elevation[v] <= ocean_level);
                        const bool v_tmask = !is_b && tree.open_terrace_dist[v] > 0 && tree.pixel_node[v] < 0;
                        if (elevation[v] == z0 && v_tmask && !vis[v]) {
                            vis[v] = 1;
                            fq.push_back(v);
                        } else if (elevation[v] < z0 || (is_b && elevation[v] <= z0)) {
                            n_low++;
                            if (elevation[v] < best_out_z) {
                                best_out_z = elevation[v];
                                exit_r = r;
                                exit_c = c;
                                exit_out_r = rr;
                                exit_out_c = cc;
                            }
                        } else if (elevation[v] > z0) {
                            n_high++;
                        }
                    }
                }

                const int32_t area = static_cast<int32_t>(pts.size());
                // n_low <= 0.05 * max(n_high, 1) and n_low <= 0.10 * area
                if (area >= min_flat_lake_cells &&
                    max_t >= min_max_tie &&
                    exit_r >= 0 &&
                    n_low * 20 <= std::max(n_high, 1) &&
                    n_low * 10 <= area) {
                    const int32_t nid = static_cast<int32_t>(tree.nodes.size());
                    DepressionNode nd;
                    nd.id = nid;
                    nd.is_leaf = true;
                    nd.is_surface_lake = true;
                    nd.h_floor = z0;
                    nd.h_spill = z0;
                    nd.base_A = 0;
                    nd.base_V = 0;
                    nd.seed_r = pts[0] / w;
                    nd.seed_c = pts[0] % w;
                    nd.parent = -1;
                    nd.spill_type = DepressionSpillType::OPEN;
                    nd.spill_r = exit_r;
                    nd.spill_c = exit_c;
                    nd.spill_out_r = exit_out_r;
                    nd.spill_out_c = exit_out_c;
                    nd.own_pixels = pts;
                    nd.own_z.assign(static_cast<size_t>(area), z0);
                    nd.n_cells = area;
                    detail::build_node_curves(nd);
                    tree.nodes.push_back(std::move(nd));
                    tree.root_basins.push_back(nid);
                    for (int32_t u : pts) {
                        tree.pixel_node[u] = nid;
                        tree.pixel_leaf[u] = nid;
                    }
                }
            }
        }
    }

    for (auto& node : tree.nodes) {
        if (node.is_leaf) {
            node.n_cells = static_cast<int32_t>(node.own_pixels.size());
        } else {
            int32_t cnt = static_cast<int32_t>(node.own_pixels.size());
            for (int32_t cid : node.children) {
                cnt += tree.nodes[cid].n_cells;
            }
            node.n_cells = cnt;
        }
    }

    return tree;
}

} // namespace Hydrology
