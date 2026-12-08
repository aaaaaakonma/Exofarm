extends Control

signal back_requested

@onready var backdrop: Control = $Backdrop
@onready var dim_overlay: ColorRect = $DimOverlay
@onready var back_btn: Button = $RootMargin/RootVBox/TopBar/RightSpacer/BackButton

@onready var display_tab_btn: Button = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/TabsHBox/DisplayTabButton
@onready var audio_tab_btn: Button = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/TabsHBox/AudioTabButton
@onready var gameplay_tab_btn: Button = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/TabsHBox/GameplayTabButton

@onready var display_page: VBoxContainer = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/DisplayPage
@onready var audio_page: VBoxContainer = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage
@onready var gameplay_page: VBoxContainer = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage

@onready var res_option: OptionButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/DisplayPage/ResolutionRow/ResolutionOption
@onready var quality_option: OptionButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/DisplayPage/QualityRow/QualityOption
@onready var fullscreen_toggle: BaseButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/DisplayPage/FullscreenRow/FullscreenToggle
@onready var vsync_toggle: BaseButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/DisplayPage/VsyncRow/VsyncToggle

@onready var master_slider: HSlider = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/MasterRow/MasterSlider
@onready var master_val_lbl: Label = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/MasterRow/MasterValue
@onready var music_slider: HSlider = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/MusicRow/MusicSlider
@onready var music_val_lbl: Label = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/MusicRow/MusicValue
@onready var sfx_slider: HSlider = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/SfxRow/SfxSlider
@onready var sfx_val_lbl: Label = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/SfxRow/SfxValue
@onready var mute_toggle: BaseButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/AudioPage/MuteRow/MuteToggle

@onready var sens_slider: HSlider = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage/SensitivityRow/SensitivitySlider
@onready var sens_val_lbl: Label = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage/SensitivityRow/SensitivityValue
@onready var invert_y_toggle: BaseButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage/InvertYRow/InvertYToggle
@onready var hint_toggle: BaseButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage/HintRow/HintToggle
@onready var autosave_option: OptionButton = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/GameplayPage/AutosaveRow/AutosaveOption

@onready var reset_btn: Button = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/FooterRow/ResetButton
@onready var status_lbl: Label = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/FooterRow/StatusLabel
@onready var apply_btn: Button = $RootMargin/RootVBox/CenterContainer/MainCard/CardVBox/FooterRow/ApplyButton

var _active_tab: int = 0
var _draft: Dictionary = {}


func _ready() -> void:
	_populate_options()
	back_btn.pressed.connect(func(): back_requested.emit())
	display_tab_btn.pressed.connect(func(): _select_tab(0))
	audio_tab_btn.pressed.connect(func(): _select_tab(1))
	gameplay_tab_btn.pressed.connect(func(): _select_tab(2))

	master_slider.value_changed.connect(func(v: float): master_val_lbl.text = "%d%%" % int(round(v)))
	music_slider.value_changed.connect(func(v: float): music_val_lbl.text = "%d%%" % int(round(v)))
	sfx_slider.value_changed.connect(func(v: float): sfx_val_lbl.text = "%d%%" % int(round(v)))
	sens_slider.value_changed.connect(func(v: float): sens_val_lbl.text = "%.2f" % v)

	reset_btn.pressed.connect(_on_reset_pressed)
	apply_btn.pressed.connect(_on_apply_pressed)
	visibility_changed.connect(_on_visibility_changed)

	_select_tab(0)
	_load_from_session()


func _unhandled_input(event: InputEvent) -> void:
	if visible and event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE:
		back_requested.emit()
		get_viewport().set_input_as_handled()


func set_overlay_mode(is_overlay: bool) -> void:
	if is_node_ready():
		backdrop.visible = not is_overlay
		dim_overlay.visible = is_overlay


func _on_visibility_changed() -> void:
	if visible:
		status_lbl.text = ""
		_load_from_session()


func _populate_options() -> void:
	res_option.clear()
	for r in SettingsManager.RESOLUTIONS:
		res_option.add_item("%d × %d" % [r.x, r.y])

	quality_option.clear()
	for q in SettingsManager.QUALITY_LABELS:
		quality_option.add_item(q)

	autosave_option.clear()
	autosave_option.add_item("Off")
	autosave_option.add_item("Every 5 Minutes")
	autosave_option.add_item("Every 10 Minutes")
	autosave_option.add_item("Every 15 Minutes")


