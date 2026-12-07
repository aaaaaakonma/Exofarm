@tool
extends Control
class_name ExoEmblem

## Circular botanical star emblem used in headers and menus.

@export var ring_color: Color = Color("#D7BA6B"):
	set(value):
		ring_color = value
		queue_redraw()
@export var star_color: Color = Color("#F3ECC8"):
	set(value):
		star_color = value
		queue_redraw()
@export var fill_color: Color = Color("#183728"):
	set(value):
		fill_color = value
		queue_redraw()


func _draw() -> void:
	var c := size * 0.5
	var r := minf(size.x, size.y) * 0.44
	if r <= 2.0:
		return
	draw_circle(c, r, fill_color)
	draw_arc(c, r, 0.0, TAU, 48, ring_color, maxf(1.5, r * 0.1), true)

	# 4-point star
	var outer := r * 0.44
	var inner := r * 0.14
	var pts := PackedVector2Array([
		c + Vector2(0, -outer),
		c + Vector2(inner, -inner),
		c + Vector2(outer, 0),
		c + Vector2(inner, inner),
		c + Vector2(0, outer),
		c + Vector2(-inner, inner),
		c + Vector2(-outer, 0),
		c + Vector2(-inner, -inner),
	])
	draw_colored_polygon(pts, star_color)
