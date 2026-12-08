#!/usr/bin/env python
import os
import sys

# Default configuration for godot-cpp: Godot 4.7 API and LLVM/Clang
ARGUMENTS.setdefault("api_version", "4.7")
ARGUMENTS.setdefault("use_llvm", "yes")
Export(api_version=ARGUMENTS.get("api_version", "4.7"))

# Load the SConscript from godot-cpp
# This will return the environment configured by godot-cpp
env = SConscript("godot-cpp/SConstruct")

# MSVC on Windows, GCC/Clang on others, with optimized flags
if env["platform"] == "windows":
    if env.get("is_msvc", False):
        env.Append(CCFLAGS=["/O2", "/Ob2", "/Oi", "/Ot", "/Oy", "/fp:precise", "/arch:AVX2", "/DNDEBUG"])
        env.Append(CXXFLAGS=["/std:c++17", "/EHsc"])
        env.Append(LINKFLAGS=["/DEBUG"])
    else:
        env.Append(CCFLAGS=["-O3", "-fno-fast-math", "-mavx2", "-DNDEBUG", "-fvisibility=hidden"])
        env.Append(CXXFLAGS=["-std=c++20"])
else:
    # GCC/Clang for Linux/macOS
    env.Append(CCFLAGS=[
        "-O3", 
        "-fno-fast-math",
        "-march=native",
        "-mtune=native",
        "-flto=thin",
        "-fno-math-errno",
        "-fno-trapping-math",
        "-fno-signed-zeros",
        "-funroll-loops",
        "-fvectorize",
        "-fslp-vectorize",
        "-fprefetch-loop-arrays",
        "-fomit-frame-pointer",
        "-DNDEBUG",
        "-fvisibility=hidden"
    ])
    env.Append(LINKFLAGS=["-flto=thin"])


# Add the src directory and all its subdirectories to the include path
src_dir = "src"
cpp_paths = [src_dir]
for root, dirs, files in os.walk(src_dir):
    for d in dirs:
        cpp_paths.append(os.path.join(root, d).replace('\\', '/'))

env.Append(CPPPATH=cpp_paths)

# Source files to compile
# We include all .cpp files recursively in the src directory
sources = []
for root, dirs, files in os.walk(src_dir):
    if "tests" in root:
        continue
    for f in files:
        if f.endswith(".cpp"):
            sources.append(os.path.join(root, f).replace('\\', '/'))


# Target library name
lib_name = "exofarm"

# Determine the library path and name based on the platform
if env["platform"] == "macos":
    library = env.SharedLibrary(
        "bin/lib{}.{}.{}.framework/lib{}.{}.{}".format(
            lib_name, env["platform"], env["target"], lib_name, env["platform"], env["target"]
        ),
        source=sources,
    )
elif env["platform"] == "ios":
    if env["ios_simulator"]:
        library = env.StaticLibrary(
            "bin/lib{}.{}.{}.simulator.a".format(lib_name, env["platform"], env["target"]),
            source=sources,
        )
    else:
        library = env.StaticLibrary(
            "bin/lib{}.{}.{}.a".format(lib_name, env["platform"], env["target"]),
            source=sources,
        )
else:
    # Windows and Linux
    library = env.SharedLibrary(
        "bin/lib{}{}{}".format(lib_name, env["suffix"], env["SHLIBSUFFIX"]),
        source=sources,
    )

# Disable caching for the library itself
env.NoCache(library)

# Set the library as the default target
Default(library)

# --- Headless Targets ---
# Standalone tools for performance testing and deterministic verification
# These use the SIM_HEADLESS define to strip Godot dependencies.
headless_env = env.Clone()
headless_env["OBJSUFFIX"] = ".headless" + headless_env["OBJSUFFIX"]
headless_env["LIBS"] = []
headless_env.Append(CPPDEFINES=["SIM_HEADLESS"])
if not env.get("is_msvc", False):
    headless_env.Append(CXXFLAGS=["-fexceptions"])

headless_env.Prepend(CPPPATH=["."]) 

world_sources = sorted(headless_env.Glob("src/core/world*.cpp"), key=lambda n: str(n))

determinism_test = headless_env.Program(
    target="bin/test_determinism",
    source=["tests/cpp/test_determinism.cpp"] + world_sources
)
Alias("test", determinism_test)

biomes_test = headless_env.Program(
    target="bin/test_biomes",
    source=["tests/cpp/test_biomes.cpp"] + world_sources
)
Alias("biomes", biomes_test)

hydrology_test = headless_env.Program(
    target="bin/test_hydrology",
    source=["tests/cpp/test_hydrology.cpp"] + world_sources
)
Alias("hydrology", hydrology_test)

tectonics_test = headless_env.Program(
    target="bin/test_tectonics",
    source="tests/cpp/test_tectonics.cpp"
)
Alias("tectonics", tectonics_test)

erosion_test = headless_env.Program(
    target="bin/test_erosion",
    source="tests/cpp/test_erosion.cpp"
)
Alias("erosion", erosion_test)

estuary_test = headless_env.Program(
    target="bin/test_estuary_waves",
    source="tests/cpp/test_estuary_waves.cpp"
)
Alias("estuary", estuary_test)

fixed_3d_test = headless_env.Program(
    target="bin/test_fixed_3d",
    source="src/tests/test_fixed_3d.cpp"
)
Alias("fixed_3d", fixed_3d_test)

droplet_river_test = headless_env.Program(
    target="bin/test_droplet_river",
    source=["tests/cpp/test_droplet_river.cpp"] + world_sources
)
Alias("droplet_river", droplet_river_test)
Alias("test_droplet_river", droplet_river_test)

gameplay_power_test = headless_env.Program(
    target="bin/test_gameplay_power",
    source=["tests/cpp/test_gameplay_power.cpp"] + world_sources
)
Alias("gameplay_power", gameplay_power_test)

death_infill_test = headless_env.Program(
    target="bin/test_death_infill_hydrology",
    source=["tests/cpp/test_death_infill_hydrology.cpp"] + world_sources
)
Alias("death_infill", death_infill_test)

export_raw_orogeny = headless_env.Program(
    target="bin/export_raw_orogeny",
    source="tools/export_raw_orogeny.cpp"
)
Alias("export_orogeny", export_raw_orogeny)

voxel_water_test = headless_env.Program(
    target="bin/test_voxel_water",
    source=["tests/cpp/test_voxel_water.cpp"] + world_sources
)
Alias("voxel_water", voxel_water_test)

inventory_test = headless_env.Program(
    target="bin/test_inventory",
    source=["tests/cpp/test_inventory.cpp"] + world_sources
)
Alias("inventory", inventory_test)

Alias("test_determinism", determinism_test)
Alias("all_tests", [determinism_test, biomes_test, hydrology_test, tectonics_test, erosion_test, estuary_test, fixed_3d_test, droplet_river_test, gameplay_power_test, death_infill_test, voxel_water_test, inventory_test])



