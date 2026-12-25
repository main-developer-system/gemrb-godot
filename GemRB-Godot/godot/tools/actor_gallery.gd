# Actor gallery: every demo creature drawn through the CharAnimations port.
# Keys: Left/Right turn, Up/Down change stance, PgUp/PgDn page, Space pause,
#       R spin all orientations, T translucent shadows.
# Args after "--": page=N stance=N orient=N spin=1 shot=path.png (saves after 40 frames, quits)
extends Node2D

const STANCES := ["attack", "awake", "cast", "conjure", "damage", "die", "head turn", "ready",
	"shoot", "twitch", "walk", "attack slash", "attack backslash", "attack jab", "emerge",
	"hide", "sleep", "get up", "pst start"]
const COLS := 8
const ROWS := 3
const CELL := Vector2(160, 250)

var res := IEResources.new()
var creatures: PackedStringArray = []
var actors: Array[IEActor] = []
var labels: Array[Label] = []
var page := 0
var stance := 1
var orient := 0
var spin := false
var spin_t := 0.0
var header := Label.new()
var shot := ""
var frames := 0

func _ready() -> void:
	RenderingServer.set_default_clear_color(Color(0.16, 0.16, 0.18))
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	for a in OS.get_cmdline_user_args():
		if a.begins_with("page="): page = int(a.substr(5))
		if a.begins_with("stance="): stance = int(a.substr(7))
		if a.begins_with("orient="): orient = int(a.substr(7))
		if a == "spin=1": spin = true
		if a.begins_with("shot="): shot = a.substr(5)
	# one creature per distinct animation, so the pages show variety
	var seen := {}
	var probe := IEActor.new()
	for c in res.list_resources(0x3F1):
		if not probe.load_creature(res, c): continue
		var id := probe.get_animation_id()
		if seen.has(id): continue
		seen[id] = true
		creatures.append(c)
	probe.free()
	var ui := CanvasLayer.new()
	add_child(ui)
	ui.add_child(header)
	header.position = Vector2(8, 4)
	_build()

func _build() -> void:
	for a in actors: a.queue_free()
	for l in labels: l.queue_free()
	actors.clear()
	labels.clear()
	var per := COLS * ROWS
	page = clampi(page, 0, (creatures.size() - 1) / per)
	for i in per:
		var n := page * per + i
		if n >= creatures.size(): break
		var a := IEActor.new()
		var cell := Vector2(i % COLS, i / COLS) * CELL + Vector2(CELL.x / 2, CELL.y - 60 + 30)
		a.position = cell
		add_child(a)
		a.load_creature(res, creatures[n])
		a.stance = stance
		a.orientation = orient
		actors.append(a)
		var l := Label.new()
		l.text = "%s\n%s" % [a.get_creature_name(), creatures[n]]
		l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		l.size = Vector2(CELL.x, 40)
		l.position = cell + Vector2(-CELL.x / 2, 8)
		l.add_theme_font_size_override("font_size", 11)
		add_child(l)
		labels.append(l)
	_update_header()

func _update_header() -> void:
	header.text = "Page %d/%d  (%d distinct creature animations)   stance %d %s   orientation %d   %s" % [
		page + 1, (creatures.size() + COLS * ROWS - 1) / (COLS * ROWS), creatures.size(),
		stance, STANCES[stance], orient, "PAUSED" if IEActor.is_game_paused() else ""]

func _set_all() -> void:
	for a in actors:
		a.stance = stance
		a.orientation = orient
	_update_header()

func _process(delta: float) -> void:
	if spin:
		spin_t += delta
		if spin_t > 0.6:
			spin_t = 0
			orient = (orient + 1) % 16
			for a in actors: a.orientation = orient
			_update_header()
	if shot != "":
		frames += 1
		if frames == 40:
			get_viewport().get_texture().get_image().save_png(shot)
			print("saved ", shot)
			get_tree().quit()

func _unhandled_input(e: InputEvent) -> void:
	if not (e is InputEventKey and e.pressed): return
	match e.keycode:
		KEY_LEFT: orient = (orient + 15) % 16; _set_all()
		KEY_RIGHT: orient = (orient + 1) % 16; _set_all()
		KEY_UP: stance = (stance + 1) % STANCES.size(); _set_all()
		KEY_DOWN: stance = (stance + STANCES.size() - 1) % STANCES.size(); _set_all()
		KEY_PAGEDOWN: page += 1; _build()
		KEY_PAGEUP: page -= 1; _build()
		KEY_SPACE: IEActor.set_game_paused(not IEActor.is_game_paused()); _update_header()
		KEY_R: spin = not spin
