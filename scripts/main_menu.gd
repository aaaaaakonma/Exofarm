extends Control

@onready var menu_center: CenterContainer = $MenuCenter
@onready var footer_margin: MarginContainer = $FooterMargin
@onready var play_btn: Button = $MenuCenter/VBox/ButtonsVBox/PlayButton
@onready var play_text_lbl: Label = $MenuCenter/VBox/ButtonsVBox/PlayButton/Row/Text
@onready var save_mgmt_btn: Button = $MenuCenter/VBox/ButtonsVBox/SaveMgmtButton
@onready var settings_btn: Button = $MenuCenter/VBox/ButtonsVBox/SettingsButton
@onready var quit_btn: Button = $MenuCenter/VBox/ButtonsVBox/QuitButton
@onready var status_lbl: Label = $MenuCenter/VBox/StatusLabel
@onready var save_management: Control = $SaveManagement
@onready var settings_menu: Control = $SettingsMenu


func _ready() -> void:
	get_tree().paused = false
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	_show_main_menu()

	play_btn.pressed.connect(_on_play_pressed)
	save_mgmt_btn.pressed.connect(_show_save_management)
	settings_btn.pressed.connect(_show_settings)
	quit_btn.pressed.connect(_on_quit_pressed)
	save_management.back_requested.connect(_show_main_menu)
	settings_menu.back_requested.connect(_show_main_menu)


func _show_main_menu() -> void:
	menu_center.visible = true
	footer_margin.visible = true
	save_management.visible = false
	settings_menu.visible = false
	status_lbl.text = ""
	var saves: Array[Dictionary] = SaveManager.list_saves()
	play_text_lbl.text = "Continue" if not saves.is_empty() else "Play"


func _show_save_management() -> void:
	menu_center.visible = false
	footer_margin.visible = false
	settings_menu.visible = false
	save_management.visible = true


func _show_settings() -> void:
	menu_center.visible = false
	footer_margin.visible = false
	save_management.visible = false
	settings_menu.visible = true


func _on_play_pressed() -> void:
	var saves: Array[Dictionary] = SaveManager.list_saves()
	if not saves.is_empty():
		var latest_id: String = str(saves[0].get("save_id", ""))
		if GameSession.load_saved_world(latest_id):
			play_btn.disabled = true
			status_lbl.text = "Loading %s..." % str(saves[0].get("world_name", "Frontier"))
			get_tree().change_scene_to_file("res://main.tscn")
			return
	play_btn.disabled = true
	status_lbl.text = "Generating new frontier..."
	GameSession.start_new_world("New Frontier", 1337, 512, 512)
	get_tree().change_scene_to_file("res://main.tscn")


func _on_quit_pressed() -> void:
	get_tree().quit()
