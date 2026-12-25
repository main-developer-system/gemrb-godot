extends SceneTree
# Prints the light map colour at a few points of an area (GemRB Map::GetLighting).
func _init() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	var res := IEResources.new()
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	var area := IEArea.new()
	var name := "AR0602"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("area="): name = a.substr(5)
	area.load_are(res, name)
	for p in [Vector2i(2464, 1792), Vector2i(2600, 1600), Vector2i(2000, 2000), Vector2i(3000, 1500)]:
		print(p, " ", area.get_lighting(p))
	area.free()
	quit()
