# Walking test bed: creatures on an area, moved by GemRB's pathfinder and Movable::DoStep.
# Mouse and keyboard go to the game, as in GemRB (area.gemrb_mouse, gemrb_key_event): the
#        wheel zooms, the middle button drags the view, the window's edges and the arrow keys
#        scroll, Space pauses, keymap.ini's letters open the windows.
# The viewer's own keys, with Alt: B saves a bug report (the last half minute, to bugs/), R toggles running, P shows paths, S prints the search map
#       under the cursor, W shows wall polygons, O shows door/container/region outlines, F fog,
#       H/Shift+H moves the clock an hour, PgUp/PgDn change area.
# Args after "--": size=800x600 (the game's screen, else GemRB.cfg) area=AR0602 hour=12 shot=path.png demo=1 ticks=N tps=N (walk everyone to a spot,
#       then screenshot) at=X,Y (centre the camera there for the screenshot)
#       place=X,Y (where the party starts) walls=1 objects=1 toggle=DOORNAME
#       click=X,Y;X,Y... (area points GemRB's GameControl gets left clicks on, one each
#       action=SLOT:ACTION (a GemRB script action run as that party member at tick 30, e.g.
#         action=2:GiveItemCreate("SW1H01",Myself,1,0,0)); actiontick=N runs them at tick N
#         @NAME clicks the nearest creature of that name; ?who:R lists what is within R of the hero,
#         ?talk:N,N plays a conversation, ?actor:NAME dumps a creature, ?fog:X,Y its surroundings,
#         ?SLOT:TRIGGER and ?=NAME:TRIGGER evaluate a trigger as that party member or creature
#         ?later:MS:KEY presses a key MS from now, also while a movie plays
#         sX,Y is a left click on a screen point (a GUI control), rX,Y a right click, hX,Y shift+left
#       60 ticks after the area loads; the result is printed)
extends Node2D

const CANDIDATES := ["aerie", "jaheira", "minsc", "imoen", "yoshimo", "anomen"]
var res := IEResources.new()
var area := IEArea.new()
var cam := Camera2D.new()
var label := Label.new()
var overlay := Node2D.new()
var party: Array[IEActor] = []
var selected: Array[IEActor] = []
var areas: PackedStringArray = ["AR0602", "AR0603", "AR0604", "AR0605", "AR0601", "AR0606", "AR0607", "AR0714"]
var index := 0
var running := false
var show_paths := true
var shot := ""
var shot_ticks: Array[int] = []
var windows: Array[String] = [] # pack:id:position, GemRB.LoadWindow
var demo := false
var demo_ticks := 60
var frames := 0
var party_refs: PackedStringArray = []
var start_ms := 0
var hour := 12
var shot_at := Vector2.INF
var place_at := Vector2i(-1, -1)
var toggle_doors: PackedStringArray = []
var trail: Array[Vector2i] = []  # trail=X,Y;X,Y: party[0] visits these first (fog test)
var clicks: Array[Vector2] = []  # click=X,Y;X,Y: scripted left clicks through GemRB
var screen_clicks: Array[int] = []  # click=sX,Y (left) or rX,Y (right): a screen point (a GUI button); 0 for an area point
var keep_healed := false
var next_click_tick := 60
const TYPED := 101  # click=tTEXT types TEXT, kN presses GemRB key code N (134 is Return)
var typed := {} # click index: "tTEXT" or "kN"
var click_index := 0
const SHIFT_LEFT := 100  # click=hX,Y: a shift+left click on a screen point
var actions: Array[String] = []  # action=SLOT:ACTION (repeatable): GemRB script actions run as that party member at tick 30
var action_tick := 30  # actiontick=N: run them at tick N instead (after the opening dialog, say)
var scripted := false
var menu := false  # menu=1: GemRB's start (the main menu) instead of an area
const CONTROL := 102  # click=cPACK:WINDOW:CONTROL clicks the middle of a window's control
var last_click_frame := 0
var shooting := false
var force_type := ""  # areatype=TYPE[,FLAGS]: debug override of the ARE header

# GemRB's Width and Height (GemRB.cfg), or size=WxH after "--"
func _set_screen_size() -> void:
	var size := get_window().content_scale_size
	# a GemRB.cfg in the user folder goes before the project's own: the app can't be edited
	var cfg := FileAccess.open("user://GemRB.cfg" if FileAccess.file_exists("user://GemRB.cfg") else "res://GemRB.cfg", FileAccess.READ)
	while cfg and not cfg.eof_reached():
		var line := cfg.get_line().strip_edges()
		if line.begins_with("#") or not line.contains("="): continue
		var value := line.get_slice("=", 1).strip_edges()
		match line.get_slice("=", 0).strip_edges().to_lower():
			"width": if int(value) > 0: size.x = int(value)
			"height": if int(value) > 0: size.y = int(value)
	for a in OS.get_cmdline_user_args():
		if a.begins_with("size="): size = Vector2i(int(a.substr(5).get_slice("x", 0)), int(a.substr(5).get_slice("x", 1)))
	var win := get_window()
	win.content_scale_size = size
	if DisplayServer.get_name() == "headless": return
	# SDL counts a window in points: on a Retina screen it is that many times larger in pixels
	win.size = Vector2i(size * DisplayServer.screen_get_scale(win.current_screen))
	win.move_to_center()

# in the finished app the project is packed: GemRB's data files lie in the app's Resources folder
var packed := OS.has_feature("template")

# what is wrong with a game folder, or "" for Baldur's Gate II: the files GemRB's bg2/Autodetect.py looks for
func _folder_fault(folder: String) -> String:
	var dir := DirAccess.open(folder)
	if dir == null: return "This folder can't be opened."
	var files := {}
	for f in dir.get_files(): files[f.to_lower()] = folder.path_join(f)
	if not files.has("chitin.key"): return "There is no game in this folder: the file chitin.key is missing."
	if not files.has("dialog.tlk"): return "This looks like an Enhanced Edition or an incomplete game: the file dialog.tlk is missing next to chitin.key."
	var key := FileAccess.get_file_as_bytes(files["chitin.key"])
	for name in ["STARTPOS", "STARTARE", "KITLIST", "SONGLIST"]:
		if not _holds(key, name.to_ascii_buffer()): return "This is another game. Only Baldur's Gate II and its demo work so far."
	return ""

func _holds(bytes: PackedByteArray, name: PackedByteArray) -> bool:
	var at := bytes.find(name[0])
	while at >= 0:
		if bytes.slice(at, at + name.size()) == name: return true
		at = bytes.find(name[0], at + 1)
	return false

