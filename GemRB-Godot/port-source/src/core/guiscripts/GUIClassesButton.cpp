// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// More of the GUIClasses.py view methods (GemRB.Control_*, View_* and Button_* bindings of
// plugins/GUIScript/GUIScript.cpp): the ones the action bar, the portraits and the options
// bar use. Each keeps the body of the binding it replaces, minus the Python argument handling.
#include "GUIScripts.h"

#include "Animation.h"
#include "GUIAnimation.h"
#include "GameData.h"
#include "ImageMgr.h"
#include "Interface.h"
#include "Item.h"
#include "KeyMap.h"
#include "Log.h"
#include "SClassID.h"
#include "Slider.h"
#include "Spell.h"
#include "Variables.h"
#include "WindowManager.h"

#include <array>
#include <stdexcept>

namespace ie::gs::GUIClasses {

static void SetViewTooltipFromRef(View* view, ieStrRef ref)
{
	if (view) view->SetTooltip(core->GetString(ref));
}

// GControl.OnRightPress: SetAction(handler, IE_ACT_MOUSE_PRESS, GEM_MB_MENU, 0, 1)
void OnRightPress(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::Click, GEM_MB_MENU, 0, 1);
}

// GControl.OnMouseEnter and OnMouseLeave
void OnMouseEnter(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::HoverBegin);
}

void OnMouseLeave(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::HoverEnd);
}

void OnChange(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::ValueChange);
}

void OnSelect(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), TextArea::Action::Select);
}

// GControl.OnDoublePress: SetAction(handler, IE_ACT_MOUSE_PRESS, GEM_MB_ACTION, 0, 2)
void OnDoublePress(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::Click, GEM_MB_ACTION, 0, 2);
}

// GControl.OnShiftPress: SetAction(handler, IE_ACT_MOUSE_PRESS, GEM_MB_ACTION, 1, 1)
void OnShiftPress(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::Click, GEM_MB_ACTION, GEM_MOD_SHIFT, 1);
}

// GemRB_Button_SetHotKey with a keymap.2da name: the button runs the keymap's function
void SetHotKey(Control* ctrl, const char* keymapName, bool global)
{
	Button* btn = dynamic_cast<Button*>(ctrl);
	if (!btn) return;
	const KeyMap::Function* func = core->GetKeyMap()->LookupFunction(StringView(keymapName));
	if (!func) {
		Log(LogLevel::Debug, "GUIScript", "Couldn't find keymap entry for {}", keymapName);
		return;
	}
	const std::string module = func->moduleName.c_str();
	const std::string function = func->function.c_str();
	// PythonControlCallback: the function gets the button
	btn->SetAction([module, function](Control* control) {
		core->GetGUIScriptEngine()->RunFunction(module.c_str(), function.c_str(), { ScriptEngine::Parameter(control) }, true);
	});
	btn->SetHotKey(static_cast<unsigned char>(func->key), 0, global);
}

// GButton.MakeEscape
void MakeEscape(Control* ctrl, bool global)
{
	SetHotKey(ctrl, GEM_ESCAPE, 0, global);
}

// GemRB_Control_SetText with a bytearray: ISO-8859-1, one glyph per byte
void SetTextBytes(Control* ctrl, const std::string& bytes)
{
	if (!ctrl) return;
	String text;
	text.reserve(bytes.size());
	for (const char c : bytes) {
		if (c == 0) break; // the binding reads it as a C string
		text.push_back(static_cast<char16_t>(static_cast<unsigned char>(c)));
	}
	ctrl->SetText(text);
}

// GemRB_View_SetTooltip
void SetTooltip(View* view, ieStrRef strref)
{
	SetViewTooltipFromRef(view, strref);
}

void SetTooltip(View* view, const String& text)
{
	if (view) view->SetTooltip(text);
}

// GemRB_Control_SetFont
void SetFont(Control* ctrl, const ResRef& fontRef, int which)
{
	if (!ctrl) return;
	if (ctrl->ControlType == IE_GUI_BUTTON) {
		static_cast<Button*>(ctrl)->SetFont(core->GetFont(fontRef));
	} else if (ctrl->ControlType == IE_GUI_LABEL) {
		static_cast<Label*>(ctrl)->SetFont(core->GetFont(fontRef));
	} else if (ctrl->ControlType == IE_GUI_TEXTAREA) {
		static_cast<TextArea*>(ctrl)->SetFont(core->GetFont(fontRef), which);
	}
}

