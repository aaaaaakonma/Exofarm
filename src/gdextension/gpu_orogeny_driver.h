#pragma once
// gdextension/gpu_orogeny_driver.h
//
// Godot 4.x RenderingDevice GLSL compute driver for ExoFarm's continuous
// tectonic / orogeny heightmap generation.

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rd_shader_file.hpp>
#include <godot_cpp/classes/rd_shader_spirv.hpp>
#include <godot_cpp/classes/rd_uniform.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "../core/tectonic_heightmap.h"
#include <vector>
#include <cstring>
#include <algorithm>

class GpuOrogenyDriver {
public:
    GpuOrogenyDriver() = default;
    ~GpuOrogenyDriver() { cleanup(); }

    bool initialize() {
        if (_initialized) return _ready;
        _initialized = true;

        godot::RenderingServer* rs = godot::RenderingServer::get_singleton();
        if (!rs) return false;

        _rd = rs->create_local_rendering_device();
        if (!_rd) {
            godot::UtilityFunctions::push_warning("GpuOrogenyDriver: create_local_rendering_device() returned null; using CPU fallback.");
            return false;
        }

        godot::ResourceLoader* rl = godot::ResourceLoader::get_singleton();
        if (!rl) { cleanup(); return false; }

        godot::Ref<godot::RDShaderFile> sf = rl->load("res://assets/shaders/orogeny_tectonics.glsl");
        if (sf.is_null()) {
            godot::UtilityFunctions::push_warning("GpuOrogenyDriver: Failed to load res://assets/shaders/orogeny_tectonics.glsl");
            cleanup();
            return false;
        }

        godot::Ref<godot::RDShaderSPIRV> spirv = sf->get_spirv();
        if (spirv.is_null()) { cleanup(); return false; }

        godot::String err = spirv->get_stage_compile_error(godot::RenderingDevice::SHADER_STAGE_COMPUTE);
        if (!err.is_empty()) {
            godot::UtilityFunctions::push_error("GpuOrogenyDriver compile error: " + err);
            cleanup();
            return false;
        }

        _shader = _rd->shader_create_from_spirv(spirv);
        if (!_shader.is_valid()) { cleanup(); return false; }
        _pipeline = _rd->compute_pipeline_create(_shader);
        if (!_pipeline.is_valid()) { cleanup(); return false; }

        _ready = true;
        return true;
    }

    void cleanup() {
        if (_rd) {
            if (_pipeline.is_valid()) { _rd->free_rid(_pipeline); _pipeline = godot::RID(); }
            if (_shader.is_valid()) { _rd->free_rid(_shader); _shader = godot::RID(); }
            memdelete(_rd);
            _rd = nullptr;
        }
        _ready = false;
    }

