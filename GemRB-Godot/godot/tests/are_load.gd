extends SceneTree
# Loads every demo area through IEArea.load_are and prints what it placed.
func _init() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	var res := IEResources.new()
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	for name in ["AR0601", "AR0602", "AR0603", "AR0604", "AR0605", "AR0606", "AR0607", "AR0714"]:
		var area := IEArea.new()
		get_root().add_child(area)
		var t := Time.get_ticks_usec()
		var ok := area.load_are(res, name)
		print(name, " ok=", ok, " ", (Time.get_ticks_usec() - t) / 1000, " ms ", area.get_are_info())
		area.free()
	quit()
