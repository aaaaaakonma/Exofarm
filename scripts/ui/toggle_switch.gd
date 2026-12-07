@tool
extends BaseButton
class_name ToggleSwitch

## Sleek olive-green & cream pill toggle switch matching the Settings UI mockup.

@export var on_track_color: Color = Color("#6A8B4B"):
	set(value):
		on_track_color = value
		queue_redraw()
@export var off_track_color: Color = Color("#2C4838"):
	set(value):
		off_track_color = value
		queue_redraw()
@export var knob_color: Color = Color("#F3ECC8"):
	set(value):
		knob_color = value
		queue_redraw()


func _init() -> void:
	toggle_mode = true
	custom_minimum_size = Vector2(54, 28)
	mouse_default_cursor_shape = CURSOR_POINTING_HAND


func _toggled(_toggled_on: bool) -> void:
	queue_redraw()


func _draw() -> void:
	var w: float = size.x
	var h: float = size.y
	var r: float = h * 0.5
	var track_col: Color = on_track_color if button_pressed else off_track_color
	if is_hovered():
		track_col = track_col.lightened(0.08)

	# Pill track: two end caps + center rect
	draw_circle(Vector2(r, r), r, track_col)
	draw_circle(Vector2(w - r, r), r, track_col)
	draw_rect(Rect2(r, 0.0, maxf(0.0, w - h), h), track_col)

	# Outline
	if not button_pressed:
		draw_arc(Vector2(r, r), r - 1.0, PI * 0.5, PI * 1.5, 16, Color("#56705A"), 1.5, true)
		draw_arc(Vector2(w - r, r), r - 1.0, -PI * 0.5, PI * 0.5, 16, Color("#56705A"), 1.5, true)

	# Circular cream knob
	var knob_r: float = r - 4.0
	var knob_x: float = (w - r) if button_pressed else r
	draw_circle(Vector2(knob_x, r), knob_r, knob_color)
