extends SceneTree
# Times fog updates in AR0602: one explorer is placed at 12 spots across the area and
# each placement runs the sight update and rebuilds the fog geometry.
func _init() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	var res := IEResources.new()
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	var area := IEArea.new()
	get_root().add_child(area)
	area.load_are(res, "AR0602")
	var a := IEActor.new()
	print("creature ", a.load_creature(res, "imoen"))
	var worst := 0.0
	var total := 0.0
	for i in 12:
		var p := Vector2i(600 + (i % 4) * 900, 600 + (i / 4) * 900)
		area.remove_actor(a)
		area.add_actor(a, p, true)
		var t := Time.get_ticks_usec()
		area.join_party(a)
		var ms := (Time.get_ticks_usec() - t) / 1000.0
		worst = max(worst, ms)
		total += ms
		print("at ", a.get_map_position(), " update ", ms, " ms (geometry ", area.get_fog_build_ms(), " ms) visible here ", area.is_visible_at(a.get_map_position()))
	var t2 := Time.get_ticks_usec()
	area.join_party(a)
	print("unchanged update ", (Time.get_ticks_usec() - t2) / 1000.0, " ms")
	print("worst ", worst, " ms, average ", total / 12, " ms")
	area.free()
	a.free()
	quit()