# the game's folder: game=PATH, the one chosen before, the workspace's demo, or the person's choice
func _game_folder() -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("game="): return a.substr(5)
	var saved := ConfigFile.new()
	saved.load("user://settings.cfg")
	var folder: String = saved.get_value("game", "folder", "")
	if folder != "" and _folder_fault(folder) == "": return folder
	if not packed:
		folder = ProjectSettings.globalize_path("res://").path_join("../../external/bg2demo-game").simplify_path()
		if DirAccess.dir_exists_absolute(folder): return folder
	set_process(false)
	set_process_unhandled_input(false)
	var ask := preload("res://tools/choose_game.gd").new()
	ask.fault = _folder_fault
	add_child(ask)
	folder = await ask.chosen
	ask.queue_free()
	saved.set_value("game", "folder", folder)
	saved.save("user://settings.cfg")
	set_process(true)
	set_process_unhandled_input(true)
	return folder

func _ready() -> void:
	_set_screen_size()
	var game := await _game_folder()
	var data := OS.get_executable_path().get_base_dir().path_join("../Resources/gemrb").simplify_path() if packed else ProjectSettings.globalize_path("res://").path_join("../ENGINE SOURCE/gemrb").simplify_path()
	var cache := ProjectSettings.globalize_path("user://Cache2")
	DirAccess.make_dir_recursive_absolute(cache)
	if not res.open(game, data, "bg2", cache): OS.alert("The game in " + game + " could not be opened.", "GemRB Godot")
	add_child(area)
	area.area_changed.connect(_on_area_changed)
	area.game_reset.connect(_on_game_reset)
	add_child(overlay)
	overlay.z_index = 1
	overlay.draw.connect(_draw_overlay)
	add_child(cam)
	# the bug recorder is on whenever a person plays, off in scripted runs unless asked for
	var args := Array(OS.get_cmdline_user_args())
	var record := args.has("recorder=1") or not args.any(func(a): return a == "recorder=0" or a.begins_with("steps=") or a.begins_with("click="))
	if record: area.start_recorder()
	var ui := CanvasLayer.new()
	add_child(ui)
	ui.add_child(label)
	label.position = Vector2(8, 8)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 4)
	for a in OS.get_cmdline_user_args():
		if a.begins_with("area="):
			var want := a.substr(5).to_upper()
			index = areas.find(want)
			if index < 0: areas.insert(0, want); index = 0
		if a.begins_with("shot="): shot = a.substr(5)
		if a.begins_with("record="): # PATH,SECONDS: save what is heard from the start, then quit
			_record(a.substr(7).get_slice(",", 0), float(a.substr(7).get_slice(",", 1)))
		if a.begins_with("steps="): # FILE: steps for the comparison with GemRB, read as they are written
			steps_path = a.substr(6)
			scripted = true
			get_window().set_flag(Window.FLAG_NO_FOCUS, true) # the user may be typing elsewhere
		if a.begins_with("shotticks="): # T1,T2...: also save shot_T.png at these ticks
			for t in a.substr(10).split(","): shot_ticks.append(int(t))
		if a == "demo=1": demo = true
		if a == "menu=1": menu = true
		if a.begins_with("ticks="): demo_ticks = int(a.substr(6))
		if a == "outdoor=1": outdoor = true
		if a == "end=1": end_after_clicks = true # quit once the last click= step is done
		if a.begins_with("pace="): pace = int(a.substr(5))
		if a.begins_with("tps="): area.ticks_per_second = int(a.substr(4))
		if a == "walls=1": area.show_walls = true
		if a == "objects=1": area.show_objects = true
		if a == "fog=0": area.show_fog = false
		if a.begins_with("areatype="): force_type = a.substr(9)
		if a.begins_with("toggle="): toggle_doors.append(a.substr(7))
		if a.begins_with("click="):
			scripted = true
			for xy in a.substr(6).split(";"):
				var kind := 0
				if xy == "": continue
				if xy.begins_with("c"):
					typed[clicks.size()] = xy
					clicks.append(Vector2.ZERO)
					screen_clicks.append(CONTROL)
					continue
				if xy.begins_with("@"): # an area click on the nearest creature of that name, wherever it is by then
					typed[clicks.size()] = xy
					clicks.append(Vector2.ZERO)
					screen_clicks.append(0)
					continue
				if xy[0] in "tkpa?": # typed text, a GemRB key code, a picture to save, or aSLOT:ACTION
					typed[clicks.size()] = xy
					clicks.append(Vector2.ZERO)
					screen_clicks.append(TYPED)
					continue
				if xy.begins_with("s"): kind = MOUSE_BUTTON_LEFT
				elif xy.begins_with("r"): kind = MOUSE_BUTTON_RIGHT
				elif xy.begins_with("h"): kind = SHIFT_LEFT
				var v := xy.trim_prefix("s").trim_prefix("r").trim_prefix("h").split(",")
				clicks.append(Vector2(float(v[0]), float(v[1])))
				screen_clicks.append(kind)
		if a.begins_with("trail="):
			for xy in a.substr(6).split(";"):
				var v := xy.split(",")
				trail.append(Vector2i(int(v[0]), int(v[1])))
		if a.begins_with("place="):
			var pxy := a.substr(6).split(",")
			place_at = Vector2i(int(pxy[0]), int(pxy[1]))
		if a.begins_with("hour="): hour = int(a.substr(5))
		if a.begins_with("action="): actions.append(a.substr(7))
		if a.begins_with("watch="): watched.append(a.substr(6))
		if a.begins_with("tlk="):
			tlks.append(a.substr(4))
			if actions.is_empty(): actions.append("1:NoAction()")
		if a.begins_with("effect="):
			effects.append(a.substr(7))
			if actions.is_empty(): actions.append("1:NoAction()")
		if a.begins_with("stat="):
			stats.append(a.substr(5))
			if actions.is_empty(): actions.append("1:NoAction()")
		if a.begins_with("actiontick="): action_tick = int(a.substr(11))
		if a.begins_with("window="): windows.append(a.substr(7))
		if a.begins_with("at="):
			var xy := a.substr(3).split(",")
			shot_at = Vector2(float(xy[0]), float(xy[1]))
	# the party: known NPCs if the data has them, else the first creatures that load
	var probe := IEActor.new()
	# party=CRE,CRE...: exactly these (the filler below can pick monsters that turn hostile)
	var asked := PackedStringArray()
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("party="): asked = arg.substr(6).split(",")
	for c in (asked if not asked.is_empty() else PackedStringArray(CANDIDATES)):
		if probe.load_creature(res, c): party_refs.append(c)
	if party_refs.size() < 4 and asked.is_empty():
		for c in res.list_resources(0x3F1):
			if party_refs.size() >= 4: break
			if not party_refs.has(c) and probe.load_creature(res, c) and probe.get_speed() > 0: party_refs.append(c)
	probe.free()
	if menu or packed or OS.get_cmdline_user_args().is_empty(): # nothing of the viewer shows around GemRB's windows
		label.visible = false
		RenderingServer.set_default_clear_color(Color.BLACK)
		print("menu started ", area.start_menu(res))
		return
	_load()

