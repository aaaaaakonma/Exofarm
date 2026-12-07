#pragma once
// gdextension/gpu_erosion_driver.h
//
// Godot 4.x RenderingDevice GLSL compute driver for ExoFarm's hybrid
// momentum- and lake-coupled eroder. Uses integer fixed-point atomicAdd
// on Vulkan 1.0+ local RenderingDevice, with automatic fallback if unavailable.

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rd_shader_file.hpp>
#include <godot_cpp/classes/rd_shader_spirv.hpp>
#include <godot_cpp/classes/rd_uniform.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "../core/dem_erosion.h"
#include <vector>
#include <cstring>
#include <algorithm>
#include <cmath>

class GpuErosionDriver {
public:
    GpuErosionDriver() = default;
    ~GpuErosionDriver() { cleanup(); }

    bool initialize() {
        if (_initialized) return _ready;
        _initialized = true;

        godot::RenderingServer* rs = godot::RenderingServer::get_singleton();
        if (!rs) return false;

        _rd = rs->create_local_rendering_device();
        if (!_rd) {
            godot::UtilityFunctions::push_warning("GpuErosionDriver: create_local_rendering_device() returned null; using CPU fallback.");
            return false;
        }

        if (!compile_shader("res://assets/shaders/erosion_hydro_update.glsl", _sh_hydro, _pl_hydro) ||
            !compile_shader("res://assets/shaders/erosion_transport.glsl", _sh_transport, _pl_transport) ||
            !compile_shader("res://assets/shaders/erosion_particles.glsl", _sh_particles, _pl_particles)) {
            cleanup();
            return false;
        }

        _ready = true;
        return true;
    }

    bool is_ready() const { return _ready; }

    void cleanup() {
        if (_rd) {
            auto free_if = [&](godot::RID& r) {
                if (r.is_valid()) {
                    _rd->free_rid(r);
                    r = godot::RID();
                }
            };
            free_if(_pl_hydro);
            free_if(_sh_hydro);
            free_if(_pl_transport);
            free_if(_sh_transport);
            free_if(_pl_particles);
            free_if(_sh_particles);
            memdelete(_rd);
            _rd = nullptr;
        }
        _ready = false;
    }

