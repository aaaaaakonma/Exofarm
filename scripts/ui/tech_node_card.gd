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
var _style_researched_sel: StyleBoxFlat
var _style_available_sel: StyleBoxFlat
var _style_locked_sel: StyleBoxFlat
var _code_style_researched: StyleBoxFlat
var _code_style_available: StyleBoxFlat
var _code_style_locked: StyleBoxFlat


func _ready() -> void:
	_build_styles()
	hit_btn.pressed.connect(func(): node_selected.emit(tech_id))


func _make_selected_variant(base: StyleBoxFlat) -> StyleBoxFlat:
	var sel := base.duplicate() as StyleBoxFlat
	sel.bg_color = sel.bg_color.lightened(0.12)
	sel.set_border_width_all(3)
	sel.border_color = Color("#F5EFC8")
	return sel


func _make_code_style(bg: Color) -> StyleBoxFlat:
	var cs := StyleBoxFlat.new()
	cs.bg_color = bg
	cs.set_corner_radius_all(6)
	return cs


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

	_style_researched_sel = _make_selected_variant(_style_researched)
	_style_available_sel = _make_selected_variant(_style_available)
	_style_locked_sel = _make_selected_variant(_style_locked)

	_code_style_researched = _make_code_style(Color("#CFD6AE"))
	_code_style_available = _make_code_style(Color("#E5CE9E"))
	_code_style_locked = _make_code_style(Color("#546155"))


func configure(data: Dictionary, state: int, is_selected: bool, dimmed: bool) -> void:
	tech_id = str(data.get("id", ""))
	code_lbl.text = str(data.get("code", "??"))
	branch_lbl.text = str(data.get("branch", "TECH"))
	title_lbl.text = str(data.get("name", "Technology"))
	var cost: int = int(data.get("cost", 0))

	var base_style: StyleBoxFlat
	var code_style: StyleBoxFlat
	var title_col: Color
	var sub_col: Color

	match state:
		NodeState.RESEARCHED:
			base_style = _style_researched_sel if is_selected else _style_researched
			code_style = _code_style_researched
			title_col = Color("#1F2A1A")
			sub_col = Color("#3D4933")
			status_lbl.text = "RESEARCHED"
			cost_lbl.text = "✓"
		NodeState.AVAILABLE:
			base_style = _style_available_sel if is_selected else _style_available
			code_style = _code_style_available
			title_col = Color("#1F2619")
			sub_col = Color("#4B3F28")
			status_lbl.text = "AVAILABLE"
			cost_lbl.text = str(cost)
		_:
			base_style = _style_locked_sel if is_selected else _style_locked
			code_style = _code_style_locked
			title_col = Color("#D7D8C4")
			sub_col = Color("#9EA690")
			status_lbl.text = "LOCKED"
			cost_lbl.text = str(cost)

	add_theme_stylebox_override("panel", base_style)
	code_box.add_theme_stylebox_override("panel", code_style)

	code_lbl.add_theme_color_override("font_color", title_col)
	title_lbl.add_theme_color_override("font_color", title_col)
	branch_lbl.add_theme_color_override("font_color", sub_col)
	status_lbl.add_theme_color_override("font_color", sub_col)
	cost_lbl.add_theme_color_override("font_color", title_col)

	modulate = Color(1, 1, 1, 0.35) if dimmed else Color(1, 1, 1, 1)