func _load() -> void:
	for a in party: a.queue_free()
	party.clear()
	selected.clear()
	# the full area (GemRB AREImporter): tiles, its creatures, animations and doors
	var ok := area.load_are(res, areas[index])
	if not ok: ok = area.load_area(res, areas[index], true)
	area.set_hour(hour)
	print(areas[index], " ", area.get_are_info())
	for d in area.get_doors(): print("  door ", d)
	for d in area.get_containers(): print("  container ", d)
	for d in area.get_regions(): print("  region ", d)
	var sz := area.get_area_size()
	cam.position = sz / 2
	cam.zoom = Vector2.ONE
	# stand the party near the middle; add_actor moves each onto free ground
	var start := Vector2i(sz / 2) if place_at.x < 0 else place_at
	for i in party_refs.size():
		var a := IEActor.new()
		if not a.load_creature(res, party_refs[i]): a.free(); continue
		area.add_actor(a, start + Vector2i((i % 3) * 40, (i / 3) * 36))
		area.join_party(a)
		party.append(a)
	if not party.is_empty():
		cam.position = Vector2(party[0].get_map_position())
		selected = party.duplicate()
	if shot_at != Vector2.INF: cam.position = shot_at
	for w in windows:
		var p := w.split(":")
		area.open_window(p[0], int(p[1]), int(p[2]) if p.size() > 2 else 15)
	if force_type != "":
		var tf := force_type.split(",")
		area.set_area_type(int(tf[0]), int(tf[1]) if tf.size() > 1 else 0)
	if not trail.is_empty() and not party.is_empty():
		var home := party[0].get_map_position()
		for p in trail + [home]:
			area.remove_actor(party[0])
			area.add_actor(party[0], p, true)
			area.join_party(party[0])
		print("trail visited; explored at first spot ", area.is_explored_at(trail[0]), ", visible there ", area.is_visible_at(trail[0]))
	for dn in toggle_doors:
		print("toggle ", dn, " -> ", area.set_door_open(dn, not area.is_door_open(dn)), " open ", area.is_door_open(dn))
	_update_label()
	print(label.text)
	start_ms = Time.get_ticks_msec()
	if demo: _demo_walk()

func _demo_walk() -> void:
	# walk everyone to the farthest walkable spot within ~800 px that a path reaches
	# (closed doors block the search map, so the far side of one is not a goal)
	var from := party[0].get_map_position()
	var spots: Array[Vector2i] = []
	for dy in range(-600, 601, 60):
		for dx in range(-800, 801, 60):
			var p := from + Vector2i(dx, dy)
			if area.get_search_flags(p) & 1: spots.append(p)
	spots.sort_custom(func(a, b): return Vector2(a - from).length() > Vector2(b - from).length())
	var best := from
	for p in spots:
		party[0].walk_to(p, false)
		if party[0].get_path_points().size() > 0:
			best = p
			break
	for a in party:
		a.walk_to(best, false)
		print(a.get_creature_name(), " walking ", a.get_map_position(), " -> ", best, " path nodes ", a.get_path_points().size())

func _update_label() -> void:
	var names := []
	for a in selected: names.append(a.get_creature_name())
	label.text = "%s  %s  %02d:00  tick %d  %s  selected: %s\nclick ground: walk, click creature: select (shift adds), click door: open/close, Space pause; Alt with R run, P paths, W walls, O objects, F fog, H hour" % [
		area.get_are_name().to_upper(), "" if area.has_navigation() else "NO SEARCH MAP", area.get_hour(), area.get_game_ticks(),
		"RUN" if running else "walk", ", ".join(names)]

func _scripted_actions() -> void:
	if actions.is_empty() or area.get_game_ticks() < action_tick: return
	for a in actions:
		var colon := a.find(":")
		var ok: bool = area.run_action(a.substr(colon + 1), int(a.substr(0, colon)))
		print("action '", a, "' queued ", ok)
	actions.clear()
	_print_watched("before")
	# tlk=STRREF:FLAGS (repeatable): the string as the game resolves it
	for t in tlks:
		var f := t.split(":")
		print("tlk ", t, ": ", area.get_tlk_string(int(f[0]), int(f[1])))
	# effect=SLOT:OPCODE:P1:P2:TIMING:DURATION (repeatable)
	for e in effects:
		var f := e.split(":") # opcode names can hold a colon (State:Blur)
		var n := f.size()
		print("effect ", e, " -> ", area.apply_pc_effect(int(f[0]), ":".join(f.slice(1, n - 4)), int(f[n - 4]), int(f[n - 3]), int(f[n - 2]), int(f[n - 1])))
	# stat=SLOT:STAT:VALUE (repeatable): sets a party member's base stat
	for t in stats:
		var f := t.split(":")
		area.set_pc_stat(int(f[0]), int(f[1]), int(f[2]))
	if outdoor: area.make_outdoor()
	_print_watched("at the action")
	watch_until = area.get_game_ticks() + 240

# watch=SLOT:STAT (repeatable): a party member's stat, printed at the action and after it
var watched: Array[String] = []
var effects: Array[String] = []
var stats: PackedStringArray = []
var outdoor := false # outdoor=1: the area has weather
var tlks: Array[String] = []
var watch_until := -1 # until then the stats print every 30 ticks (and the screenshot waits)
var watch_last := -1
func _print_watched(when: String) -> void:
	var slots := {}
	for w in watched: slots[int(w.split(":")[0])] = true
	for s in slots:
		print("effects ", s, " ", when, ": ", area.get_pc_effects(s))
		print("items ", s, " ", when, ": ", area.get_pc_items(s))
	for w in watched:
		var p := w.split(":")
		print("stat ", w, " ", when, ": ", area.get_pc_stat(int(p[0]), int(p[1]), false), " (base ", area.get_pc_stat(int(p[0]), int(p[1]), true), ")")

# the click script's clock: game ticks, or real time from the main menu (no game there)
var steps_path := "" # steps=FILE: see engine/tools/original/README.md, the original takes the same file
var steps_at := 0
var steps_until := 0

