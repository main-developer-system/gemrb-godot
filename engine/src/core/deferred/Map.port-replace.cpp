// replaces: void Map::DrawMap(
// GemRB Map::DrawMap without its background tiles and its fog, which IEArea draws with
// shaders below and between the two layers this draws into. Everything else is GemRB's, in
// its order.
void Map::DrawMap(const Region& viewport, uint32_t dFlags)
{
	assert(TMap);
	debugFlags = dFlags;

	Game* game = core->GetGame();
	ieDword gametime = game->GameTime;
	static ieDword oldGameTime = 0;
	bool timestop = game->IsTimestopActive();
	if (core->HasFeature(GFFlags::HAS_EE_EFFECTS) && core->GetGameControl()->GetDialogueFlags() & DF_FREEZE_SCRIPTS) {
		// also grey on pause
		timestop = true;
	}

	// GemRB runs INISpawn->CheckSpawn() here (spawn.ini, a PST feature): waits for IniSpawn

	VideoDriver->SetMapLayer(Video::MapLayer::BelowFog, viewport);

	// Map Drawing Strategy
	// 1. Draw background
	// 2. Draw overlays (weather) and target reticles
	// 3. Create a stencil set: a WF_COVERANIMS wall stencil and an opaque wall stencil
	// 4. set the video stencil buffer to animWallStencil
	// 5. Draw background animations (BlitFlags::STENCIL_GREEN)
	// 6. set the video stencil buffer to wallStencil
	// 7. draw scriptables (order depending on their effective height)
	// 8. draw fog (BlitFlags::BLENDED)
	// 9. draw text (BlitFlags::BLENDED)

	//Blit the Background Map Animations (before actors)
	int bgoverride = false;

	if (Background) {
		if (BgDuration < gametime) {
			Background = nullptr;
		} else {
			VideoDriver->BlitSprite(Background, Point());
			bgoverride = true;
		}
	}

	// TMap->DrawOverlays: the tiles are drawn below this layer by the Godot side (IEArea),
	// with the same grey, sepia and global tint

	// draw reticles before actors
	core->GetGameControl()->DrawTargetReticles();

	const auto& viewportWalls = WallsIntersectingRegion(viewport, false);
	RedrawScreenStencil(viewport, viewportWalls.first);
	VideoDriver->SetStencilBuffer(wallStencil);

	//draw all background animations first
	auto aniidx = animations.begin();
	const AreaAnimation* masterAreaAnimation = nullptr; // save one for syncing purposes

	auto DrawAreaAnimation = [&, this](AreaAnimation* a) {
		BlitFlags flags = SetDrawingStencilForAreaAnimation(a, viewport);
		flags |= BlitFlags::COLOR_MOD | BlitFlags::BLENDED;

		if (timestop) {
			flags |= BlitFlags::GREY;
		}

		Color tint = ColorWhite;
		if (bool(a->flags & AreaAnimation::Flags::NoShadow)) {
			tint = GetLighting(a->Pos);
		}

		game->ApplyGlobalTint(tint, flags);

		a->Draw(viewport, tint, flags);
		a->Update(masterAreaAnimation);
		if (!masterAreaAnimation && bool(a->flags & AreaAnimation::Flags::Sync)) {
			masterAreaAnimation = a;
		}
		return GetNextAreaAnimation(aniidx, gametime);
	};

	AreaAnimation* a = GetNextAreaAnimation(aniidx, gametime);
	while (a && a->GetHeight() == ANI_PRI_BACKGROUND) {
		a = DrawAreaAnimation(a);
	}

	if (!bgoverride) {
		//Draw Outlines
		DrawHighlightables(viewport);
	}

	//drawing queues 1 and 0
	//starting with lower priority
	//so displayed, but inactive actors (dead) will be drawn over
	int q = int(Priority::Display);
	size_t index = queue[q].size();
	Actor* actor = GetNextActor(q, index);

	scaIterator scaidx = vvcCells.begin();
	proIterator proidx = projectiles.begin();
	spaIterator spaidx = particles.begin();
	size_t pileIdx = 0;
	const Container* pile = GetNextPile(pileIdx);

	VEFObject* sca = GetNextScriptedAnimation(scaidx);
	Projectile* pro = GetNextProjectile(proidx);
	Particles* spark = GetNextSpark(spaidx);

	// TODO: In at least HOW/IWD2 actor ground circles will be hidden by
	// an area animation with height > 0 even if the actors themselves are not
	// hidden by it.

	while (actor || a || sca || spark || pro || pile) {
		switch (SelectObject(actor, q, a, sca, spark, pro, pile)) {
			case AnimationObjectType::ACTOR:
				bool visible;
				visible = false;
				// always update the animations even if we arent visible
				if (actor->UpdateDrawingState() && IsExplored(actor->Pos)) {
					// apparently birds and the dead are always visible?
					visible = IsVisible(actor->Pos) || actor->Modified[IE_DONOTJUMP] & DNJ_BIRD || actor->GetInternalFlag() & IF_REALLYDIED;
				}
				// the port's: with the fog switched off for debugging, hidden creatures show too
				if ((debugFlags & DEBUG_SHOW_FOG_ALL) == DEBUG_SHOW_FOG_ALL) visible = true;
				{
					if (visible) {
						BlitFlags flags = SetDrawingStencilForScriptable(actor, viewport);
						if (game->TimeStoppedFor(actor)) {
							// when time stops, almost everything turns dull grey,
							// the caster and immune actors being the most notable exceptions
							flags |= BlitFlags::GREY;
						}

						Color baseTint = area->GetLighting(actor->Pos);
						Color tint(baseTint);
						game->ApplyGlobalTint(tint, flags);
						actor->Draw(viewport, baseTint, tint, flags | BlitFlags::BLENDED);
					}
				}

				if (!visible || (actor->GetInternalFlag() & (IF_REALLYDIED | IF_ACTIVE)) == (IF_REALLYDIED | IF_ACTIVE)) {
					actor->SetInternalFlag(IF_TRIGGER_AP, BitOp::NAND);
					// turning actor inactive if there is no action next turn
					actor->HibernateIfAble();
				}
				actor = GetNextActor(q, index);
				break;
			case AnimationObjectType::PILE:
				// draw piles
				if (!bgoverride) {
					BlitFlags flags = SetDrawingStencilForScriptable(pile, viewport);
					flags |= BlitFlags::COLOR_MOD | BlitFlags::BLENDED;

					if (timestop) {
						flags |= BlitFlags::GREY;
					}

					Color tint = GetLighting(pile->Pos);
					game->ApplyGlobalTint(tint, flags);

					if (pile->Highlight || (debugFlags & DEBUG_SHOW_CONTAINERS)) {
						pile->Draw(true, viewport, tint, flags);
					} else {
						pile->Draw(false, viewport, tint, flags);
					}
					pile = GetNextPile(pileIdx);
				}
				break;
			case AnimationObjectType::AREA:
				a = DrawAreaAnimation(a);
				break;
			case AnimationObjectType::SCRIPTED:
				bool endReached;
				endReached = sca->UpdateDrawingState(-1);
				if (endReached) {
					scaidx->reset();
					scaidx = vvcCells.erase(scaidx);
				} else {
					VideoDriver->SetStencilBuffer(wallStencil);
					Color tint = GetLighting(sca->Pos);
					tint.a = 255;

					BlitFlags flags = SetDrawingStencilForScriptedAnimation(sca->GetSingleObject(), viewport, 0);
					if (timestop) {
						flags |= BlitFlags::GREY;
					}
					game->ApplyGlobalTint(tint, flags);
					sca->Draw(viewport, tint, 0, flags);
					scaidx++;
				}
				sca = GetNextScriptedAnimation(scaidx);
				break;
			case AnimationObjectType::PROJECTILE:
				{
					BlitFlags flags = SetDrawingStencilForProjectile(pro, viewport);
					pro->Draw(viewport, flags);
					pro = GetNextProjectile(++proidx);
				}
				break;
			case AnimationObjectType::SPARK:
				int drawn;
				if (gametime > oldGameTime) {
					drawn = spark->Update();
				} else {
					drawn = 1;
				}
				if (drawn) {
					// no wallgroup stenciling needed, in the original these were always drawn
					spark->Draw(viewport.origin);
					spaidx++;
				} else {
					delete spark;
					spaidx = particles.erase(spaidx);
				}
				spark = GetNextSpark(spaidx);
				break;
			default:
				error("Map", "Trying to draw unknown animation type.");
		}
	}

	VideoDriver->SetStencilBuffer(nullptr);

	bool updateScripts = (core->GetGameControl()->GetDialogueFlags() & DF_FREEZE_SCRIPTS) == 0;
	game->DrawWeather(viewport, updateScripts);

	if (dFlags & (DEBUG_SHOW_LIGHTMAP | DEBUG_SHOW_HEIGHTMAP | DEBUG_SHOW_MATERIALMAP | DEBUG_SHOW_SEARCHMAP)) {
		DrawDebugOverlay(viewport, dFlags);
	}

	// fogRenderer.DrawFog: the Godot side draws the fog between the two layers
	VideoDriver->SetMapLayer(Video::MapLayer::AboveFog, viewport);

	// This must go AFTER the fog!
	DrawOverheadText();

	oldGameTime = gametime;

	// Show wallpolygons
	if (debugFlags & (DEBUG_SHOW_WALLS_ALL | DEBUG_SHOW_DOORS_DISABLED)) {
		DrawWallPolygons(viewport);
	}
}
