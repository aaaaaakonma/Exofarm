class_name TerrainMaterialArrays
extends RefCounted

## Loads packed terrain PBR Texture2DArrays from assets/material_packed.
static func load_arrays(dir_path: String = "res://assets/material_packed", num_slices: int = 14) -> Dictionary:
	var result := {
		"albedo": null,
		"normal": null,
		"orm": null,
		"slices_loaded": 0,
	}
	if not DirAccess.dir_exists_absolute(dir_path):
		push_warning("Terrain material pack directory not found: %s" % dir_path)
		return result

	var dir := DirAccess.open(dir_path)
	if not dir:
		return result

	var slice_files: Array[Dictionary] = []
	slice_files.resize(num_slices)
	for i in range(num_slices):
		slice_files[i] = {"a": "", "n": "", "o": ""}

	dir.list_dir_begin()
	var fn := dir.get_next()
	while fn != "":
		if not dir.current_is_dir() and fn.begins_with("slice_"):
			var parts := fn.split("_")
			if parts.size() >= 3 and parts[1].is_valid_int():
				var idx := int(parts[1])
				if idx >= 0 and idx < num_slices:
					var full_path := dir_path.path_join(fn)
					if fn.ends_with("_albedo.jpg") or fn.ends_with("_albedo.png"):
						slice_files[idx]["a"] = full_path
					elif fn.ends_with("_normal.jpg") or fn.ends_with("_normal.png"):
						slice_files[idx]["n"] = full_path
					elif fn.ends_with("_orm.jpg") or fn.ends_with("_orm.png"):
						slice_files[idx]["o"] = full_path
		fn = dir.get_next()
	dir.list_dir_end()

	var albedo_imgs: Array[Image] = []
	var normal_imgs: Array[Image] = []
	var orm_imgs: Array[Image] = []
	for i in range(num_slices):
		var a_path: String = slice_files[i]["a"]
		var n_path: String = slice_files[i]["n"]
		var o_path: String = slice_files[i]["o"]
		if a_path != "":
			var img_a := Image.load_from_file(a_path)
			if img_a:
				img_a.generate_mipmaps()
				albedo_imgs.append(img_a)
		if n_path != "":
			var img_n := Image.load_from_file(n_path)
			if img_n:
				img_n.generate_mipmaps()
				normal_imgs.append(img_n)
		if o_path != "":
			var img_o := Image.load_from_file(o_path)
			if img_o:
				img_o.generate_mipmaps()
				orm_imgs.append(img_o)

	if albedo_imgs.size() == num_slices:
		var arr_a := Texture2DArray.new()
		arr_a.create_from_images(albedo_imgs)
		result["albedo"] = arr_a
	if normal_imgs.size() == num_slices:
		var arr_n := Texture2DArray.new()
		arr_n.create_from_images(normal_imgs)
		result["normal"] = arr_n
	if orm_imgs.size() == num_slices:
		var arr_o := Texture2DArray.new()
		arr_o.create_from_images(orm_imgs)
		result["orm"] = arr_o
	result["slices_loaded"] = albedo_imgs.size()
	return result