func _file_step() -> void:
	if Time.get_ticks_msec() < steps_until: return
	var f := FileAccess.open(steps_path, FileAccess.READ)
	if f == null or f.get_length() <= steps_at: return
	f.seek(steps_at)
	var line := f.get_line()
	steps_at = f.get_position()
	var w := line.split(" ", false)
	if w.is_empty(): return
	match w[0]:
		"wait": steps_until = Time.get_ticks_msec() + int(w[1])
		"move": _step_mouse(Vector2(int(w[1]), int(w[2])), 0, false)
		"down": _step_mouse(Vector2(int(w[1]), int(w[2])), int(w[3]), true)
		"up": _step_mouse(Vector2(int(w[1]), int(w[2])), int(w[3]), false)
		"ctl":
			var at := area.get_control_position(w[1], int(w[2]), int(w[3]))
			if at.x < 0: printraw("NO SUCH CONTROL ")
			else:
				var button := int(w[4]) if w.size() > 4 else 1
				_step_mouse(at, 0, false)
				_step_mouse(at, button, true)
				_step_mouse(at, button, false)
		"wheel": # X Y CLICKS: up is positive
			_step_mouse(Vector2(int(w[1]), int(w[2])), 0, false)
			for i in absi(int(w[3])):
				_step_mouse(Vector2(int(w[1]), int(w[2])), 4 if int(w[3]) > 0 else 5, true)
				_step_mouse(Vector2(int(w[1]), int(w[2])), 4 if int(w[3]) > 0 else 5, false)
		"bug": # the bug key itself
			var b := InputEventKey.new()
			b.keycode = KEY_B
			b.alt_pressed = true
			b.pressed = true
			Input.parse_input_event(b)
		"do": area.run_action(line.substr(3), 1) # a game script action, by the first party member
		"act": # SCRIPTNAME or partyN [BUTTON, 0 to only point]: a creature, wherever it stands
			var all := area.describe_screen()
			var who := "party " + w[1].substr(5) + " " if w[1].begins_with("party") else "actor " + w[1] + " "
			var re := RegEx.create_from_string("(?i) actor [^\\n]*?" + ("" if who.begins_with("party") else "(?<= actor )" + w[1] + " party \\d+ ") + (who if who.begins_with("party") else "") + "at (-?\\d+),(-?\\d+)")
			var hit := re.search(all)
			var view := RegEx.create_from_string("view (-?\\d+),(-?\\d+)").search(all)
			if hit == null or view == null: printraw("NO SUCH CREATURE ")
			else:
				var on := Vector2(int(hit.get_string(1)) - int(view.get_string(1)), int(hit.get_string(2)) - int(view.get_string(2)))
				var press := int(w[2]) if w.size() > 2 else 1
				_step_mouse(on, 0, false)
				if press:
					_step_mouse(on, press, true)
					_step_mouse(on, press, false)
		"key": # the SDL code, then GemRB's own if it is another
			for down in [true, false]:
				var k := InputEventKey.new()
				var code := int(w[1])
				k.keycode = {27: KEY_ESCAPE, 13: KEY_ENTER, 9: KEY_TAB, 8: KEY_BACKSPACE, 32: KEY_SPACE,
					0x4000004F: KEY_RIGHT, 0x40000050: KEY_LEFT, 0x40000051: KEY_DOWN, 0x40000052: KEY_UP,
					0x400000E0: KEY_CTRL, 0x400000E1: KEY_SHIFT, 0x400000E2: KEY_ALT}.get(code, code - 1073741882 + KEY_F1 if code >= 1073741882 and code < 1073741894 else (code - 32 if code >= 97 and code <= 122 else code))
				k.physical_keycode = k.keycode
				k.unicode = code if down and code >= 32 and code < 127 else 0
				k.pressed = down
				Input.parse_input_event(k)
			Input.flush_buffered_events()
		"ctrl": area.gemrb_key(w[1].unicode_at(0), 2, 3) # Ctrl and a letter: GemRB's cheat keys
		"text": area.gemrb_text(line.substr(5))
		"describe": print(area.describe_screen())
		"state": print("state ", area.get_engine_state("")) # ours only
		"shot":
			RenderingServer.force_draw() # draws even when the window is covered
			RenderingServer.force_draw() # a covered window draws nothing by itself: the first shows the frame before
			RenderingServer.force_draw() # a window opened just now (an item's page) needs one more
			get_viewport().get_texture().get_image().save_png(line.substr(5).get_basename() + ".png")
		"winshot": # the whole window: the picture enlarged to it, with any bars
			for i in 3: RenderingServer.force_draw()
			var shown: Image = area.get_shown_picture()
			if shown: shown.save_png(line.substr(8).get_basename() + ".png")
			print("window ", get_window().size, " picture ", shown.get_size() if shown else "none", " mode ", get_window().mode, " screen scale ", DisplayServer.screen_get_scale(), " mouse fit ", get_window().get_final_transform())
		"winsize": get_window().size = Vector2i(int(w[1]), int(w[2])) # in pixels, as if dragged by its corner
		"full": DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_FULLSCREEN if w[1] == "on" else DisplayServer.WINDOW_MODE_WINDOWED)
		"heal": keep_healed = w[1] == "on" # heals the party every frame, so that a fight lasts
		"perf": _perf(w[1]) # perf start, later perf NAME: what the frames in between cost
		"close": get_tree().root.propagate_notification(NOTIFICATION_WM_CLOSE_REQUEST) # the window's close button
		"quit": get_tree().quit()
	print("step ", Time.get_ticks_msec(), " ", line)

# the work of each frame between "perf start" and "perf NAME": from the frame's start to after the
# last node, without the drawing itself and without waiting for the next frame
class PerfEnd extends Node:
	var begin := 0
	var costs := PackedFloat32Array()
	func _ready() -> void:
		process_priority = 1000000
		get_tree().process_frame.connect(func(): begin = Time.get_ticks_usec())
	func _process(_d: float) -> void:
		if begin > 0: costs.append((Time.get_ticks_usec() - begin) / 1000.0)
var perf_end: PerfEnd
func _perf(what: String) -> void:
	if perf_end == null:
		perf_end = PerfEnd.new()
		RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(), true)
		add_child(perf_end)
	var c := perf_end.costs.duplicate()
	perf_end.costs.clear()
	if what == "start" or c.is_empty(): return
	var vp := get_viewport().get_viewport_rid()
	print("drawing: cpu %.2f gpu %.2f ms, setup %.2f ms, %d draw calls, video memory %.0f MB" % [RenderingServer.viewport_get_measured_render_time_cpu(vp), RenderingServer.viewport_get_measured_render_time_gpu(vp), RenderingServer.get_frame_setup_time_cpu(), Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1048576.0])
	c.sort()
	var sum := 0.0
	for x in c: sum += x
	print("perf %s: %d frames, ms average %.2f, middle %.2f, 95%% under %.2f, 99%% under %.2f, worst %.2f" % [what, c.size(), sum / c.size(), c[c.size() / 2], c[int(c.size() * 0.95)], c[int(c.size() * 0.99)], c[-1]])

func _step_mouse(at: Vector2, button: int, down: bool) -> void:
	var e: InputEventMouse
	if button == 0: e = InputEventMouseMotion.new()
	else:
		e = InputEventMouseButton.new()
		e.button_index = {1: MOUSE_BUTTON_LEFT, 2: MOUSE_BUTTON_MIDDLE, 3: MOUSE_BUTTON_RIGHT, 4: MOUSE_BUTTON_WHEEL_UP, 5: MOUSE_BUTTON_WHEEL_DOWN}[button]
		e.pressed = down
	e.position = get_viewport().get_screen_transform() * at
	e.global_position = e.position
	stepping = true
	Input.parse_input_event(e) # the way a player's mouse comes in
	Input.flush_buffered_events()
	stepping = false