    bool run_hybrid_eroder_gpu(
        std::vector<int32_t>& elevation,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        const Erosion::StagedErosionConfig& cfg,
        std::vector<int32_t>* out_sediment = nullptr,
        Erosion::StagedErosionStats* out_stats = nullptr
    ) {
        if (!initialize() || !_rd) return false;
        if (w <= 2 || h <= 2 || elevation.size() != static_cast<size_t>(w) * h) return false;

        const size_t n_cells = static_cast<size_t>(w) * h;
        const float dx_m = (cell_size_fixed > 0) ? (static_cast<float>(cell_size_fixed) / 65536.0f) : 1.0f;
        if (out_sediment) out_sediment->assign(n_cells, 0);
        if (out_stats) *out_stats = Erosion::StagedErosionStats{};

        if (cfg.apply_coastal && cfg.coastal_iterations > 0) {
            const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
            Erosion::apply_wave_cage_coastal_erosion(elevation, w, h, cs, cfg.coastal_iterations, cfg.coastal_strength);
        }

        const int32_t total_droplets = cfg.apply_droplets ? std::max(0, cfg.droplet.droplet_count) : 0;
        if (total_droplets <= 0) {
            if (cfg.talus_iterations > 0) {
                const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
                Erosion::apply_talus_relaxation(elevation, w, h, cfg.talus_threshold, std::min(cfg.talus_iterations, 2), cs);
            }
            return true;
        }

        const int32_t n_epochs = std::max(1, cfg.coupled_epochs);
        const int32_t batches_per_epoch = 8;
        const int32_t total_batches = n_epochs * batches_per_epoch;
        const int32_t batch_size = std::max(1, total_droplets / total_batches);
        const int32_t max_particle_steps = 2 * (w + h);

        const float ema_beta = 0.25f;
        const float sample_ratio = 0.5f;
        const float K_cap = 0.03f;
        const float m_q = static_cast<float>(cfg.droplet.q_capacity_exp) / 65536.0f;
        const float m_er = static_cast<float>(cfg.droplet.q_erosion_exp) / 65536.0f;
        const float shear_weight = 0.25f;
        const float min_slope = 0.005f;
        const float erode_rate = 0.25f;
        const float dep_rate = 0.15f;
        const float max_erode_step = 0.04f;
        const float flux_scale = 4096.0f;

        // Persistent per-cell GPU buffers
        struct alignas(16) Vec4f { float x, y, z, w; };
        struct alignas(16) IVec4i { int32_t x, y, z, w; };

        std::vector<Vec4f> init_vhq(n_cells, {0.0f, 0.0f, 0.01f, 0.0f});
        godot::RID buf_elev = create_ssbo(elevation.data(), n_cells * sizeof(int32_t));
        godot::RID buf_zeff = create_ssbo_empty(n_cells * sizeof(float));
        godot::RID buf_mfdd8 = create_ssbo_empty(n_cells * sizeof(Vec4f));
        godot::RID buf_masks = create_ssbo_empty(n_cells * sizeof(IVec4i));
        godot::RID buf_vhq = create_ssbo(init_vhq.data(), n_cells * sizeof(Vec4f));
        godot::RID buf_aux = create_ssbo_empty(n_cells * sizeof(Vec4f));
        godot::RID buf_er = create_ssbo_empty(n_cells * sizeof(Vec4f));
        godot::RID buf_phi_vel = create_ssbo_empty(n_cells * 2 * sizeof(float));
        godot::RID buf_phi_depth = create_ssbo_empty(n_cells * sizeof(float));
        godot::RID buf_flux_x = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_flux_y = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_land_all = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_land_er = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_pit_sed = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_out_sed = create_ssbo_empty(n_cells * sizeof(int32_t));
        godot::RID buf_stats = create_ssbo_empty(4 * sizeof(int32_t));

        godot::RID ubo_hydro = create_ubo(48);
        godot::RID ubo_transport = create_ubo(48);
        godot::RID ubo_particles = create_ubo(64);

        godot::RID buf_basin_lut;
        godot::RID buf_basin_spill;
        godot::RID buf_basin_parent;
        godot::RID buf_basin_sed;

        auto free_basin_bufs = [&]() {
            auto f = [&](godot::RID& r) { if (r.is_valid()) { _rd->free_rid(r); r = godot::RID(); } };
            f(buf_basin_lut);
            f(buf_basin_spill);
            f(buf_basin_parent);
            f(buf_basin_sed);
        };

        auto make_uniform = [](godot::RenderingDevice::UniformType type, int binding, godot::RID rid) {
            godot::Ref<godot::RDUniform> u;
            u.instantiate();
            u->set_uniform_type(type);
            u->set_binding(binding);
            u->add_id(rid);
            return u;
        };

        const int32_t baselevel_fp = 0; // 16.16 fixed-point sea_level / baselevel

        for (int32_t epoch = 0; epoch < n_epochs; ++epoch) {
            Erosion::HybridHydroSnapshot hydro;
            std::vector<uint8_t> erodible_mask(n_cells, 0);
            std::vector<int32_t> land_all;
            std::vector<int32_t> land_erodible;
            int32_t n_basins = 0;
            int32_t alloc_basins = 1;
            std::vector<Vec4f> basin_lut;
            std::vector<Vec4f> basin_spill;
            std::vector<int32_t> basin_parent;
            std::vector<uint8_t> basin_full;

            auto upload_hydro_snapshot = [&](uint64_t snap_seed) -> bool {
                hydro = Erosion::build_hybrid_hydro_snapshot(
                    elevation, w, h, cfg.aridity_k, cfg.brune_c, snap_seed, true
                );

                erodible_mask.assign(n_cells, 0);
                land_all.clear();
                land_erodible.clear();
                land_all.reserve(n_cells);
                land_erodible.reserve(n_cells);

                std::vector<float> z_eff_f(n_cells);
                std::vector<Vec4f> mfd_d8_f(n_cells);
                std::vector<IVec4i> masks_i(n_cells);

                for (int32_t r = 0; r < h; ++r) {
                    for (int32_t c = 0; c < w; ++c) {
                        const size_t idx = static_cast<size_t>(r) * w + c;
                        const bool is_interior = (r > 0 && r < h - 1 && c > 0 && c < w - 1);
                        const bool is_er = is_interior && !hydro.outlet_mask[idx];
                        erodible_mask[idx] = is_er ? 1 : 0;
                        if (!hydro.outlet_mask[idx]) land_all.push_back(static_cast<int32_t>(idx));
                        if (is_er) land_erodible.push_back(static_cast<int32_t>(idx));

                        z_eff_f[idx] = static_cast<float>(hydro.surface.z_micro[idx]) / 16777216.0f;
                        mfd_d8_f[idx] = {
                            static_cast<float>(hydro.vx_eff[idx]) / 65536.0f,
                            static_cast<float>(hydro.vy_eff[idx]) / 65536.0f,
                            static_cast<float>(hydro.d8x_eff[idx]) / 65536.0f,
                            static_cast<float>(hydro.d8y_eff[idx]) / 65536.0f
                        };
                        masks_i[idx] = {
                            hydro.outlet_mask[idx] ? 1 : 0,
                            hydro.surface.sink_basin[idx],
                            hydro.surface.spill_mask_id[idx],
                            is_er ? 1 : 0
                        };
                    }
                }
                if (land_erodible.empty()) return false;

                update_buffer(buf_elev, elevation.data(), n_cells * sizeof(int32_t));
                update_buffer(buf_zeff, z_eff_f.data(), n_cells * sizeof(float));
                update_buffer(buf_mfdd8, mfd_d8_f.data(), n_cells * sizeof(Vec4f));
                update_buffer(buf_masks, masks_i.data(), n_cells * sizeof(IVec4i));
                if (!land_all.empty()) update_buffer(buf_land_all, land_all.data(), land_all.size() * sizeof(int32_t));
                update_buffer(buf_land_er, land_erodible.data(), land_erodible.size() * sizeof(int32_t));

                n_basins = static_cast<int32_t>(hydro.tree.nodes.size());
                alloc_basins = std::max(1, n_basins);
                basin_lut.assign(alloc_basins, {0.0f, 1.0f, 0.0f, 0.0f});
                basin_spill.assign(alloc_basins, {0.0f, 0.0f, -1.0f, -1.0f});
                basin_parent.assign(alloc_basins, -1);
                basin_full.assign(alloc_basins, 0);

                for (int32_t nid = 0; nid < n_basins; ++nid) {
                    basin_lut[nid] = {
                        static_cast<float>(hydro.basin_h_spill[nid]) / 65536.0f,
                        static_cast<float>(hydro.basin_alpha[nid]) / 65536.0f,
                        static_cast<float>(hydro.basin_eta_trap[nid]) / 65536.0f,
                        0.0f
                    };
                    basin_spill[nid] = {
                        static_cast<float>(hydro.basin_spill_x[nid]) / 65536.0f,
                        static_cast<float>(hydro.basin_spill_y[nid]) / 65536.0f,
                        static_cast<float>(hydro.basin_spill_rc_r[nid]),
                        static_cast<float>(hydro.basin_spill_rc_c[nid])
                    };
                    basin_parent[nid] = hydro.tree.nodes[nid].parent;
                }

                free_basin_bufs();
                buf_basin_lut = create_ssbo(basin_lut.data(), alloc_basins * sizeof(Vec4f));
                buf_basin_spill = create_ssbo(basin_spill.data(), alloc_basins * sizeof(Vec4f));
                buf_basin_parent = create_ssbo(basin_parent.data(), alloc_basins * sizeof(int32_t));
                buf_basin_sed = create_ssbo_empty(alloc_basins * sizeof(int32_t));
                return true;
            };

            if (!upload_hydro_snapshot(static_cast<uint64_t>(cfg.droplet.seed) + static_cast<uint64_t>(epoch))) {
                break;
            }
            buf_basin_parent = create_ssbo(basin_parent.data(), alloc_basins * sizeof(int32_t));
            buf_basin_sed = create_ssbo_empty(alloc_basins * sizeof(int32_t));

            auto run_transport_gpu = [&](int32_t is_vec, float v_floor, uint32_t seed_val) {
                const int32_t n_land = static_cast<int32_t>(land_all.size());
                const int32_t n_samples = std::max(1, static_cast<int32_t>(std::lround(static_cast<double>(n_land) * sample_ratio)));
                godot::RID out_phi_rid = is_vec ? buf_phi_vel : buf_phi_depth;

                auto dispatch_mode = [&](int32_t mode, uint32_t count) {
                    struct {
                        int32_t w, h, mode, is_vec;
                        int32_t n_land, n_samples;
                        uint32_t seed;
                        float dx_m;
                        float v_floor;
                        int32_t maxsteps;
                        float flux_scale;
                        float _pad0;
                    } tp{w, h, mode, is_vec, n_land, n_samples, seed_val, dx_m, v_floor, max_particle_steps, flux_scale, 0.0f};
                    update_buffer(ubo_transport, &tp, sizeof(tp));

                    godot::TypedArray<godot::RDUniform> s0, s1, s2;
                    s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_elev));
                    s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_mfdd8));
                    s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_masks));
                    s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_vhq));
                    s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_aux));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_flux_x));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_flux_y));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, out_phi_rid));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 3, buf_basin_lut));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 4, buf_basin_spill));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 5, buf_land_all));
                    s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER, 6, ubo_transport));

                    godot::RID us0 = _rd->uniform_set_create(s0, _sh_transport, 0);
                    godot::RID us1 = _rd->uniform_set_create(s1, _sh_transport, 1);
                    godot::RID us2 = _rd->uniform_set_create(s2, _sh_transport, 2);

                    int64_t cl = _rd->compute_list_begin();
                    _rd->compute_list_bind_compute_pipeline(cl, _pl_transport);
                    _rd->compute_list_bind_uniform_set(cl, us0, 0);
                    _rd->compute_list_bind_uniform_set(cl, us1, 1);
                    _rd->compute_list_bind_uniform_set(cl, us2, 2);
                    _rd->compute_list_dispatch(cl, (count + 63u) / 64u, 1, 1);
                    _rd->compute_list_end();
                    _rd->submit();
                    _rd->sync();

                    _rd->free_rid(us0);
                    _rd->free_rid(us1);
                    _rd->free_rid(us2);
                };

                dispatch_mode(0, static_cast<uint32_t>(n_cells));
                dispatch_mode(1, static_cast<uint32_t>(n_samples));
                dispatch_mode(2, static_cast<uint32_t>(n_cells));
            };

            auto run_hydro_stage = [&](int32_t stage, int32_t bootstrap, float beta_val, float tau_ref_val) {
                struct {
                    int32_t w, h, stage, bootstrap;
                    float dx_m, ema_beta, m_q, m_er;
                    float tau_ref, _p0, _p1, _p2;
                } hp{w, h, stage, bootstrap, dx_m, beta_val, m_q, m_er, tau_ref_val, 0.0f, 0.0f, 0.0f};
                update_buffer(ubo_hydro, &hp, sizeof(hp));

                godot::TypedArray<godot::RDUniform> s0, s1, s2;
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_zeff));
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_mfdd8));
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_masks));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_vhq));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_aux));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_er));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 3, buf_phi_vel));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 4, buf_phi_depth));
                s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER, 0, ubo_hydro));

                godot::RID us0 = _rd->uniform_set_create(s0, _sh_hydro, 0);
                godot::RID us1 = _rd->uniform_set_create(s1, _sh_hydro, 1);
                godot::RID us2 = _rd->uniform_set_create(s2, _sh_hydro, 2);

                int64_t cl = _rd->compute_list_begin();
                _rd->compute_list_bind_compute_pipeline(cl, _pl_hydro);
                _rd->compute_list_bind_uniform_set(cl, us0, 0);
                _rd->compute_list_bind_uniform_set(cl, us1, 1);
                _rd->compute_list_bind_uniform_set(cl, us2, 2);
                _rd->compute_list_dispatch(cl, static_cast<uint32_t>((w + 15) / 16), static_cast<uint32_t>((h + 15) / 16), 1);
                _rd->compute_list_end();
                _rd->submit();
                _rd->sync();

                _rd->free_rid(us0);
                _rd->free_rid(us1);
                _rd->free_rid(us2);
            };

            auto run_hydro_step = [&](float beta_val, int32_t is_bootstrap, uint32_t seed_val) {
                run_hydro_stage(0, is_bootstrap, beta_val, 1.0f);
                run_transport_gpu(1, 0.01f, seed_val);
                run_hydro_stage(1, is_bootstrap, beta_val, 1.0f);
                run_transport_gpu(0, 0.1f, seed_val + 1000u);
                run_hydro_stage(2, is_bootstrap, beta_val, 1.0f);
            };

            float tau_ref = 1.0f;
            const int32_t n_warmup = (epoch == 0) ? 2 : 1;
            for (int32_t wi = 0; wi < n_warmup; ++wi) {
                const float beta_w = (epoch == 0 && wi == 0) ? 0.5f : ema_beta;
                const int32_t boot = (epoch == 0 && wi == 0) ? 1 : 0;
                run_hydro_step(beta_w, boot, static_cast<uint32_t>(cfg.droplet.seed + epoch * 100 + wi * 10));
            }

            // Compute 75th percentile tau_ref from buf_er
            {
                godot::PackedByteArray er_bytes = _rd->buffer_get_data(buf_er);
                const Vec4f* er_ptr = reinterpret_cast<const Vec4f*>(er_bytes.ptr());
                std::vector<float> taus;
                taus.reserve(land_erodible.size());
                for (int32_t u : land_erodible) taus.push_back(er_ptr[u].w);
                if (!taus.empty()) {
                    std::sort(taus.begin(), taus.end());
                    tau_ref = std::max(1e-6f, taus[(taus.size() * 3) / 4]);
                }
            }
            run_hydro_stage(3, 0, ema_beta, tau_ref);

            bool need_hydro_refresh = false;
            int32_t mid_hydro_rebuilds = 0;

            for (int32_t b_idx = 0; b_idx < batches_per_epoch; ++b_idx) {
                if (need_hydro_refresh && mid_hydro_rebuilds < 2) {
                    if (!upload_hydro_snapshot(static_cast<uint64_t>(cfg.droplet.seed) + static_cast<uint64_t>(epoch) * 1000 + static_cast<uint64_t>(b_idx))) {
                        break;
                    }
                    need_hydro_refresh = false;
                    mid_hydro_rebuilds++;
                    run_hydro_step(ema_beta, 0, static_cast<uint32_t>(cfg.droplet.seed + epoch * 100 + b_idx));
                    run_hydro_stage(3, 0, ema_beta, tau_ref);
                } else if (b_idx > 0 && (b_idx % 4 == 0)) {
                    need_hydro_refresh = false;
                    run_hydro_step(ema_beta, 0, static_cast<uint32_t>(cfg.droplet.seed + epoch * 100 + b_idx));
                    run_hydro_stage(3, 0, ema_beta, tau_ref);
                }

                // Clear per-batch atomic buffers
                std::vector<int32_t> zero_cells(n_cells, 0);
                std::vector<int32_t> zero_basins(alloc_basins, 0);
                std::vector<int32_t> zero_stats(4, 0);
                update_buffer(buf_pit_sed, zero_cells.data(), n_cells * sizeof(int32_t));
                update_buffer(buf_basin_sed, zero_basins.data(), alloc_basins * sizeof(int32_t));
                update_buffer(buf_stats, zero_stats.data(), 4 * sizeof(int32_t));

                struct {
                    int32_t w, h, n_erodible, batch_size;
                    int32_t n_basins, max_steps;
                    uint32_t seed;
                    int32_t record_out_sed;
                    float dx_m, K_cap, shear_weight, min_slope;
                    float erode_rate, dep_rate, max_erode_step;
                    int32_t baselevel_fp;
                } pp{
                    w, h, static_cast<int32_t>(land_erodible.size()), batch_size,
                    n_basins, max_particle_steps,
                    static_cast<uint32_t>(cfg.droplet.seed + epoch * 10000 + b_idx * 131),
                    out_sediment ? 1 : 0,
                    dx_m, K_cap, shear_weight, min_slope,
                    erode_rate, dep_rate, max_erode_step, baselevel_fp
                };
                update_buffer(ubo_particles, &pp, sizeof(pp));

                godot::TypedArray<godot::RDUniform> s0, s1, s2, s3;
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_elev));
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_mfdd8));
                s0.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_masks));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_vhq));
                s1.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_er));
                s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_basin_lut));
                s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_basin_spill));
                s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_basin_parent));
                s2.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 3, buf_land_er));
                s3.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_basin_sed));
                s3.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_pit_sed));
                s3.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_out_sed));
                s3.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 3, buf_stats));
                s3.push_back(make_uniform(godot::RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER, 4, ubo_particles));

                godot::RID us0 = _rd->uniform_set_create(s0, _sh_particles, 0);
                godot::RID us1 = _rd->uniform_set_create(s1, _sh_particles, 1);
                godot::RID us2 = _rd->uniform_set_create(s2, _sh_particles, 2);
                godot::RID us3 = _rd->uniform_set_create(s3, _sh_particles, 3);

                int64_t cl = _rd->compute_list_begin();
                _rd->compute_list_bind_compute_pipeline(cl, _pl_particles);
                _rd->compute_list_bind_uniform_set(cl, us0, 0);
                _rd->compute_list_bind_uniform_set(cl, us1, 1);
                _rd->compute_list_bind_uniform_set(cl, us2, 2);
                _rd->compute_list_bind_uniform_set(cl, us3, 3);
                _rd->compute_list_dispatch(cl, static_cast<uint32_t>((batch_size + 63) / 64), 1, 1);
                _rd->compute_list_end();
                _rd->submit();
                _rd->sync();

                _rd->free_rid(us0);
                _rd->free_rid(us1);
                _rd->free_rid(us2);
                _rd->free_rid(us3);

                // Readback elevation, basin_sed_pool, pit_sed, stats
                {
                    godot::PackedByteArray eb = _rd->buffer_get_data(buf_elev);
                    std::memcpy(elevation.data(), eb.ptr(), n_cells * sizeof(int32_t));
                }
                std::vector<int64_t> basin_sed_pool(alloc_basins, 0);
                {
                    godot::PackedByteArray bsb = _rd->buffer_get_data(buf_basin_sed);
                    const int32_t* p = reinterpret_cast<const int32_t*>(bsb.ptr());
                    for (int32_t i = 0; i < alloc_basins; ++i) basin_sed_pool[i] = p[i];
                }
                {
                    godot::PackedByteArray psb = _rd->buffer_get_data(buf_pit_sed);
                    const int32_t* p = reinterpret_cast<const int32_t*>(psb.ptr());
                    for (int32_t r = 0; r < h; ++r) {
                        for (int32_t c = 0; c < w; ++c) {
                            const int32_t u = r * w + c;
                            if (p[u] > 0) {
                                Erosion::deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, r, c, p[u]);
                                if (out_stats) out_stats->hillslope_deposited += p[u];
                            }
                        }
                    }
                }
                if (out_stats) {
                    godot::PackedByteArray sb = _rd->buffer_get_data(buf_stats);
                    const int32_t* sp = reinterpret_cast<const int32_t*>(sb.ptr());
                    out_stats->eroded_volume += sp[0];
                    out_stats->hillslope_deposited += sp[1];
                    out_stats->coastal_deposited += sp[2];
                    out_stats->exited_sediment += sp[3];
                }

                // CPU horizontal lake-floor aggradation (2-pass with parent-lake routing & coastal overflow)
                std::vector<int64_t> ov_by_nid;
                std::vector<uint8_t> full_nids;
                const int64_t l_dep = Erosion::deposit_lake_pool_horizontal(elevation, hydro, basin_sed_pool, ov_by_nid, full_nids);
                if (out_stats) out_stats->lake_deposited += l_dep;
                bool lut_dirty = false;
                for (int32_t nid = 0; nid < n_basins; ++nid) {
                    if (full_nids[nid] && !basin_full[nid]) {
                        basin_full[nid] = 1;
                        basin_lut[nid].w = 1.0f;
                        lut_dirty = true;
                        if (hydro.basin_pixels[nid].size() >= 8) need_hydro_refresh = true;
                    }
                }

                auto find_unfilled = [&](int32_t nid_start) -> int32_t {
                    int32_t cur = nid_start;
                    while (cur >= 0) {
                        if (cur < n_basins && !basin_full[cur] && !hydro.basin_pixels[cur].empty()) return cur;
                        cur = hydro.tree.nodes[cur].parent;
                    }
                    return -1;
                };
                auto deposit_overflow_at_spill = [&](int32_t sr, int32_t sc, int64_t ov) {
                    if (ov <= 0) return;
                    if (sr > 0 && sr < h - 1 && sc > 0 && sc < w - 1 && !hydro.outlet_mask[sr * w + sc]) {
                        Erosion::deposit_pit_fill_neighborhood(elevation, w, h, erodible_mask, sr, sc, ov);
                        if (out_stats) out_stats->hillslope_deposited += ov;
                    } else {
                        const int32_t su = sr * w + sc;
                        if (sr >= 0 && sr < h && sc >= 0 && sc < w && hydro.outlet_mask[su] && elevation[su] < baselevel_fp) {
                            const int64_t hr = static_cast<int64_t>(baselevel_fp) - elevation[su];
                            const int64_t d_c = std::min(ov, hr);
                            if (d_c > 0) {
                                elevation[su] += static_cast<int32_t>(d_c);
                                if (out_stats) out_stats->coastal_deposited += d_c;
                                ov -= d_c;
                            }
                        }
                        if (out_stats) out_stats->exited_sediment += ov;
                    }
                };

                std::vector<int64_t> parent_pool(alloc_basins, 0);
                bool has_parent_pool = false;
                for (int32_t nid_o = 0; nid_o < n_basins; ++nid_o) {
                    const int64_t ov = ov_by_nid[nid_o];
                    if (ov <= 0) continue;
                    const int32_t anc = find_unfilled(hydro.tree.nodes[nid_o].parent);
                    if (anc >= 0) {
                        parent_pool[anc] += ov;
                        has_parent_pool = true;
                    } else {
                        deposit_overflow_at_spill(hydro.basin_spill_rc_r[nid_o], hydro.basin_spill_rc_c[nid_o], ov);
                    }
                }
                if (has_parent_pool) {
                    std::vector<int64_t> p_ov;
                    std::vector<uint8_t> p_full;
                    const int64_t p_dep = Erosion::deposit_lake_pool_horizontal(elevation, hydro, parent_pool, p_ov, p_full);
                    if (out_stats) out_stats->lake_deposited += p_dep;
                    for (int32_t nid = 0; nid < n_basins; ++nid) {
                        if (p_full[nid] && !basin_full[nid]) {
                            basin_full[nid] = 1;
                            basin_lut[nid].w = 1.0f;
                            lut_dirty = true;
                            if (hydro.basin_pixels[nid].size() >= 8) need_hydro_refresh = true;
                        }
                    }
                    for (int32_t nid_po = 0; nid_po < n_basins; ++nid_po) {
                        if (p_ov[nid_po] > 0) {
                            deposit_overflow_at_spill(hydro.basin_spill_rc_r[nid_po], hydro.basin_spill_rc_c[nid_po], p_ov[nid_po]);
                        }
                    }
                }
                if (lut_dirty) {
                    update_buffer(buf_basin_lut, basin_lut.data(), alloc_basins * sizeof(Vec4f));
                }

                // Upload updated elevation for next batch
                update_buffer(buf_elev, elevation.data(), n_cells * sizeof(int32_t));
            }
        }

        if (out_sediment) {
            godot::PackedByteArray osb = _rd->buffer_get_data(buf_out_sed);
            std::memcpy(out_sediment->data(), osb.ptr(), n_cells * sizeof(int32_t));
        }

        free_basin_bufs();
        auto free_rid = [&](godot::RID& r) { if (r.is_valid()) { _rd->free_rid(r); r = godot::RID(); } };
        free_rid(buf_elev);
        free_rid(buf_zeff);
        free_rid(buf_mfdd8);
        free_rid(buf_masks);
        free_rid(buf_vhq);
        free_rid(buf_aux);
        free_rid(buf_er);
        free_rid(buf_phi_vel);
        free_rid(buf_phi_depth);
        free_rid(buf_flux_x);
        free_rid(buf_flux_y);
        free_rid(buf_land_all);
        free_rid(buf_land_er);
        free_rid(buf_pit_sed);
        free_rid(buf_out_sed);
        free_rid(buf_stats);
        free_rid(ubo_hydro);
        free_rid(ubo_transport);
        free_rid(ubo_particles);

        if (cfg.talus_iterations > 0) {
            const int64_t cs = (cell_size_fixed > 0) ? cell_size_fixed : ONE;
            Erosion::apply_talus_relaxation(elevation, w, h, cfg.talus_threshold, std::min(cfg.talus_iterations, 2), cs);
        }
        if (out_stats) {
            out_stats->equilibrium_droplets = total_droplets;
        }
        return true;
    }

