extends CanvasLayer

signal slot_selected(idx: int)
signal kit_toggled()
signal crop_cycled()
signal inventory_slot_clicked(idx: int)
signal tech_tree_requested()
signal grafting_lab_requested()
signal pause_requested()
signal inventory_toggled(is_open: bool)
signal rest_requested()
signal contract_ship_requested(contract_slot: int)
signal shop_buy_requested(shop_id: String)
signal chest_deposit_all_requested()
signal chest_withdraw_requested(item_id: int)
signal modal_closed()

const CROP_NAMES: Dictionary = {1: "Wheat", 2: "Corn", 3: "Soy", 4: "Carrot", 5: "Potato"}
const WEATHER_NAMES: Array[String] = ["Clear", "Rain", "Acid Rain", "Storm", "Flood"]
const STRUCTURE_NAMES: Dictionary = {
	1: "Well",
	2: "Water Pump",
	3: "Water Channel",
	4: "Small Sprinkler",
	5: "Pivot Sprinkler",
	6: "Wooden Bridge",
	7: "Solar Panel",
	8: "Hydro Turbine",
	9: "Battery Bank",
	10: "Power Pole",
	11: "Farmhouse",
	12: "Wooden Fence",
	13: "Storage Chest",
	14: "Water Cistern",
	15: "Wind Turbine"
}
const SURFACE_SHORT_NAMES: Array[String] = [
	"Dry Soil",
	"Tilled Soil",
	"Mud Bank",
	"Shallow Water",
	"Deep Water",
	"Rock Cliff",
	"Nitrogen Ore",
	"Phosphorus Ore",
	"Potassium Ore"
]

@onready var day_time_lbl: Label = $TelemetryPanel/VBox/DayTimeLabel
@onready var resources_lbl: Label = $TelemetryPanel/VBox/ResourcesLabel
@onready var stamina_lbl: Label = $TelemetryPanel/VBox/StaminaRow/StaminaLabel
@onready var stamina_bar: ProgressBar = $TelemetryPanel/VBox/StaminaRow/StaminaBar
@onready var active_gear_lbl: Label = $TelemetryPanel/VBox/ActiveGearLabel
@onready var power_lbl: Label = $TelemetryPanel/VBox/PowerLabel
@onready var status_lbl: Label = $TelemetryPanel/VBox/StatusLabel

@onready var objective_title_lbl: Label = $ObjectivePanel/VBox/ObjectiveTitle
@onready var objective_body_lbl: Label = $ObjectivePanel/VBox/ObjectiveBody
@onready var interact_prompt_lbl: Label = $InteractPromptLabel

@onready var farmhouse_panel: PanelContainer = $FarmhousePanel
@onready var farmhouse_rest_btn: Button = $FarmhousePanel/VBox/Header/RestButton
@onready var farmhouse_close_btn: Button = $FarmhousePanel/VBox/Header/CloseButton
@onready var contracts_list: VBoxContainer = $FarmhousePanel/VBox/ContractsList
@onready var shop_list: VBoxContainer = $FarmhousePanel/VBox/ShopList

@onready var chest_panel: PanelContainer = $ChestPanel
@onready var chest_deposit_btn: Button = $ChestPanel/VBox/Header/DepositBlocksButton
@onready var chest_close_btn: Button = $ChestPanel/VBox/Header/CloseButton
@onready var chest_summary_lbl: Label = $ChestPanel/VBox/ChestSummaryLabel
@onready var chest_items_list: VBoxContainer = $ChestPanel/VBox/ChestItemsList

@onready var feedback_lbl: Label = $FeedbackLabel
@onready var inspector_title_lbl: Label = $TileInspector/VBox/InspectorTitle
@onready var inspector_body_lbl: Label = $TileInspector/VBox/InspectorBody

@onready var kit_toggle_btn: Button = $HotbarPanel/VBox/TopBar/KitToggleButton
@onready var crop_cycle_btn: Button = $HotbarPanel/VBox/TopBar/CropCycleButton
@onready var slot_row: HBoxContainer = $HotbarPanel/VBox/SlotRow

