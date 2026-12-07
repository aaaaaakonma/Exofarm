extends Control

signal close_requested
signal hybrid_created(hybrid_data: Dictionary)

const CROPS: Array[Dictionary] = [
	{
		"id": "carrot",
		"name": "Carrot",
		"art": 0,
		"crop_type": 4,
		"trait": "Strong roots",
		"desc": "Adaptable deep taproot",
		"prefix": 1,   # CropPrefix::THICK_STEM
		"suffix": 1,   # CropSuffix::TAP_ROOT
		"implicit": 1, # CropImplicit::WILD
	},
	{
		"id": "corn",
		"name": "Corn",
		"art": 1,
		"crop_type": 2,
		"trait": "High yield",
		"desc": "Productive succulent grain",
		"prefix": 3,   # CropPrefix::SUCCULENT_FRUIT
		"suffix": 2,   # CropSuffix::FIBROUS_ROOT
		"implicit": 2, # CropImplicit::DOMESTICATED
	},
	{
		"id": "wheat",
		"name": "Wheat",
		"art": 2,
		"crop_type": 1,
		"trait": "Hardy stalk",
		"desc": "Resilient heirloom cereal",
		"prefix": 2,   # CropPrefix::BROAD_LEAF
		"suffix": 4,   # CropSuffix::ADVENTITIOUS_ROOT
		"implicit": 3, # CropImplicit::HEIRLOOM
	},
	{
		"id": "soy",
		"name": "Soy",
		"art": 3,
		"crop_type": 3,
		"trait": "Nitrogen fixer",
		"desc": "Enriches surrounding soil",
		"prefix": 4,   # CropPrefix::THORNY_STEM
		"suffix": 5,   # CropSuffix::MYCORRHIZAL_ROOT
		"implicit": 4, # CropImplicit::ORGANIC
	},
	{
		"id": "potato",
		"name": "Potato",
		"art": 7,
		"crop_type": 5,
		"trait": "Dense tubers",
		"desc": "Drought-hardy tuber crop",
		"prefix": 5,   # CropPrefix::VARIEGATED_LEAF
		"suffix": 3,   # CropSuffix::TUBEROUS_ROOT
		"implicit": 2, # CropImplicit::DOMESTICATED
	},
]

const HYBRID_RECIPES: Dictionary = {
	"carrot+corn": {
		"name": "Sunroot Maize",
		"desc": "Deep-rooted high-yield grain. (Succulent Fruit, Taproot)",
		"crop_type": 2,
		"prefix": 3,
		"suffix": 1,
		"implicit": 2,
	},
	"carrot+potato": {
		"name": "Deep-Earth Spud",
		"desc": "Compaction-proof tuberous cultivar suited to rocky soils.",
		"crop_type": 5,
		"prefix": 1,
		"suffix": 3,
		"implicit": 4,
	},
	"carrot+soy": {
		"name": "Nitro-Root Bean",
		"desc": "Symbiotic legume restoring depleted NPK beds.",
		"crop_type": 3,
		"prefix": 4,
		"suffix": 5,
		"implicit": 1,
	},
	"carrot+wheat": {
		"name": "Amber Tapwheat",
		"desc": "Anchored golden grain adapted to sloped terraces.",
		"crop_type": 1,
		"prefix": 1,
		"suffix": 1,
		"implicit": 3,
	},
	"corn+potato": {
		"name": "Goldstarch Maize",
		"desc": "Drought-storing high-yield grain with dense starch reserves.",
		"crop_type": 2,
		"prefix": 3,
		"suffix": 3,
		"implicit": 2,
	},
	"corn+soy": {
		"name": "Prairie Polycrop",
		"desc": "Self-fertilizing high-yield stalk with mycorrhizal roots.",
		"crop_type": 2,
		"prefix": 3,
		"suffix": 5,
		"implicit": 4,
	},
	"corn+wheat": {
		"name": "Sovereign Grain",
		"desc": "Broad-leaf cereal resistant to seasonal flooding.",
		"crop_type": 2,
		"prefix": 2,
		"suffix": 4,
		"implicit": 3,
	},
	"potato+soy": {
		"name": "Rhizo-Tuber",
		"desc": "Phosphorus-generating hardy tuber with resilient stems.",
		"crop_type": 5,
		"prefix": 4,
		"suffix": 5,
		"implicit": 1,
	},
	"potato+wheat": {
		"name": "Highland Tuberwheat",
		"desc": "Heirloom cereal with drought-storing tuberous roots.",
		"crop_type": 1,
		"prefix": 5,
		"suffix": 3,
		"implicit": 3,
	},
	"soy+wheat": {
		"name": "Verdant Spelt",
		"desc": "Flood-tolerant heirloom cereal with symbiotic soil support.",
		"crop_type": 1,
		"prefix": 2,
		"suffix": 5,
		"implicit": 4,
	},
}

