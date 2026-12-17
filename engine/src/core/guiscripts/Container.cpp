// SPDX-FileCopyrightText: 2021 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/Container.py: the container and ground-pile window.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Interface.h"
#include "Log.h"
#include "ScrollBar.h"
#include "Window.h"
#include "ie_stats.h"

namespace ie::gs {

using namespace GUIClasses;

namespace InventoryCommon {
void SetEncumbranceLabels(Window* window, ScriptingId ControlID, ScriptingId Control2ID, int pc);
void UpdateInventorySlot(int pc, Button* button, const std::optional<GemRB::SlotItem>& slot, const char* type, bool equipped);
}

namespace GUIContainer { // Container.py

static bool HideOnClose = false;
static Window* ContainerWindow = nullptr;
static GemRB::ContainerInfo Container;

static int leftdiv()
{
	return GameCheck::IsIWD2() ? 5 : 3;
}

static int ground_size()
{
	return GameCheck::IsIWD2() ? 10 : 6;
}

static String ToString(int value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

static void TakeItemContainer(Control*);
static void DropItemContainer(Control*);
static void RedrawContainerWindow();

// the slot dict UpdateInventorySlot reads, from a container item
static std::optional<GemRB::SlotItem> AsSlot(const std::optional<GemRB::ContainerItem>& item)
{
	if (!item) return std::nullopt;
	GemRB::SlotItem slot;
	slot.ItemResRef = item->ItemResRef;
	slot.Usages = item->Usages;
	slot.Flags = item->Flags;
	return slot;
}

// pst container override (maybe recheck if UpdateInventorySlot could handle it)
static void SetItemButton(Window* /*Window*/, Button* button, const std::optional<GemRB::SlotItem>& Slot, std::function<void(Control*)> PressHandler, std::function<void(Control*)> RightPressHandler)
{
	if (Slot) {
		const std::optional<GemRB::ItemInfo> Item = GemRB::GetItem(Slot->ItemResRef);
		if (!Item) throw std::runtime_error("SetItemButton: no item");
		const bool identified = Slot->Flags & IE_INV_ITEM_IDENTIFIED;
		SetItemIcon(button, Slot->ItemResRef, 0);

		if (Item->MaxStackAmount > 1) {
			SetText(button, ToString(Slot->Usages[0]));
		} else {
			SetText(button, u"");
		}

		if (!identified || Item->ItemNameIdentified == ieStrRef(-1)) {
			SetTooltip(button, Item->ItemName);
		} else {
			SetTooltip(button, Item->ItemNameIdentified);
		}

		OnPress(button, PressHandler);
		OnRightPress(button, RightPressHandler);
	} else {
		SetItemIcon(button, ResRef());
		SetTooltip(button, ieStrRef(4273)); // Ground Item
		SetText(button, u"");
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);

		OnPress(button, nullptr);
		OnRightPress(button, nullptr);
	}
}

static void UpdateContainerWindow()
{
	Window* Window = ContainerWindow;

	const int pc = GemRB::GameGetFirstSelectedPC();
	if (GameCheck::IsPST()) {
		InventoryCommon::SetEncumbranceLabels(Window, 54, 0, pc);
	} else {
		InventoryCommon::SetEncumbranceLabels(Window, 0x10000045, 0x10000046, pc);
	}

	const int party_gold = GemRB::GameGetPartyGold();
	SetText(GetControl(Window, 0x10000036), ToString(party_gold));

	Container = GemRB::GetContainer(0); //will use first selected pc anyway
	const int LeftCount = Container.ItemCount;
	ScrollBar* scrollBar = GetControl<ScrollBar>(Window, 52);
	int Count = std::max(0, (LeftCount - ground_size() + leftdiv() - 1) / leftdiv());
	SetVarAssoc(scrollBar, "LeftTopIndex", Control::value_t(GemRB::GetVar("LeftTopIndex")), 0, Control::value_t(Count));

	const std::vector<int> inventory_slots = GemRB::GetSlots(pc, 0x8000);
	const int RightCount = int(inventory_slots.size());
	scrollBar = GetControl<ScrollBar>(Window, 53);
	Count = std::max(0, (RightCount - 4 + 1) / 2);
	SetVarAssoc(scrollBar, "RightTopIndex", Control::value_t(GemRB::GetVar("RightTopIndex")), 0, Control::value_t(Count));

	RedrawContainerWindow();
}

static void RedrawContainerWindow()
{
	Window* Window = ContainerWindow;

	// scroll in multiples of the number of columns
	const int LeftTopIndex = int(GemRB::GetVar("LeftTopIndex")) * leftdiv();
	const int RightTopIndex = int(GemRB::GetVar("RightTopIndex")) * 2;
	const int pc = GemRB::GameGetFirstSelectedPC();
	const std::vector<int> inventory_slots = GemRB::GetSlots(pc, 0x8000);
	const int RightCount = int(inventory_slots.size());

	for (int i = 0; i < ground_size(); ++i) {
		//this is an autoselected container, but we could use PC too
		const std::optional<GemRB::SlotItem> Slot = AsSlot(GemRB::GetContainerItem(0, i + LeftTopIndex));
		Button* button = GetControl<Button>(Window, i);
		std::function<void(Control*)> callback;
		if (Slot) {
			SetVarAssoc(button, "LeftIndex", Control::value_t(LeftTopIndex + i));
			callback = TakeItemContainer;
		} else {
			SetVarAssoc(button, "LeftIndex", Control::INVALID_VALUE);
		}
		if (GameCheck::IsPST()) {
			SetItemButton(Window, button, Slot, callback, nullptr);
		} else {
			InventoryCommon::UpdateInventorySlot(pc, button, Slot, "container", false);
		}
	}

	for (int i = 0; i < 4; ++i) {
		std::optional<GemRB::SlotItem> Slot;
		if (i + RightTopIndex < RightCount) {
			Slot = GemRB::GetSlotItem(pc, inventory_slots[i + RightTopIndex]);
		}
		Button* button = GetControl<Button>(Window, i + 10);

		//pst had a redundant call here, reenable if it turns out it isn't redundant:
		//SetItemButton (Window, Button, Slot, None, None)

		std::function<void(Control*)> callback;
		if (Slot) {
			SetVarAssoc(button, "RightIndex", Control::value_t(RightTopIndex + i));
			callback = DropItemContainer;
		} else {
			SetVarAssoc(button, "RightIndex", Control::INVALID_VALUE);
		}
		if (GameCheck::IsPST()) {
			SetItemButton(Window, button, Slot, callback, nullptr);
		} else {
			InventoryCommon::UpdateInventorySlot(pc, button, Slot, "inventory", false);
		}
	}

	// shade the inventory icon if it is full
	Button* button = GetControl<Button>(Window, 54);
	if (button) {
		const std::vector<int> free_slots = GemRB::GetSlots(pc, 0x8000, -1);
		if (free_slots.empty()) {
			SetState(button, IE_GUI_BUTTON_PRESSED);
		} else {
			SetState(button, IE_GUI_BUTTON_LOCKED);
		}
	}
}

// doing this way it will inform the core system too, which in turn will call
// CloseContainerWindow
static void LeaveContainer()
{
	GemRB::LeaveContainer();
}

void OpenContainerWindow()
{
	if (ContainerWindow) {
		return;
	}

	HideOnClose = CommonWindow::IsGameGUIHidden();

	if (HideOnClose) {
		CommonWindow::SetGameGUIHidden(false);
		// must use a timed event because SetGameGUIHidden(False) sets a flag to unhide the gui next frame
		// AFIK not needed, commented out in case it turns out there are conditions we will need it
		// GemRB.SetTimedEvent (lambda: GemRB.GetView ("MSGWIN").SetVisible(False), 1)
	} else if (!GameCheck::IsPST()) {
		SetVisible(GemRB::GetView("MSGWIN"), false);
		if (View* ActWin = GemRB::GetView("ACTWIN")) {
			SetVisible(ActWin, false);
		}
	}

	Window* Window = ContainerWindow = GemRB::LoadWindow(8, GUICommon::GetWindowPack(), Window::WindowPosition(WINDOW_BOTTOM | WINDOW_HCENTER));
	ContainerWindow->SetEventProxy(GemRB::GetView("GC"));

	// fix wrong height in the guiw10.chu and reposition
	// that chu is also used as a base for some arbitrary resolutions
	if (GameCheck::IsBG2() && GemRB::GetSystemVariable(SV_HEIGHT) >= 768) {
		Region frame = GetFrame(Window);
		frame.h = 90;
		frame.y = GemRB::GetSystemVariable(SV_HEIGHT) - 90;
		SetFrame(Window, frame);
	}

	if (!GameCheck::IsIWD2() && !GameCheck::IsGemRBDemo() && !GameCheck::IsPST()) {
		// container window shouldnt be in front
		Focus(GemRB::GetView("OPTWIN"));
		Focus(GemRB::GetView("PORTWIN"));
	}

	Container = GemRB::GetContainer(0);

	// Gears (time) when options pane is down
	if (GameCheck::IsBG2OrEE()) {
		Clock::CreateClockButton(GetControl<Button>(Window, 62));
	}

	// 0-5 - Ground Item
	for (int i = 0; i < ground_size(); ++i) {
		Button* button = GetControl<Button>(Window, i);
		SetVarAssoc(button, "LeftIndex", Control::value_t(i));
		OnPress(button, TakeItemContainer);
		if (GameCheck::IsPST()) {
			SetFont(button, "NUMBER");
			SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM, BitOp::OR);
		}
	}