@onready var inventory_panel: PanelContainer = $InventoryPanel
@onready var inventory_close_btn: Button = $InventoryPanel/VBox/Header/CloseButton
@onready var inventory_grid: GridContainer = $InventoryPanel/VBox/SlotGrid
@onready var help_panel: PanelContainer = $HelpPanel
@onready var tech_btn: Button = $QuickBar/TechButton
@onready var graft_btn: Button = $QuickBar/GraftButton
@onready var bag_btn: Button = $QuickBar/BagButton
@onready var pause_btn: Button = $QuickBar/PauseButton

var hotbar_buttons: Array[Button] = []
var inventory_buttons: Array[Button] = []
var selected_inv_slot: int = -1
var feedback_timer: float = 0.0
var _last_label_colors: Dictionary = {}
var _last_genetics_unlocked: int = -1

func _ready() -> void:
	kit_toggle_btn.pressed.connect(func(): kit_toggled.emit())
	crop_cycle_btn.pressed.connect(func(): crop_cycled.emit())

	hotbar_buttons.clear()
	for i in range(slot_row.get_child_count()):
		var btn := slot_row.get_child(i) as Button
		if btn:
			var idx := i
			btn.pressed.connect(func(): slot_selected.emit(idx))
			hotbar_buttons.append(btn)

	if inventory_close_btn:
		inventory_close_btn.pressed.connect(func():
			toggle_inventory(false)
			inventory_toggled.emit(false)
		)
	if tech_btn:
		tech_btn.pressed.connect(func(): tech_tree_requested.emit())
	if graft_btn:
		graft_btn.pressed.connect(func(): grafting_lab_requested.emit())
	if bag_btn:
		bag_btn.pressed.connect(func():
			var open := toggle_inventory()
			inventory_toggled.emit(open)
		)
	if pause_btn:
		pause_btn.pressed.connect(func(): pause_requested.emit())
	if farmhouse_rest_btn:
		farmhouse_rest_btn.pressed.connect(func(): rest_requested.emit())
	if farmhouse_close_btn:
		farmhouse_close_btn.pressed.connect(func():
			close_modals()
			modal_closed.emit()
		)
	if chest_deposit_btn:
		chest_deposit_btn.pressed.connect(func(): chest_deposit_all_requested.emit())
	if chest_close_btn:
		chest_close_btn.pressed.connect(func():
			close_modals()
			modal_closed.emit()
		)
	if inventory_grid:
		inventory_buttons.clear()
		for i in range(inventory_grid.get_child_count()):
			var ibtn := inventory_grid.get_child(i) as Button
			if ibtn:
				var idx := i
				ibtn.pressed.connect(func(): inventory_slot_clicked.emit(idx))
				inventory_buttons.append(ibtn)

	refresh_tech_state()


func _process(delta: float) -> void:
	if feedback_timer > 0.0:
		feedback_timer -= minf(delta, 0.1)
		if feedback_timer <= 0.0:
			feedback_timer = 0.0
			_set_label_text(feedback_lbl, "")


func _set_label_text(lbl: Label, txt: String) -> void:
	if lbl and lbl.text != txt:
		lbl.text = txt


func _set_control_visible(ctrl: Control, vis: bool) -> void:
	if ctrl and ctrl.visible != vis:
		ctrl.visible = vis


func _set_label_color(lbl: Label, col: Color) -> void:
	if not lbl:
		return
	var prev: Variant = _last_label_colors.get(lbl, null)
	if prev is Color and prev == col:
		return
	_last_label_colors[lbl] = col
	lbl.add_theme_color_override("font_color", col)


func _set_button_state(btn: Button, txt: String, is_disabled: bool, variation: StringName, mod: Color) -> void:
	if not btn:
		return
	if btn.text != txt:
		btn.text = txt
	if btn.disabled != is_disabled:
		btn.disabled = is_disabled
	if btn.theme_type_variation != variation:
		btn.theme_type_variation = variation
	if btn.modulate != mod:
		btn.modulate = mod


func toggle_visibility() -> bool:
	visible = not visible
	return visible


