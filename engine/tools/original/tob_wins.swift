import CoreGraphics
let l = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as! [[String: Any]]
for w in l { let o = (w["kCGWindowOwnerName"] as? String ?? "").lowercased()
 if (w["kCGWindowLayer"] as? Int ?? 1) == 0 { let b = w["kCGWindowBounds"] as! [String: Any]; print(o, b["X"]!, b["Y"]!, b["Width"]!, b["Height"]!) } }
