#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "src/core/tectonic_heightmap.h"

namespace {

void print_usage(const char* prog) {
    std::cout << "Usage: " << prog << " --out <path.raw> [options]\n"
              << "Exports pre-eroded raw tectonic orogeny grid as little-endian int32 (16.16 fixed-point meters).\n"
              << "Options:\n"
              << "  --out <path>                   Output raw int32 file path (required)\n"
              << "  --seed <uint64>                Random seed (default: 1337)\n"
              << "  --width <int>                  Grid width in cells (default: 512)\n"
              << "  --height <int>                 Grid height in cells (default: 512)\n"
              << "  --cell-size <double>           Cell spacing in meters (default: 2.0)\n"
              << "  --num-plates <int>             Coarse tectonic plate count (default: 16)\n"
              << "  --num-fine-plates <int>        Fine retessellation node count (default: 0)\n"
              << "  --continent-chance <double>    Continent chance pct or [0,1] (default: 100)\n"
              << "  --island-arc-chance <double>   Island arc chance pct or [0,1] (default: 0)\n"
              << "  --center-bias <double>         Plate velocity center bias [-1,1] (default: 0.0)\n"
              << "  --velocity-min <double>        Min plate velocity (default: ~0.0915)\n"
              << "  --velocity-max <double>        Max plate velocity (default: ~0.3662)\n"
              << "  --warp-scale <double>          Domain warp scale in meters (default: 32.0)\n"
              << "  --warp-frequency <int64>       Domain warp frequency (default: 800)\n"
              << "  --collision-uplift <double>    Collision uplift scale in meters (default: 54.0)\n"
              << "  --subduction-arc <double>      Subduction arc scale in meters (default: 32.0)\n"
              << "  --subduction-trench <double>   Subduction trench scale in meters (default: 24.0)\n"
              << "  --fold-belt-width <double>     Fold belt base width in meters (default: 44.0)\n"
              << "  --rift-graben <double>         Rift graben depth in meters (default: 22.0)\n"
              << "  --rift-shoulder <double>       Rift shoulder height in meters (default: 12.0)\n"
              << "  --continental-base <double>    Continental base elevation in meters (default: 8.0)\n"
              << "  --oceanic-base <double>        Oceanic base elevation in meters (default: -36.0)\n"
              << "  --island-arc-base <double>     Island arc base elevation in meters (default: -10.0)\n"
              << "  --coastal-boundary <double>    Coastal boundary elevation in meters (default: 2.5)\n"
              << "  --shelf-width <double>         Shelf width in meters (default: 36.0)\n"
              << "  --shelf-depth <double>         Shelf depth in meters (default: -8.0)\n"
              << "  --margin-fraction <double>     Perimeter sea margin fraction (default: 0.15)\n"
              << "  --sea-floor <double>           Sea floor elevation at border in meters (default: -24.0)\n"
              << "  --detail-noise-scale <double>  Detail noise scale in meters (default: 0.0)\n"
              << "  --noise-octaves <int>          Detail noise octaves (default: 4)\n";
}

int64_t to_fixed(double v) {
    return static_cast<int64_t>(v * static_cast<double>(ONE));
}

bool require_arg(int i, int argc, const char* flag) {
    if (i + 1 >= argc) {
        std::cerr << "Missing value for " << flag << "\n";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Tectonics::ContinuousTectonicHeightmap::Config cfg;
    int32_t width = 512;
    int32_t height = 512;
    double cell_size = 2.0;
    std::string out_path;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--out" || arg == "-o") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            out_path = argv[++i];
        } else if (arg == "--seed") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--width") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            width = static_cast<int32_t>(std::strtol(argv[++i], nullptr, 10));
        } else if (arg == "--height") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            height = static_cast<int32_t>(std::strtol(argv[++i], nullptr, 10));
        } else if (arg == "--cell-size") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cell_size = std::strtod(argv[++i], nullptr);
        } else if (arg == "--num-plates") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.num_plates = static_cast<int32_t>(std::strtol(argv[++i], nullptr, 10));
        } else if (arg == "--num-fine-plates") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.num_fine_plates = static_cast<int32_t>(std::strtol(argv[++i], nullptr, 10));
        } else if (arg == "--continent-chance") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            double c = std::strtod(argv[++i], nullptr);
            cfg.continent_chance_pct = (c <= 1.0) ? static_cast<int32_t>(c * 100.0) : static_cast<int32_t>(c);
        } else if (arg == "--island-arc-chance") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            double c = std::strtod(argv[++i], nullptr);
            cfg.island_arc_chance_pct = (c <= 1.0) ? static_cast<int32_t>(c * 100.0) : static_cast<int32_t>(c);
        } else if (arg == "--center-bias") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            double val = std::strtod(argv[++i], nullptr);
            cfg.center_bias = (std::abs(val) > 1.5) ? to_fixed(val / 100.0) : to_fixed(val);
        } else if (arg == "--velocity-min") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.velocity_min = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--velocity-max") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.velocity_max = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--warp-scale") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.warp_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--warp-frequency") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.warp_frequency = static_cast<int64_t>(std::strtoll(argv[++i], nullptr, 10));
        } else if (arg == "--collision-uplift") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.collision_uplift_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--subduction-arc") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.subduction_arc_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--subduction-trench") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.subduction_trench_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--fold-belt-width") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.fold_belt_base_width = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--rift-graben") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.rift_graben_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--rift-shoulder") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.rift_shoulder_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--continental-base") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.continental_base_elevation = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--oceanic-base") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.oceanic_base_elevation = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--island-arc-base") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.island_arc_base_elevation = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--coastal-boundary") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.coastal_boundary_elevation = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--shelf-width") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.shelf_width = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--shelf-depth") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.shelf_depth = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--margin-fraction") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.margin_fraction = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--sea-floor") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.sea_floor_elevation = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--detail-noise-scale") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.detail_noise_scale = to_fixed(std::strtod(argv[++i], nullptr));
        } else if (arg == "--noise-octaves") {
            if (!require_arg(i, argc, arg.c_str())) return 1;
            cfg.noise_octaves = static_cast<int>(std::strtol(argv[++i], nullptr, 10));
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    if (out_path.empty()) {
        std::cerr << "Error: --out is required.\n";
        print_usage(argv[0]);
        return 1;
    }
    if (width <= 0 || height <= 0 || cell_size <= 0.0) {
        std::cerr << "Error: width, height, and cell-size must be positive.\n";
        return 1;
    }

    const int64_t cell_size_fixed = to_fixed(cell_size);
    if (cell_size_fixed <= 0) {
        std::cerr << "Error: cell-size too small for 16.16 fixed-point.\n";
        return 1;
    }

    if (cfg.num_plates <= 0) cfg.num_plates = 14;
    cfg.world_width = static_cast<int64_t>(width) * cell_size_fixed;
    cfg.world_height = static_cast<int64_t>(height) * cell_size_fixed;

    Tectonics::ContinuousTectonicHeightmap tect;
    tect.init(cfg);

    std::vector<int32_t> elevation;
    tect.generate_grid(width, height, cell_size_fixed, elevation);

    std::ofstream ofs(out_path, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        std::cerr << "Error: failed to open output file: " << out_path << "\n";
        return 1;
    }
    ofs.write(reinterpret_cast<const char*>(elevation.data()),
              static_cast<std::streamsize>(elevation.size() * sizeof(int32_t)));
    if (!ofs) {
        std::cerr << "Error: failed writing elevation data to: " << out_path << "\n";
        return 1;
    }

    return 0;
}
