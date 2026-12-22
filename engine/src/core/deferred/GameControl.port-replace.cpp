// replaces: void GameControl::DrawSelf(
// GemRB GameControl::DrawSelf; the map and the markers over it go to the map's layers
// (Video::SetMapLayer), on-screen text to the window
/** Draws the Control on the Output Display */
void GameControl::DrawSelf(const Region& screen, const Region& /*clip*/)
{
	const Game* game = core->GetGame();
	Map* area = game->GetCurrentArea();
	if (!area) return;

	OutlineInfoPoints();
	OutlineDoors();
	OutlineContainers();

	uint32_t tmpflags = DebugFlags;
	if (EventMgr::ModState(GEM_MOD_ALT)) {
		tmpflags |= DEBUG_SHOW_CONTAINERS | DEBUG_SHOW_DOORS;
	}
	//drawmap should be here so it updates fog of war
	area->DrawMap(viewport, tmpflags); // leaves the layer above the fog open

	DrawTrackingArrows();

	if (lastActorID && !(DialogueFlags & DF_FREEZE_SCRIPTS)) {
		const Actor* actor = GetLastActor();
		if (actor) {
			DrawArrowMarker(actor->Pos, ColorGreen);
		}
	}

	// Draw selection rect
	if (isSelectionRect) {
		Region r = SelectionRect();
		r.x -= viewport.origin.x;
		r.y -= viewport.origin.y;
		VideoDriver->DrawRect(r, ColorGreen, false);
	}

	VideoDriver->SetMapLayer(Video::MapLayer::None, viewport);

	if (core->HasFeature(GFFlags::ONSCREEN_TEXT) && !DisplayText.empty()) {
		Font::PrintColors colors = { displaymsg->GetColor(GUIColors::FLOAT_TXT_INFO), ColorBlack };
		core->GetTextFont()->Print(screen, DisplayText, IE_FONT_ALIGN_CENTER | IE_FONT_ALIGN_MIDDLE, colors);
		if (!(DialogueFlags & DF_FREEZE_SCRIPTS)) {
			// just replicating original engine behaviour
			if (DisplayTextTime == 0) {
				SetDisplayText(u"", 0);
			} else {
				DisplayTextTime--;
			}
		}
	}
}
// replaces: template<typename CONTAIN>
// fmt::join of a name to value map: one ("name", value) a line, as fmt prints pairs
template<typename CONTAIN>
static void PrintCollection(const char* name, const CONTAIN& container)
{
	std::string lines;
	for (const auto& entry : container) {
		if (!lines.empty()) lines += '\n';
		lines += std::format("(\"{}\", {})", std::string_view(entry.first.c_str()), entry.second);
	}
	fmt::println("{} ({}):\n{}", name, container.size(), lines);
}