	// 10-13 - Personal Item
	for (int i = 0; i < 4; ++i) {
		Button* button = GetControl<Button>(Window, i + 10);
		SetVarAssoc(button, "RightIndex", Control::value_t(i));
		OnPress(button, DropItemContainer);
		if (GameCheck::IsPST()) {
			SetFont(button, "NUMBER");
			SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM, BitOp::OR);
		}
	}

	// left scrollbar (container)
	ScrollBar* scrollBar = GetControl<ScrollBar>(Window, 52);
	SetVisible(scrollBar, true); // unhide because in PST it is linked to a TextArea
	SetAction(scrollBar, [](Control*) { RedrawContainerWindow(); }, Control::ValueChange);

	// right scrollbar (inventory)
	scrollBar = GetControl<ScrollBar>(Window, 53);
	SetVisible(scrollBar, true); // unhide because in PST it is linked to a TextArea
	SetAction(scrollBar, [](Control*) { RedrawContainerWindow(); }, Control::ValueChange);

	// encumbrance and inventory icon
	// iwd has a handy button
	Button* button = GetControl<Button>(Window, 54);
	if (button) {
		if (GameCheck::IsPST()) {
			SetFont(button, "NUMBER");
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		}
		Region frame = GetFrame(button);
		frame.x = frame.y = 0;
		CreateLabel(button, 0x10000045, frame, "NUMBER", u"", IE_FONT_ALIGN_LEFT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
		CreateLabel(button, 0x10000046, frame, "NUMBER", u"", IE_FONT_ALIGN_RIGHT | IE_FONT_ALIGN_BOTTOM | IE_FONT_SINGLE_LINE);
	} else {
		CreateLabel(Window, 0x10000045, Region(323, 14, 60, 15), "NUMBER", u"0:", IE_FONT_ALIGN_LEFT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
		CreateLabel(Window, 0x10000046, Region(323, 20, 80, 15), "NUMBER", u"0:", IE_FONT_ALIGN_RIGHT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
	}

	// container icon
	button = GetControl<Button>(Window, 50);
	if (GameCheck::IsPST()) {
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	}
	SetState(button, IE_GUI_BUTTON_LOCKED);

	if (!GameCheck::IsPST()) {
		AutoTable Table = core->gamedata->LoadTable("containr", true);
		const int row = Container.Type;
		const std::string rowName = Table->GetRowName(row);
		std::string tmp = Table->QueryField(rowName, "SOUND");
		if (tmp != "*") {
			GemRB::PlaySound(tmp.c_str());
		}
		tmp = Table->QueryField(rowName, "BAM");
		if (tmp != "*") {
			SetSprites(button, ResRef(tmp), 0, 0, 0, 0, 0);
		}
	}

	// Done
	button = GetControl<Button>(Window, 51);
	if (GameCheck::IsPST()) {
		SetText(button, ieStrRef(1403));
	} else {
		SetText(button, u"");
	}

	MakeEscape(button);
	OnPress(button, [](Control*) { LeaveContainer(); });

	GemRB::SetVar("LeftTopIndex", 0);
	GemRB::SetVar("RightTopIndex", 0);
	UpdateContainerWindow();
}

void CloseContainerWindow()
{
	if (!ContainerWindow) {
		return;
	}

	ContainerWindow->Close();
	ContainerWindow = nullptr;
	if (!GameCheck::IsPST()) {
		SetVisible(GemRB::GetView("MSGWIN"), true);
		if (View* ActWin = GemRB::GetView("ACTWIN")) {
			SetVisible(ActWin, true);
		}
	}
	CommonWindow::SetGameGUIHidden(HideOnClose);

	AutoTable Table = core->gamedata->LoadTable("containr");
	const int row = Container.Type;
	const std::string rowName = Table->GetRowName(row);
	const std::string tmp = Table->QueryField(rowName, "CLOSE");
	//play closing sound if applicable
	if (tmp != "*") {
		GemRB::PlaySound(tmp.c_str());
	}
}

static void DropItemContainer(Control*)
{
	const std::optional<ieDword> RightIndex = GemRB::GetVarOpt("RightIndex");
	if (!RightIndex) {
		return;
	}

	//we need to get the right slot number
	const int pc = GemRB::GameGetFirstSelectedPC();
	const std::vector<int> inventory_slots = GemRB::GetSlots(pc, 0x8000);
	if (*RightIndex >= inventory_slots.size()) {
		return;
	}

	GemRB::ChangeContainerItem(0, inventory_slots[*RightIndex], 0);
	UpdateContainerWindow();
}

static void TakeItemContainer(Control*)
{
	const std::optional<ieDword> LeftIndex = GemRB::GetVarOpt("LeftIndex");
	if (!LeftIndex) {
		return;
	}

	if (int(*LeftIndex) >= Container.ItemCount) {
		return;
	}

	GemRB::ChangeContainerItem(0, int(*LeftIndex), 1);
	UpdateContainerWindow();
}

}
}
