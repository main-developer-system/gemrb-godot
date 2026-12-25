// What is on the screen and in the area, as text. Included by GemRB's SDL driver (test hook,
// namespace GemRB) and by our IEArea.cpp (namespace ie), so both sides print the same way.
static std::string DescribeScreen()
{
	static const char* states[] = { "", " pressed", " selected", " disabled", " locked", " fakedisabled", " fakepressed", " lockedpressed" };
	std::string out;
	out += "area frames " + std::to_string(DescribedFrames) + "\n"; // drawn so far
	auto add = [&out](const char* f, auto... a) {
		char buf[4096];
		snprintf(buf, sizeof(buf), f, a...);
		out += buf;
	};
	std::vector<std::pair<std::string, ScriptingId>> seen;
	for (const char* pack : DescribedPacks) {
		for (const View* view : GetViews(ScriptingGroup_t(pack))) {
			const Window* win = dynamic_cast<const Window*>(view);
			if (!win || !win->IsVisible()) continue;
			const auto* ref = win->GetScriptingRef();
			const Region f = win->Frame();
			add("window %s:%d @%d,%d %dx%d%s\n", pack, ref ? int(ref->Id) : -1, f.x, f.y, f.w, f.h, win->IsDisabled() ? " disabled" : "");
			for (const ScriptingId base : { ScriptingId(0), ScriptingId(0x10000000), ScriptingId(0x0fff0000) }) {
				for (int id = 0; id < 200; ++id) {
					const Control* ctrl = GetControl(base + id, win);
					if (!ctrl || !ctrl->IsVisible()) continue;
					const auto* button = dynamic_cast<const Button*>(ctrl);
					const Region r = ctrl->ConvertRegionToScreen(Region(Point(), ctrl->Dimensions()));
					std::string text = MBStringFromString(ctrl->QueryText());
					for (char& c : text) if (c == '\n') c = '/';
					add("  %s%d @%d,%d %dx%d%s '%s'\n", base ? "label " : "", id, r.x, r.y, r.w, r.h, button ? (button->IsDisabled() ? " disabled" : states[int(button->GetState())]) : "", text.substr(0, 1500).c_str());
				}
			}
		}
	}
	const Game* game = core->GetGame();
	const GameControl* gc = core->GetGameControl();
	const Map* area = game ? game->GetCurrentArea() : nullptr;
	if (!area) return out;
	const Region v = gc ? gc->Viewport() : Region();
	add("area %s time %u view %d,%d %dx%d gold %u\n", area->GetScriptRef().c_str(), unsigned(game->GameTime), v.x, v.y, v.w, v.h, unsigned(game->PartyGold));
	for (const Actor* a : area->GetAllActors()) {
		add(" actor %s party %d at %d,%d hp %d/%d state %x stance %d face %d sel %d action %d ea %d target %u heard %u id %u\n", a->GetScriptName().c_str(), int(a->InParty), a->Pos.x, a->Pos.y,
		    int(a->GetStat(IE_HITPOINTS)), int(a->GetStat(IE_MAXHITPOINTS)), unsigned(a->GetStat(IE_STATE_ID)), int(a->GetStance()), int(a->GetOrientation()), int(a->IsSelected()),
		    a->GetCurrentAction() ? int(a->GetCurrentAction()->actionID) : 0, int(a->GetStat(IE_EA)), unsigned(a->objects.LastTarget), unsigned(a->objects.LastHeard), unsigned(a->GetGlobalID()));
	}
	return out;
}