private:
    godot::RenderingDevice* _rd = nullptr;
    godot::RID _sh_hydro, _pl_hydro;
    godot::RID _sh_transport, _pl_transport;
    godot::RID _sh_particles, _pl_particles;
    bool _initialized = false;
    bool _ready = false;

    bool compile_shader(const char* path, godot::RID& out_shader, godot::RID& out_pipeline) {
        godot::ResourceLoader* rl = godot::ResourceLoader::get_singleton();
        if (!rl) return false;
        godot::Ref<godot::RDShaderFile> sf = rl->load(path);
        if (sf.is_null()) {
            godot::UtilityFunctions::push_warning(godot::String("GpuErosionDriver: Failed to load shader: ") + path);
            return false;
        }
        godot::Ref<godot::RDShaderSPIRV> spirv = sf->get_spirv();
        if (spirv.is_null()) return false;
        godot::String err = spirv->get_stage_compile_error(godot::RenderingDevice::SHADER_STAGE_COMPUTE);
        if (!err.is_empty()) {
            godot::UtilityFunctions::push_error(godot::String("GpuErosionDriver compile error in ") + path + ": " + err);
            return false;
        }
        out_shader = _rd->shader_create_from_spirv(spirv);
        if (!out_shader.is_valid()) return false;
        out_pipeline = _rd->compute_pipeline_create(out_shader);
        return out_pipeline.is_valid();
    }

    godot::RID create_ssbo(const void* data, size_t size_bytes) {
        godot::PackedByteArray pba;
        pba.resize(static_cast<int64_t>(size_bytes));
        if (data && size_bytes > 0) std::memcpy(pba.ptrw(), data, size_bytes);
        return _rd->storage_buffer_create(static_cast<uint32_t>(size_bytes), pba);
    }

    godot::RID create_ssbo_empty(size_t size_bytes) {
        godot::PackedByteArray pba;
        pba.resize(static_cast<int64_t>(size_bytes));
        pba.fill(0);
        return _rd->storage_buffer_create(static_cast<uint32_t>(size_bytes), pba);
    }

    godot::RID create_ubo(size_t size_bytes) {
        godot::PackedByteArray pba;
        pba.resize(static_cast<int64_t>(size_bytes));
        pba.fill(0);
        return _rd->uniform_buffer_create(static_cast<uint32_t>(size_bytes), pba);
    }

    void update_buffer(godot::RID rid, const void* data, size_t size_bytes) {
        if (!rid.is_valid() || !data || size_bytes == 0) return;
        godot::PackedByteArray pba;
        pba.resize(static_cast<int64_t>(size_bytes));
        std::memcpy(pba.ptrw(), data, size_bytes);
        _rd->buffer_update(rid, 0, static_cast<uint32_t>(size_bytes), pba);
    }
};
