extends Control

signal close_requested

const TECH_DEFS: Array[Dictionary] = [
	{
		"id": "seed_selection",
		"code": "SE",
		"name": "Seed Selection",
		"branch": "AGRICULTURE",
		"cost": 0,
		"reqs": [],
		"desc": "Foundational botanical cataloging for cultivating Wheat, Corn, Soy, Carrot, and Potato crops.",
	},
	{
		"id": "soil_analysis",
		"code": "SO",
		"name": "Soil Analysis",
		"branch": "AGRICULTURE",
		"cost": 35,
		"reqs": ["seed_selection"],
		"desc": "Unlock detailed moisture, compaction, NPK nutrient, and grid telemetry in the Tile Inspector.",
	},
	{
		"id": "smart_irrigation",
		"code": "IR",
		"name": "Smart Irrigation",
		"branch": "IRRIGATION",
		"cost": 50,
		"reqs": ["seed_selection"],
		"desc": "Unlock Well, Water Pump, Channel, Small Sprinkler, and Pivot Sprinkler construction.",
	},
	{
		"id": "field_machinery",
		"code": "FM",
		"name": "Field Machinery",
		"branch": "MACHINERY",
		"cost": 65,
		"reqs": ["soil_analysis", "smart_irrigation"],
		"desc": "Unlock 3x3 wide-area field tilling, watering, and harvesting sweeps.",
	},
	{
		"id": "farm_automation",
		"code": "AU",
		"name": "Farm Automation",
		"branch": "AUTOMATION",
		"cost": 90,
		"reqs": ["field_machinery"],
		"desc": "Unlock autonomous agricultural bots to plant, water, and harvest fields.",
	},
	{
		"id": "plant_genetics",
		"code": "GN",
		"name": "Plant Genetics",
		"branch": "GENETICS",
		"cost": 110,
		"reqs": ["field_machinery"],
		"desc": "Unlock the Grafting Laboratory [G] to cross-breed resilient hybrid cultivars.",
	},
	{
		"id": "solar_grid",
		"code": "EN",
		"name": "Solar Grid",
		"branch": "ENERGY",
		"cost": 80,
		"reqs": ["farm_automation", "plant_genetics"],
		"desc": "Unlock Solar Panels, Hydro Turbines, Battery Banks, and Power Poles.",
	},
]

@onready var close_btn: Button = $RootMargin/RootVBox/TopBar/RightBar/CloseButton
@onready var rp_value_lbl: Label = $RootMargin/RootVBox/TopBar/RightBar/RpBox/VBox/RpValueLabel
@onready var count_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/HeaderRow/CountLabel
@onready var graph_lines: TechGraphLines = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/GraphLines

@onready var node_se: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeSE
@onready var node_so: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeSO
@onready var node_ir: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeIR
@onready var node_fm: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeFM
@onready var node_au: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeAU
@onready var node_gn: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeGN
@onready var node_en: TechNodeCard = $RootMargin/RootVBox/MainCenter/MainSplit/PathwaysPanel/VBox/GraphCanvas/NodeEN

@onready var filter_all: Button = $RootMargin/RootVBox/FilterRow/FilterAll
@onready var filter_agri: Button = $RootMargin/RootVBox/FilterRow/FilterAgriculture
@onready var filter_irri: Button = $RootMargin/RootVBox/FilterRow/FilterIrrigation
@onready var filter_mach: Button = $RootMargin/RootVBox/FilterRow/FilterMachinery
@onready var filter_auto: Button = $RootMargin/RootVBox/FilterRow/FilterAutomation
@onready var filter_gen: Button = $RootMargin/RootVBox/FilterRow/FilterGenetics
@onready var filter_eng: Button = $RootMargin/RootVBox/FilterRow/FilterEnergy

@onready var badge_code_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/BadgeCircle/BadgeCodeLabel
@onready var tech_title_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/TechTitleLabel
@onready var tech_desc_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/TechDescLabel
@onready var branch_val_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/BranchValueLabel
@onready var req_val_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/ReqValueLabel
@onready var cost_val_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/CostRow/CostValueLabel
@onready var research_btn: Button = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/ResearchButton
@onready var hint_lbl: Label = $RootMargin/RootVBox/MainCenter/MainSplit/InspectorPanel/VBox/HintLabel

var _nodes_by_id: Dictionary = {}
var _defs_by_id: Dictionary = {}
var _filter_buttons: Dictionary = {}
var _active_branch: String = "ALL"
var _selected_tech_id: String = "soil_analysis"


