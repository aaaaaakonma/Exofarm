@tool
extends Control
class_name UiBackdrop

## Draws stylized ExoFarm botanical backdrops matching the UI design mockups.
## mode 0 = Deep forest hills + sun orb (Save Management, Settings, Tech Tree, Grafting)
## mode 1 = Atmospheric misty farmland with wind turbines (Main Menu)

@export_enum("BotanicalHills:0", "WindmillFrontier:1") var mode: int = 0:
	set(value):
		mode = value
		queue_redraw()


func _draw() -> void:
	var w: float = size.x
	var h: float = size.y
	if w <= 1.0 or h <= 1.0:
		return

	if mode == 1:
		_draw_windmill_frontier(w, h)
	else:
		_draw_botanical_hills(w, h)


func _draw_botanical_hills(w: float, h: float) -> void:
	# Base deep forest vertical gradient
	var pts := PackedVector2Array([Vector2(0, 0), Vector2(w, 0), Vector2(w, h), Vector2(0, h)])
	var cols := PackedColorArray([
		Color("#1D4331"),
		Color("#254E38"),
		Color("#1F4633"),
		Color("#183728")
	])
	draw_polygon(pts, cols)

	# Subtle warm radial glow in top-right (sun halo)
	var sun_center := Vector2(w * 0.80, h * 0.24)
	for i in range(6, 0, -1):
		var r: float = minf(w, h) * (0.08 + float(i) * 0.055)
		var alpha: float = 0.032 / float(i)
		draw_circle(sun_center, r, Color(0.76, 0.78, 0.48, alpha))
	draw_circle(sun_center, minf(w, h) * 0.082, Color(0.68, 0.72, 0.46, 0.22))

	# Sweeping hill layer 1 (distant sage ridge)
	var hill1 := PackedVector2Array()
	var steps := 28
	for i in range(steps + 1):
		var t: float = float(i) / float(steps)
		var x: float = t * w
		var y: float = h * (0.64 - 0.09 * sin(t * 2.2 + 0.3) + 0.04 * cos(t * 4.1))
		hill1.append(Vector2(x, y))
	hill1.append(Vector2(w, h))
	hill1.append(Vector2(0, h))
	draw_colored_polygon(hill1, Color("#2E5D3D"))

	# Sweeping hill layer 2 (mid forest slope)
	var hill2 := PackedVector2Array()
	for i in range(steps + 1):
		var t: float = float(i) / float(steps)
		var x: float = t * w
		var y: float = h * (0.76 - 0.06 * sin(t * 2.7 - 0.6) + 0.025 * sin(t * 5.0))
		hill2.append(Vector2(x, y))
	hill2.append(Vector2(w, h))
	hill2.append(Vector2(0, h))
	draw_colored_polygon(hill2, Color("#254F36"))

	# Sweeping hill layer 3 (foreground dark olive contour)
	var hill3 := PackedVector2Array()
	for i in range(steps + 1):
		var t: float = float(i) / float(steps)
		var x: float = t * w
		var y: float = h * (0.87 + 0.04 * sin(t * 2.1 + 1.1))
		hill3.append(Vector2(x, y))
	hill3.append(Vector2(w, h))
	hill3.append(Vector2(0, h))
	draw_colored_polygon(hill3, Color("#1C3E2B"))