// GemRB_Control_SetVarAssoc
void SetVarAssoc(Control* ctrl, const char* varName, Control::value_t val, Control::value_t min, Control::value_t max)
{
	if (!ctrl) throw std::runtime_error("SetVarAssoc: no control");
	Control::value_t realVal = core->GetDictionary().Get(varName, 0);
	Control::varname_t varname = Control::varname_t(StringView(varName));

	ctrl->BindDictVariable(varname, val, Control::ValueRange(min, max));
	// restore variable for sliders, since it's only a multiplier for them
	if (ctrl->ControlType == IE_GUI_SLIDER) {
		ctrl->UpdateState(realVal);
		core->GetDictionary().Set(varName, val * static_cast<Slider*>(ctrl)->GetPosition());
	}
}

Control::value_t GetValue(const Control* ctrl)
{
	return ctrl ? ctrl->GetValue() : Control::INVALID_VALUE;
}

// GView.GetInsetFrame
Region GetInsetFrame(const View* view, int l, int r, int t, int b)
{
	r = r >= 0 ? r : l;
	t = t >= 0 ? t : l;
	b = b >= 0 ? b : t;
	Region frame = GetFrame(view);
	frame.x = l;
	frame.y = b;
	frame.w -= (l + r);
	frame.h -= (b + t);
	return frame;
}

// GView.CreateSubview: GemRB.CreateView, then AddSubview moves the reference into the
// window's group, then the creation reference goes
template<class T>
static T* AddCreated(View* parent, T* ctrl, ScriptingId id)
{
	RegisterScriptableControl(ctrl, id);
	const ViewScriptingRef* created = ctrl->GetScriptingRef();
	parent->AddSubviewInFrontOfView(ctrl, nullptr);
	// GemRB_View_AddSubview: a control coming from no window gets a reference in its new window
	RegisterScriptableControl(ctrl, id);
	if (created) ctrl->RemoveScriptingRef(created);
	return ctrl;
}

Label* CreateLabel(View* parent, ScriptingId id, const Region& frame, const ResRef& font, const String& text, unsigned char align)
{
	if (!parent) return nullptr;
	Label* lbl = new Label(frame, core->GetFont(font), text);
	lbl->SetAlignment(align);
	return AddCreated(parent, lbl, id);
}

Button* CreateButton(View* parent, ScriptingId id, const Region& frame)
{
	if (!parent) return nullptr;
	return AddCreated(parent, new Button(frame), id);
}

TextArea* CreateTextArea(View* parent, ScriptingId id, const Region& frame, const ResRef& font)
{
	if (!parent) return nullptr;
	return AddCreated(parent, new TextArea(frame, core->GetFont(font)), id);
}

// GemRB_Button_SetSprites
void SetSprites(Button* btn, const ResRef& bam, int cycle, int unpressed, int pressed, int selected, int disabled)
{
	if (!btn) throw std::runtime_error("SetSprites: no button");
	if (bam.IsEmpty()) {
		btn->SetImage(ButtonImage::None, nullptr);
		return;
	}
	auto af = core->gamedata->GetFactoryResourceAs<AnimationFactory>(bam, IE_BAM_CLASS_ID);
	if (!af) throw std::runtime_error(std::format("{} BAM not found!", bam));
	const auto cyc = static_cast<unsigned char>(cycle);
	btn->SetImage(ButtonImage::Unpressed, af->GetFrame(AnimationFactory::index_t(unpressed), cyc));
	btn->SetImage(ButtonImage::Pressed, af->GetFrame(AnimationFactory::index_t(pressed), cyc));
	btn->SetImage(ButtonImage::Selected, af->GetFrame(AnimationFactory::index_t(selected), cyc));
	btn->SetImage(ButtonImage::Disabled, af->GetFrame(AnimationFactory::index_t(disabled), cyc));
}

// GemRB_Button_SetBorder
void SetBorder(Button* btn, int index, const Color& color, bool enabled, bool filled, const Region* rgn)
{
	if (!btn) throw std::runtime_error("SetBorder: no button");
	const Region r = rgn ? *rgn : Region(Point(), btn->Dimensions());
	btn->SetBorder(index, r, color, enabled, filled);
}

// GemRB_Button_EnableBorder
void EnableBorder(Button* btn, int index, bool enabled)
{
	if (!btn) throw std::runtime_error("EnableBorder: no button");
	btn->EnableBorder(index, enabled);
}