func _ready() -> void:
	_nodes_by_id = {
		"seed_selection": node_se,
		"soil_analysis": node_so,
		"smart_irrigation": node_ir,
		"field_machinery": node_fm,
		"farm_automation": node_au,
		"plant_genetics": node_gn,
		"solar_grid": node_en,
	}
	for def in TECH_DEFS:
		_defs_by_id[def["id"]] = def

	_filter_buttons = {
		"ALL": filter_all,
		"AGRICULTURE": filter_agri,
		"IRRIGATION": filter_irri,
		"MACHINERY": filter_mach,
		"AUTOMATION": filter_auto,
		"GENETICS": filter_gen,
		"ENERGY": filter_eng,
	}

	for branch_key in _filter_buttons.keys():
		var btn: Button = _filter_buttons[branch_key]
		var key := str(branch_key)
		btn.pressed.connect(func(): _set_filter(key))

	for tid in _nodes_by_id.keys():
		var card: TechNodeCard = _nodes_by_id[tid]
		card.node_selected.connect(_select_node)

	close_btn.pressed.connect(func(): close_requested.emit())
	research_btn.pressed.connect(_on_research_pressed)
	visibility_changed.connect(_on_visibility_changed)
	GameSession.research_updated.connect(func(_p, _u): refresh())

	_setup_edges()
	refresh()


func _unhandled_input(event: InputEvent) -> void:
	if visible and event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_ESCAPE or event.keycode == KEY_T:
			close_requested.emit()
			get_viewport().set_input_as_handled()


func _setup_edges() -> void:
	graph_lines.set_edges([
		[node_se, node_so],
		[node_se, node_ir],
		[node_so, node_fm],
		[node_ir, node_fm],
		[node_fm, node_au],
		[node_fm, node_gn],
		[node_au, node_en],
		[node_gn, node_en],
	])


func _on_visibility_changed() -> void:
	if visible:
		refresh()


func _set_filter(branch: String) -> void:
	_active_branch = branch
	for k in _filter_buttons.keys():
		var btn: Button = _filter_buttons[k]
		btn.theme_type_variation = &"GoldButton" if k == branch else &"OutlineButton"
	refresh()


func _select_node(tech_id: String) -> void:
	_selected_tech_id = tech_id
	hint_lbl.text = "Select a node to inspect its research."
	refresh()


func _get_node_state(def: Dictionary) -> int:
	var tid: String = str(def["id"])
	if GameSession.is_tech_unlocked(tid):
		return TechNodeCard.NodeState.RESEARCHED
	for req in def.get("reqs", []):
		if not GameSession.is_tech_unlocked(str(req)):
			return TechNodeCard.NodeState.LOCKED
	return TechNodeCard.NodeState.AVAILABLE


func refresh() -> void:
	rp_value_lbl.text = "✦ %d" % GameSession.research_points
	var unlocked_count := 0
	for def in TECH_DEFS:
		var tid: String = str(def["id"])
		var state := _get_node_state(def)
		if state == TechNodeCard.NodeState.RESEARCHED:
			unlocked_count += 1
		var card: TechNodeCard = _nodes_by_id.get(tid)
		if card:
			var dimmed: bool = (_active_branch != "ALL" and str(def["branch"]) != _active_branch)
			card.configure(def, state, tid == _selected_tech_id, dimmed)

	count_lbl.text = "%02d — %02d" % [unlocked_count, TECH_DEFS.size()]
	_refresh_inspector()


func _refresh_inspector() -> void:
	var def: Dictionary = _defs_by_id.get(_selected_tech_id, TECH_DEFS[0])
	badge_code_lbl.text = str(def["code"])
	tech_title_lbl.text = str(def["name"])
	tech_desc_lbl.text = str(def["desc"])
	branch_val_lbl.text = str(def["branch"])

	var req_names: Array[String] = []
	for req_id in def.get("reqs", []):
		var rdef: Dictionary = _defs_by_id.get(str(req_id), {})
		req_names.append(str(rdef.get("name", req_id)))
	req_val_lbl.text = "None" if req_names.is_empty() else " & ".join(req_names)

	var cost: int = int(def.get("cost", 0))
	cost_val_lbl.text = "Free" if cost == 0 else "✦ %d RP" % cost

	var state := _get_node_state(def)
	match state:
		TechNodeCard.NodeState.RESEARCHED:
			research_btn.disabled = true
			research_btn.text = "RESEARCHED  ✓"
		TechNodeCard.NodeState.AVAILABLE:
			var can_afford := GameSession.research_points >= cost
			research_btn.disabled = not can_afford
			research_btn.text = "RESEARCH" if can_afford else "NEED %d RP" % cost
		_:
			research_btn.disabled = true
			research_btn.text = "LOCKED"


func _on_research_pressed() -> void:
	var def: Dictionary = _defs_by_id.get(_selected_tech_id, {})
	if def.is_empty():
		return
	var cost: int = int(def.get("cost", 0))
	if _get_node_state(def) != TechNodeCard.NodeState.AVAILABLE:
		return
	if GameSession.unlock_tech(_selected_tech_id, cost):
		hint_lbl.text = "Researched %s!" % str(def["name"])
		refresh()
	else:
		hint_lbl.text = "Not enough Research Points."
