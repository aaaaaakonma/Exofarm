extends PanelContainer
class_name TechNodeCard

signal node_selected(tech_id: String)

enum NodeState {
	LOCKED = 0,
	AVAILABLE = 1,
	RESEARCHED = 2,
}

@export var tech_id: String = ""

@onready var code_box: PanelContainer = $HBox/CodeBox
@onready var code_lbl: Label = $HBox/CodeBox/CodeLabel
@onready var branch_lbl: Label = $HBox/TextVBox/BranchLabel
@onready var title_lbl: Label = $HBox/TextVBox/TitleLabel
@onready var status_lbl: Label = $HBox/TextVBox/StatusLabel
@onready var cost_lbl: Label = $HBox/CostLabel
@onready var hit_btn: Button = $HitButton

var _style_researched: StyleBoxFlat
var _style_available: StyleBoxFlat
var _style_locked: StyleBoxFlat
var _style_selected_ring: StyleBoxFlat


func _ready() -> void:
	_build_styles()
	hit_btn.pressed.connect(func(): node_selected.emit(tech_id))


func _build_styles() -> void:
	_style_researched = StyleBoxFlat.new()
	_style_researched.bg_color = Color("#B5BE8E")
	_style_researched.border_width_left = 1
	_style_researched.border_width_top = 1
	_style_researched.border_width_right = 1
	_style_researched.border_width_bottom = 3
	_style_researched.border_color = Color("#8D9767")
	_style_researched.set_corner_radius_all(8)
	_style_researched.content_margin_left = 12
	_style_researched.content_margin_right = 12
	_style_researched.content_margin_top = 10
	_style_researched.content_margin_bottom = 10

	_style_available = StyleBoxFlat.new()
	_style_available.bg_color = Color("#C9A56D")
	_style_available.border_width_left = 1
	_style_available.border_width_top = 1
	_style_available.border_width_right = 1
	_style_available.border_width_bottom = 3
	_style_available.border_color = Color("#9B7A45")
	_style_available.set_corner_radius_all(8)
	_style_available.content_margin_left = 12
	_style_available.content_margin_right = 12
	_style_available.content_margin_top = 10
	_style_available.content_margin_bottom = 10

	_style_locked = StyleBoxFlat.new()
	_style_locked.bg_color = Color("#3D4B40")
	_style_locked.border_width_left = 1
	_style_locked.border_width_top = 1
	_style_locked.border_width_right = 1
	_style_locked.border_width_bottom = 2
	_style_locked.border_color = Color("#636247")
	_style_locked.set_corner_radius_all(8)
	_style_locked.content_margin_left = 12
	_style_locked.content_margin_right = 12
	_style_locked.content_margin_top = 10
	_style_locked.content_margin_bottom = 10


func configure(data: Dictionary, state: int, is_selected: bool, dimmed: bool) -> void:
	tech_id = str(data.get("id", ""))
	code_lbl.text = str(data.get("code", "??"))
	branch_lbl.text = str(data.get("branch", "TECH"))
	title_lbl.text = str(data.get("name", "Technology"))
	var cost: int = int(data.get("cost", 0))

	var base_style: StyleBoxFlat
	var title_col: Color
	var sub_col: Color
	var code_bg: Color

	match state:
		NodeState.RESEARCHED:
			base_style = _style_researched.duplicate()
			title_col = Color("#1F2A1A")
			sub_col = Color("#3D4933")
			code_bg = Color("#CFD6AE")
			status_lbl.text = "RESEARCHED"
			cost_lbl.text = "✓"
		NodeState.AVAILABLE:
			base_style = _style_available.duplicate()
			title_col = Color("#1F2619")
			sub_col = Color("#4B3F28")
			code_bg = Color("#E5CE9E")
			status_lbl.text = "AVAILABLE"
			cost_lbl.text = str(cost)
		_:
			base_style = _style_locked.duplicate()
			title_col = Color("#D7D8C4")
			sub_col = Color("#9EA690")
			code_bg = Color("#546155")
			status_lbl.text = "LOCKED"
			cost_lbl.text = str(cost)

	if is_selected:
		base_style.bg_color = base_style.bg_color.lightened(0.12)
		base_style.set_border_width_all(3)
		base_style.border_color = Color("#F5EFC8")

	add_theme_stylebox_override("panel", base_style)

	var code_style := StyleBoxFlat.new()
	code_style.bg_color = code_bg
	code_style.set_corner_radius_all(6)
	code_box.add_theme_stylebox_override("panel", code_style)

	code_lbl.add_theme_color_override("font_color", title_col)
	title_lbl.add_theme_color_override("font_color", title_col)
	branch_lbl.add_theme_color_override("font_color", sub_col)
	status_lbl.add_theme_color_override("font_color", sub_col)
	cost_lbl.add_theme_color_override("font_color", title_col)

	modulate = Color(1, 1, 1, 0.35) if dimmed else Color(1, 1, 1, 1)
