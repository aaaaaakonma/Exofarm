@tool
extends Control
class_name TechGraphLines

## Draws orthogonal pathway connectors between Tech Tree node controls.

@export var line_color: Color = Color("#7A864C"):
	set(value):
		line_color = value
		queue_redraw()

var _edges: Array[Array] = []


func set_edges(edges: Array[Array]) -> void:
	_edges = edges
	queue_redraw()


func _draw() -> void:
	for pair in _edges:
		if pair.size() < 2:
			continue
		var from_ctrl := pair[0] as Control
		var to_ctrl := pair[1] as Control
		if not is_instance_valid(from_ctrl) or not is_instance_valid(to_ctrl):
			continue
		if not from_ctrl.visible or not to_ctrl.visible:
			continue

		var a := from_ctrl.position + from_ctrl.size * 0.5
		var b := to_ctrl.position + to_ctrl.size * 0.5
		if absf(a.x - b.x) < 4.0 or absf(a.y - b.y) < 4.0:
			draw_line(a, b, line_color, 3.0, true)
		else:
			var mid_y := (a.y + b.y) * 0.5
			draw_line(a, Vector2(a.x, mid_y), line_color, 3.0, true)
			draw_line(Vector2(a.x, mid_y), Vector2(b.x, mid_y), line_color, 3.0, true)
			draw_line(Vector2(b.x, mid_y), b, line_color, 3.0, true)
