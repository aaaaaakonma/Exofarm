@tool
extends Control
class_name CropArtwork

## Crisp vector artwork for Grafting Lab crop badges, unknown/hybrid results,
## and Save Management landscape thumbnails.

@export_enum("Carrot:0", "Corn:1", "Wheat:2", "Soy:3", "Unknown:4", "Hybrid:5", "SaveThumb:6", "Potato:7") var art_kind: int = 0:
	set(value):
		art_kind = value
		queue_redraw()

@export var accent_color: Color = Color("#8D6B3B"):
	set(value):
		accent_color = value
		queue_redraw()


func _draw() -> void:
	var w: float = size.x
	var h: float = size.y
	if w <= 2.0 or h <= 2.0:
		return

	if art_kind == 6:
		_draw_save_thumb(w, h)
		return

	var c := Vector2(w * 0.5, h * 0.5)
	var r := minf(w, h) * 0.46
	draw_circle(c, r, Color("#EDE3C2") if art_kind != 4 else Color("#E5D8B1"))
	draw_arc(c, r, 0.0, TAU, 48, Color("#8D6E3E"), 2.5, true)

	match art_kind:
		0: # Carrot
			_draw_carrot(c, r)
		1: # Corn
			_draw_corn(c, r)
		2: # Wheat
			_draw_wheat(c, r)
		3: # Soy
			_draw_soy(c, r)
		4: # Unknown (?)
			_draw_question(c, r)
		5: # Hybrid
			_draw_hybrid(c, r)
		7: # Potato
			_draw_potato(c, r)


func _draw_carrot(c: Vector2, r: float) -> void:
	# Green leafy top (3 separate convex leaf triangles)
	var leaf_col := Color("#4C8E3E")
	var base := c + Vector2(0, -r * 0.20)
	draw_colored_polygon(PackedVector2Array([
		base,
		c + Vector2(-r * 0.26, -r * 0.50),
		c + Vector2(-r * 0.08, -r * 0.48),
	]), leaf_col)
	draw_colored_polygon(PackedVector2Array([
		base,
		c + Vector2(-r * 0.06, -r * 0.58),
		c + Vector2(r * 0.06, -r * 0.58),
	]), leaf_col)
	draw_colored_polygon(PackedVector2Array([
		base,
		c + Vector2(r * 0.08, -r * 0.48),
		c + Vector2(r * 0.26, -r * 0.50),
	]), leaf_col)
	# Orange carrot body
	draw_colored_polygon(PackedVector2Array([
		c + Vector2(-r * 0.26, -r * 0.24),
		c + Vector2(r * 0.26, -r * 0.24),
		c + Vector2(r * 0.12, r * 0.44),
		c + Vector2(0, r * 0.58),
		c + Vector2(-r * 0.12, r * 0.44),
	]), Color("#E37D24"))
	# Horizontal carrot ridges
	draw_line(c + Vector2(-r * 0.16, -r * 0.04), c + Vector2(r * 0.04, -r * 0.04), Color("#B85914"), 2.0)
	draw_line(c + Vector2(-r * 0.02, r * 0.14), c + Vector2(r * 0.12, r * 0.14), Color("#B85914"), 2.0)
	draw_line(c + Vector2(-r * 0.08, r * 0.30), c + Vector2(r * 0.04, r * 0.30), Color("#B85914"), 2.0)


func _draw_corn(c: Vector2, r: float) -> void:
	# Husks
	draw_colored_polygon(PackedVector2Array([
		c + Vector2(-r * 0.36, -r * 0.06),
		c + Vector2(-r * 0.14, r * 0.12),
		c + Vector2(-r * 0.18, r * 0.44),
		c + Vector2(-r * 0.32, r * 0.24),
	]), Color("#4C8E3E"))
	draw_colored_polygon(PackedVector2Array([
		c + Vector2(r * 0.36, -r * 0.06),
		c + Vector2(r * 0.14, r * 0.12),
		c + Vector2(r * 0.18, r * 0.44),
		c + Vector2(r * 0.32, r * 0.24),
	]), Color("#4C8E3E"))
	# Golden cob
	var cob_rect := Rect2(c.x - r * 0.21, c.y - r * 0.44, r * 0.42, r * 0.86)
	draw_rect(cob_rect, Color("#E7B832"), true)
	draw_circle(c + Vector2(0, -r * 0.40), r * 0.20, Color("#E7B832"))
	draw_circle(c + Vector2(0, r * 0.38), r * 0.20, Color("#E7B832"))
	# Kernel ribs
	for x_off in [-0.09, 0.0, 0.09]:
		draw_line(
			c + Vector2(r * x_off, -r * 0.44),
			c + Vector2(r * x_off, r * 0.42),
			Color("#C38C1C"),
			1.8
		)