// GemRB_Button_SetState
void SetState(Button* btn, int state)
{
	if (!btn) throw std::runtime_error("SetState: no button");
	btn->SetState(Button::State(state));
}

// GemRB_Button_SetPicture: a sprite, or the default image when there is none
void SetPicture(Button* btn, Holder<Sprite2D> pic, const ResRef& defaultPic)
{
	if (!btn) throw std::runtime_error("Cannot find the button!");
	if (!pic && !defaultPic.IsEmpty()) {
		ResourceHolder<ImageMgr> im = core->gamedata->GetResourceHolder<ImageMgr>(defaultPic);
		if (im) pic = im->GetSprite2D();
		if (!pic) {
			Log(LogLevel::Error, "GUIScript", "Neither picture resource found!");
		}
	}
	btn->SetPicture(std::move(pic));
}

// GButton.SetBAM: SetPicture(GemRB.GetSprite(resref, pal, cycle, frame))
void SetBAM(Button* btn, const ResRef& bam, int cycle, int frame, int pal)
{
	SetPicture(btn, GemRB::GetSprite(bam, pal, cycle, frame));
}

// GemRB_Button_SetAnchor
void SetAnchor(Button* btn, int x, int y)
{
	if (!btn) throw std::runtime_error("SetAnchor: no button");
	btn->SetAnchor(x, y);
}

// GemRB_Button_SetPictureClipping
void SetPictureClipping(Button* btn, double clipping)
{
	if (!btn) throw std::runtime_error("SetPictureClipping: no button");
	btn->SetPictureClipping(std::clamp(clipping, 0.0, 1.0));
}

// GemRB_Button_SetOverlay
void SetOverlay(Button* btn, double clipping, const Color& src, const Color& dest)
{
	if (!btn) throw std::runtime_error("SetOverlay: no button");
	//can't call clipping, because the change of ratio triggers color change
	btn->SetHorizontalOverlay(std::clamp(clipping, 0.0, 1.0), src, dest);
}

// GemRB_Button_SetAnimation with a BAM name
void SetAnimation(Button* btn, const ResRef& bam, int cycle, int flags)
{
	if (!btn) throw std::runtime_error("SetAnimation: no button");
	if (bam.IsEmpty()) {
		btn->SetAnimation(nullptr);
		return;
	}
	auto af = core->gamedata->GetFactoryResourceAs<AnimationFactory>(bam, IE_BAM_CLASS_ID);
	if (!af) throw std::runtime_error(std::format("{} BAM not found", bam));
	std::shared_ptr<Animation> anim = af->GetCycle(AnimationFactory::index_t(cycle));
	if (!anim) throw std::runtime_error(std::format("{} has no cycle {}", bam, cycle));

	constexpr auto GAMEANIM = Animation::Flags::Unused; // repurpose the unused bit
	Animation::Flags animFlags = Animation::Flags(flags);
	anim->fps = ANI_DEFAULT_FRAMERATE;
	anim->flags = (animFlags | Animation::Flags::Active) & ~GAMEANIM;
	anim->gameAnimation = bool(animFlags & GAMEANIM);
	btn->SetAnimation(MakeHolder<SpriteAnimation>(std::move(anim)));
}

// guibtact.2da, read once (ReadActionButtons)
namespace {
struct ActionButtons {
	std::array<ieDword, 100> action;
	std::array<ieStrRef, 100> tooltip;
	std::array<ResRef, 100> resRef;
	std::array<std::string, 100> event;
	bool read = false;
};

ActionButtons& GUIActions()
{
	static ActionButtons buttons;
	if (buttons.read) return buttons;
	buttons.action.fill(~0U);
	buttons.tooltip.fill(ieStrRef::INVALID);
	auto tab = core->gamedata->LoadTable("guibtact");
	if (!tab) throw std::runtime_error("guibtact.2da is missing");
	for (size_t i = 0; i < buttons.action.size(); i++) {
		const auto row = Table2DA::index_t(i);
		union {
			ieDword data;
			ieByte bytes[4];
		} packed;
		packed.bytes[0] = tab->QueryFieldUnsigned<ieByte>(row, Table2DA::index_t(0));
		packed.bytes[1] = tab->QueryFieldUnsigned<ieByte>(row, Table2DA::index_t(1));
		packed.bytes[2] = tab->QueryFieldUnsigned<ieByte>(row, Table2DA::index_t(2));
		packed.bytes[3] = tab->QueryFieldUnsigned<ieByte>(row, Table2DA::index_t(3));
		buttons.action[i] = packed.data;
		buttons.tooltip[i] = tab->QueryFieldAsStrRef(row, Table2DA::index_t(4));
		buttons.resRef[i] = ResRef(tab->QueryField(row, Table2DA::index_t(5)));
		buttons.event[i] = tab->GetRowName(row);
	}
	buttons.read = true;
	return buttons;
}

void SetButtonCycle(const std::shared_ptr<const AnimationFactory>& bam, Button* btn, AnimationFactory::index_t cycle, ButtonImage which)
{
	btn->SetImage(which, bam->GetFrame(cycle, 0));
}
}