@onready var close_btn: Button = $RootMargin/RootVBox/TopBar/RightBar/CloseButton
@onready var lab_count_lbl: Label = $RootMargin/RootVBox/TopBar/RightBar/LabBadge/CountLabel

@onready var root_art: CropArtwork = $RootMargin/RootVBox/CenterStage/StageRow/RootstockCol/RootstockCard/VBox/Art
@onready var root_name_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/RootstockCol/RootstockCard/VBox/NameLabel
@onready var root_trait_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/RootstockCol/RootstockCard/VBox/TraitLabel
@onready var root_desc_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/RootstockCol/RootstockCard/VBox/DescLabel
@onready var root_option: OptionButton = $RootMargin/RootVBox/CenterStage/StageRow/RootstockCol/RootstockCard/VBox/RootstockOption

@onready var scion_art: CropArtwork = $RootMargin/RootVBox/CenterStage/StageRow/ScionCol/ScionCard/VBox/Art
@onready var scion_name_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ScionCol/ScionCard/VBox/NameLabel
@onready var scion_trait_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ScionCol/ScionCard/VBox/TraitLabel
@onready var scion_desc_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ScionCol/ScionCard/VBox/DescLabel
@onready var scion_option: OptionButton = $RootMargin/RootVBox/CenterStage/StageRow/ScionCol/ScionCard/VBox/ScionOption

@onready var result_art: CropArtwork = $RootMargin/RootVBox/CenterStage/StageRow/ResultCol/ResultCard/VBox/Art
@onready var result_name_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ResultCol/ResultCard/VBox/ResultNameLabel
@onready var result_desc_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ResultCol/ResultCard/VBox/ResultDescLabel
@onready var graft_btn: Button = $RootMargin/RootVBox/CenterStage/StageRow/ResultCol/GraftButton
@onready var status_lbl: Label = $RootMargin/RootVBox/CenterStage/StageRow/ResultCol/StatusLabel


func _ready() -> void:
	_populate_options()
	close_btn.pressed.connect(func(): close_requested.emit())
	root_option.item_selected.connect(func(_idx: int): _on_selection_changed())
	scion_option.item_selected.connect(func(_idx: int): _on_selection_changed())
	graft_btn.pressed.connect(_on_graft_pressed)
	visibility_changed.connect(_on_visibility_changed)
	_on_selection_changed()


func _unhandled_input(event: InputEvent) -> void:
	if visible and event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_ESCAPE or event.keycode == KEY_G:
			close_requested.emit()
			get_viewport().set_input_as_handled()


func _on_visibility_changed() -> void:
	if visible:
		_refresh_lab_badge()
		_on_selection_changed()


func _populate_options() -> void:
	root_option.clear()
	scion_option.clear()
	for crop in CROPS:
		root_option.add_item(str(crop["name"]))
		scion_option.add_item(str(crop["name"]))
	root_option.select(0) # Carrot
	scion_option.select(1) # Corn


func _refresh_lab_badge() -> void:
	lab_count_lbl.text = "%02d" % GameSession.discovered_hybrids.size()


func _build_hybrid_for_pair(r_crop: Dictionary, s_crop: Dictionary) -> Dictionary:
	var id_a: String = str(r_crop["id"])
	var id_b: String = str(s_crop["id"])
	var pair: Array[String] = [id_a, id_b]
	pair.sort()
	var key: String = "%s+%s" % [pair[0], pair[1]]

	if id_a == id_b:
		return {
			"id": key,
			"name": "Purebred %s" % str(r_crop["name"]),
			"desc": "Stabilized cultivar preserving %s." % str(r_crop["trait"]).to_lower(),
			"crop_type": int(r_crop["crop_type"]),
			"prefix": int(r_crop["prefix"]),
			"suffix": int(r_crop["suffix"]),
			"implicit": int(r_crop["implicit"]),
		}
	if HYBRID_RECIPES.has(key):
		var rec: Dictionary = HYBRID_RECIPES[key]
		return {
			"id": key,
			"name": str(rec["name"]),
			"desc": str(rec["desc"]),
			"crop_type": int(rec["crop_type"]),
			"prefix": int(rec["prefix"]),
			"suffix": int(rec["suffix"]),
			"implicit": int(rec.get("implicit", 0)),
		}
	return {
		"id": key,
		"name": "%s-%s Hybrid" % [str(r_crop["name"]), str(s_crop["name"])],
		"desc": "Combines %s with %s." % [str(r_crop["trait"]).to_lower(), str(s_crop["trait"]).to_lower()],
		"crop_type": int(s_crop["crop_type"]),
		"prefix": int(s_crop["prefix"]),
		"suffix": int(r_crop["suffix"]),
		"implicit": int(s_crop["implicit"]),
	}


