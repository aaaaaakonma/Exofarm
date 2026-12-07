extends SceneTree

func _init() -> void:
	print("\n=======================================================")
	print("   EXOFARM GPU EROSION COMPUTE VERIFICATION")
	print("=======================================================\n")

	if not ClassDB.class_exists("SimBridge"):
		printerr("FAIL: SimBridge is not registered in ClassDB!")
		quit(1)
		return

	var sim_gpu = ClassDB.instantiate("SimBridge")
	var sim_cpu = ClassDB.instantiate("SimBridge")
	if not sim_gpu or not sim_cpu:
		printerr("FAIL: Failed to instantiate SimBridge!")
		quit(1)
		return

	var w := 128
	var h := 128
	var cell_fixed := 2 * 65536
	var seed_val := 424242

	sim_gpu.set_use_gpu_orogeny(true)
	sim_gpu.set_use_gpu_erosion(true)
	var t0 := Time.get_ticks_msec()
	sim_gpu.generate_player_map(seed_val, w, h, cell_fixed)
	var dt_gpu := Time.get_ticks_msec() - t0
	var elev_gpu: PackedInt64Array = sim_gpu.get_water_table()
	var reaches_gpu: Array = sim_gpu.get_parametric_river_reaches()
	print("GPU orogeny + erosion (128x128): ", dt_gpu, " ms | Reaches: ", reaches_gpu.size())

	sim_cpu.set_use_gpu_orogeny(false)
	sim_cpu.set_use_gpu_erosion(false)
	var t1 := Time.get_ticks_msec()
	sim_cpu.generate_player_map(seed_val, w, h, cell_fixed)
	var dt_cpu := Time.get_ticks_msec() - t1
	var reaches_cpu: Array = sim_cpu.get_parametric_river_reaches()
	print("CPU orogeny + erosion (128x128): ", dt_cpu, " ms | Reaches: ", reaches_cpu.size())

	assert(reaches_gpu.size() > 0, "GPU-eroded terrain must yield extracted river reaches")
	assert(reaches_cpu.size() > 0, "CPU-eroded terrain must yield extracted river reaches")
	assert(elev_gpu.size() == w * h, "Elevation array size mismatch")

	print("\n>>> [PASS] GPU erosion compute shaders compiled, executed, and extracted rivers cleanly! <<<\n")
	quit(0)
