# Area viewer for checking the tile renderer against GemRB.
# Keys: arrows/drag pan, wheel zoom, Space pause anims, W walls, O toggle all doors,
#       N night tint, PgUp/PgDn previous/next area.
# Args after "--": area=AR0602 shot=path.png (save a screenshot after loading, then quit)
extends Node2D

var res := IEResources.new()
var area := IEArea.new()
var cam := Camera2D.new()
var label := Label.new()
var areas: PackedStringArray = []
var index := 0
var doors_open := false
var night := false
var shot := ""
var frames := 0
var shot_zoom := 0.0
var shot_at := Vector2(-1, -1)

func _ready() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	add_child(area)
	add_child(cam)
	var ui := CanvasLayer.new()
	add_child(ui)
	ui.add_child(label)
	label.position = Vector2(8, 8)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 4)
	for name in ["AR0602", "AR0603", "AR0604", "AR0700", "AR0601", "AR0603", "AR0606", "AR0607"]:
		if res.exists(name, 0x3E9) and not areas.has(name):
			areas.append(name)
	var want := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("area="): want = a.substr(5)
		if a.begins_with("shot="): shot = a.substr(5)
		if a.begins_with("zoom="): shot_zoom = float(a.substr(5))
		if a.begins_with("at="): var xy := a.substr(3).split(","); shot_at = Vector2(float(xy[0]), float(xy[1]))
		if a == "walls=1": area.show_walls = true
	if want != "":
		index = max(0, areas.find(want))
		if areas.find(want) < 0: areas.insert(0, want); index = 0
	_load()

func _load() -> void:
	var t0 := Time.get_ticks_usec()
	var ok := area.load_area(res, areas[index], true)
	var ms := (Time.get_ticks_usec() - t0) / 1000.0
	var sz := area.get_area_size()
	cam.position = sz / 2
	cam.zoom = Vector2.ONE * 0.5 if shot == "" else Vector2.ONE * max(get_viewport_rect().size.x / sz.x, get_viewport_rect().size.y / sz.y) * 0.999
	if shot != "": cam.zoom = Vector2.ONE * min(get_viewport_rect().size.x / sz.x, get_viewport_rect().size.y / sz.y)
	if shot_zoom > 0: cam.zoom = Vector2.ONE * shot_zoom
	if shot_at.x >= 0: cam.position = shot_at
	label.text = "%s  %s  %dx%d px, %d tiles, %d doors, loaded in %.1f ms" % [areas[index], "ok" if ok else "FAILED", sz.x, sz.y, area.get_tile_count(), area.get_door_names().size(), ms]
	print(label.text)

func _process(delta: float) -> void:
	var v := Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	cam.position += v * 900.0 * delta / cam.zoom.x
	if shot != "":
		frames += 1
		if frames == 30:
			get_viewport().get_texture().get_image().save_png(shot)
			print("saved ", shot)
			get_tree().quit()

func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseMotion and e.button_mask & MOUSE_BUTTON_MASK_LEFT:
		cam.position -= e.relative / cam.zoom.x
	elif e is InputEventMouseButton and e.pressed:
		if e.button_index == MOUSE_BUTTON_WHEEL_UP: cam.zoom *= 1.1
		elif e.button_index == MOUSE_BUTTON_WHEEL_DOWN: cam.zoom /= 1.1
	elif e is InputEventKey and e.pressed and not e.echo:
		match e.keycode:
			KEY_SPACE: area.paused = not area.paused
			KEY_W: area.show_walls = not area.show_walls
			KEY_O:
				doors_open = not doors_open
				for d in area.get_door_names(): area.set_door_open(d, doors_open)
			KEY_N:
				night = not night
				area.set_tint(Color(0.55, 0.55, 0.75) if night else Color.WHITE)
			KEY_PAGEDOWN: index = (index + 1) % areas.size(); _load()
			KEY_PAGEUP: index = (index - 1 + areas.size()) % areas.size(); _load()
