# Headless smoke test: godot --headless --path godot -s res://tests/resource_smoke.gd
extends SceneTree

func _init() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	var res := IEResources.new()
	var ok := res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	print("open: ", ok, " ", res.stats())
	var xp: Dictionary = res.load_2da("XPLEVEL")
	print("XPLEVEL MAGE: ", xp["rows"]["MAGE"].slice(0, 5))
	print("EA.IDS PC=", res.load_ids("EA").get("pc"))
	print("strref 1: ", res.get_string(1))
	print("AR0602.ARE bytes: ", res.get_bytes("AR0602", 0x3F2).size(), " from ", res.source_of("AR0602", 0x3F2))
	quit(0 if ok else 1)