func show_feedback(msg: String, col: Color = Color.WHITE, duration: float = 3.0) -> void:
	if feedback_lbl:
		_set_label_text(feedback_lbl, msg)
		_set_label_color(feedback_lbl, col)
		feedback_timer = duration


func refresh_tech_state() -> void:
	var genetics_unlocked: int = 1 if GameSession.is_tech_unlocked("plant_genetics") else 0
	if genetics_unlocked == _last_genetics_unlocked:
		return
	_last_genetics_unlocked = genetics_unlocked
	if graft_btn:
		var lbl := "[G] Graft Lab" if genetics_unlocked == 1 else "[G] Graft (Locked)"
		var mod := Color(1.0, 1.0, 1.0) if genetics_unlocked == 1 else Color(0.68, 0.72, 0.68)
		_set_button_state(graft_btn, lbl, false, &"OutlineButton", mod)


func refresh_hotbar(
	selected_slot: int,
	build_kit: int,
	selected_crop_type: int,
	kit_structures: Array,
	active_hybrid_name: String = "",
	equipped_block_name: String = ""
) -> void:
	if hotbar_buttons.size() < 10:
		return
	var crop_label: String = active_hybrid_name if not active_hybrid_name.is_empty() else str(CROP_NAMES.get(selected_crop_type, "Wheat"))
	var short_crop: String = crop_label if crop_label.length() <= 10 else (crop_label.substr(0, 9) + "…")
	var tool_labels: Array[String] = [
		"[1] Digger",
		"[2] Water",
		"[3] Axe/Hmr",
		"[4] %s" % short_crop
	]
	for i in range(4):
		var var_name: StringName = &"GoldButton" if i == selected_slot else &"OutlineButton"
		var mod := Color(1.0, 1.0, 1.0) if i == selected_slot else Color(0.88, 0.90, 0.86)
		_set_button_state(hotbar_buttons[i], tool_labels[i], false, var_name, mod)

	var kit_list: Array = kit_structures[clampi(build_kit, 0, maxi(0, kit_structures.size() - 1))] if not kit_structures.is_empty() else []
	for i in range(5):
		var key_num: int = 5 + i
		var slot_idx: int = 4 + i
		var btn := hotbar_buttons[slot_idx]
		var var_name: StringName = &"GoldButton" if slot_idx == selected_slot else &"OutlineButton"
		var mod := Color(1.0, 1.0, 1.0) if slot_idx == selected_slot else Color(0.88, 0.90, 0.86)
		if i < kit_list.size():
			_set_button_state(btn, "[%d] %s" % [key_num, kit_list[i]["name"]], false, var_name, mod)
		else:
			_set_button_state(btn, "[%d] ---" % key_num, true, var_name, mod)

	var block_lbl := "[0] %s" % (equipped_block_name if not equipped_block_name.is_empty() else "Block")
	var block_var: StringName = &"GoldButton" if selected_slot == 9 else &"OutlineButton"
	var block_mod := Color(1.0, 1.0, 1.0) if selected_slot == 9 else Color(0.88, 0.90, 0.86)
	_set_button_state(hotbar_buttons[9], block_lbl, false, block_var, block_mod)

	if kit_toggle_btn:
		var kit_names := ["Irrigation", "Power Grid", "Homestead"]
		var kit_txt := "[B] Kit: %s" % kit_names[clampi(build_kit, 0, kit_names.size() - 1)]
		if kit_toggle_btn.text != kit_txt:
			kit_toggle_btn.text = kit_txt
	if crop_cycle_btn:
		var crop_txt := "[C] Seed: %s" % crop_label
		if crop_cycle_btn.text != crop_txt:
			crop_cycle_btn.text = crop_txt
	refresh_tech_state()