func _on_selection_changed() -> void:
	var r_idx: int = clampi(root_option.selected, 0, CROPS.size() - 1)
	var s_idx: int = clampi(scion_option.selected, 0, CROPS.size() - 1)
	var r_crop: Dictionary = CROPS[r_idx]
	var s_crop: Dictionary = CROPS[s_idx]

	root_art.art_kind = int(r_crop["art"])
	root_name_lbl.text = str(r_crop["name"])
	root_trait_lbl.text = str(r_crop["trait"])
	root_desc_lbl.text = str(r_crop["desc"])

	scion_art.art_kind = int(s_crop["art"])
	scion_name_lbl.text = str(s_crop["name"])
	scion_trait_lbl.text = str(s_crop["trait"])
	scion_desc_lbl.text = str(s_crop["desc"])

	var unlocked: bool = GameSession.is_tech_unlocked("plant_genetics")
	var candidate: Dictionary = _build_hybrid_for_pair(r_crop, s_crop)
	var existing: Dictionary = GameSession.find_discovered_hybrid(str(candidate["id"]))

	if not existing.is_empty():
		result_art.art_kind = 5
		result_name_lbl.text = str(existing.get("name", candidate["name"]))
		result_desc_lbl.text = str(existing.get("desc", candidate["desc"]))
		graft_btn.disabled = not unlocked
		graft_btn.text = "EQUIP CULTIVAR" if unlocked else "LOCKED (PLANT GENETICS)"
		status_lbl.text = "Already discovered — equip anytime with no RP cost." if unlocked else "Research Plant Genetics [T] to use the lab."
	else:
		_reset_result_preview()
		graft_btn.disabled = not unlocked
		graft_btn.text = "GRAFT PLANTS   +" if unlocked else "LOCKED (PLANT GENETICS)"
		if not unlocked:
			status_lbl.text = "Research Plant Genetics [T] to graft hybrids."


func _reset_result_preview() -> void:
	result_art.art_kind = 4 # Unknown
	result_name_lbl.text = "Unknown Hybrid"
	result_desc_lbl.text = "Combine the selected crops to reveal the result."
	status_lbl.text = ""


func equip_discovered_hybrid(hybrid_id: String) -> bool:
	var found: Dictionary = GameSession.find_discovered_hybrid(hybrid_id)
	if found.is_empty():
		return false
	result_art.art_kind = 5
	result_name_lbl.text = str(found.get("name", "Hybrid"))
	result_desc_lbl.text = str(found.get("desc", ""))
	status_lbl.text = "Equipped %s." % result_name_lbl.text
	hybrid_created.emit(found.duplicate(true))
	return true


func _on_graft_pressed() -> void:
	if not GameSession.is_tech_unlocked("plant_genetics"):
		status_lbl.text = "Research Plant Genetics [T] first!"
		return
	var r_crop: Dictionary = CROPS[clampi(root_option.selected, 0, CROPS.size() - 1)]
	var s_crop: Dictionary = CROPS[clampi(scion_option.selected, 0, CROPS.size() - 1)]
	var hybrid: Dictionary = _build_hybrid_for_pair(r_crop, s_crop)
	var already_known: bool = not GameSession.find_discovered_hybrid(str(hybrid["id"])).is_empty()

	GameSession.record_hybrid(hybrid)
	if not already_known:
		GameSession.add_research_points(15)
		status_lbl.text = "New Hybrid Discovered! (+15 RP)"
	else:
		status_lbl.text = "Cultivar equipped (already discovered, no RP cost)."

	result_art.art_kind = 5 # Hybrid crest
	result_name_lbl.text = str(hybrid["name"])
	result_desc_lbl.text = str(hybrid["desc"])
	graft_btn.text = "EQUIP CULTIVAR"
	_refresh_lab_badge()
	hybrid_created.emit(hybrid)