// GemRB_Button_SetActionIcon (SetActionIcon)
void SetActionIcon(Button* btn, const HandlerResolver& resolve, int index, int function)
{
	ActionButtons& actions = GUIActions();
	if (index >= int(actions.action.size())) {
		throw std::runtime_error(std::format("action icon {} is out of range", index));
	}
	if (!btn) throw std::runtime_error("SetActionIcon: no button");

	// for customization we need to preserve the original button's value / place
	// and we need to do this even for imageless buttons, so in iwd2 the empty
	// action bar buttons can be properly configured
	ieDword customizationState = core->GetDictionary().Get("SettingButtons", 0);
	if (customizationState == 0) {
		btn->BindDictVariable("QuickSlotButton", Control::value_t(function - 1));
	} else {
		btn->BindDictVariable("SecondLevelActionButton", btn->GetValue());
	}

	if (index < 0) {
		btn->SetImage(ButtonImage::None, nullptr);
		btn->SetAction(nullptr, Control::Click, GEM_MB_ACTION, 0, 1);
		btn->SetAction(nullptr, Control::Click, GEM_MB_MENU, 0, 1);
		btn->SetTooltip(u"");
		return;
	}

	auto bam = core->gamedata->GetFactoryResourceAs<const AnimationFactory>(actions.resRef[index], IE_BAM_CLASS_ID);
	if (!bam) throw std::runtime_error(std::format("{} BAM not found", actions.resRef[index]));
	union {
		ieDword data;
		ieByte bytes[4];
	} row;
	row.data = actions.action[index];
	SetButtonCycle(bam, btn, AnimationFactory::index_t(static_cast<char>(row.bytes[0])), ButtonImage::Unpressed);
	SetButtonCycle(bam, btn, AnimationFactory::index_t(static_cast<char>(row.bytes[1])), ButtonImage::Pressed);
	SetButtonCycle(bam, btn, AnimationFactory::index_t(static_cast<char>(row.bytes[2])), ButtonImage::Selected);
	SetButtonCycle(bam, btn, AnimationFactory::index_t(static_cast<char>(row.bytes[3])), ButtonImage::Disabled);
	btn->SetFlags(IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::NAND);

	const std::string& event = actions.event[index];
	auto press = resolve("Action" + event + "Pressed");
	ControlEventHandler cb = nullptr;
	if (press) cb = std::move(press);
	btn->SetAction(std::move(cb), Control::Click, GEM_MB_ACTION, 0, 1);
	auto rightPress = resolve("Action" + event + "RightPressed");
	ControlEventHandler cb2 = nullptr;
	if (rightPress) cb2 = std::move(rightPress);
	btn->SetAction(std::move(cb2), Control::Click, GEM_MB_MENU, 0, 1);

	if (actions.tooltip[index] != ieStrRef::INVALID) {
		SetViewTooltipFromRef(btn, actions.tooltip[index]);
	}
	btn->SetHotKey(GEM_FUNCTIONX(function), 0, true);
}