func update_gameplay_status(
	day_num: int,
	time_of_day: float,
	weather_idx: int,
	power_summary: Dictionary,
	wood_count: int,
	harvested_crops: Dictionary,
	research_points: int,
	active_tool_label: String,
	active_crop_label: String,
	status_text: String = "",
	credits: int = 0,
	stamina: float = 100.0,
	max_stamina: float = 100.0
) -> void:
	var total_mins: int = int(time_of_day * 24.0 * 60.0) % 1440
	var hh: int = total_mins / 60
	var mm: int = total_mins % 60
	var w_str: String = WEATHER_NAMES[weather_idx] if weather_idx >= 0 and weather_idx < WEATHER_NAMES.size() else "Clear"
	_set_label_text(day_time_lbl, "Day %d · %02d:%02d | %s" % [maxi(1, day_num), hh, mm, w_str])

	var total_crops: int = 0
	for k in [1, 2, 3, 4, 5]:
		total_crops += int(harvested_crops.get(k, 0))
	_set_label_text(resources_lbl, "Wood: %d | Crops: %d | Cr: %d | RP: %d" % [wood_count, total_crops, credits, research_points])
	_set_label_text(active_gear_lbl, "Tool: %s | Seed: %s" % [active_tool_label, active_crop_label])

	if stamina_lbl:
		_set_label_text(stamina_lbl, "Stamina: %.0f/%.0f" % [stamina, max_stamina])
	if stamina_bar:
		stamina_bar.max_value = maxf(1.0, max_stamina)
		stamina_bar.value = clampf(stamina, 0.0, max_stamina)

	if power_lbl:
		_set_label_text(
			power_lbl,
			"Power: +%.0fW (S:%.0f H:%.0f W:%.0f) / -%.0fW | Batt: %.0f/%.0fWh" % [
				float(power_summary.get("total_gen", 0.0)),
				float(power_summary.get("solar_gen", 0.0)),
				float(power_summary.get("hydro_gen", 0.0)),
				float(power_summary.get("wind_gen", 0.0)),
				float(power_summary.get("total_demand", 0.0)),
				float(power_summary.get("total_stored", 0.0)),
				float(power_summary.get("total_capacity", 0.0))
			]
		)

	if status_lbl:
		var has_status := not status_text.is_empty()
		_set_control_visible(status_lbl, has_status)
		if has_status:
			_set_label_text(status_lbl, status_text)

	refresh_tech_state()