var stepping := false

var end_after_clicks := false
var pace := 0  # pace=N: from the menu, N clicks' ticks a second, while the game keeps its own speed
var paused_ms := 0.0 # the clicks go on while the game is paused
func _now() -> int:
	if menu: return Time.get_ticks_msec() * (pace if pace > 0 else area.ticks_per_second) / 1000
	return area.get_game_ticks() + int(paused_ms * area.ticks_per_second / 1000.0)

func _scripted_clicks() -> void:
	if clicks.is_empty() or _now() < next_click_tick: return
	var at: Vector2 = clicks.pop_front()
	var on_screen: int = screen_clicks.pop_front()
	next_click_tick = _now() + 1000000 # until this click is done
	last_click_frame = Engine.get_process_frames() # nor may the shot fire while it runs
	click_index += 1
	if on_screen == CONTROL:
		var f: PackedStringArray = typed[click_index - 1].substr(1).split(":")
		at = area.get_control_position(f[0], int(f[1]), int(f[2]))
		var give_up := Time.get_ticks_msec() + 10000 # the window may still be on its way
		while at.x < 0 and Time.get_ticks_msec() < give_up:
			await get_tree().process_frame
			at = area.get_control_position(f[0], int(f[1]), int(f[2]))
		print("click ", typed[click_index - 1], " at ", at)
		if at.x < 0:
			print("NO SUCH CONTROL; open windows:\n", "\n".join(area.describe_windows()))
			clicks.clear() # the rest would go to the wrong window
			get_tree().quit(1)
			return
		# cPACK:WINDOW:CONTROL:N clicks N times (a thief's skill points)
		for n in int(f[3]) - 1 if f.size() > 3 else 0:
			for down in [true, false]:
				var b := InputEventMouseButton.new()
				b.button_index = MOUSE_BUTTON_LEFT
				b.pressed = down
				b.position = at
				area.gemrb_mouse(b)
			if n % 10 == 0: await get_tree().process_frame
		await _screen_click(at, MOUSE_BUTTON_LEFT)
		print("\n".join(area.describe_windows()))
		return
	if on_screen == TYPED:
		var what: String = typed[click_index - 1]
		if what.begins_with("p"): # pPATH saves a picture (needs a window that draws)
			var drawn := [false]
			RenderingServer.frame_post_draw.connect(func(): drawn[0] = true, CONNECT_ONE_SHOT)
			var late := Time.get_ticks_msec() + 5000
			while not drawn[0] and Time.get_ticks_msec() < late: await get_tree().process_frame
			if drawn[0]:
				var shown: Image = area.get_shown_picture() # as the window shows it: scaled and smoothed
				if shown: shown.save_png(what.substr(1))
				print("picture ", what.substr(1), " ", shown.get_size() if shown else "none", " window ", get_window().size, " mode ", get_window().mode)
			else: print("no frame drawn, picture skipped")
		elif what.begins_with("t"): area.gemrb_text(what.substr(1))
		elif what.begins_with("a"):
			var colon := what.find(":")
			print("queued ", area.run_action(what.substr(colon + 1), int(what.substr(1, colon - 1))))
		elif what.begins_with("?"): # ?SLOT:TRIGGER is evaluated and printed; ?store:NAME prints a store's stock
			var colon := what.find(":")
			if what.begins_with("?store"): print(area.get_engine_state(what.substr(colon + 1)))
			elif what.begins_with("?debug"): area.set_script_debug(int(what.substr(colon + 1))) # GemRB's script log
			elif what.begins_with("?talk"): await _talk(what.substr(colon + 1).split(","))
			elif what.begins_with("?tps"): area.ticks_per_second = int(what.substr(colon + 1)) # ?tps:15 is normal speed
			elif what.begins_with("?later"): _later(int(what.get_slice(":", 1)), int(what.get_slice(":", 2)))
			elif what.begins_with("?who"): _who(int(what.substr(colon + 1)))
			elif what.begins_with("?fog"): # ?fog:X,Y: around that point: . unexplored, o explored, V in view; upper line pairs: search flags
				var at_fog := Vector2i(int(what.substr(colon + 1).get_slice(",", 0)), int(what.substr(colon + 1).get_slice(",", 1)))
				for dy in range(-10, 11):
					var line := ""
					var flags := ""
					for dx in range(-12, 13):
						var q := at_fog + Vector2i(dx * 16, dy * 12)
						line += "V" if area.is_visible_at(q) else ("o" if area.is_explored_at(q) else ".")
						flags += "%03x " % area.get_search_flags(q)
					print("fog ", line, "  ", flags)
			elif what.begins_with("?fight"): await _fight(what.get_slice(":", 1), int(what.get_slice(":", 2)), what.get_slice(":", 3))
			elif what.begins_with("?use"): print("used at ", what, " cursor ", await _travel_click(_container_point(what.substr(colon + 1).split(","))))
			elif what.begins_with("?loot"): await _loot(what.substr(colon + 1).split(","))
			elif what.begins_with("?go"): await _go(what.substr(colon + 1).split(","))
			elif what.begins_with("?heal"): # ?heal: once; ?heal:on keeps the party whole from here on
				area.heal_party()
				keep_healed = what.ends_with("on")
			elif what.begins_with("?meet"): # ?meet: wait for someone to start talking, up to 1500 ticks
				var until := _now() + 1500
				while _now() < until and not area.get_dialog_state()["in_dialog"]: await get_tree().process_frame
				print("met: ", area.get_dialog_state()["in_dialog"], " tick ", _now())
			elif what.begins_with("?run"): area.run_gui_function(what.get_slice(":", 1), what.get_slice(":", 2)) # ?run:MODULE:FUNCTION
			elif what.begins_with("?actor"): print(area.describe_actor(what.substr(colon + 1)))
			elif what.begins_with("?="): print("trigger ", what.substr(2), " is ", area.evaluate_trigger(what.substr(colon + 1), 0, what.substr(2, colon - 2)))
			elif what.begins_with("?dialog"): print("dialog ", area.get_dialog_state())
			else: print("trigger ", what.substr(1), " is ", area.evaluate_trigger(what.substr(colon + 1), int(what.substr(1, colon - 1))))
		else: # kN[:MOD[:PART]]: a key code, Shift 1 Ctrl 2 Alt 4, part 1 press 2 release
			var k := what.substr(1).split(":")
			area.gemrb_key(int(k[0]), int(k[1]) if k.size() > 1 else 0, int(k[2]) if k.size() > 2 else 3)
		print("typed ", what, " at tick ", _now(), " ms ", Time.get_ticks_msec(), " camera ", cam.position, " zoom ", cam.zoom.x, " paused ", area.paused, " ", area.get_engine_state(""))
		next_click_tick = _now() + 30
		return
	if on_screen:
		await _screen_click(at, on_screen)
		return
	var heap := {}
	if typed.get(click_index - 1, "") == "@pile": # the fullest heap on the ground
		for c in area.get_containers():
			if c["pile"] and c["items"] > heap.get("items", 0): heap = c
	if not heap.is_empty(): at = Vector2(heap["click"])
	elif typed.has(click_index - 1):
		var target := _nearest(typed[click_index - 1].substr(1))
		if target == null:
			print("no creature ", typed[click_index - 1])
			next_click_tick = _now() + 30
			last_click_frame = Engine.get_process_frames()
			return
		at = Vector2(target.get_map_position())
	# a player scrolls there first: a point outside the window would scroll the view (its edges do)
	var on_view: Vector2 = get_viewport().get_canvas_transform() * at
	if not Rect2(100, 100, 1080, 520).has_point(on_view):
		cam.position = at
		for i in 2: await get_tree().process_frame
	# a real mouse sends a stream of motion events; GemRB's window lets the first one after a
	# click end the click's tracking (Window::DispatchMouseMotion), so send the approach too
	for step in [Vector2(-8, -8), Vector2(-4, -4), Vector2(-1, 0), Vector2.ZERO]:
		var move := InputEventMouseMotion.new()
		move.position = get_viewport().get_canvas_transform() * (at + step)
		area.gemrb_mouse(move)
		await get_tree().process_frame
	# GemRB picks the cursor while drawing (GameControl::WillDraw); a click acts on it
	for i in 3: await get_tree().process_frame
	var cursor := area.get_gemrb_cursor()
	var door := area.get_door_at(Vector2i(at))
	var door_was := area.is_door_open(door) if door != "" else false
	gemrb_click(at)
	_sync_selection()
	print("click ", at, " tick ", _now(), " cursor ", cursor, " door '", door, "' open ", door_was, " selected ", area.get_selected_names())
	next_click_tick = _now() + 90
	last_click_frame = Engine.get_process_frames()
	if door != "": _report_door_later(door, door_was)
	else: _report_party_later(at)