    bool generate_grid_gpu(
        const Tectonics::ContinuousTectonicHeightmap& tect,
        int32_t width, int32_t height, int64_t cell_size_fixed,
        std::vector<int32_t>& out_elevation,
        std::vector<Tectonics::TectonicSample>* out_samples = nullptr
    ) {
        if (!initialize() || !_rd) return false;
        if (width <= 0 || height <= 0) return false;

        const auto& coarse_raw = tect.get_coarse_nodes();
        const auto& fine_raw = tect.get_nodes();
        const auto& edges_raw = tect.get_macro_edges();
        if (edges_raw.empty()) return false;

        const auto& cfg = tect.get_config();
        const size_t total = static_cast<size_t>(width) * height;
        out_elevation.resize(total);
        if (out_samples) out_samples->resize(total);

        struct alignas(16) GpuNode {
            float pos_x, pos_y;
            float base_elevation;
            float crust_thickness;
            float crust_rigidity;
            float roughness;
            uint32_t id;
            int32_t plate_type;
        };

        struct alignas(16) GpuEdge {
            float v0_x, v0_y;
            float v1_x, v1_y;
            float normal_x, normal_y;
            float tangent_x, tangent_y;
            float length;
            float strike_phase;
            int32_t plate_a;
            int32_t plate_b;
            int32_t plate_type_a;
            int32_t plate_type_b;
            float convergence_rate;
            float shear_rate;
            float peak_uplift;
            float uplift_v0;
            float uplift_v1;
            float base_v0;
            float base_v1;
            int32_t boundary_type;
            float _pad0;
            float _pad1;
        };

        struct alignas(16) GpuSample {
            uint32_t primary_plate_id;
            uint32_t secondary_plate_id;
            int32_t primary_type;
            int32_t secondary_type;
            int32_t boundary_type;
            float dist_to_primary;
            float dist_to_boundary;
            float convergence_rate;
            float shear_rate;
            float elevation_base;
            float elevation_tectonic;
            float elevation_noise;
            float elevation_final;
            float _pad0, _pad1, _pad2;
        };

        auto fpx = [](int64_t v) -> float { return static_cast<float>(v) / 65536.0f; };

        const auto& coarse_src = !coarse_raw.empty() ? coarse_raw : fine_raw;
        std::vector<GpuNode> g_coarse(std::max<size_t>(1, coarse_src.size()));
        for (size_t i = 0; i < coarse_src.size(); ++i) {
            const auto& n = coarse_src[i];
            g_coarse[i] = {fpx(n.position.x), fpx(n.position.y), fpx(n.base_elevation),
                           fpx(n.crust_thickness), fpx(n.crust_rigidity), fpx(n.roughness),
                           n.id, static_cast<int32_t>(n.plate_type)};
        }

        std::vector<GpuNode> g_fine(std::max<size_t>(1, fine_raw.size()));
        for (size_t i = 0; i < fine_raw.size(); ++i) {
            const auto& n = fine_raw[i];
            g_fine[i] = {fpx(n.position.x), fpx(n.position.y), fpx(n.base_elevation),
                         fpx(n.crust_thickness), fpx(n.crust_rigidity), fpx(n.roughness),
                         n.id, static_cast<int32_t>(n.plate_type)};
        }

        std::vector<GpuEdge> g_edges(edges_raw.size());
        for (size_t i = 0; i < edges_raw.size(); ++i) {
            const auto& e = edges_raw[i];
            g_edges[i] = {
                fpx(e.v0.x), fpx(e.v0.y), fpx(e.v1.x), fpx(e.v1.y),
                fpx(e.normal.x), fpx(e.normal.y), fpx(e.tangent.x), fpx(e.tangent.y),
                fpx(e.length), fpx(e.strike_phase),
                e.plate_a, e.plate_b,
                static_cast<int32_t>(e.plate_type_a), static_cast<int32_t>(e.plate_type_b),
                fpx(e.convergence_rate), fpx(e.shear_rate),
                fpx(e.peak_uplift), fpx(e.uplift_v0), fpx(e.uplift_v1),
                fpx(e.base_v0), fpx(e.base_v1),
                static_cast<int32_t>(e.boundary_type), 0.0f, 0.0f
            };
        }

        struct {
            int32_t w, h, n_coarse, n_fine;
            int32_t n_edges;
            uint32_t seed_lo, seed_hi;
            int32_t noise_octaves;
            float cell_size, world_width, world_height, warp_scale;
            float warp_freq, margin_fraction, sea_floor_elev, fold_belt_base_width;
            float blend_range_scale, collision_uplift_scale, subduction_arc_scale, subduction_trench_scale;
            float rift_graben_scale, rift_shoulder_scale, mid_ocean_ridge_scale, mid_ocean_axial_scale;
            float shear_scarp_continental, shear_scarp_oceanic, coastal_boundary_elev, shelf_width;
            float shelf_depth, detail_noise_scale, noise_persistence, noise_lacunarity;
        } op{
            width, height,
            static_cast<int32_t>(coarse_src.size()),
            static_cast<int32_t>(fine_raw.size()),
            static_cast<int32_t>(edges_raw.size()),
            static_cast<uint32_t>(tect.get_seed() & 0xFFFFFFFFULL),
            static_cast<uint32_t>(tect.get_seed() >> 32),
            cfg.noise_octaves,
            fpx(cell_size_fixed), fpx(cfg.world_width), fpx(cfg.world_height), fpx(cfg.warp_scale),
            fpx(cfg.warp_frequency), fpx(cfg.margin_fraction), fpx(cfg.sea_floor_elevation), fpx(cfg.fold_belt_base_width),
            fpx(cfg.blend_range_scale), fpx(cfg.collision_uplift_scale), fpx(cfg.subduction_arc_scale), fpx(cfg.subduction_trench_scale),
            fpx(cfg.rift_graben_scale), fpx(cfg.rift_shoulder_scale), fpx(cfg.mid_ocean_ridge_scale), fpx(cfg.mid_ocean_axial_scale),
            fpx(cfg.shear_scarp_continental), fpx(cfg.shear_scarp_oceanic), fpx(cfg.coastal_boundary_elevation), fpx(cfg.shelf_width),
            fpx(cfg.shelf_depth), fpx(cfg.detail_noise_scale), fpx(cfg.noise_persistence), fpx(cfg.noise_lacunarity)
        };

        auto make_ssbo = [&](const void* data, size_t bytes) {
            godot::PackedByteArray pba;
            pba.resize(static_cast<int64_t>(bytes));
            if (data && bytes > 0) std::memcpy(pba.ptrw(), data, bytes);
            else pba.fill(0);
            return _rd->storage_buffer_create(static_cast<uint32_t>(bytes), pba);
        };

        godot::RID buf_coarse = make_ssbo(g_coarse.data(), g_coarse.size() * sizeof(GpuNode));
        godot::RID buf_fine = make_ssbo(g_fine.data(), g_fine.size() * sizeof(GpuNode));
        godot::RID buf_edges = make_ssbo(g_edges.data(), g_edges.size() * sizeof(GpuEdge));
        godot::RID buf_elev = make_ssbo(nullptr, total * sizeof(int32_t));
        godot::RID buf_samples = make_ssbo(nullptr, total * sizeof(GpuSample));

        godot::PackedByteArray ubo_bytes;
        ubo_bytes.resize(sizeof(op));
        std::memcpy(ubo_bytes.ptrw(), &op, sizeof(op));
        godot::RID buf_ubo = _rd->uniform_buffer_create(sizeof(op), ubo_bytes);

        auto make_u = [](godot::RenderingDevice::UniformType t, int b, godot::RID r) {
            godot::Ref<godot::RDUniform> u;
            u.instantiate();
            u->set_uniform_type(t);
            u->set_binding(b);
            u->add_id(r);
            return u;
        };

        godot::TypedArray<godot::RDUniform> s0, s1, s2;
        s0.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_coarse));
        s0.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_fine));
        s0.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 2, buf_edges));
        s1.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 0, buf_elev));
        s1.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, 1, buf_samples));
        s2.push_back(make_u(godot::RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER, 0, buf_ubo));

        godot::RID us0 = _rd->uniform_set_create(s0, _shader, 0);
        godot::RID us1 = _rd->uniform_set_create(s1, _shader, 1);
        godot::RID us2 = _rd->uniform_set_create(s2, _shader, 2);

        int64_t cl = _rd->compute_list_begin();
        _rd->compute_list_bind_compute_pipeline(cl, _pipeline);
        _rd->compute_list_bind_uniform_set(cl, us0, 0);
        _rd->compute_list_bind_uniform_set(cl, us1, 1);
        _rd->compute_list_bind_uniform_set(cl, us2, 2);
        _rd->compute_list_dispatch(cl, static_cast<uint32_t>((width + 15) / 16), static_cast<uint32_t>((height + 15) / 16), 1);
        _rd->compute_list_end();
        _rd->submit();
        _rd->sync();

        godot::PackedByteArray eb = _rd->buffer_get_data(buf_elev);
        if (eb.size() >= static_cast<int64_t>(total * sizeof(int32_t))) {
            std::memcpy(out_elevation.data(), eb.ptr(), total * sizeof(int32_t));
        }

        if (out_samples) {
            godot::PackedByteArray sb = _rd->buffer_get_data(buf_samples);
            if (sb.size() >= static_cast<int64_t>(total * sizeof(GpuSample))) {
                const GpuSample* sp = reinterpret_cast<const GpuSample*>(sb.ptr());
            auto to_fp = [](float v) -> int64_t { return static_cast<int64_t>(std::llround(v * 65536.0f)); };
            for (size_t i = 0; i < total; ++i) {
                auto& dst = (*out_samples)[i];
                const auto& src = sp[i];
                dst.primary_plate_id = src.primary_plate_id;
                dst.secondary_plate_id = src.secondary_plate_id;
                dst.primary_type = static_cast<Tectonics::PlateType>(src.primary_type);
                dst.secondary_type = static_cast<Tectonics::PlateType>(src.secondary_type);
                dst.boundary_type = static_cast<Tectonics::BoundaryType>(src.boundary_type);
                dst.dist_to_primary = to_fp(src.dist_to_primary);
                dst.dist_to_boundary = to_fp(src.dist_to_boundary);
                dst.convergence_rate = to_fp(src.convergence_rate);
                dst.shear_rate = to_fp(src.shear_rate);
                dst.elevation_base = to_fp(src.elevation_base);
                dst.elevation_tectonic = to_fp(src.elevation_tectonic);
                dst.elevation_noise = to_fp(src.elevation_noise);
                dst.elevation_final = to_fp(src.elevation_final);
            }
            }
        }

        _rd->free_rid(us0);
        _rd->free_rid(us1);
        _rd->free_rid(us2);
        _rd->free_rid(buf_coarse);
        _rd->free_rid(buf_fine);
        _rd->free_rid(buf_edges);
        _rd->free_rid(buf_elev);
        _rd->free_rid(buf_samples);
        _rd->free_rid(buf_ubo);
        return true;
    }

private:
    godot::RenderingDevice* _rd = nullptr;
    godot::RID _shader;
    godot::RID _pipeline;
    bool _initialized = false;
    bool _ready = false;
};