func _draw_windmill_frontier(w: float, h: float) -> void:
	# Atmospheric overcast olive-sage sky
	var sky_pts := PackedVector2Array([Vector2(0, 0), Vector2(w, 0), Vector2(w, h), Vector2(0, h)])
	var sky_cols := PackedColorArray([
		Color("#2A3B2E"),
		Color("#3A4D3C"),
		Color("#2B3D2C"),
		Color("#1E2C21")
	])
	draw_polygon(sky_pts, sky_cols)

	# Horizon haze band
	draw_rect(Rect2(0, h * 0.30, w, h * 0.34), Color(0.32, 0.42, 0.34, 0.25))

	# Distant ridge line
	var ridge := PackedVector2Array([
		Vector2(0, h * 0.46),
		Vector2(w * 0.18, h * 0.43),
		Vector2(w * 0.42, h * 0.44),
		Vector2(w * 0.72, h * 0.40),
		Vector2(w, h * 0.42),
		Vector2(w, h),
		Vector2(0, h),
	])
	draw_colored_polygon(ridge, Color("#233325"))

	# Wind turbines on horizon
	_draw_turbine(Vector2(w * 0.075, h * 0.44), h * 0.30, -0.35, Color("#1B281E"))
	_draw_turbine(Vector2(w * 0.445, h * 0.43), h * 0.24, 0.25, Color("#1D2A20"))
	_draw_turbine(Vector2(w * 0.502, h * 0.42), h * 0.28, -0.15, Color("#18241A"))
	_draw_turbine(Vector2(w * 0.760, h * 0.43), h * 0.18, 0.55, Color("#273729"))
	_draw_turbine(Vector2(w * 0.915, h * 0.43), h * 0.20, -0.52, Color("#253427"))

	# Midground tree line & greenhouse rows
	var trees := PackedVector2Array()
	var t_steps := 40
	for i in range(t_steps + 1):
		var t: float = float(i) / float(t_steps)
		var x: float = t * w
		var bump: float = sin(t * 27.0) * 8.0 + cos(t * 43.0) * 5.0
		trees.append(Vector2(x, h * 0.54 + bump))
	trees.append(Vector2(w, h))
	trees.append(Vector2(0, h))
	draw_colored_polygon(trees, Color("#1A271B"))

	# Subtle greenhouse / crop row lines in midground
	for r in range(6):
		var y0: float = h * (0.58 + float(r) * 0.014)
		draw_line(Vector2(w * 0.04, y0 + 18.0), Vector2(w * 0.28, y0 - 8.0), Color(0.45, 0.54, 0.46, 0.16), 2.0)
	for r in range(5):
		var y1: float = h * (0.56 + float(r) * 0.013)
		draw_line(Vector2(w * 0.65, y1), Vector2(w * 0.96, y1 + 14.0), Color(0.45, 0.54, 0.46, 0.15), 2.0)

	# Foreground rolling green crop field with furrow lines
	var fg := PackedVector2Array([
		Vector2(0, h * 0.67),
		Vector2(w * 0.35, h * 0.66),
		Vector2(w * 0.70, h * 0.675),
		Vector2(w, h * 0.69),
		Vector2(w, h),
		Vector2(0, h),
	])
	draw_colored_polygon(fg, Color("#22391F"))

	for f_idx in range(18):
		var t: float = float(f_idx) / 17.0
		var x_top: float = lerpf(w * 0.05, w * 0.98, t)
		var x_bot: float = lerpf(-w * 0.12, w * 1.15, t)
		draw_line(Vector2(x_top, h * 0.69), Vector2(x_bot, h), Color(0.10, 0.18, 0.09, 0.38), 3.0)

	# Dark atmospheric vignette
	draw_rect(Rect2(0, 0, w, h), Color(0.06, 0.11, 0.08, 0.24))


func _draw_turbine(base: Vector2, tower_h: float, blade_angle: float, col: Color) -> void:
	var hub := Vector2(base.x, base.y - tower_h)
	var tower := PackedVector2Array([
		Vector2(base.x - 4.5, base.y),
		Vector2(base.x + 4.5, base.y),
		Vector2(hub.x + 1.5, hub.y),
		Vector2(hub.x - 1.5, hub.y),
	])
	draw_colored_polygon(tower, col)
	var blade_len: float = tower_h * 0.48
	for b in range(3):
		var ang: float = blade_angle + float(b) * (TAU / 3.0)
		var tip := hub + Vector2(cos(ang), sin(ang)) * blade_len
		var perp := Vector2(-sin(ang), cos(ang)) * 2.4
		var blade := PackedVector2Array([
			hub - perp,
			hub + perp,
			tip,
		])
		draw_colored_polygon(blade, col)
	draw_circle(hub, 3.2, col)