// SetSpellIcon
void SetSpellIcon(Button* btn, const ResRef& spellResRef, int type, int tooltip, int function)
{
	if (!btn) throw std::runtime_error("SetSpellIcon: no button");
	if (spellResRef.IsEmpty()) {
		btn->SetPicture(nullptr);
		return;
	}
	const Spell* spell = core->gamedata->GetSpell(spellResRef, true);
	if (!spell) {
		btn->SetPicture(nullptr);
		Log(LogLevel::Error, "GUIScript", "Spell not found: {}", spellResRef);
		return;
	}
	ResRef iconResRef;
	if (type) {
		iconResRef = spell->ext_headers[0].memorisedIcon;
	} else {
		iconResRef = spell->SpellbookIcon;
	}
	auto af = core->gamedata->GetFactoryResourceAs<const AnimationFactory>(iconResRef, IE_BAM_CLASS_ID, true);
	if (!af) {
		core->gamedata->FreeSpell(spell, spellResRef, false);
		throw std::runtime_error(std::format("{} BAM not found", iconResRef));
	}
	// small difference: pst has a other frames in cycle 0, no cycle 1
	// others (mostly?) only have the same frame in cycle 0 and 1
	// so we overlay a picture for others and replace the button bam for pst
	if (af->GetCycleSize(0) == 4) { // pst
		btn->SetImage(ButtonImage::Unpressed, af->GetFrame(0, 0));
		btn->SetImage(ButtonImage::Pressed, af->GetFrame(1, 0));
		btn->SetImage(ButtonImage::Selected, af->GetFrame(2, 0));
		btn->SetImage(ButtonImage::Disabled, af->GetFrame(3, 0));
	} else {
		btn->SetPicture(af->GetFrame(0, 0));
	}
	if (tooltip) {
		SetViewTooltipFromRef(btn, spell->SpellName);
		btn->SetHotKey(GEM_FUNCTIONX(function), 0, true);
	}
	core->gamedata->FreeSpell(spell, spellResRef, false);
}

static Holder<Sprite2D> GetUsedWeaponIcon(const Item* item, int which)
{
	const ITMExtHeader* ieh = item->GetWeaponHeader(false);
	if (!ieh) {
		ieh = item->GetWeaponHeader(true);
	}
	if (ieh) {
		return core->gamedata->GetAnySprite(ieh->UseIcon, -1, which);
	}
	return core->gamedata->GetAnySprite(item->ItemIcon, -1, which);
}

// SetItemIcon
void SetItemIcon(Button* btn, const ResRef& itemResRef, int which, int tooltip, int function, const ResRef& item2ResRef, const ResRef& bam3ResRef)
{
	if (!btn) throw std::runtime_error("SetItemIcon: no button");
	if (itemResRef.IsEmpty()) {
		btn->SetPicture(nullptr);
		return;
	}
	const Item* item = core->gamedata->GetItem(itemResRef, true);
	if (!item) {
		btn->SetPicture(nullptr);
		return;
	}

	btn->SetFlags(IE_GUI_BUTTON_PICTURE, BitOp::OR);
	Holder<Sprite2D> picture;
	bool setpicture = true;
	switch (which) {
		case 0:
		case 1:
			picture = core->gamedata->GetAnySprite(item->ItemIcon, -1, which);
			break;
		case 2:
			btn->SetPicture(nullptr); // also calls ClearPictureList
			for (int i = 0; i < 4; i++) {
				picture = core->gamedata->GetAnySprite(item->DescriptionIcon, -1, i);
				if (picture) btn->StackPicture(picture);
			}
			[[fallthrough]];
		case 3:
			setpicture = false;
			picture = nullptr;
			break;
		case 4:
		case 5:
			picture = GetUsedWeaponIcon(item, which - 4);
			if (item2ResRef.IsEmpty()) {
				break;
			}
			btn->SetPicture(nullptr); // also calls ClearPictureList
			if (const Item* item2 = core->gamedata->GetItem(item2ResRef, true)) {
				Holder<Sprite2D> picture2 = core->gamedata->GetAnySprite(item2->ItemIcon, -1, which - 4);
				if (picture2) btn->StackPicture(picture2);
				core->gamedata->FreeItem(item2, item2ResRef, false);
			}
			if (picture) btn->StackPicture(picture);
			setpicture = false;
			break;
		default:
			if (const ITMExtHeader* eh = item->GetExtHeader(which - 6)) {
				picture = core->gamedata->GetAnySprite(eh->UseIcon, -1, 0);
			}
	}

	if (setpicture) btn->SetPicture(std::move(picture));
	if (tooltip) {
		//later getitemname could also return tooltip stuff
		SetViewTooltipFromRef(btn, item->GetItemName(tooltip == 2));
		btn->SetHotKey(GEM_FUNCTIONX(function), 0, true);
	}
	if (!bam3ResRef.IsEmpty()) {
		Holder<Sprite2D> picture3 = core->gamedata->GetAnySprite(bam3ResRef, -1, 0);
		if (picture3) btn->StackPicture(picture3);
	}
	core->gamedata->FreeItem(item, itemResRef, false);
}

}