func update_inspector(targeted_tile: Vector2i, info: Dictionary) -> void:
	if not inspector_body_lbl or not inspector_title_lbl:
		return
	if targeted_tile.x < 0 or targeted_tile.y < 0:
		_set_label_text(inspector_title_lbl, "TARGET TILE")
		_set_label_text(inspector_body_lbl, "Aim at ground within reach...")
		return
	if not info.get("valid", false):
		return

	var has_soil_analysis: bool = GameSession.is_tech_unlocked("soil_analysis")
	var st_idx: int = int(info.get("surface_type", 0))
	var surf_name: String = SURFACE_SHORT_NAMES[st_idx] if st_idx >= 0 and st_idx < SURFACE_SHORT_NAMES.size() else "Soil"
	var aq_tag: String = " [Aquifer]" if (has_soil_analysis and info.get("has_aquifer", false)) else ""
	var tree_tag: String = " [Tree]" if info.get("has_tree", false) else ""
	_set_label_text(inspector_title_lbl, "TILE (%d, %d) // %s%s%s" % [targeted_tile.x, targeted_tile.y, surf_name, aq_tag, tree_tag])

	var body: String = ""
	if has_soil_analysis:
		body = "Moisture: %.0f%% | Compact: %.0f%% | NPK: %.0f/%.0f/%.0f" % [
			float(info.get("moisture", 0.0)),
			float(info.get("compactness", 0.0)),
			float(info.get("nitrogen", 0.0)),
			float(info.get("phosphorus", 0.0)),
			float(info.get("potassium", 0.0))
		]

	var c_type: int = int(info.get("crop_type", 0))
	if c_type > 0:
		var cname: String = CROP_NAMES.get(c_type, "Crop")
		var cgrow: float = float(info.get("crop_growth", 0.0))
		var chp: float = float(info.get("crop_health", 0.0))
		var crop_line: String
		if has_soil_analysis:
			var ready_tag: String = " [READY!]" if cgrow >= 100.0 else ""
			crop_line = "Crop: %s | Growth: %.0f%%%s | Health: %.0f%%" % [cname, cgrow, ready_tag, chp]
		else:
			var stage_tag: String = "READY!" if cgrow >= 100.0 else ("Growing" if cgrow >= 35.0 else "Sprouting")
			crop_line = "Crop: %s [%s]" % [cname, stage_tag]
		body = crop_line if body.is_empty() else (body + "\n" + crop_line)

	var s_type: int = int(info.get("structure_type", 0))
	if s_type > 0:
		var sname: String = STRUCTURE_NAMES.get(s_type, "Structure")
		var wp: float = float(info.get("water_pressure", 0.0))
		var pwr: int = int(info.get("powered", 0))
		var struct_line: String
		if has_soil_analysis:
			var pgen: float = float(info.get("power_gen", 0.0))
			var pstor: float = float(info.get("power_stored", 0.0))
			var pcap: float = float(info.get("power_capacity", 3600.0))
			var gid: int = int(info.get("power_grid_id", -1))
			if s_type in [7, 8, 15]:
				struct_line = "%s: +%.1f W | Grid #%d" % [sname, pgen, gid]
			elif s_type == 9:
				struct_line = "%s: %.0f / %.0f Wh | Grid #%d" % [sname, pstor, pcap, gid]
			elif s_type == 14:
				var wstor: float = float(info.get("water_stored", 0.0))
				var wcap: float = float(info.get("water_capacity", 100.0))
				struct_line = "%s: %.0f/%.0f | Pressure: %.0f" % [sname, wstor, wcap, wp]
			elif s_type in [2, 4, 5]:
				var status_txt := "ACTIVE" if (wp > 0.0 and pwr >= 50) else ("NO POWER" if pwr < 50 else "NO WATER")
				struct_line = "%s [%s] | Water: %.0f | Power: %d%%" % [sname, status_txt, wp, pwr]
			else:
				struct_line = "%s | Water Pressure: %.0f | Grid #%d" % [sname, wp, gid]
		else:
			if s_type in [2, 4, 5]:
				var status_txt := "ACTIVE" if (wp > 0.0 and pwr >= 50) else ("NO POWER" if pwr < 50 else "NO WATER")
				struct_line = "%s [%s]" % [sname, status_txt]
			else:
				struct_line = sname
		body = struct_line if body.is_empty() else (body + "\n" + struct_line)

	if not has_soil_analysis:
		var hint_line := "Research Soil Analysis [T] for NPK & moisture."
		body = hint_line if body.is_empty() else (body + "\n" + hint_line)

	_set_label_text(inspector_body_lbl, body)


func set_controls_hint_visible(is_visible: bool) -> void:
	_set_control_visible(help_panel, is_visible)


func toggle_inventory(show_panel: Variant = null) -> bool:
	if not inventory_panel:
		return false
	if show_panel == null:
		inventory_panel.visible = not inventory_panel.visible
	else:
		inventory_panel.visible = bool(show_panel)
	if not inventory_panel.visible:
		selected_inv_slot = -1
	return inventory_panel.visible


func refresh_inventory(slots: Array) -> void:
	for i in range(inventory_buttons.size()):
		var btn := inventory_buttons[i]
		var txt := ""
		var tip := ""
		var occupied := false
		if i < slots.size():
			var s: Dictionary = slots[i]
			var item_id := int(s.get("item_id", 0))
			var count := int(s.get("count", 0))
			var item_name := str(s.get("name", ""))
			if item_id > 0 and count > 0:
				occupied = true
				txt = "%s\nx%d" % [item_name, count]
				var is_block := bool(s.get("is_block", item_id > 1000 and item_id <= 1015))
				tip = "%s (x%d) — %s" % [item_name, count, "Click to equip in [0]" if is_block else "Click to move/swap"]
		var mod := Color(1.0, 0.9, 0.5, 1.0) if i == selected_inv_slot else (Color(1.0, 1.0, 1.0, 1.0) if occupied else Color(0.75, 0.80, 0.76, 0.55))
		if btn.text != txt:
			btn.text = txt
		if btn.tooltip_text != tip:
			btn.tooltip_text = tip
		if btn.modulate != mod:
			btn.modulate = mod