func _report_door_later(door: String, was: bool) -> void:
	var until := area.get_game_ticks() + 85
	while area.get_game_ticks() < until: await get_tree().process_frame
	var where := []
	for a in party: where.append(a.get_map_position())
	print("  door '", door, "' was open ", was, ", now open ", area.is_door_open(door), "; party at ", where)

# GemRB moved the party to another area (a travel region): follow it
# GemRB deleted the game (quit or load): its creatures went with it
func _on_game_reset() -> void:
	party.clear()
	selected.clear()
	print("game reset at frame ", Engine.get_process_frames())

func _on_area_changed(from: String, to: String) -> void:
	var where := []
	for a in party: where.append(a.get_map_position())
	print("area changed ", from, " -> ", to, " at tick ", area.get_game_ticks(), "; party at ", where)

func _report_party_later(at: Vector2) -> void:
	var until := area.get_game_ticks() + 85
	while area.get_game_ticks() < until: await get_tree().process_frame
	var where := []
	for a in party: where.append(a.get_map_position())
	print("  after click ", at, ": party at ", where, " area ", area.get_are_name(), " open container '", area.get_open_container(), "'")
	for r in area.get_regions():
		if r["text_showing"]: print("  region '", r["script_name"], "' shows: ", r["text"])

func _tick_shot() -> void:
	if shot_ticks.is_empty() or area.get_game_ticks() < shot_ticks[0]: return
	var t: int = shot_ticks.pop_front()
	RenderingServer.force_draw() # draws even when the window is covered
	RenderingServer.force_draw() # a covered window draws nothing by itself: the first shows the frame before
	get_viewport().get_texture().get_image().save_png("%s_%d.png" % [shot.get_basename(), t])
	print("tick shot ", t, " at tick ", area.get_game_ticks())

# what a frame costs, averaged over the run after its first 60 frames
var cost_frames := 0
var cost_ms := 0.0
var cost_worst := 0.0
func _count_cost() -> void:
	if Engine.get_process_frames() < 60: return
	var ms := Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0
	cost_frames += 1
	cost_ms += ms
	cost_worst = maxf(cost_worst, ms)

func _process(delta: float) -> void:
	if steps_path != "": _file_step()
	if keep_healed: area.heal_party()
	if area.paused: paused_ms += delta * 1000.0
	_count_cost()
	_tick_shot()
	_scripted_actions()
	if watch_until >= 0:
		var t := area.get_game_ticks()
		if t >= watch_last + 30:
			watch_last = t
			_print_watched("tick %d" % t)
		if t >= watch_until: watch_until = -1
		else:
			last_click_frame = Engine.get_process_frames()
			next_click_tick = t + 1
	_scripted_clicks()
	overlay.queue_redraw()
	if Engine.get_process_frames() % 10 == 0: _update_label()
	if shot != "":
		frames += 1
		var ms := Time.get_ticks_msec()
		if demo and not area.paused and shot_at == Vector2.INF:
			cam.position = Vector2(party[0].get_map_position())
		if demo and area.get_game_ticks() >= demo_ticks and not area.paused:
			area.paused = true # freeze the walk so the picture is one consistent tick
			frames = 0
		if (demo and area.paused and frames == 20) or (not demo and clicks.is_empty() and frames > 30 and (area.get_game_ticks() > next_click_tick or Engine.get_process_frames() - last_click_frame > 600)):
			if shooting: return
			shooting = true
			_update_label()
			overlay.queue_redraw()
			# macOS stops drawing a window that is fully covered, so no frame may come: quit
			# anyway after a while and say so, instead of hanging
			get_tree().create_timer(15.0).timeout.connect(func():
				print("no frame drawn in 15 s (window covered or minimized?): screenshot skipped")
				get_tree().quit(3))
			# a covered window gets no frames of its own, so after 2 s draw one by force
			get_tree().create_timer(2.0).timeout.connect(func(): RenderingServer.force_draw())
			for i in 3: # the first forced frame can miss what was queued while covered
				await RenderingServer.frame_post_draw
				if i < 2: get_tree().create_timer(0.5).timeout.connect(func(): RenderingServer.force_draw())
			get_viewport().get_texture().get_image().save_png(shot)
			print("saved ", shot, " fog build ms ", area.get_fog_build_ms())
			for ct in area.get_containers():
				if ct["pile"]: print("pile at ", ct["pos"], " items ", ct["items"])
			print("frame: process ms avg %.2f worst %.2f over %d, fps %d, draw calls %d, video memory %.1f MB" % [cost_ms / maxi(1, cost_frames), cost_worst, cost_frames,
				Engine.get_frames_per_second(), Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1048576.0])
			for a in area.get_area_actors():
				if a.is_behind_wall(): print("behind a wall: ", a.get_creature_name(), " at ", a.get_map_position())
			for a in party: print(a.get_creature_name(), " at ", a.get_map_position(), " node ", a.position, " zoom ", cam.zoom, " cam ", cam.position, " ticks ", area.get_game_ticks(), " moving ", a.is_moving(), " stance ", a.stance)
			get_tree().quit()

