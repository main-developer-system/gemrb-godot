extends SceneTree
func _init():
	var root := ProjectSettings.globalize_path("res://").path_join("..").simplify_path()
	var r = ClassDB.instantiate("IEResources")
	r.open(root.path_join("../external/bg2demo-game"), root.path_join("ENGINE SOURCE/gemrb"), "bg2")
	for n in ["GUIINVHI","GUIINV","GUIMGB","GUIERR"]:
		var im: Image = r.get_mos(n)
		if im == null: print(n, " none"); continue
		print(n, " ", im.get_size(), " ", mean(im, Rect2i(45, 310, 60, 40)) , " ", im.get_pixel(300, 300) if im.get_width()>300 and im.get_height()>300 else "")
	for a in [["sc1.png", Rect2i(429, 470, 60, 40)],["info603.png", Rect2i(429,470,60,40)],["sb1.png", Rect2i(474,470,60,40)]]:
		print(a[0], " ", mean(Image.load_from_file(root.path_join("godot/tests/"+a[0])), a[1]))
	print("GUIMGB90 png ", mean(r.get_mos("GUIMGB"), Rect2i(90,310,60,40)))
	quit()
func mean(im: Image, q: Rect2i) -> Vector3:
	var s := Vector3.ZERO
	var n := 0
	for y in range(q.position.y, min(q.end.y, im.get_height())):
		for x in range(q.position.x, min(q.end.x, im.get_width())):
			var c := im.get_pixel(x, y); s += Vector3(c.r, c.g, c.b); n += 1
	return s / max(n, 1)
