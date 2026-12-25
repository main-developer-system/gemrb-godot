# Exports sample decoded images as PNG for visual checking.
# godot --headless --path godot -s res://tests/image_export.gd
extends SceneTree

func _init() -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..")
	var out := root.path_join("../docs/screens")
	var res := IEResources.new()
	res.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	for name in ["GUIMAIN", "START", "GUILS", "GUICG"]:
		var m: Image = res.get_mos(name)
		if m: m.save_png(out.path_join("mos_%s.png" % name)); print("MOS ", name, " ", m.get_size())
	# Assemble an area's base tileset using the first WED overlay's size.
	var area := "AR0602"
	var wed: PackedByteArray = res.get_bytes(area, 0x3E9)
	var ovl := wed.decode_u32(0x10)
	var w := wed.decode_u16(ovl); var h := wed.decode_u16(ovl + 2)
	var tis := wed.slice(ovl + 4, ovl + 12).get_string_from_ascii()
	var img := Image.create_empty(w * 64, h * 64, false, Image.FORMAT_RGBA8)
	# tilemap: each cell has start index into the tile index lookup (simple case: no animation)
	var tmapOff := wed.decode_u32(ovl + 0x10); var lookupOff := wed.decode_u32(ovl + 0x14)
	for i in w * h:
		var start := wed.decode_u16(tmapOff + i * 10)
		var tile := wed.decode_u16(lookupOff + start * 2)
		var t: Image = res.get_tis_tile(tis, tile)
		if t: img.blit_rect(t, Rect2i(0, 0, 64, 64), Vector2i((i % w) * 64, (i / w) * 64))
	img.save_png(out.path_join("area_%s.png" % area)); print("area ", area, " ", w, "x", h, " tiles from ", tis)
	var sr: Image = res.get_bmp(area + "SR")
	if sr: sr.save_png(out.path_join("bmp_%sSR.png" % area)); print("search map ", sr.get_size())
	var info: Dictionary = res.get_bam_info("CURSORS")
	print("CURSORS frames=", info.get("frames", []).size())
	for anim in ["CURSORS", "SPWI101"]:
		var f: Image = res.get_bam_frame(anim, 0)
		if f: f.save_png(out.path_join("bam_%s_0.png" % anim)); print("BAM ", anim, " ", f.get_size())
	quit()