func _draw_wheat(c: Vector2, r: float) -> void:
	var stalk_col := Color("#D1A33B")
	draw_line(c + Vector2(0, r * 0.54), c + Vector2(0, -r * 0.48), Color("#A67D24"), 3.0)
	for i in range(5):
		var y: float = lerpf(r * 0.24, -r * 0.38, float(i) / 4.0)
		draw_circle(c + Vector2(-r * 0.14, y), r * 0.10, stalk_col)
		draw_circle(c + Vector2(r * 0.14, y - r * 0.04), r * 0.10, stalk_col)
	draw_circle(c + Vector2(0, -r * 0.48), r * 0.10, stalk_col)


func _draw_soy(c: Vector2, r: float) -> void:
	# Green pod arc with beans
	var pod := PackedVector2Array([
		c + Vector2(-r * 0.34, r * 0.24),
		c + Vector2(-r * 0.14, -r * 0.22),
		c + Vector2(r * 0.32, -r * 0.36),
		c + Vector2(r * 0.24, r * 0.06),
		c + Vector2(-r * 0.08, r * 0.34),
	])
	draw_colored_polygon(pod, Color("#569643"))
	for pt in [Vector2(-0.14, 0.12), Vector2(0.04, -0.04), Vector2(0.18, -0.18)]:
		draw_circle(c + pt * r, r * 0.11, Color("#B4D66D"))


func _draw_potato(c: Vector2, r: float) -> void:
	draw_circle(c + Vector2(-r * 0.06, r * 0.04), r * 0.38, Color("#B98445"))
	draw_circle(c + Vector2(r * 0.14, -r * 0.06), r * 0.28, Color("#C69352"))
	for eye in [Vector2(-0.18, -0.04), Vector2(0.06, 0.14), Vector2(0.20, -0.14)]:
		draw_circle(c + eye * r, r * 0.045, Color("#734E24"))


func _draw_question(c: Vector2, r: float) -> void:
	var font := ThemeDB.fallback_font
	var fsize := int(r * 0.95)
	var txt := "?"
	var tsize := font.get_string_size(txt, HORIZONTAL_ALIGNMENT_CENTER, -1, fsize)
	draw_string(font, c + Vector2(-tsize.x * 0.5, tsize.y * 0.32), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, fsize, Color("#7F6740"))


func _draw_hybrid(c: Vector2, r: float) -> void:
	# Botanical star-leaf crest
	draw_circle(c, r * 0.48, Color("#5C8E46"))
	var pts := PackedVector2Array([
		c + Vector2(0, -r * 0.48),
		c + Vector2(r * 0.14, -r * 0.14),
		c + Vector2(r * 0.48, 0),
		c + Vector2(r * 0.14, r * 0.14),
		c + Vector2(0, r * 0.48),
		c + Vector2(-r * 0.14, r * 0.14),
		c + Vector2(-r * 0.48, 0),
		c + Vector2(-r * 0.14, -r * 0.14),
	])
	draw_colored_polygon(pts, Color("#DFB864"))
	draw_circle(c, r * 0.14, Color("#EDE3C2"))


func _draw_save_thumb(w: float, h: float) -> void:
	# Stylized rolling green field + cream sun + archway matching Save Management screenshot
	draw_rect(Rect2(0, 0, w, h), Color("#B8BC8A"))
	draw_circle(Vector2(w * 0.72, h * 0.24), minf(w, h) * 0.16, Color("#EDE3C2"))

	var hill_back := PackedVector2Array([
		Vector2(0, h * 0.46),
		Vector2(w * 0.45, h * 0.34),
		Vector2(w, h * 0.48),
		Vector2(w, h),
		Vector2(0, h),
	])
	draw_colored_polygon(hill_back, Color("#75935A"))

	var hill_mid := PackedVector2Array([
		Vector2(0, h * 0.62),
		Vector2(w * 0.60, h * 0.46),
		Vector2(w, h * 0.64),
		Vector2(w, h),
		Vector2(0, h),
	])
	draw_colored_polygon(hill_mid, Color("#577B42"))

	var hill_front := PackedVector2Array([
		Vector2(0, h * 0.78),
		Vector2(w * 0.55, h * 0.70),
		Vector2(w, h * 0.80),
		Vector2(w, h),
		Vector2(0, h),
	])
	draw_colored_polygon(hill_front, Color("#406432"))

	# Subtle archway silhouette
	var arch_c := Vector2(w * 0.68, h * 0.78)
	draw_arc(arch_c, minf(w, h) * 0.11, PI, TAU, 24, Color("#EDE3C2"), 2.0, true)
	draw_line(arch_c + Vector2(-minf(w, h) * 0.11, 0), arch_c + Vector2(-minf(w, h) * 0.11, h * 0.16), Color("#EDE3C2"), 2.0)
	draw_line(arch_c + Vector2(minf(w, h) * 0.11, 0), arch_c + Vector2(minf(w, h) * 0.11, h * 0.16), Color("#EDE3C2"), 2.0)
	# Frame border
	draw_rect(Rect2(1, 1, w - 2, h - 2), Color("#8B7E58"), false, 2.0)