# the paths (P); GemRB draws the selection circles itself (Selectable::DrawCircle)
func _draw_overlay() -> void:
	for a in party:
		var c := Vector2(a.get_map_position())
		if show_paths and a.is_moving():
			var pts := a.get_path_points()
			var prev := c
			for p in pts:
				overlay.draw_line(prev, p, Color(1, 1, 0, 0.7), 1.5)
				overlay.draw_circle(p, 2.5, Color(1, 1, 0, 0.9))
				prev = p

# the selection is GemRB's (GameControl selects through Game::SelectActor)
func _sync_selection() -> void:
	selected.clear()
	for a in party:
		if a.is_selected(): selected.append(a)

func _actor_at(p: Vector2) -> IEActor:
	for a in party:
		var d := p - Vector2(a.get_map_position())
		if (d.x / 20.0) ** 2 + ((d.y + 30.0) / 45.0) ** 2 <= 1.0: return a
	return null

# a left click at an area point, as the mouse would make it: move there, press, release
# a click on a screen point (GemRB's windows), with the motion before it
# ?talk:1,2...: play the conversation from the keyboard: Enter for Continue and End Dialog,
# these numbers for the choices in turn (then always 1); prints each step
func _talk(choices: PackedStringArray) -> void:
	var asked := 0
	for step in 80:
		var state: Dictionary = area.get_dialog_state()
		if not state["in_dialog"]:
			print("talk over after ", step, " steps at tick ", _now())
			return
		var options: PackedStringArray = state["options"]
		if options.is_empty():
			print("talk: ", str(state["message"]).right(200).replace("\n", " / "))
			area.gemrb_key(0x86)
		else:
			var pick := int(choices[asked]) if asked < choices.size() else 1
			asked += 1
			print("talk: ", str(state["message"]).right(200).replace("\n", " / "))
			print("talk choice ", pick, " of ", options)
			area.gemrb_key(48 + pick)
		var until := Time.get_ticks_msec() + 700
		while Time.get_ticks_msec() < until: await get_tree().process_frame
	print("TALK STUCK: ", area.get_dialog_state())

# ?who:RADIUS: the creatures, doors, containers and exits near the hero
# ?go:X,Y the selected party is clicked there; ends on arrival, standing still, a conversation, or 1500 ticks
func _go(xy: PackedStringArray) -> void:
	var goal := Vector2(float(xy[0]), float(xy[1]))
	cam.position = goal
	for i in 2: await get_tree().process_frame
	for step in [Vector2(-8, -8), Vector2(-4, -4), Vector2(-1, 0), Vector2.ZERO]:
		var move := InputEventMouseMotion.new()
		move.position = get_viewport().get_canvas_transform() * (goal + step)
		area.gemrb_mouse(move)
		await get_tree().process_frame
	for i in 3: await get_tree().process_frame
	var cursor := area.get_gemrb_cursor()
	gemrb_click(goal)
	var last := Vector2i(-1, -1)
	var still := 0
	var until := _now() + 1500
	var talking := false
	while _now() < until and not talking:
		for i in 10: await get_tree().process_frame
		talking = area.get_dialog_state()["in_dialog"]
		var here: Vector2i = area.get_protagonist_position()
		still = still + 1 if here == last else 0
		last = here
		if still > 20: break
	print("went to ", goal, " cursor ", cursor, ": hero at ", area.get_protagonist_position(), " tick ", _now(), " in dialog ", talking, " area ", area.get_are_name())

# the mouse travels to a map point as a player's would, then clicks; returns the cursor there
func _travel_click(at: Vector2, only_cursor := -1) -> int:
	cam.position = at
	for i in 2: await get_tree().process_frame
	for step in [Vector2(-8, -8), Vector2(-4, -4), Vector2(-1, 0), Vector2.ZERO]:
		var move := InputEventMouseMotion.new()
		move.position = get_viewport().get_canvas_transform() * (at + step)
		area.gemrb_mouse(move)
		await get_tree().process_frame
	for i in 3: await get_tree().process_frame
	var cursor := area.get_gemrb_cursor()
	if only_cursor < 0 or cursor == only_cursor: gemrb_click(at)
	return cursor

# ?fight:NAMES:TICKS[:talk answers]: everyone attacks the nearest creature in view whose name matches
# (NAMES like *Mephit|Duergar), again every 180 ticks, until none is within 600; talks are answered
func _fight(names: String, ticks: int, answers: String) -> void:
	var until := _now() + ticks
	var quiet := 0
	var skipped := {} # not attackable when tried (invisible, or hidden behind another): tried again later
	while _now() < until and quiet < 4:
		if area.get_dialog_state()["in_dialog"]: await _talk(answers.split(",", false))
		var me := Vector2(area.get_protagonist_position())
		var best: IEActor = null
		for e in area.get_area_actors():
			if not e is IEActor or e.is_dead() or not area.is_visible_at(e.get_map_position()): continue
			var fits := false
			for n in names.split("|"): fits = fits or String(e.get_creature_name()).match(n)
			var far := me.distance_to(e.get_map_position())
			if skipped.get(e, 0) > _now(): continue
			if fits and far < 600 and (best == null or far < me.distance_to(best.get_map_position())): best = e
		var next := _now() + 180
		if best == null:
			quiet += 1
			next = _now() + 45
		else:
			quiet = 0
			await _screen_click(area.get_control_position("GUIW10", 1, 7), MOUSE_BUTTON_LEFT)
			next_click_tick = _now() + 1000000 # _screen_click released the queue
			if not best.is_dead():
				var who := best.get_creature_name()
				var cursor := await _travel_click(Vector2(best.get_map_position()), 12)
				print("attack ", who, " at ", best.get_map_position(), " cursor ", cursor, " tick ", _now())
				if cursor != 12:
					skipped[best] = _now() + 400
					next = _now() + 10
		while _now() < next: await get_tree().process_frame
	print("fight over at tick ", _now(), " hero at ", area.get_protagonist_position(), "" if quiet >= 4 else " OUT OF TIME")

# where a click finds the container that the area file puts at X,Y (?use:X,Y clicks there: a thief's target)
func _container_point(xy: PackedStringArray) -> Vector2:
	var at := Vector2(float(xy[0]), float(xy[1]))
	for c in area.get_containers():
		if Vector2i(c["pos"]) == Vector2i(at): return Vector2(c["click"])
	return at