func update_objective(title: String, body: String) -> void:
	_set_label_text(objective_title_lbl, title)
	_set_label_text(objective_body_lbl, body)


func set_interact_prompt(prompt_text: String) -> void:
	if not interact_prompt_lbl:
		return
	var vis := not prompt_text.is_empty()
	_set_control_visible(interact_prompt_lbl, vis)
	if vis:
		_set_label_text(interact_prompt_lbl, prompt_text)


func is_modal_open() -> bool:
	return (farmhouse_panel != null and farmhouse_panel.visible) or (chest_panel != null and chest_panel.visible)


func close_modals() -> void:
	_set_control_visible(farmhouse_panel, false)
	_set_control_visible(chest_panel, false)


func open_farmhouse(contracts: Array, shop_items: Array, credits: int, get_have_count: Callable) -> void:
	if not farmhouse_panel:
		return
	_set_control_visible(chest_panel, false)
	_set_control_visible(farmhouse_panel, true)

	for ch in contracts_list.get_children():
		ch.queue_free()
	if contracts.is_empty():
		var empty_lbl := Label.new()
		empty_lbl.text = "All daily contracts shipped! Rest until dawn for new orders."
		contracts_list.add_child(empty_lbl)
	else:
		for c in contracts:
			var row := HBoxContainer.new()
			var lbl := Label.new()
			lbl.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			var have: int = int(get_have_count.call(c))
			var need: int = int(c.get("amount", 1))
			lbl.text = "%s: %s (%d/%d) -> +%d Cr, +%d RP" % [
				str(c.get("title", "Contract")),
				str(c.get("item_name", "Item")),
				have, need,
				int(c.get("credits", 0)),
				int(c.get("rp", 0))
			]
			var btn := Button.new()
			btn.text = "Ship"
			btn.custom_minimum_size = Vector2(72, 28)
			btn.disabled = have < need
			var slot_idx := int(c.get("slot", 0))
			btn.pressed.connect(func(): contract_ship_requested.emit(slot_idx))
			row.add_child(lbl)
			row.add_child(btn)
			contracts_list.add_child(row)

	for ch in shop_list.get_children():
		ch.queue_free()
	for s in shop_items:
		var row := HBoxContainer.new()
		var lbl := Label.new()
		lbl.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		var cost: int = int(s.get("cost", 0))
		lbl.text = "%s — %d Cr" % [str(s.get("name", "Supply")), cost]
		var btn := Button.new()
		btn.text = "Buy"
		btn.custom_minimum_size = Vector2(72, 28)
		btn.disabled = credits < cost
		var sid := str(s.get("id", ""))
		btn.pressed.connect(func(): shop_buy_requested.emit(sid))
		row.add_child(lbl)
		row.add_child(btn)
		shop_list.add_child(row)


func open_chest(chest_items: Array) -> void:
	if not chest_panel:
		return
	_set_control_visible(farmhouse_panel, false)
	_set_control_visible(chest_panel, true)

	for ch in chest_items_list.get_children():
		ch.queue_free()
	if chest_items.is_empty():
		_set_label_text(chest_summary_lbl, "Chest is empty. Store blocks from your bag to keep inventory clear.")
	else:
		_set_label_text(chest_summary_lbl, "Stored items (%d stack types):" % chest_items.size())
		for entry in chest_items:
			var row := HBoxContainer.new()
			var lbl := Label.new()
			lbl.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			lbl.text = "%s x%d" % [str(entry.get("name", "Item")), int(entry.get("count", 0))]
			var btn := Button.new()
			btn.text = "Take"
			btn.custom_minimum_size = Vector2(72, 28)
			var iid := int(entry.get("item_id", 0))
			btn.pressed.connect(func(): chest_withdraw_requested.emit(iid))
			row.add_child(lbl)
			row.add_child(btn)
			chest_items_list.add_child(row)
