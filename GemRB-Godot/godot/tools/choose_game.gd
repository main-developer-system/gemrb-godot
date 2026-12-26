# The first start: asks for the game's folder. Shown before GemRB's own screens exist, so it is
# plain Godot interface in GemRB's colors.
extends CanvasLayer
signal chosen(folder: String)
var fault: Callable # (folder) -> what is wrong with it, or ""
var note := Label.new()
var dialog := FileDialog.new()

func _ready() -> void:
	layer = 100
	var back := ColorRect.new()
	back.color = Color("14100c")
	back.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(back)
	var middle := CenterContainer.new()
	middle.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(middle)
	var box := VBoxContainer.new()
	box.custom_minimum_size.x = 520
	box.add_theme_constant_override("separation", 16)
	middle.add_child(box)
	if ResourceLoader.exists("res://tools/logo.png"):
		var logo := TextureRect.new()
		logo.texture = load("res://tools/logo.png")
		logo.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		logo.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		logo.texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR
		logo.custom_minimum_size.y = 160
		box.add_child(logo)
	_line(box, "Where is your game?", 26, Color("e9e2ca"))
	_line(box, "This engine plays Baldur's Gate II, or its free demo. Choose the folder it is installed in: the one with the file chitin.key. Saved games go to that folder too.", 15, Color("b8ab8c"))
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 12)
	box.add_child(row)
	var choose := _button(row, "Choose folder…")
	choose.pressed.connect(func(): dialog.popup_centered_ratio(0.8))
	_button(row, "Quit").pressed.connect(func(): get_tree().quit())
	note.custom_minimum_size.y = 44
	_style(note, 15, Color("e0885a"))
	box.add_child(note)
	dialog.file_mode = FileDialog.FILE_MODE_OPEN_DIR
	dialog.access = FileDialog.ACCESS_FILESYSTEM
	dialog.use_native_dialog = true
	dialog.title = "Choose the game's folder"
	dialog.dir_selected.connect(pick)
	add_child(dialog)
	choose.grab_focus()

func pick(folder: String) -> void:
	note.text = fault.call(folder)
	if note.text == "": chosen.emit(folder)

func _line(box: Node, text: String, size: int, color: Color) -> void:
	var l := Label.new()
	l.text = text
	_style(l, size, color)
	box.add_child(l)

func _style(l: Label, size: int, color: Color) -> void:
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART

func _button(row: Node, text: String) -> Button:
	var b := Button.new()
	b.text = text
	b.custom_minimum_size = Vector2(150, 38)
	b.add_theme_color_override("font_color", Color("e9e2ca"))
	for state in ["normal", "hover", "pressed", "focus"]:
		var s := StyleBoxFlat.new()
		s.bg_color = Color({"normal": "3a2c1c", "hover": "4d3a24", "pressed": "2a1f13", "focus": "00000000"}[state])
		s.border_color = Color("c9a45c" if state == "focus" else "7a6038")
		s.set_border_width_all(2 if state == "focus" else 1)
		s.set_corner_radius_all(3)
		b.add_theme_stylebox_override(state, s)
	row.add_child(b)
	return b