# ?loot:X,Y (a container's position in the area file) the selected creature opens the container there and takes everything it can carry
func _loot(xy: PackedStringArray) -> void:
	var at := _container_point(xy)
	var cursor := await _travel_click(at)
	var until := _now() + 900
	while _now() < until and area.get_control_position("GUIW10", 8, 0).x < 0: await get_tree().process_frame
	if area.get_control_position("GUIW10", 8, 0).x < 0:
		print("loot ", xy, " cursor ", cursor, ": did not open; ", str(area.get_dialog_state()["message"]).right(200).replace("\n", " / "))
		return
	for n in 14:
		await _screen_click(area.get_control_position("GUIW10", 8, 0), MOUSE_BUTTON_LEFT)
		next_click_tick = _now() + 1000000
		for i in 6: await get_tree().process_frame
	var left := -1
	for c in area.get_containers():
		if Vector2i(c["click"]) == Vector2i(at) or Vector2i(c["pos"]) == Vector2i(at): left = c["items"]
	print("looted ", xy, ", ", left, " left,", " cursor ", cursor, " by ", area.get_selected_names(), " tick ", _now())

func _nearest(creature: String) -> IEActor:
	var me := Vector2(area.get_protagonist_position())
	var best: IEActor = null
	for e in area.get_area_actors():
		if e is IEActor and e.get_creature_name() == creature and not e.is_dead():
			if best == null or me.distance_to(e.get_map_position()) < me.distance_to(best.get_map_position()): best = e
	return best

func _who(radius: int) -> void:
	var me: Vector2i = area.get_protagonist_position()
	print("hero at ", me)
	for list in [area.get_area_actors(), area.get_doors(), area.get_containers(), area.get_regions()]:
		for e in list:
			if e is IEActor:
				if Vector2(e.get_map_position() - me).length() < radius: print("  near creature ", e.get_creature_name(), " at ", e.get_map_position(), " DEAD" if e.is_dead() else "")
				continue
			var p = e.get("pos", null)
			if p != null and Vector2(p - me).length() < radius: print("  near ", str(e).left(260))

func _screen_click(at: Vector2, button := MOUSE_BUTTON_LEFT) -> void:
	for step in [Vector2(-8, -8), Vector2.ZERO]:
		var move := InputEventMouseMotion.new()
		move.position = at + step
		area.gemrb_mouse(move)
	for i in 3: await get_tree().process_frame
	var before: Dictionary = area.get_dialog_state()
	for down in [true, false]:
		var b := InputEventMouseButton.new()
		b.button_index = MOUSE_BUTTON_LEFT if button == SHIFT_LEFT else button
		b.shift_pressed = button == SHIFT_LEFT
		b.pressed = down
		b.position = at
		area.gemrb_mouse(b)
	print("screen click ", at, " button ", button, " tick ", _now(), " in dialog ", before["in_dialog"])
	next_click_tick = _now() + 90
	last_click_frame = Engine.get_process_frames()
	var until := _now() + 60
	while _now() < until: await get_tree().process_frame
	var after: Dictionary = area.get_dialog_state()
	print("  after screen click: in dialog ", after["in_dialog"], "; message window:\n", after["message"])

func gemrb_click(at: Vector2) -> void:
	var screen := get_viewport().get_canvas_transform() * at
	for down in [true, false]:
		var b := InputEventMouseButton.new()
		b.button_index = MOUSE_BUTTON_LEFT
		b.pressed = down
		b.position = screen
		area.gemrb_mouse(b)

# ?later:MS:KEY: a real key press MS from now, also while a movie holds the frame
var _late_key := Thread.new()
func _later(ms: int, key: int) -> void:
	if _late_key.is_started(): _late_key.wait_to_finish()
	_late_key.start(func():
		OS.delay_msec(ms)
		for down in [true, false]:
			var e := InputEventKey.new()
			e.keycode = key
			e.pressed = down
			Input.parse_input_event(e))

func _unhandled_input(e: InputEvent) -> void:
	if scripted and not stepping and e is InputEventMouse: return # a scripted run ignores the real mouse
	# the mouse and the keyboard are the game's; the viewer's own keys come with Alt
	if e is InputEventMouse:
		area.gemrb_mouse(e)
		if e is InputEventMouseButton:
			_sync_selection()
			_update_label()
	elif e is InputEventKey and e.alt_pressed and e.keycode != KEY_ALT:
		if not e.pressed or e.echo: return
		match e.keycode:
			KEY_B: _report_bug()
			KEY_R: running = not running
			KEY_W: area.show_walls = not area.show_walls
			KEY_O: area.show_objects = not area.show_objects
			KEY_F: area.show_fog = not area.show_fog
			KEY_H:
				hour = (hour + (23 if e.shift_pressed else 1)) % 24
				area.set_hour(hour)
			KEY_P: show_paths = not show_paths
			KEY_S:
				var p := Vector2i(get_global_mouse_position())
				print("search flags at ", p, ": ", area.get_search_flags(p), " material ", area.get_material(p))
			KEY_PAGEDOWN: index = (index + 1) % areas.size(); _load()
			KEY_PAGEUP: index = (index - 1 + areas.size()) % areas.size(); _load()
		_update_label()
	elif e is InputEventKey:
		area.gemrb_key_event(e)
		_sync_selection()
		_update_label()

# Alt+B, the bug key: the last half minute goes to bugs/ in the workspace (Recorder.h)
var bug_note: Label
func _report_bug() -> void:
	var name := area.save_bug_report(ProjectSettings.globalize_path("user://bugs") if packed else ProjectSettings.globalize_path("res://").path_join("../../bugs").simplify_path())
	if bug_note == null:
		var layer := CanvasLayer.new()
		layer.layer = 50 # above GemRB's screen
		add_child(layer)
		bug_note = Label.new()
		bug_note.add_theme_color_override("font_outline_color", Color.BLACK)
		bug_note.add_theme_constant_override("outline_size", 6)
		bug_note.position = Vector2(80, 20)
		layer.add_child(bug_note)
	if name == "":
		bug_note.text = "Bug report: still saving the last one" if area.is_saving_report() else "Bug report: the recorder is off"
	else:
		bug_note.text = "Bug report: saving the last 30 seconds..."
		while area.is_saving_report(): await get_tree().process_frame
		bug_note.text = "Bug report saved: " + name
		print("bug report saved: ", name)
	var shown := bug_note.text
	await get_tree().create_timer(4.0).timeout
	if bug_note.text == shown: bug_note.text = ""

func _record(path: String, seconds: float) -> void:
	var effect := AudioEffectRecord.new()
	effect.format = AudioStreamWAV.FORMAT_16_BITS
	AudioServer.add_bus_effect(0, effect)
	effect.set_recording_active(true)
	var stop_at := Time.get_ticks_msec() + int(seconds * 1000)
	while Time.get_ticks_msec() < stop_at and not (end_after_clicks and click_index > 0 and clicks.is_empty() and _now() >= next_click_tick):
		await get_tree().process_frame
	var heard := effect.get_recording()
	effect.set_recording_active(false)
	if heard == null:
		print("nothing recorded")
	else:
		heard.save_to_wav(path)
		if not watched.is_empty(): _print_watched("at the end")
		print("recorded ", path, " ", heard.get_length(), " s")
	get_tree().quit()