const WOOD_NORM_TEX: Texture2D = preload("res://assets/ui/wood_button_normal.png")
const WOOD_HOVER_TEX: Texture2D = preload("res://assets/ui/wood_button_hover.png")

func _make_tab_style(tex: Texture2D) -> StyleBoxTexture:
	var sb := StyleBoxTexture.new()
	sb.texture = tex
	return sb

func _select_tab(tab_idx: int) -> void:
	_active_tab = tab_idx
	display_page.visible = (tab_idx == 0)
	audio_page.visible = (tab_idx == 1)
	gameplay_page.visible = (tab_idx == 2)

	var tabs: Array[Button] = [display_tab_btn, audio_tab_btn, gameplay_tab_btn]
	var active_style := _make_tab_style(WOOD_NORM_TEX)
	var inactive_style := _make_tab_style(WOOD_HOVER_TEX)
	for i in range(tabs.size()):
		var btn: Button = tabs[i]
		var is_active: bool = (i == tab_idx)
		btn.add_theme_stylebox_override("normal", active_style if is_active else inactive_style)
		btn.add_theme_stylebox_override("hover", active_style)
		btn.add_theme_color_override("font_color", Color.WHITE if is_active else Color.BLACK)


func _load_from_session() -> void:
	_draft = GameSession.settings.duplicate(true)
	if _draft.is_empty():
		_draft = SettingsManager.get_defaults()

	res_option.select(clampi(int(_draft.get("resolution_index", 2)), 0, res_option.item_count - 1))
	quality_option.select(clampi(int(_draft.get("graphics_quality", 2)), 0, quality_option.item_count - 1))
	fullscreen_toggle.button_pressed = bool(_draft.get("fullscreen", true))
	vsync_toggle.button_pressed = bool(_draft.get("vsync", true))

	master_slider.value = float(_draft.get("master_volume", 0.85)) * 100.0
	music_slider.value = float(_draft.get("music_volume", 0.70)) * 100.0
	sfx_slider.value = float(_draft.get("sfx_volume", 0.85)) * 100.0
	master_val_lbl.text = "%d%%" % int(round(master_slider.value))
	music_val_lbl.text = "%d%%" % int(round(music_slider.value))
	sfx_val_lbl.text = "%d%%" % int(round(sfx_slider.value))
	mute_toggle.button_pressed = bool(_draft.get("muted", false))

	sens_slider.value = float(_draft.get("mouse_sensitivity", 0.16))
	sens_val_lbl.text = "%.2f" % sens_slider.value
	invert_y_toggle.button_pressed = bool(_draft.get("invert_y", false))
	hint_toggle.button_pressed = bool(_draft.get("show_controls_hint", true))
	autosave_option.select(clampi(int(_draft.get("autosave_index", 1)), 0, autosave_option.item_count - 1))


func _collect_draft() -> Dictionary:
	return {
		"resolution_index": maxi(0, res_option.selected),
		"graphics_quality": maxi(0, quality_option.selected),
		"fullscreen": fullscreen_toggle.button_pressed,
		"vsync": vsync_toggle.button_pressed,
		"master_volume": clampf(master_slider.value / 100.0, 0.0, 1.0),
		"music_volume": clampf(music_slider.value / 100.0, 0.0, 1.0),
		"sfx_volume": clampf(sfx_slider.value / 100.0, 0.0, 1.0),
		"muted": mute_toggle.button_pressed,
		"mouse_sensitivity": clampf(sens_slider.value, 0.05, 0.5),
		"invert_y": invert_y_toggle.button_pressed,
		"show_controls_hint": hint_toggle.button_pressed,
		"autosave_index": maxi(0, autosave_option.selected),
	}


func _on_apply_pressed() -> void:
	_draft = _collect_draft()
	GameSession.update_settings(_draft)
	status_lbl.text = "Changes applied and saved."


func _on_reset_pressed() -> void:
	_draft = GameSession.reset_settings()
	_load_from_session()
	status_lbl.text = "Defaults restored."
