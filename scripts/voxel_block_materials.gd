class_name VoxelBlockMaterials
extends RefCounted

## Shared loader for stylized voxel block Texture2DArray and tilled furrow textures.

const BLOCK_SLICE_PATHS: Array[String] = [
	"res://assets/voxel/Grass.jpg",           # 0: VOXEL_SLICE_GRASS
	"res://assets/voxel/Dirt+grass side.jpg", # 1: VOXEL_SLICE_GRASS_SIDE
	"res://assets/voxel/Dirt.jpg",            # 2: VOXEL_SLICE_DIRT
	"res://assets/voxel/Rock.jpg",            # 3: VOXEL_SLICE_ROCK
	"res://assets/voxel/Sand.jpg",            # 4: VOXEL_SLICE_SAND
]

const FURROW_TEXTURE_PATH := "res://assets/voxel/Furrow.jpg"
const VOXEL_SHADER_PATH := "res://assets/shaders/voxel_terrain.gdshader"

static var _cached_block_array: Texture2DArray = null
static var _cached_textures: Dictionary = {}
static var _cached_shader: Shader = null


static func load_image(res_path: String) -> Image:
	var global_path := ProjectSettings.globalize_path(res_path)
	if FileAccess.file_exists(global_path):
		var disk_img := Image.load_from_file(global_path)
		if disk_img != null and not disk_img.is_empty():
			return disk_img

	if ResourceLoader.exists(res_path):
		var res := ResourceLoader.load(res_path)
		if res is Texture2D:
			var tex_img := (res as Texture2D).get_image()
			if tex_img != null and not tex_img.is_empty():
				if tex_img.is_compressed():
					tex_img.decompress()
				return tex_img
	return null


static func load_texture(res_path: String) -> Texture2D:
	if _cached_textures.has(res_path):
		return _cached_textures[res_path]

	var tex: Texture2D = null
	if ResourceLoader.exists(res_path):
		var loaded := ResourceLoader.load(res_path)
		if loaded is Texture2D:
			tex = loaded as Texture2D
	if tex == null:
		var img := load_image(res_path)
		if img != null:
			tex = ImageTexture.create_from_image(img)

	if tex != null:
		_cached_textures[res_path] = tex
	return tex


static func get_block_texture_array() -> Texture2DArray:
	if _cached_block_array != null:
		return _cached_block_array

	var images: Array[Image] = []
	var target_w := 0
	var target_h := 0
	for path in BLOCK_SLICE_PATHS:
		var img := load_image(path)
		if img == null or img.is_empty():
			push_warning("VoxelBlockMaterials: missing voxel texture %s" % path)
			return null
		if img.is_compressed():
			if img.decompress() != OK:
				push_warning("VoxelBlockMaterials: failed to decompress voxel texture %s" % path)
				return null
		if img.has_mipmaps():
			img.clear_mipmaps()
		if img.get_format() != Image.FORMAT_RGB8:
			img.convert(Image.FORMAT_RGB8)
		if target_w == 0:
			target_w = img.get_width()
			target_h = img.get_height()
		elif img.get_width() != target_w or img.get_height() != target_h:
			img.resize(target_w, target_h, Image.INTERPOLATE_LANCZOS)
		img.generate_mipmaps()
		images.append(img)

	var arr := Texture2DArray.new()
	if arr.create_from_images(images) != OK:
		push_warning("VoxelBlockMaterials: failed to create block Texture2DArray")
		return null
	_cached_block_array = arr
	return _cached_block_array


static func create_voxel_terrain_material() -> Material:
	if _cached_shader == null and ResourceLoader.exists(VOXEL_SHADER_PATH):
		_cached_shader = ResourceLoader.load(VOXEL_SHADER_PATH) as Shader
	var arr := get_block_texture_array()
	if _cached_shader != null:
		var smat := ShaderMaterial.new()
		smat.shader = _cached_shader
		smat.set_shader_parameter("roughness", 0.88)
		smat.set_shader_parameter("metallic", 0.0)
		if arr != null:
			smat.set_shader_parameter("block_albedo_array", arr)
			smat.set_shader_parameter("has_textures", true)
		else:
			smat.set_shader_parameter("has_textures", false)
		return smat

	var fallback := StandardMaterial3D.new()
	fallback.vertex_color_use_as_albedo = true
	fallback.roughness = 0.88
	fallback.metallic = 0.0
	fallback.cull_mode = BaseMaterial3D.CULL_BACK
	return fallback
