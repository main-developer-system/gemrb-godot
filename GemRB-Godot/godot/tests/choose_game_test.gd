# The first start's folder question: Godot --headless --path godot -s tests/choose_game_test.gd
extends SceneTree
func _initialize() -> void:
	var walk: Node = load("res://tools/area_walk.gd").new()
	var demo := ProjectSettings.globalize_path("res://").path_join("../../external/bg2demo-game").simplify_path()
	print("demo: '", walk._folder_fault(demo), "'")
	print("empty: ", walk._folder_fault(ProjectSettings.globalize_path("res://tools")))
	print("missing: ", walk._folder_fault("/no/such/folder"))
	print("other game: ", walk._folder_fault(ProjectSettings.globalize_path("res://").path_join("../ENGINE SOURCE/demo").simplify_path()))
	var ask: Node = load("res://tools/choose_game.gd").new()
	ask.fault = walk._folder_fault
	root.add_child(ask)
	await process_frame
	var got := [""]
	ask.chosen.connect(func(f): got[0] = f)
	ask.pick("/no/such/folder")
	print("wrong pick stays: ", got[0] == "" and ask.note.text != "")
	ask.pick(demo)
	print("right pick goes on: ", got[0] == demo)
	quit()
