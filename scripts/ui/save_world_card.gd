extends PanelContainer
class_name SaveWorldCard

signal load_requested(save_id: String)
signal delete_requested(save_id: String)

@onready var name_lbl: Label = $HBox/InfoVBox/NameLabel
@onready var meta_lbl: Label = $HBox/InfoVBox/MetaLabel
@onready var date_lbl: Label = $HBox/InfoVBox/DateLabel
@onready var load_btn: Button = $HBox/ActionsVBox/LoadButton
@onready var delete_btn: Button = $HBox/ActionsVBox/DeleteButton

var _save_id: String = ""


func _ready() -> void:
	load_btn.pressed.connect(func(): load_requested.emit(_save_id))
	delete_btn.pressed.connect(func(): delete_requested.emit(_save_id))


func set_save_data(meta: Dictionary) -> void:
	_save_id = str(meta.get("save_id", ""))
	var wname: String = str(meta.get("world_name", "New Frontier"))
	var seed_val: int = int(meta.get("seed", 1337))
	var width: int = int(meta.get("map_width", 512))
	var updated_at: int = int(meta.get("updated_at", 0))
	var date_str: String = str(meta.get("date_str", ""))

	name_lbl.text = wname
	meta_lbl.text = "SEED %06d  ·  %s" % [seed_val, SaveManager.size_label(width)]
	date_lbl.text = SaveManager.format_relative_date(updated_at, date_str)
