// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUISTORE.py: the store, inn, tavern and temple windows, and bags
// opened from the inventory (a bag is a store).
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "ScrollBar.h"
#include "TextArea.h"
#include "TextEdit.h"
#include "Window.h"
#include "ie_feats.h"
#include "ie_stats.h"

#include <map>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

namespace GUIINV {
Window* OpenInventoryWindow(Control* btn);
}

namespace InventoryCommon {
void SetEncumbranceLabels(Window* window, ScriptingId ControlID, ScriptingId Control2ID, int pc);
}

namespace GUISTORE {

// ie_sounds.py
constexpr int DEF_SOLD = 25;
constexpr int DEF_STOLEN = 26;
constexpr int DEF_DRUNK = 27;
constexpr int DEF_DONATE1 = 28;
constexpr int DEF_DONATE2 = 29;

// GUIDefines.py
constexpr int SHOP_BUY = 1;
constexpr int SHOP_SELL = 2;
constexpr int SHOP_ID = 4;
constexpr int SHOP_STEAL = 8;
constexpr int SHOP_NOREPADJ = 0x2000;
constexpr int SHOP_SELECT = 0x20000;
constexpr int A_ANI_PLAYONCE = 8;

static Window* StoreWindow = nullptr;

static Window* RentConfirmWindow = nullptr;
static Button* LeftButton = nullptr;
static Button* RightButton = nullptr;
static AutoTable CureTable;
static AutoTable RaiseDeadTable;

constexpr int ITEM_PC = 0;
constexpr int ITEM_STORE = 1;
constexpr int ITEM_BAG = 2;

constexpr int STORE_MAIN = 0;
constexpr int STORE_BAG = 1;

static bool Inventory = false;
static std::optional<GemRB::StoreInfo> Store;
static std::optional<GemRB::StoreInfo> Bag;
static std::vector<int> inventory_slots;
static AutoTable RepModTable;
static AutoTable SpellTable;
static int PreviousPC = 0;
static int BestCharmer = 0;
static int MaxAmount = 0;
static int BuySum = 0;
static int SellSum = 0;

// the module-level values of GUISTORE.py, computed at its first use (the game type is known then)
struct StoreTables {
	int ItemButtonCount = 4;
	std::array<ieStrRef, 7> storetips { ieStrRef(14288), ieStrRef(14292), ieStrRef(14291), ieStrRef(12138), ieStrRef(15013), ieStrRef(14289), ieStrRef(14287) };
	std::array<ieStrRef, 4> roomdesc { ieStrRef(17389), ieStrRef(17517), ieStrRef(17521), ieStrRef(17519) };
	std::array<ieStrRef, 4> roomnames { ieStrRef(14294), ieStrRef(14295), ieStrRef(14296), ieStrRef(14297) };
	std::map<std::string, ScriptingId> windowIDs { { "shop", 2 }, { "ident", 4 }, { "steal", 6 }, { "donate", 9 }, { "heal", 5 }, { "rumour", 8 }, { "rent", 7 }, { "iteminfo", 12 }, { "cureinfo", 14 }, { "rentconfirm", 11 }, { "error", 10 } };
	std::map<std::string, int> strrefs { { "done", 11973 }, { "cancel", 13727 }, { "buy", 13703 }, { "sell", 13704 }, { "identify", 14133 }, { "steal", 14179 }, { "donate", 15101 }, { "heal", 8786 }, { "rumors", 14144 }, { "rent", 14293 }, { "itemnamecost", 10162 }, { "restedfor", 16476 }, { "rest", 17199 }, { "confirmrest", 15358 }, { "itemstoocostly", 11047 }, { "spelltoocostly", 11048 }, { "drinktoocostly", 11049 }, { "toodrunk", 10832 }, { "idtoocostly", 11050 }, { "roomtoocostly", 11051 }, { "donorgood", 10468 }, { "donorfail", 10469 } };
	int StoreButtonCount = 4;
	std::vector<ResRef> storebams;
	int StoreWindowPlacement = WINDOW_HCENTER | WINDOW_VCENTER;
};

static const StoreTables& T()
{
	static std::optional<StoreTables> t;
	if (t) return *t;
	t.emplace();
	if (GameCheck::IsIWD2() || GameCheck::IsAnyEE()) {
		t->ItemButtonCount = 6;
	}
	if (GameCheck::IsIWD1()) {
		// no bam for bags
		t->storebams = { "STORSTOR", "STORTVRN", "STORINN", "STORTMPL", "STORSTOR", "STORSTOR" };
	} else if (GameCheck::IsPST()) {
		//             Buy/Sell Identify   Steal      Aid        Donate    Drink     Rent
		t->storebams = { "SSBBS", "SSBIDNT", "SSBSTEL", "SSBHEAL", "SSBDON", "SSBRMR", "SSBRENT" };
		t->storetips = { ieStrRef(44970), ieStrRef(44971), ieStrRef(44972), ieStrRef(67294), ieStrRef(45121), ieStrRef(45119), ieStrRef(45120) };
		t->roomdesc = { ieStrRef(66865), ieStrRef(66866), ieStrRef(66867), ieStrRef(66868) };
		t->roomnames = { ieStrRef(45308), ieStrRef(45310), ieStrRef(45313), ieStrRef(45316) };
		t->windowIDs = { { "shop", 4 }, { "ident", 5 }, { "steal", 7 }, { "donate", 10 }, { "heal", 6 }, { "rumour", 9 }, { "rent", 8 }, { "iteminfo", 13 }, { "cureinfo", 13 }, { "rentconfirm", 12 }, { "error", 11 } };
		t->strrefs = { { "done", 1403 }, { "cancel", 4196 }, { "identify", 44971 }, { "buy", 45303 }, { "sell", 45304 }, { "steal", 45305 }, { "rent", 45306 }, { "donate", 45307 }, { "heal", 8836 }, { "rumors", 0 }, { "itemnamecost", 45374 }, { "restedfor", 19262 }, { "rest", 4242 }, { "confirmrest", 4241 }, { "itemstoocostly", 50081 }, { "spelltoocostly", 50082 }, { "drinktoocostly", 50083 }, { "toodrunk", 0 }, { "idtoocostly", 50084 }, { "roomtoocostly", 50085 }, { "donorgood", 26914 }, { "donorfail", 26914 } };
		t->StoreButtonCount = 7;
	} else {
		t->storebams = { "STORSTOR", "STORTVRN", "STORINN", "STORTMPL", "STORBAG", "STORBAG" };
		if (GameCheck::IsBG1()) {
			t->strrefs["heal"] = t->strrefs["buy"];
		}
	}

	// center the windows according to game needs and available space
	const int ResolutionH = GemRB::GetSystemVariable(SV_HEIGHT);
	// iwd2 keeps everything displayed, so we only vertically center when
	// there's enough room to fit bottom windows (934 = (600-433)*2 + 600)
	if (ResolutionH < 600 || (GameCheck::IsIWD2() && ResolutionH < 934)) {
		t->StoreWindowPlacement = WINDOW_HCENTER | WINDOW_TOP;
	}
	return *t;
}

static String ToString(int value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

static ieStrRef S(const char* name)
{
	return ieStrRef(T().strrefs.at(name));
}

static std::vector<Button*> Buttons;

// unified view of the slot dicts GUISTORE reads: GetStoreItem's and GetSlotItem's
struct ShopSlot {
	ResRef ItemResRef;
	int Usages0 = 0;
	ieDword Flags = 0;
	int Purchased = 0;
	int Amount = -1;
	bool hasAmount = false; // only store items carry 'Amount'
};

static std::optional<ShopSlot> FromStore(const std::optional<GemRB::StoreItem>& si)
{
	if (!si) return std::nullopt;
	ShopSlot s;
	s.ItemResRef = si->ItemResRef;
	s.Usages0 = si->Usages[0];
	s.Flags = si->Flags;
	s.Purchased = si->Purchased;
	s.Amount = si->Amount;
	s.hasAmount = true;
	return s;
}

static std::optional<ShopSlot> FromPC(const std::optional<GemRB::SlotItem>& si)
{
	if (!si) return std::nullopt;
	ShopSlot s;
	s.ItemResRef = si->ItemResRef;
	s.Usages0 = si->Usages[0];
	s.Flags = si->Flags;
	return s;
}

static GemRB::ItemInfo GetItemOrThrow(const ResRef& ref)
{
	std::optional<GemRB::ItemInfo> item = GemRB::GetItem(ref);
	if (!item) throw std::runtime_error("GUISTORE: no item " + std::string(ref.c_str()));
	return *item;
}

// GWindow.AliasControls / GetControlAlias: aliases scoped by the window's id
static void AliasControls(Window* win, const std::map<std::string, ScriptingId>& map)
{
	const ScriptingId winID = win->GetScriptingRef()->Id;
	for (const auto& [alias, cid] : map) {
		Control* control = GetControl(win, cid);
		if (control) {
			AddAlias(control, alias.c_str(), winID);
		} else {
			Log(LogLevel::Message, "GUIScript", "no control with id={}", cid);
		}
	}
}

template<class T = Control>
static T* GetControlAlias(const Window* win, const std::string& alias)
{
	return GemRB::GetView<T>(alias.c_str(), win->GetScriptingRef()->Id);
}

static void AliasRange(Window* win, const std::string& prefix, ScriptingId first)
{
	std::map<std::string, ScriptingId> map;
	for (int x = 0; x < T().ItemButtonCount; ++x) {
		map[prefix + std::to_string(x)] = first + x;
	}
	AliasControls(win, map);
}

// GControl.QueryInteger
static int QueryInteger(const Control* ctrl)
{
	const std::string text = MBStringFromString(ctrl->QueryText());
	return int(std::strtol(("0" + text).c_str(), nullptr, 10));
}

// GTextArea.Append
static void Append(TextArea* ta, ieStrRef ref)
{
	if (!ta) throw std::runtime_error("Append: no TextArea");
	ta->AppendText(GemRB::GetString(ref));
}

static void Append(TextArea* ta, const String& text)
{
	if (!ta) throw std::runtime_error("Append: no TextArea");
	ta->AppendText(text);
}

// GWindow.DeleteControl
static void DeleteControl(Window* win, ScriptingId id)
{
	Control* ctrl = GetControl(win, id);
	if (!ctrl) return;
	ctrl->RemoveFromSuperview();
	delete ctrl;
}

static void ShowModal(Window* win)
{
	win->DisplayModal(Window::ModalShadow::Gray);
}

static Window* LoadWindow(ScriptingId id, int pos = -1)
{
	if (pos < 0) return GemRB::LoadWindow(id, "GUISTORE");
	return GemRB::LoadWindow(id, "GUISTORE", Window::WindowPosition(pos));
}

// CommonWindow.AddScrollbarProxy
static void AddScrollbarProxy(Window* win, ScrollBar* sbar, const View* leftctl)
{
	static ScriptingId proxyID = 1000;
	Region frame = GetFrame(sbar);

	const Region ctlFrame = GetFrame(leftctl);
	frame.w = frame.x - ctlFrame.x;
	frame.x = ctlFrame.x;

	View* scrollview = new View(frame);
	scrollview->AssignScriptingRef(proxyID++, "VIEW");
	win->AddSubviewInFrontOfView(scrollview, GetControl(win, 99)); // just something behind all the buttons and labels
	scrollview->SetEventProxy(sbar);
}

static ScrollBar* SetupScrollBar(ScrollBar* sb, const char* VarName, int Count, const View* Proxy, std::function<void()> Callback)
{
	SetVarAssoc(sb, VarName, Control::value_t(GemRB::GetVarOpt(VarName).value_or(0)), 0, Control::value_t(std::max(0, Count)));
	SetAction(sb, [Callback](Control*) { Callback(); }, Control::ValueChange); // must come after SetVarAssoc
	if (Proxy) {
		AddScrollbarProxy(sb->GetWindow(), sb, Proxy);
	}
	return sb;
}

static void UnselectNoRedraw();
static void UnselectBag();
static void RedrawStoreShoppingWindow(Window* Window);
static void RedrawStoreIdentifyWindow(Window* Window);
static void RedrawStoreStealWindow(Window* Window);
static void UpdateStoreShoppingWindow(Window* Window);
static void UpdateStoreIdentifyWindow(Window* Window);
static void UpdateStoreStealWindow(Window* Window);
static void UpdateStoreDonateWindow(Window* Window);
static void UpdateStoreHealWindow(Window* Window);
static void UpdateStoreRumourWindow(Window* Window);
static void UpdateStoreRentWindow(Window* Window);
static void ErrorWindow(ieStrRef strref);
static int GetPC();

void CloseStoreWindow()
{
	if (StoreWindow) {
		StoreWindow->Close();
		StoreWindow = nullptr;
	}

	if (Bag) {
		UnselectBag();
		GemRB::CloseRighthandStore();
		Bag.reset();
	}

	GemRB::LeaveStore();

	if (View* OptionsWindow = GemRB::GetView("OPTWIN")) {
		SetDisabled(OptionsWindow, false);
	}
	if (View* PortraitWindow = GemRB::GetView("PORTWIN")) {
		SetDisabled(PortraitWindow, false);
	}

	CureTable = nullptr;

	if (Inventory) {
		// reopen the inventory
		GUIINV::OpenInventoryWindow(nullptr);
	} else {
		GemRB::GamePause(0, 3);
		GUICommonWindows::SetSelectionChangeHandler(nullptr);
		GUICommonWindows::CloseTopWindow();
	}
}

static void PositionStoreWinRelativeTo(Window* win)
{
	Window* storewin = GemRB::GetView<Window>("WIN_STORE");
	if (!storewin) {
		return;
	}

	// ignore the esc key, normally it would be fine, but we have multiple windows that join together.
	Button* EscButton = CreateButton(win, 99, Region(0, 0, 0, 0));
	MakeEscape(EscButton);

	const Region winframe = GetFrame(win);
	Region storeframe = GetFrame(storewin);

	if (GameCheck::IsIWD2()) {
		SetFlags(win, WF_ALPHA_CHANNEL, BitOp::OR);
		storeframe.x = winframe.x;
		storeframe.y = winframe.y;
	} else {
		storeframe.x = winframe.x;
		storeframe.y = winframe.y + winframe.h;
	}

	SetFrame(storewin, storeframe);
}

static void SetupBorders(Button* btn)
{
	const Color UnusableColor { 255, 128, 128, 64 };
	const Color DisabledColor { 61, 47, 24, 100 };

	Color IDColor;
	if (GameCheck::IsBG2OrEE()) {
		IDColor = { 0, 0, 128, 160 };
	} else if (GameCheck::IsPST()) {
		IDColor = { 128, 0, 0, 100 };
	} else {
		IDColor = { 32, 32, 192, 128 };
	}

	SetBorder(btn, 0, IDColor, false, true);
	SetBorder(btn, 1, UnusableColor, false, true);
	SetBorder(btn, 2, DisabledColor, false, true);
}

// ---------------------------------------------------------------- shopping

static void SelectBuy(Control* btn);
static void SelectSell(Control* btn);
static void SelectSteal(Control* btn);
static void SelectID(Control* btn);
static void InfoLeftWindow(Control* btn);
static void InfoRightWindow(Control* btn);
static void InfoIdentifyWindow();
static void OpenItemAmountWindow(Window* ShopWin, int store = STORE_MAIN);
static void OpenBag(Window* Window);
static void CloseBag(Window* Window);
static void ToBackpackPressed();
static void BuyPressed();
static void ToBagPressed();
static void SellPressed();

static void InitStoreShoppingWindow(Window* Window)
{
	AddAlias(Window, "WINSHOP");
	PositionStoreWinRelativeTo(Window);

	std::map<std::string, ScriptingId> aliases;
	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		// strings must be able to fit into a resref (<= 8 char)
		aliases = { { "STOLBTN", 0 }, { "STORBTN", 1 },
			    { "STOSBARR", 16 }, { "STOSBARL", 7 },

			    { "PRICEB", 0x10000003 }, { "PRICES", 0x10000004 },
			    { "STOTITLE", 0x10000001 }, { "STONAME", 0x10000005 }, { "STOGOLD", 0x10000002 } };

		AliasRange(Window, "LBTN", 8);
		AliasRange(Window, "RBTN", 17);
		AliasRange(Window, "RLBL", 0x10000014);
		AliasRange(Window, "LLBL", 0x1000000b);
	} else {
		aliases = { { "STOLBTN", 2 }, { "STORBTN", 3 },
			    { "STOSBARR", 12 }, { "STOSBARL", 11 },

			    { "PRICEB", 0x1000002b }, { "PRICES", 0x1000002c },
			    { "STOTITLE", 0x10000003 }, { "STONAME", 0x1000002e }, { "STOGOLD", 0x1000002a } };

		AliasRange(Window, "LBTN", 5);
		AliasRange(Window, "RBTN", 13);
		AliasRange(Window, "RLBL", 0x1000001e);
		AliasRange(Window, "LLBL", 0x10000012);
	}

	AliasControls(Window, aliases);

	if (Inventory) {
		// Title
		Control* Label = GetControl(Window, 0xfffffff);
		if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
			SetText(Label, ieStrRef(26291));
		} else if (GameCheck::IsBG2OrEE()) {
			SetText(Label, ieStrRef(51881));
		} else {
			SetText(Label, u"");
		}

		// buy price ...
		SetText(GetControl(Window, 0x1000002f), u"");
		// sell price ...
		SetText(GetControl(Window, 0x10000030), u"");
	}

	// buy price ...
	SetText(GetControlAlias(Window, "PRICEB"), u"");
	// sell price ...
	SetText(GetControlAlias(Window, "PRICES"), u"");

	for (int i = 0; i < T().ItemButtonCount; ++i) {
		Button* button = GetControlAlias<Button>(Window, "LBTN" + std::to_string(i));
		SetVarAssoc(button, "LeftIndex", Control::value_t(i));
		SetupBorders(button);
		OnPress(button, SelectBuy);
		OnDoublePress(button, [Window](Control*) { OpenItemAmountWindow(Window); });
		OnRightPress(button, InfoLeftWindow);
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_PICTURE, BitOp::OR);

		button = GetControlAlias<Button>(Window, "RBTN" + std::to_string(i));
		SetVarAssoc(button, "RightIndex", Control::value_t(i));
		if (GameCheck::IsBG2OrEE()) {
			SetSprites(button, "GUIBTBUT", 0, 0, 1, 2, 5);
		}

		SetupBorders(button);
		if (Store->StoreType != 3) { // can't sell to temples
			OnPress(button, SelectSell);
			OnDoublePress(button, [Window](Control*) { OpenBag(Window); });
		}
		OnRightPress(button, InfoRightWindow);
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_PICTURE, BitOp::OR);
	}

	GemRB::SetVar("RightIndex", 0);
	GemRB::SetVar("LeftIndex", 0);
	UnselectNoRedraw();

	// Buy
	Button* button = LeftButton = GetControlAlias<Button>(Window, "STOLBTN");
	if (Inventory) {
		if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
			SetText(button, ieStrRef(26287));
		} else if (GameCheck::IsBG2OrEE()) {
			SetText(button, ieStrRef(51882));
		} else {
			SetText(button, u"");
		}
		OnPress(button, [](Control*) { ToBackpackPressed(); });
	} else {
		SetText(button, S("buy"));
		OnPress(button, [](Control*) { BuyPressed(); });
	}

	// Sell
	button = RightButton = GetControlAlias<Button>(Window, "STORBTN");
	if (Inventory) {
		if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
			SetText(button, ieStrRef(26288));
		} else if (GameCheck::IsBG2OrEE()) {
			SetText(button, ieStrRef(51883));
		} else {
			SetText(button, u"");
		}
		OnPress(button, [](Control*) { ToBagPressed(); });
	} else {
		SetText(button, S("sell"));
		if (Store->StoreType != 3) { // can't sell to temples
			OnPress(button, [](Control*) { SellPressed(); });
		}
	}

	// inactive button (close container)
	button = GetControl<Button>(Window, 50);
	if (button) {
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetText(button, ieStrRef(24892));
		OnPress(button, [Window](Control*) { CloseBag(Window); });
	}

	//backpack
	Button* BackpackButton = GetControl<Button>(Window, 44);
	if (BackpackButton) {
		SetState(BackpackButton, IE_GUI_BUTTON_LOCKED);
	}

	// encumbrance
	if (GameCheck::IsPST()) {
		button = GetControl<Button>(Window, 25);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		SetFont(button, "NUMBER");
	} else {
		// GButton.CreateLabel: the button's own frame
		Region frame = GetFrame(BackpackButton);
		frame.x = frame.y = 0;
		CreateLabel(BackpackButton, 0x10000043, frame, "NUMBER", u"0:", IE_FONT_ALIGN_LEFT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
		CreateLabel(BackpackButton, 0x10000044, frame, "NUMBER", u"0:", IE_FONT_ALIGN_RIGHT | IE_FONT_ALIGN_BOTTOM | IE_FONT_SINGLE_LINE);
	}

	// find pc with highest charisma for pricing purposes
	const int PartySize = GemRB::GetPartySize();
	int maxCha = 0;
	for (int pc = 1; pc < PartySize + 1; ++pc) {
		const int cha = GemRB::GetPlayerStat(pc, IE_CHR);
		if (cha > maxCha) {
			maxCha = cha;
			BestCharmer = pc;
		}
	}
}

static void UpdateStoreShoppingWindow(Window* Window)
{
	//reget store in case of a change
	Store = GemRB::GetStore();
	const int pc = GetPC();
	Bag = GemRB::GetStore(STORE_BAG);

	auto callback = [Window]() { RedrawStoreShoppingWindow(Window); };
	const int LeftCount = Store->StoreItemCount - T().ItemButtonCount;
	// left scrollbar
	SetupScrollBar(GetControlAlias<ScrollBar>(Window, "STOSBARL"), "LeftTopIndex", LeftCount, GetControlAlias(Window, "LBTN0"), callback);

	int RightCount;
	if (Bag) {
		RightCount = Bag->StoreItemCount - T().ItemButtonCount;
	} else {
		inventory_slots = GemRB::GetSlots(pc, SLOT_INVENTORY);
		RightCount = int(inventory_slots.size()) - T().ItemButtonCount;
	}

	// right scrollbar
	SetupScrollBar(GetControlAlias<ScrollBar>(Window, "STOSBARR"), "RightTopIndex", RightCount, GetControlAlias(Window, "RBTN0"), callback);

	Button* button = GetControl<Button>(Window, 50);
	if (button) {
		if (Bag) {
			SetState(button, IE_GUI_BUTTON_ENABLED);
		} else {
			SetState(button, IE_GUI_BUTTON_DISABLED);
		}
	}

	RedrawStoreShoppingWindow(Window);
}

static GUICommonWindows::TopWinLoader& OpenStoreShoppingWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("shop"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreShoppingWindow, UpdateStoreShoppingWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- identify

static void IdentifyPressed(Window* Window);

static void InitStoreIdentifyWindow(Window* Window)
{
	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		AliasControls(Window, { { "IDSBAR", 5 }, { "IDLBTN", 4 }, { "IDTA", 14 },
					{ "IDPRICE", 0x10000001 }, { "STOGOLD", 0x10000000 },
					{ "STOTITLE", 0x0fffffff }, { "STONAME", 0x10000002 } });
		AliasRange(Window, "IDBTN", 6);
	} else {
		AliasControls(Window, { { "IDSBAR", 7 }, { "IDLBTN", 5 }, { "IDTA", 23 },
					{ "IDPRICE", 0x10000003 }, { "STOGOLD", 0x10000001 },
					{ "STOTITLE", 0x10000000 }, { "STONAME", 0x10000005 } });
		AliasRange(Window, "IDBTN", 8);
	}

	TextArea* textArea = GetControlAlias<TextArea>(Window, "IDTA");
	SetFlags(textArea, IE_GUI_TEXTAREA_AUTOSCROLL);

	// Identify
	Button* button = LeftButton = GetControlAlias<Button>(Window, "IDLBTN");
	SetText(button, S("identify"));
	OnPress(button, [Window](Control*) { IdentifyPressed(Window); });
	OnRightPress(button, [](Control*) { InfoIdentifyWindow(); });

	// price ...
	SetText(GetControlAlias(Window, "IDPRICE"), u"0");

	// 8-11 item slots, 0x1000000c-f labels
	for (int i = 0; i < T().ItemButtonCount; ++i) {
		button = GetControlAlias<Button>(Window, "IDBTN" + std::to_string(i));
		SetVarAssoc(button, "Index", Control::value_t(i));

		if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
			SetSprites(button, "GUISTMSC", 0, 1, 2, 0, 3);
		}

		SetupBorders(button);
		OnPress(button, SelectID);
		OnRightPress(button, [](Control*) { InfoIdentifyWindow(); });
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM, BitOp::OR);
	}

	GemRB::UnsetVar("Index");
	UnselectNoRedraw();
}

static void UpdateStoreIdentifyWindow(Window* Window)
{
	const int pc = GetPC();
	inventory_slots = GemRB::GetSlots(pc, SLOT_INVENTORY);

	auto callback = [Window]() { RedrawStoreIdentifyWindow(Window); };
	const int Count = int(inventory_slots.size()) - T().ItemButtonCount;
	ScrollBar* scrollBar = GetControlAlias<ScrollBar>(Window, "IDSBAR");
	SetupScrollBar(scrollBar, "TopIndex", Count, GetControlAlias(Window, "IDBTN0"), callback);

	RedrawStoreIdentifyWindow(Window);
}

static GUICommonWindows::TopWinLoader& OpenStoreIdentifyWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("ident"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreIdentifyWindow, UpdateStoreIdentifyWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- steal

static void StealPressed(Control* btn);

static void InitStoreStealWindow(Window* Window)
{
	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs

		AliasControls(Window, { { "STEAL", 0 }, { "SWLSBAR", 4 }, { "SWRSBAR", 13 },
					{ "STONAME", 0x10000002 }, { "STOTITLE", 0x10000000 }, { "STOGOLD", 0x10000001 } });

		AliasRange(Window, "SWLBTN", 5);
		AliasRange(Window, "SWRBTN", 14);
		AliasRange(Window, "SWRLBL", 0x10000011);
		AliasRange(Window, "SWLLBL", 0x10000008);
	} else {
		const ScriptingId offset = GameCheck::IsAnyEE() ? 1 : 0; // sigh, random id changes

		AliasControls(Window, { { "STEAL", 1 }, { "SWLSBAR", 9 + offset }, { "SWRSBAR", 10 + offset },
					{ "STONAME", 0x10000027 }, { "STOTITLE", 0x10000002 }, { "STOGOLD", 0x10000023 } });

		AliasRange(Window, "SWLBTN", 4);
		AliasRange(Window, "SWRBTN", 11 + offset);
		AliasRange(Window, "SWRLBL", 0x10000019);
		AliasRange(Window, "SWLLBL", 0x1000000f);
	}

	for (int i = 0; i < T().ItemButtonCount; ++i) {
		Button* button = GetControlAlias<Button>(Window, "SWLBTN" + std::to_string(i));
		SetVarAssoc(button, "LeftIndex", Control::value_t(i));
		SetupBorders(button);
		OnRightPress(button, InfoLeftWindow);
		OnPress(button, SelectSteal);
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_PICTURE, BitOp::OR);

		button = GetControlAlias<Button>(Window, "SWRBTN" + std::to_string(i));
		SetVarAssoc(button, "RightIndex", Control::value_t(i));
		SetupBorders(button);
		OnRightPress(button, InfoRightWindow);
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_PICTURE, BitOp::OR);
	}

	GemRB::UnsetVar("RightIndex");
	GemRB::UnsetVar("LeftIndex");
	UnselectNoRedraw();

	// Steal
	Button* button = LeftButton = GetControlAlias<Button>(Window, "STEAL");
	SetText(button, S("steal"));
	OnPress(button, StealPressed);

	// bag icon
	button = GetControl<Button>(Window, 37);
	if (button) {
		SetState(button, IE_GUI_BUTTON_LOCKED);
	}

	// encumbrance
	if (GameCheck::IsPST()) {
		button = GetControl<Button>(Window, 22);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		SetFont(button, "NUMBER");
	} else {
		Region frame = GetFrame(button);
		frame.x = frame.y = 0;
		CreateLabel(button, 0x10000043, frame, "NUMBER", u"0:", IE_FONT_ALIGN_LEFT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
		CreateLabel(button, 0x10000044, frame, "NUMBER", u"0:", IE_FONT_ALIGN_RIGHT | IE_FONT_ALIGN_BOTTOM | IE_FONT_SINGLE_LINE);
	}
}

static void UpdateStoreStealWindow(Window* Window)
{
	//reget store in case of a change
	Store = GemRB::GetStore();

	const int pc = GetPC();
	inventory_slots = GemRB::GetSlots(pc, SLOT_INVENTORY);

	// left scrollbar
	auto callback = [Window]() { RedrawStoreStealWindow(Window); };
	const int LeftCount = Store->StoreItemCount - T().ItemButtonCount;
	SetupScrollBar(GetControlAlias<ScrollBar>(Window, "SWLSBAR"), "LeftTopIndex", LeftCount, GetControlAlias(Window, "SWLBTN0"), callback);

	// right scrollbar
	const int RightCount = int(inventory_slots.size()) - T().ItemButtonCount;
	SetupScrollBar(GetControlAlias<ScrollBar>(Window, "SWRSBAR"), "RightTopIndex", RightCount, GetControlAlias(Window, "SWRBTN0"), callback);

	SetState(LeftButton, IE_GUI_BUTTON_DISABLED);
	RedrawStoreStealWindow(Window);
}

static GUICommonWindows::TopWinLoader& OpenStoreStealWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("steal"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreStealWindow, UpdateStoreStealWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- donate

static void DonateGold();
static void UpdateStoreCommon(Window* Window, const char* title, const char* name, const char* gold);

static void InitStoreDonateWindow(Window* Window)
{
	AddAlias(Window, "WINDONAT");

	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		AliasControls(Window, { { "DONATE", 2 }, { "STOTEDIT", 3 }, { "STOPLUS", 4 },
					{ "STOMINUS", 5 }, { "STOTITLE", 0x10000005 }, { "STOGOLD", 0x10000006 } });
	} else {
		AliasControls(Window, { { "DONATE", 3 }, { "STOTEDIT", 5 }, { "STOPLUS", 6 },
					{ "STOMINUS", 7 }, { "STOTITLE", 0x10000007 }, { "STOGOLD", 0x10000008 } });
	}

	// graphics
	Button* button = GetControl<Button>(Window, 10);
	if (button) {
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
		SetState(button, IE_GUI_BUTTON_LOCKED);
	}

	// Donate
	button = GetControlAlias<Button>(Window, "DONATE");
	SetText(button, S("donate"));
	OnPress(button, [](Control*) { DonateGold(); });
	MakeDefault(button);

	// Entry
	TextEdit* Field = GetControlAlias<TextEdit>(Window, "STOTEDIT");
	SetText(Field, u"0");
	SetAction(Field, [Window](Control*) { UpdateStoreDonateWindow(Window); }, Control::ValueChange);
	SetFlags(Field, TextEdit::Alpha, BitOp::NAND);
	Focus(Field);

	auto SetItemAmount = [Window, Field](int Number) {
		const int MaxAmount = GemRB::GameGetPartyGold();
		if (Number < 0) {
			Number = 0;
		} else if (Number > MaxAmount) {
			Number = MaxAmount;
		}
		SetText(Field, ToString(Number));
		SetDisabled(GetControlAlias(Window, "DONATE"), !Number);
	};

	// +
	button = GetControlAlias<Button>(Window, "STOPLUS");
	OnPress(button, [SetItemAmount, Field](Control*) { SetItemAmount(QueryInteger(Field) + 1); });
	button->SetActionInterval(50);
	// -
	button = GetControlAlias<Button>(Window, "STOMINUS");
	OnPress(button, [SetItemAmount, Field](Control*) { SetItemAmount(QueryInteger(Field) - 1); });
	button->SetActionInterval(50);
}

static void UpdateStoreDonateWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", nullptr, "STOGOLD");
	Control* Field = GetControl(Window, 5);
	int donation = QueryInteger(Field);
	const int gold = GemRB::GameGetPartyGold();
	if (donation > gold) {
		donation = gold;
		SetText(Field, ToString(gold));
	}

	SetDisabled(GetControlAlias(Window, "DONATE"), !donation);
}

static GUICommonWindows::TopWinLoader& OpenStoreDonateWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("donate"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreDonateWindow, UpdateStoreDonateWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- heal

static void InfoHealWindow();
static void BuyHeal();
static int GetRealCurePrice(const GemRB::StoreCure& cure);

static void InitStoreHealWindow(Window* Window)
{
	AddAlias(Window, "WINHEAL");

	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		AliasControls(Window, { { "HWSBAR", 4 }, { "HEALBTN", 3 }, { "HWTA", 13 },
					{ "HWPRICE", 0x10000001 }, { "STOGOLD", 0x10000000 }, { "STOTITLE", 0x0fffffff } });
		AliasRange(Window, "HWLBTN", 5);
	} else {
		AliasControls(Window, { { "HWSBAR", 7 }, { "HEALBTN", 5 }, { "HWTA", 23 },
					{ "HWPRICE", 0x10000003 }, { "STOGOLD", 0x10000001 }, { "STOTITLE", 0x10000000 } });
		AliasRange(Window, "HWLBTN", 8);
	}

	//spell buttons
	for (int i = 0; i < T().ItemButtonCount; ++i) {
		Button* button = GetControlAlias<Button>(Window, "HWLBTN" + std::to_string(i));
		SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
		OnPress(button, [Window](Control*) { UpdateStoreHealWindow(Window); });
		OnRightPress(button, [](Control*) { InfoHealWindow(); });
		SetVarAssoc(button, "Index", Control::value_t(i));
	}

	UnselectNoRedraw();

	// price tag
	SetText(GetControlAlias(Window, "HWPRICE"), u"0");

	// Heal
	Button* button = GetControlAlias<Button>(Window, "HEALBTN");
	SetText(button, S("heal"));
	OnPress(button, [](Control*) { BuyHeal(); });
	SetDisabled(button, true);

	auto callback = [Window]() { UpdateStoreHealWindow(Window); };
	const int Count = Store->StoreCureCount - 4;
	SetupScrollBar(GetControlAlias<ScrollBar>(Window, "HWSBAR"), "TopIndex", Count, GetControlAlias(Window, "HWLBTN0"), callback);
}

static void UpdateStoreHealWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", nullptr, "STOGOLD");
	const int TopIndex = int(GemRB::GetVar("TopIndex"));
	const int Index = int(GemRB::GetVarOpt("Index").value()) + TopIndex;
	const int pc = GemRB::GameGetSelectedPCSingle();
	ScriptingId labelOffset = 0x1000000c;
	if (GameCheck::IsIWD2()) {
		labelOffset += 1; // grrr
	} else if (GameCheck::IsPST()) {
		labelOffset = 0x10000008;
	}

	for (int i = 0; i < T().ItemButtonCount; ++i) {
		const std::optional<GemRB::StoreCure> Cure = GemRB::GetStoreCure(TopIndex + i);

		Button* button = GetControlAlias<Button>(Window, "HWLBTN" + std::to_string(i));
		Control* Label = GetControl(Window, labelOffset + i);
		if (Cure) {
			const std::optional<GemRB::SpellInfo> Spell = GemRB::GetSpell(Cure->CureResRef);
			if (!Spell) throw std::runtime_error("GUISTORE: no cure spell");
			SetSpellIcon(button, Cure->CureResRef, 1);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);
			SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
			const bool dead = GemRB::GetPlayerStat(pc, IE_STATE_ID) & STATE_DEAD;
			// toggle raise dead/resurrect based on state
			// unfortunately the flags are not set properly in iwd
			if (!GameCheck::IsIWD1() && !GameCheck::IsPST() && ( // 3 - non-living
										 (dead && Spell->SpellTargetType != 3) ||
										 (!dead && Spell->SpellTargetType == 3))) {
				// locked and shaded
				SetDisabled(button, true);
				SetBorder(button, 0, Color(200, 0, 0, 100), true, true);
			} else {
				SetDisabled(button, false);
				SetBorder(button, 0, Color(), false, false);
			}

			const String CurePrice = ToString(GetRealCurePrice(*Cure));
			GemRB::SetToken("ITEMNAME", GemRB::GetString(Spell->SpellName));
			GemRB::SetToken("ITEMCOST", CurePrice);
			SetText(Label, S("itemnamecost"));

			if (TopIndex + i == Index) {
				SetText(GetControlAlias(Window, "HWTA"), Cure->Description);
				SetText(GetControlAlias(Window, "HWPRICE"), CurePrice);
				SetDisabled(GetControlAlias(Window, "HEALBTN"), false);
			}
		} else {
			SetDisabled(button, true);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
			SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);
			SetBorder(button, 0, Color(), false, false);
			SetText(Label, u"");
		}
	}
}

static GUICommonWindows::TopWinLoader& OpenStoreHealWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("heal"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreHealWindow, UpdateStoreHealWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- rumours

static void GulpDrink(Control* btn);

static void InitStoreRumourWindow(Window* Window)
{
	AddAlias(Window, "WINRUMOR");

	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		// ... in case any mod adds rumours, since there are no such stores by default
		AliasControls(Window, { { "STOTITLE", 0x1000000a }, { "STOGOLD", 0x1000000b } });
		DeleteControl(Window, 16);
	} else {
		AliasControls(Window, { { "STOTITLE", 0x10000011 }, { "STOGOLD", 0x10000012 } });
	}

	//removing those pesky labels
	if (!(GameCheck::IsIWD2() || GameCheck::IsBG1())) {
		for (int i = 0; i < 5; ++i) {
			DeleteControl(Window, 0x10000005 + i);
		}
	}

	Control* textArea;
	if (GameCheck::IsIWD2() || GameCheck::IsPST()) {
		textArea = GetControl(Window, 13);
	} else {
		textArea = GetControl(Window, 11);
	}
	SetText(textArea, S("rumors"));

	//tavern quality image
	if (GameCheck::IsBG1() || GameCheck::IsBG2OrEE()) {
		const std::string BAM = std::format("TVRNQUL{}", (Store->StoreFlags >> 9) & 3);
		Button* button = GetControl<Button>(Window, 12);
		SetSprites(button, ResRef(BAM), 0, 0, 0, 0, 0);
		SetState(button, IE_GUI_BUTTON_LOCKED);
	}

	// this scrollbar must be unhidden because it is falsely linked to a TextArea
	ScrollBar* scrollBar = GetControl<ScrollBar>(Window, 5);
	SetVisible(scrollBar, true);

	auto callback = [Window]() { UpdateStoreRumourWindow(Window); };
	const int Count = Store->StoreDrinkCount - 5;
	SetupScrollBar(scrollBar, "TopIndex", Count, nullptr, callback);

	UpdateStoreRumourWindow(Window);
}

static void UpdateStoreRumourWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", nullptr, "STOGOLD");
	const int TopIndex = int(GemRB::GetVar("TopIndex"));
	int DrinkButtonCount = T().ItemButtonCount + 1;
	ScriptingId offset = 0;
	if (GameCheck::IsIWD2()) {
		offset = 40;
		DrinkButtonCount += 1; // shows even more than with inventories
	}
	for (int i = 0; i < DrinkButtonCount; ++i) {
		const std::optional<GemRB::StoreDrink> Drink = GemRB::GetStoreDrink(TopIndex + i);
		Button* button = GetControl<Button>(Window, i + offset);
		SetVarAssoc(button, "Index", Control::value_t(i));
		if (Drink) {
			if (GameCheck::IsIWD2()) {
				SetText(button, GemRB::GetString(Drink->DrinkName));
				SetText(GetControl(Window, 0x10000000 + 29 + i), ToString(Drink->Price));
			} else {
				GemRB::SetToken("ITEMNAME", GemRB::GetString(Drink->DrinkName));
				GemRB::SetToken("ITEMCOST", ToString(Drink->Price));
				SetText(button, S("itemnamecost"));
				if (GameCheck::IsBG1()) {
					SetText(GetControl(Window, 0x10000005 + i), ToString(Drink->Price));
					SetText(button, Drink->DrinkName);
				}
			}
			SetState(button, IE_GUI_BUTTON_ENABLED);
			OnPress(button, GulpDrink);
		} else {
			SetText(button, u"");
			SetDisabled(button, true);
			if (GameCheck::IsIWD2()) {
				SetText(GetControl(Window, 0x10000000 + 29 + i), u"");
			} else if (GameCheck::IsBG1()) {
				SetText(GetControl(Window, 0x10000005 + i), u"");
			}
		}
	}
}

static GUICommonWindows::TopWinLoader& OpenStoreRumourWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("rumour"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreRumourWindow, UpdateStoreRumourWindow, false, T().StoreWindowPlacement);
	return loader;
}

// ---------------------------------------------------------------- rent

static void RentRoom();

static void InitStoreRentWindow(Window* Window)
{
	AddAlias(Window, "WINRENT");

	PositionStoreWinRelativeTo(Window);

	if (GameCheck::IsPST()) {
		// remap controls, so we can avoid too many ifdefs
		AliasControls(Window, { { "RENTBTN", 8 }, { "RENTTA", 9 },
					{ "STOTITLE", 0x1000000a }, { "STOGOLD", 0x1000000b }, { "RENTLBL", 0x1000000c } });
	} else {
		AliasControls(Window, { { "RENTBTN", 11 }, { "RENTTA", 12 },
					{ "STOTITLE", 0x10000008 }, { "STOGOLD", 0x10000009 }, { "RENTLBL", 0x1000000d } });
	}

	// room types
	int RentIndex = -1;
	for (int i = 0; i < 4; ++i) {
		const int ok = Store->StoreRoomPrices[i].value_or(0);
		if (ok >= 0) {
			RentIndex = i;
			break;
		}
	}

	// RentIndex needs to be set before SetVarAssoc
	GemRB::SetVar("RentIndex", ieDword(RentIndex));

	for (int i = 0; i < 4; ++i) {
		const bool ok = Store->StoreRoomPrices[i].value_or(0) != 0;
		Button* button = GetControl<Button>(Window, i);
		OnPress(button, [Window](Control*) { UpdateStoreRentWindow(Window); });
		if (!ok) {
			SetState(button, IE_GUI_BUTTON_DISABLED); //disabled room icons are selected, not disabled
		} else {
			SetVarAssoc(button, "RentIndex", Control::value_t(i));
		}

		button = GetControl<Button>(Window, i + 4);
		SetText(button, T().roomnames[i]);
		OnPress(button, [Window](Control*) { UpdateStoreRentWindow(Window); });
		SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);

		if (GameCheck::IsBG1()) {
			//these bioware guys screw up everything possible
			//remove this line if you fixed guistore
			SetSprites(button, "GUISTROC", 0, 1, 2, 0, 3);
		}

		if (!ok) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
		} else {
			SetVarAssoc(button, "RentIndex", Control::value_t(i));
		}
	}

	// Rent
	Button* button = GetControlAlias<Button>(Window, "RENTBTN");
	SetText(button, S("rent"));
	OnPress(button, [](Control*) { RentRoom(); });
}

static void UpdateStoreRentWindow(Window* Window)
{
	if (View* PortraitWindow = GemRB::GetView("PORTWIN")) {
		SetDisabled(PortraitWindow, true);
	}

	UpdateStoreCommon(Window, "STOTITLE", nullptr, "STOGOLD");
	const std::optional<ieDword> RentIndex = GemRB::GetVarOpt("RentIndex");
	Button* button = GetControlAlias<Button>(Window, "RENTBTN");
	Control* Label = GetControlAlias(Window, "RENTLBL");
	if (RentIndex) {
		SetText(GetControlAlias(Window, "RENTTA"), T().roomdesc.at(*RentIndex));
		const int price = Store->StoreRoomPrices.at(*RentIndex).value_or(0);
		SetText(Label, ToString(price));
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetText(Label, u"0");
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}
}

static GUICommonWindows::TopWinLoader& OpenStoreRentWindow()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(T().windowIDs.at("rent"), "GUISTORE", GUICommonWindows::OpenWindowOnce, InitStoreRentWindow, UpdateStoreRentWindow, false, T().StoreWindowPlacement);
	return loader;
}

static void UpdateStoreCommon(Window* Window, const char* title, const char* name, const char* gold)
{
	if (Store->StoreName != ieStrRef(-1)) {
		Control* Label = GetControlAlias(Window, title);
		if (GameCheck::IsIWD2()) {
			// targos store is a good test - wouldn't fit as uppercase either
			SetText(Label, Store->StoreName);
		} else {
			String text = GemRB::GetString(Store->StoreName);
			for (auto& ch : text) ch = std::towupper(ch);
			SetText(Label, text);
		}
	}

	if (name) {
		Control* Label = GetControlAlias(Window, name);
		if (Bag) {
			SetText(Label, Bag->StoreName);
		} else {
			const int pc = GemRB::GameGetSelectedPCSingle();
			SetText(Label, GemRB::GetPlayerName(pc, 0));
		}
	}

	SetText(GetControlAlias(Window, gold), ToString(GemRB::GameGetPartyGold()));
}

static int GetPC()
{
	int pc;
	if (PreviousPC) {
		pc = GemRB::GameGetSelectedPCSingle();
		if (PreviousPC != pc) {
			PreviousPC = pc;
			// reset the store indices, to prevent overscrolling
			GemRB::SetVar("RightIndex", 0);
			GemRB::SetVar("RightTopIndex", 0);
			GemRB::SetVar("Index", 0);
			GemRB::SetVar("TopIndex", 0);
			UnselectBag();
			GemRB::CloseRighthandStore();
			UnselectNoRedraw();
		}
	} else {
		PreviousPC = GemRB::GameGetSelectedPCSingle();
		pc = PreviousPC;
	}

	return pc;
}

// Unselects all the selected buttons, so they are not preselected in other windows
static void UnselectNoRedraw()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int LeftCount = Store->StoreItemCount;
	for (int i = LeftCount; i > 0; --i) {
		const int Flags = GemRB::IsValidStoreItem(pc, i - 1, ITEM_STORE) & SHOP_SELECT;
		if (Flags) {
			GemRB::ChangeStoreItem(pc, i - 1, SHOP_BUY | SHOP_SELECT);
		}
	}

	const size_t RightCount = inventory_slots.size();
	for (size_t Slot = 0; Slot < RightCount; ++Slot) {
		const int Flags = GemRB::IsValidStoreItem(pc, inventory_slots[Slot], ITEM_PC) & SHOP_SELECT;
		if (Flags) {
			GemRB::ChangeStoreItem(pc, inventory_slots[Slot], SHOP_SELL | SHOP_SELECT);
			// same code for ID, so no repeat needed
		}
	}
}

static void SelectID(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int Index = int(GetValue(btn)) + int(GemRB::GetVar("TopIndex"));
	GemRB::ChangeStoreItem(pc, inventory_slots.at(Index), SHOP_ID | SHOP_SELECT);
	RedrawStoreIdentifyWindow(btn->GetWindow());
}

static void SelectBuy(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int LeftIndex = int(GetValue(btn)) + int(GemRB::GetVar("LeftTopIndex"));
	GemRB::ChangeStoreItem(pc, LeftIndex, SHOP_BUY | SHOP_SELECT);
	RedrawStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
}

static void SelectSteal(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int LeftIndex = int(GetValue(btn)) + int(GemRB::GetVar("LeftTopIndex"));
	const int isSelected = GemRB::IsValidStoreItem(pc, LeftIndex, ITEM_STORE) & SHOP_SELECT;
	UnselectNoRedraw();

	if (!isSelected) {
		GemRB::ChangeStoreItem(pc, LeftIndex, SHOP_STEAL | SHOP_SELECT);
	} else {
		GemRB::UnsetVar("LeftIndex");
	}
	RedrawStoreStealWindow(btn->GetWindow());
}

static void ToBackpackPressed()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int LeftCount = Store->StoreItemCount;
	//going backwards because removed items shift the slots
	for (int i = LeftCount; i > 0; --i) {
		const int Flags = GemRB::IsValidStoreItem(pc, i - 1, ITEM_STORE) & SHOP_SELECT;
		if (Flags) {
			GemRB::ChangeStoreItem(pc, i - 1, SHOP_BUY);
		}
	}

	UpdateStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
}

static int GetRealPrice(int pc, const std::string& mode, const GemRB::ItemInfo& Item, const ShopSlot& Slot);

static void BuyPressed()
{
	if (BuySum > GemRB::GameGetPartyGold()) {
		ErrorWindow(S("itemstoocostly"));
		return;
	}

	const int pc = GemRB::GameGetSelectedPCSingle();
	const int LeftCount = Store->StoreItemCount;
	//going backwards because removed items shift the slots
	for (int i = LeftCount; i > 0; --i) {
		const int Flags = GemRB::IsValidStoreItem(pc, i - 1, ITEM_STORE) & SHOP_SELECT;
		if (Flags) {
			const ShopSlot Slot = FromStore(GemRB::GetStoreItem(i - 1)).value();
			const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
			int Price = GetRealPrice(pc, "sell", Item, Slot) * Slot.Purchased;
			if (Price <= 0) {
				Price = Slot.Purchased;
			}

			if (GemRB::ChangeStoreItem(pc, i - 1, SHOP_BUY)) {
				GemRB::GameSetPartyGold(GemRB::GameGetPartyGold() - Price);
			}
		}
	}

	UpdateStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
}

static void SelectSell(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	int RightIndex = int(GetValue(btn)) + int(GemRB::GetVar("RightTopIndex"));
	if (!Bag) {
		RightIndex = inventory_slots.at(RightIndex);
	}
	//bags may be clickable despite not being sellable
	const int Flags = GemRB::IsValidStoreItem(pc, RightIndex, Bag ? ITEM_BAG : ITEM_PC);
	if (Flags & SHOP_SELL) {
		GemRB::ChangeStoreItem(pc, RightIndex, SHOP_SELL | SHOP_SELECT);
		RedrawStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
	}
}

static void ToBagPressed()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const size_t RightCount = inventory_slots.size();
	//no need to go reverse
	for (size_t Slot = 0; Slot < RightCount; ++Slot) {
		const int Flags = GemRB::IsValidStoreItem(pc, inventory_slots[Slot], ITEM_PC);
		if (Flags & SHOP_SELECT) {
			GemRB::ChangeStoreItem(pc, inventory_slots[Slot], SHOP_SELL);
		}
	}

	UpdateStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
}

static void SellPressed()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	if (Bag) {
		const int RightCount = Bag->StoreItemCount;
		//going backwards because removed items shift the slots
		for (int Slot = RightCount - 1; Slot > -1; --Slot) {
			const int Flags = GemRB::IsValidStoreItem(pc, Slot, ITEM_BAG);
			if (Flags & SHOP_SELECT) {
				//NOTE: what if the transaction fails?
				GemRB::ChangeStoreItem(pc, Slot, SHOP_SELL);
			}
		}
	} else {
		const size_t RightCount = inventory_slots.size();
		//no need to go reverse
		for (size_t Slot = 0; Slot < RightCount; ++Slot) {
			const int Flags = GemRB::IsValidStoreItem(pc, inventory_slots[Slot], ITEM_PC) & SHOP_SELECT;
			if (Flags) {
				GemRB::ChangeStoreItem(pc, inventory_slots[Slot], SHOP_SELL);
			}
		}
	}

	GemRB::GameSetPartyGold(GemRB::GameGetPartyGold() + SellSum);
	GemRB::PlayDefaultSound(DEF_SOLD);
	UpdateStoreShoppingWindow(GemRB::GetView<Window>("WINSHOP"));
}

static void OpenBag(Window* Window)
{
	if (Bag) {
		//nested containers are not openable in bg2,
		//but double-click has another function here
		OpenItemAmountWindow(Window, STORE_BAG);
		return;
	}
	if (Inventory) {
		return;
	}
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int RightIndex = int(GemRB::GetVar("RightIndex"));
	const std::optional<GemRB::SlotItem> Slot = GemRB::GetSlotItem(pc, inventory_slots.at(RightIndex));
	if (!Slot) throw std::runtime_error("OpenBag: empty slot");
	const GemRB::ItemInfo Item = GetItemOrThrow(Slot->ItemResRef);
	if (Item.Function & ITM_F_CONTAINER) {
		GemRB::SetVar("RightIndex", 0);
		GemRB::SetVar("RightTopIndex", 0);
		GemRB::SetVar("Index", 0);
		GemRB::SetVar("TopIndex", 0);
		UnselectNoRedraw();
		GemRB::LoadRighthandStore(Slot->ItemResRef);
		UpdateStoreShoppingWindow(Window);
	}
}

static void CloseBag(Window* Window)
{
	if (!Bag) {
		return;
	}
	GemRB::SetVar("RightIndex", 0);
	GemRB::SetVar("RightTopIndex", 0);
	GemRB::SetVar("Index", 0);
	GemRB::SetVar("TopIndex", 0);
	UnselectBag();
	GemRB::CloseRighthandStore();
	UnselectNoRedraw();
	UpdateStoreShoppingWindow(Window);
}

static void UnselectBag()
{
	if (!Bag) {
		return;
	}
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int RightCount = Bag->StoreItemCount;
	for (int Slot = 0; Slot < RightCount; ++Slot) {
		const int Flags = GemRB::IsValidStoreItem(pc, Slot, ITEM_BAG);
		if (Flags & SHOP_SELECT) {
			GemRB::ChangeStoreItem(pc, Slot, SHOP_SELL | SHOP_SELECT);
		}
	}
}

static void SetupItems(int pc, const std::optional<ShopSlot>& Slot, Button* button, Control* Label, int i, int storetype, bool steal = false);

static void RedrawStoreShoppingWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", "STONAME", "STOGOLD");
	const int pc = GemRB::GameGetSelectedPCSingle();

	const int LeftTopIndex = int(GemRB::GetVar("LeftTopIndex"));
	const int RightTopIndex = int(GemRB::GetVar("RightTopIndex"));
	const int LeftCount = Store->StoreItemCount;
	BuySum = 0;
	int selected_count = 0;
	for (int i = 0; i < LeftCount; ++i) {
		if (GemRB::IsValidStoreItem(pc, i, ITEM_STORE) & SHOP_SELECT) {
			const ShopSlot Slot = FromStore(GemRB::GetStoreItem(i)).value();
			const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
			selected_count += 1;
			int Price;
			if (Inventory) {
				Price = 1;
			} else {
				Price = GetRealPrice(pc, "sell", Item, Slot) * Slot.Purchased;
			}
			if (Price <= 0) {
				Price = Slot.Purchased;
			}
			BuySum = BuySum + Price;
		}
	}

	int RightCount;
	if (Bag) {
		RightCount = Bag->StoreItemCount;
	} else {
		RightCount = int(inventory_slots.size());
	}
	SellSum = 0;
	for (int i = 0; i < RightCount; ++i) {
		int Flags;
		if (Bag) {
			Flags = GemRB::IsValidStoreItem(pc, i, ITEM_BAG);
		} else {
			Flags = GemRB::IsValidStoreItem(pc, inventory_slots[i], ITEM_PC);
		}
		if (Flags & SHOP_SELECT) {
			ShopSlot Slot;
			if (Bag) {
				Slot = FromStore(GemRB::GetStoreItem(i, STORE_BAG)).value();
			} else {
				Slot = FromPC(GemRB::GetSlotItem(pc, inventory_slots[i])).value();
			}
			const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
			int Price;
			if (Inventory) {
				Price = 1;
			} else {
				Price = GetRealPrice(pc, "buy", Item, Slot);
				if (Bag) {
					Price *= Slot.Purchased;
				}
			}
			if (Flags & SHOP_ID) {
				Price = 1;
			}
			SellSum = SellSum + Price;
		}
	}

	Control* Label = GetControlAlias(Window, "PRICEB");
	if (Inventory) {
		SetText(Label, u"");
	} else {
		SetText(Label, ToString(BuySum));
	}

	// shade the inventory icon if it is full
	const size_t free_slots = GemRB::GetSlots(pc, SLOT_INVENTORY, -1).size();
	Button* button = GetControl<Button>(Window, 44);
	if (button) {
		if (free_slots == 0) {
			SetState(button, IE_GUI_BUTTON_PRESSED);
		} else {
			SetState(button, IE_GUI_BUTTON_LOCKED);
		}
	}

	// also disable the button if the inventory is full
	if (BuySum && size_t(selected_count) <= free_slots) {
		SetState(LeftButton, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(LeftButton, IE_GUI_BUTTON_DISABLED);
	}

	Label = GetControlAlias(Window, "PRICES");
	if (Inventory) {
		SetText(Label, u"");
	} else {
		SetText(Label, ToString(SellSum));
	}
	if (SellSum) {
		SetState(RightButton, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(RightButton, IE_GUI_BUTTON_DISABLED);
	}

	if (GameCheck::IsBG2OrEE()) {
		Button* CloseBagButton = GetControl<Button>(Window, 50);
		if (Bag) {
			SetText(CloseBagButton, ieStrRef(37452));
			SetState(CloseBagButton, IE_GUI_BUTTON_ENABLED);
			SetFlags(CloseBagButton, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);
		} else {
			SetText(CloseBagButton, u"");
			SetState(CloseBagButton, IE_GUI_BUTTON_LOCKED);
			SetFlags(CloseBagButton, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		}
	}

	for (int i = 0; i < T().ItemButtonCount; ++i) {
		std::optional<ShopSlot> Slot;
		if (i + LeftTopIndex < LeftCount) {
			Slot = FromStore(GemRB::GetStoreItem(i + LeftTopIndex));
		}
		button = GetControlAlias<Button>(Window, "LBTN" + std::to_string(i));
		Label = GetControlAlias(Window, "LLBL" + std::to_string(i));
		SetupItems(pc, Slot, button, Label, i, ITEM_STORE);

		Slot.reset();
		if (i + RightTopIndex < RightCount) {
			if (Bag) {
				Slot = FromStore(GemRB::GetStoreItem(i + RightTopIndex, STORE_BAG));
			} else {
				Slot = FromPC(GemRB::GetSlotItem(pc, inventory_slots[i + RightTopIndex]));
			}
		}
		button = GetControlAlias<Button>(Window, "RBTN" + std::to_string(i));
		Label = GetControlAlias(Window, "RLBL" + std::to_string(i));
		SetupItems(pc, Slot, button, Label, i, Bag ? ITEM_BAG : ITEM_PC);
	}

	if (GameCheck::IsPST()) {
		InventoryCommon::SetEncumbranceLabels(Window, 25, 0, pc);
	} else {
		InventoryCommon::SetEncumbranceLabels(Window, 0x10000043, 0x10000044, pc);
	}
}

static void ConfirmItemAmount(int Number, int store, int Index);

static void OpenItemAmountWindow(Window* ShopWin, int store)
{
	ScriptingId wid = 16;
	if (GameCheck::IsIWD2() || GameCheck::IsIWD1()) {
		wid = 20;
	} else if (GameCheck::IsBG2OrEE()) {
		// pass
	} else {
		return;
	}

	Window* window = LoadWindow(wid);
	int Index;
	if (store == STORE_MAIN) {
		Index = int(GemRB::GetVar("LeftIndex")) + int(GemRB::GetVar("LeftTopIndex"));
	} else {
		Index = int(GemRB::GetVar("RightIndex")) + int(GemRB::GetVar("RightTopIndex"));
	}
	const ShopSlot Slot = FromStore(GemRB::GetStoreItem(Index, store)).value();
	int Amount = Slot.Purchased;
	if (Amount == 0) {
		Amount = 1;
	}
	MaxAmount = Slot.Amount;
	if (MaxAmount == -1) {
		MaxAmount = 999;
	}

	// item icon
	Button* Icon = GetControl<Button>(window, 0);
	SetFlags(Icon, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	SetItemIcon(Icon, Slot.ItemResRef);

	// item amount
	TextEdit* Text = GetControl<TextEdit>(window, 6);
	SetText(Text, ToString(Amount));
	SetFlags(Text, TextEdit::Alpha, BitOp::NAND);
	Focus(Text);

	auto SetItemAmount = [Text](int Number) {
		if (Number < 0) {
			Number = 0;
		} else if (Number > MaxAmount) {
			Number = MaxAmount;
		}
		SetText(Text, ToString(Number));
	};

	// Decrease
	Button* button = GetControl<Button>(window, 4);
	OnPress(button, [SetItemAmount, Text](Control*) { SetItemAmount(QueryInteger(Text) - 1); });
	button->SetActionInterval(200);

	// Increase
	button = GetControl<Button>(window, 3);
	OnPress(button, [SetItemAmount, Text](Control*) { SetItemAmount(QueryInteger(Text) + 1); });
	button->SetActionInterval(200);

	auto CloseAmountWindow = [window, ShopWin]() {
		window->Close();
		UpdateStoreShoppingWindow(ShopWin);
	};

	// Done
	button = GetControl<Button>(window, 2);
	SetText(button, ieStrRef(11973));
	OnPress(button, [Text, store, Index, CloseAmountWindow](Control*) {
		ConfirmItemAmount(QueryInteger(Text), store, Index);
		CloseAmountWindow();
	});
	MakeDefault(button);

	// Cancel
	button = GetControl<Button>(window, 1);
	SetText(button, ieStrRef(13727));
	OnPress(button, [CloseAmountWindow](Control*) { CloseAmountWindow(); });

	ShowModal(window);
}

static void ConfirmItemAmount(int Number, int store, int Index)
{
	if (Number > MaxAmount) {
		Number = MaxAmount;
	} else if (Number < 0) {
		Number = 0;
	}
	GemRB::SetPurchasedAmount(Index, Number, store);
}

static void RedrawStoreIdentifyWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", "STONAME", "STOGOLD");
	const int TopIndex = int(GemRB::GetVar("TopIndex"));
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int Count = int(inventory_slots.size());
	const int IDPrice = Store->IDPrice;

	int Selected = 0;
	for (int Slot = 0; Slot < Count; ++Slot) {
		const int flags = GemRB::IsValidStoreItem(pc, inventory_slots[Slot], ITEM_PC);
		if (flags & SHOP_ID && flags & SHOP_SELECT) {
			Selected += 1;
		}
	}

	for (int i = 0; i < T().ItemButtonCount; ++i) {
		std::optional<GemRB::SlotItem> Slot;
		if (TopIndex + i < Count) {
			Slot = GemRB::GetSlotItem(pc, inventory_slots[TopIndex + i]);
		}
		Button* button = GetControlAlias<Button>(Window, "IDBTN" + std::to_string(i));
		// TODO: recheck iwd2 vs non-pst really differ
		Control* Label;
		if (GameCheck::IsIWD2()) {
			Label = GetControl(Window, 0x1000000d + i);
		} else if (GameCheck::IsPST()) {
			Label = GetControl(Window, 0x10000009 + i);
		} else {
			Label = GetControl(Window, 0x1000000c + i);
		}

		if (Slot) {
			const int Flags = GemRB::IsValidStoreItem(pc, inventory_slots[TopIndex + i], ITEM_PC);
			const GemRB::ItemInfo Item = GetItemOrThrow(Slot->ItemResRef);
			SetItemIcon(button, Slot->ItemResRef, 0);
			if (Item.MaxStackAmount > 1) {
				SetText(button, ToString(Slot->Usages[0]));
			} else {
				SetText(button, u"");
			}
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);
			SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
			if (Flags & SHOP_ID) {
				if (Flags & SHOP_SELECT) {
					SetState(button, IE_GUI_BUTTON_SELECTED);
				} else {
					SetState(button, IE_GUI_BUTTON_ENABLED);
				}

				GemRB::SetToken("ITEMNAME", GemRB::GetString(Item.ItemName));
				GemRB::SetToken("ITEMCOST", ToString(IDPrice));
				EnableBorder(button, 0, true);
			} else {
				SetState(button, IE_GUI_BUTTON_DISABLED);
				GemRB::SetToken("ITEMNAME", GemRB::GetString(Item.ItemNameIdentified));
				GemRB::SetToken("ITEMCOST", ToString(0));
				EnableBorder(button, 0, false);
			}

			SetText(Label, S("itemnamecost"));
		} else {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
			SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);
			SetText(button, u"");
			SetText(Label, u"");
		}
	}

	Button* button = GetControlAlias<Button>(Window, "IDLBTN");
	Control* Label = GetControlAlias(Window, "IDPRICE");
	if (Selected) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
		SetText(Label, ToString(IDPrice * Selected));
	} else {
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetText(Label, ToString(0));
	}
}

static void IdentifyPressed(Window* Window)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int Count = int(inventory_slots.size());

	// get all the selected items
	std::vector<int> toID;
	for (int Slot = 0; Slot < Count; ++Slot) {
		const int Flags = GemRB::IsValidStoreItem(pc, inventory_slots[Slot], ITEM_PC);
		if (Flags & SHOP_SELECT && Flags & SHOP_ID) {
			toID.push_back(Slot);
		}
	}

	// enough gold?
	const int EndGold = GemRB::GameGetPartyGold() - Store->IDPrice * int(toID.size());
	if (EndGold < 0) {
		ErrorWindow(S("idtoocostly"));
		return;
	}

	// identify
	TextArea* textArea = GetControlAlias<TextArea>(Window, "IDTA");
	for (int i : toID) {
		GemRB::ChangeStoreItem(pc, inventory_slots[i], SHOP_ID);
		const std::optional<GemRB::SlotItem> Slot = GemRB::GetSlotItem(pc, inventory_slots[i]);
		const GemRB::ItemInfo Item = GetItemOrThrow(Slot.value().ItemResRef);
		// FIXME: some items have the title, some don't - figure it out
		Append(textArea, Item.ItemNameIdentified);
		Append(textArea, u"\n\n");
		Append(textArea, Item.ItemDescIdentified);
		Append(textArea, u"\n\n\n");
	}
	GemRB::GameSetPartyGold(EndGold);

	UpdateStoreIdentifyWindow(Window);
}

static void InfoWindow(const ShopSlot& Slot, const GemRB::ItemInfo& Item);

static void InfoIdentifyWindow()
{
	const int Index = int(GemRB::GetVarOpt("Index").value());
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int Count = int(inventory_slots.size());
	if (Index >= Count) {
		return;
	}
	const ShopSlot Slot = FromPC(GemRB::GetSlotItem(pc, inventory_slots[Index])).value();
	const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
	InfoWindow(Slot, Item);
}

static void InfoLeftWindow(Control* btn)
{
	const int Index = int(GetValue(btn)) + int(GemRB::GetVar("LeftTopIndex"));
	const ShopSlot Slot = FromStore(GemRB::GetStoreItem(Index)).value();
	const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
	InfoWindow(Slot, Item);
}

static void InfoRightWindow(Control* btn)
{
	const int Index = int(GetValue(btn)) + int(GemRB::GetVar("RightTopIndex"));
	ShopSlot Slot;
	if (Bag) {
		Slot = FromStore(GemRB::GetStoreItem(Index, STORE_BAG)).value();
	} else {
		const int pc = GemRB::GameGetSelectedPCSingle();
		const int Count = int(inventory_slots.size());
		if (Index >= Count) {
			return;
		}
		Slot = FromPC(GemRB::GetSlotItem(pc, inventory_slots[Index])).value();
	}
	const GemRB::ItemInfo Item = GetItemOrThrow(Slot.ItemResRef);
	InfoWindow(Slot, Item);
}

static void InfoWindow(const ShopSlot& Slot, const GemRB::ItemInfo& Item)
{
	const bool Identify = Slot.Flags & IE_INV_ITEM_IDENTIFIED;

	Window* window = LoadWindow(T().windowIDs.at("iteminfo"), T().StoreWindowPlacement);

	// TODO: check if we can simplify bg2 vs non-pst games to see which label is which
	Control* NameLabel;
	Control* FakeLabel;
	if (GameCheck::IsBG2OrEE()) {
		NameLabel = GetControl(window, 0x10000000);
		FakeLabel = GetControl(window, 0x10000007);
	} else if (GameCheck::IsPST()) {
		NameLabel = GetControl(window, 0x0fffffff);
		FakeLabel = GetControl(window, 0x10000000);
	} else {
		NameLabel = GetControl(window, 0x10000007);
		FakeLabel = GetControl(window, 0x10000000);
	}

	if (GameCheck::IsPST()) {
		AliasControls(window, { { "INFTA", 4 }, { "INFBTN", 3 }, { "INFIMG", 6 } });
	} else {
		AliasControls(window, { { "INFTA", 5 }, { "INFBTN", 4 }, { "INFIMG", 7 } });
	}

	//fake label
	SetText(FakeLabel, u"");

	//description bam
	if (GameCheck::IsBG1() || GameCheck::IsBG2OrEE() || GameCheck::IsPST()) {
		Button* button = GetControlAlias<Button>(window, "INFIMG");
		SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_CENTER_PICTURES | IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		if (GameCheck::IsPST()) {
			SetItemIcon(button, Slot.ItemResRef, 1);
		} else {
			SetItemIcon(button, Slot.ItemResRef, 2);
		}
	}

	//slot bam
	Button* button = GetControl<Button>(window, 2);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
	SetItemIcon(button, Slot.ItemResRef, 0);

	Control* textArea = GetControlAlias(window, "INFTA");
	if (GameCheck::IsIWD1()) {
		SetFont(textArea, "TOOLFONT", 1);
	}
	if (Identify) {
		SetText(NameLabel, Item.ItemNameIdentified);
		SetText(textArea, Item.ItemDescIdentified);
	} else {
		SetText(NameLabel, Item.ItemName);
		SetText(textArea, Item.ItemDesc);
	}

	//Done
	button = GetControlAlias<Button>(window, "INFBTN");
	SetText(button, S("done"));
	OnPress(button, [window](Control*) { window->Close(); });

	// hide the empty button
	if (GameCheck::IsBG2OrEE() || GameCheck::IsIWD2()) {
		DeleteControl(window, 9);
	}

	ShowModal(window);
}

static void StealPressed(Control* btn)
{
	const int LeftIndex = int(GemRB::GetVarOpt("LeftIndex").value());
	const int pc = GemRB::GameGetSelectedPCSingle();
	//percentage skill check, if fails, trigger StealFailed
	//if difficulty = 0 and skill=100, automatic success
	//if difficulty = 0 and skill=50, 50% success
	//if difficulty = 50 and skill=50, 0% success
	const int skill = GemRB::GetPlayerStat(pc, IE_PICKPOCKET);
	const int difficulty = GemRB::Roll(1, 100, Store->StealFailure);
	if (skill > difficulty) {
		GemRB::ChangeStoreItem(pc, LeftIndex, SHOP_STEAL);
		GemRB::PlayDefaultSound(DEF_STOLEN);
		UpdateStoreStealWindow(btn->GetWindow());
	} else {
		GemRB::StealFailed();
		CloseStoreWindow();
	}
}

static void RedrawStoreStealWindow(Window* Window)
{
	UpdateStoreCommon(Window, "STOTITLE", "STONAME", "STOGOLD");
	const int LeftTopIndex = int(GemRB::GetVar("LeftTopIndex"));
	const int RightTopIndex = int(GemRB::GetVar("RightTopIndex"));
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int RightCount = int(inventory_slots.size());
	for (int i = 0; i < T().ItemButtonCount; ++i) {
		std::optional<ShopSlot> Slot = FromStore(GemRB::GetStoreItem(i + LeftTopIndex));
		Button* button = GetControlAlias<Button>(Window, "SWLBTN" + std::to_string(i));
		Control* Label = GetControlAlias(Window, "SWLLBL" + std::to_string(i));
		SetupItems(pc, Slot, button, Label, i, ITEM_STORE, true);

		Slot.reset();
		if (i + RightTopIndex < RightCount) {
			Slot = FromPC(GemRB::GetSlotItem(pc, inventory_slots[i + RightTopIndex]));
		}
		button = GetControlAlias<Button>(Window, "SWRBTN" + std::to_string(i));
		Label = GetControlAlias(Window, "SWRLBL" + std::to_string(i));
		SetupItems(pc, Slot, button, Label, i, ITEM_PC, true);
	}

	// shade the inventory icon if it is full
	const size_t free_slots = GemRB::GetSlots(pc, SLOT_INVENTORY, -1).size();
	Button* button = GetControl<Button>(Window, 37);
	if (button) {
		if (free_slots == 0) {
			SetState(button, IE_GUI_BUTTON_PRESSED);
		} else {
			SetState(button, IE_GUI_BUTTON_LOCKED);
		}
	}

	// also disable the button if the inventory is full
	if (GemRB::GetVarOpt("LeftIndex") && free_slots) {
		SetState(LeftButton, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(LeftButton, IE_GUI_BUTTON_DISABLED);
	}

	if (GameCheck::IsPST()) {
		InventoryCommon::SetEncumbranceLabels(Window, 22, 0, pc);
	} else {
		InventoryCommon::SetEncumbranceLabels(Window, 0x10000043, 0x10000044, pc);
	}
}

static void SetupItems(int pc, const std::optional<ShopSlot>& Slot, Button* button, Control* Label, int i, int storetype, bool steal)
{
	EnableBorder(button, 0, false);
	EnableBorder(button, 1, false);
	EnableBorder(button, 2, false);

	if (!Slot) {
		// BG1 doesnt have empty slots on the window bg
		// instead of GameChecking, just clear data for all instead of setting visibility
		SetPicture(button, nullptr);
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetText(button, u"");
		SetVisible(Label, false);
		return;
	}

	const GemRB::ItemInfo Item = GetItemOrThrow(Slot->ItemResRef);
	SetItemIcon(button, Slot->ItemResRef, 0);
	SetVisible(Label, true);
	if (Item.MaxStackAmount > 1) {
		SetText(button, ToString(Slot->Usages0));
	} else {
		SetText(button, u"");
	}

	int state = IE_GUI_BUTTON_DISABLED;
	std::optional<int> Price;

	if (!GemRB::CanUseItemType(SLOT_ANY, Slot->ItemResRef, pc)) {
		EnableBorder(button, 1, true);
	}

	int Flags;
	if (storetype == ITEM_STORE) {
		const int LeftTopIndex = int(GemRB::GetVar("LeftTopIndex"));
		Price = std::max(1, GetRealPrice(pc, "buy", Item, *Slot));
		Flags = GemRB::IsValidStoreItem(pc, i + LeftTopIndex, storetype);
		if (Flags & SHOP_SELECT) {
			state = IE_GUI_BUTTON_SELECTED;
		} else if ((Flags & SHOP_STEAL) && steal) {
			state = IE_GUI_BUTTON_ENABLED;
		} else if ((Flags & SHOP_BUY) && !steal) {
			state = IE_GUI_BUTTON_ENABLED;
		}

		if (!Inventory) {
			Price = std::max(1, GetRealPrice(pc, "sell", Item, *Slot));
		}
	} else {
		const int RightTopIndex = int(GemRB::GetVar("RightTopIndex"));
		int index = RightTopIndex + i;
		if (!Bag) {
			index = inventory_slots.at(index);
		}

		Flags = GemRB::IsValidStoreItem(pc, index, storetype);
		if (!steal) {
			Price = Inventory ? 1 : GetRealPrice(pc, "buy", Item, *Slot);

			if (Item.Function & ITM_F_CONTAINER && !Bag && !Inventory) {
				// containers are always clickable
				state = IE_GUI_BUTTON_ENABLED;
			} else if (Flags & SHOP_SELECT) {
				state = IE_GUI_BUTTON_SELECTED;
			} else if (Flags & SHOP_SELL && *Price > 0) {
				state = IE_GUI_BUTTON_ENABLED;
			} else {
				EnableBorder(button, 2, true);
				state = IE_GUI_BUTTON_DISABLED;
			}
		}
	}

	SetState(button, state);
	String Name;
	if (Flags & SHOP_ID) {
		Name = GemRB::GetString(Item.ItemName);
		EnableBorder(button, 0, true);
	} else {
		Name = GemRB::GetString(Item.ItemNameIdentified);
	}

	GemRB::SetToken("ITEMNAME", Name);
	// Python: str(Price), "None" when no price was set (stealing from the pc)
	GemRB::SetToken("ITEMCOST", Price ? ToString(*Price) : String(u"None"));
	// only show the item name?
	String LabelText;
	if ((Inventory || steal) && !GameCheck::IsPST()) {
		if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
			LabelText = GemRB::GetString(ieStrRef(24890));
		} else if (GameCheck::IsBG2OrEE()) {
			LabelText = GemRB::GetString(ieStrRef(28337));
		} else if (steal) {
			LabelText = Name;
		} else {
			LabelText = u"";
		}
	} else {
		LabelText = GemRB::GetString(S("itemnamecost"));
	}

	if ((storetype == ITEM_STORE && !steal) || storetype == ITEM_BAG) {
		if (Slot->hasAmount && Slot->Amount != -1) {
			LabelText = LabelText + u" (" + ToString(Slot->Amount) + u")";
		}
	}
	SetText(Label, LabelText);
}

// handle raisdead.2da price override for raising and resurrecting
static int GetRealCurePrice(const GemRB::StoreCure& cure)
{
	if (!RaiseDeadTable) {
		RaiseDeadTable = core->gamedata->LoadTable("raisdead");
	}
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int raisingPrice = RaiseDeadTable->QueryFieldSigned<int>(std::to_string(GemRB::GetPlayerStat(pc, IE_CLASSLEVELSUM)), "VALUE");
	if (cure.CureResRef == "sppr504") {
		return raisingPrice;
	}
	if (cure.CureResRef == "sppr712") {
		return 150 * raisingPrice / 100;
	}
	return cure.Price;
}

// Python's // floors toward minus infinity
static int FloorDiv(int a, int b)
{
	int q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
	return q;
}

static int GetRealPrice(int pc, const std::string& mode, const GemRB::ItemInfo& Item, const ShopSlot& Slot)
{
	// get the base from the item
	int price = Item.Price;

	if (Item.MaxStackAmount > 1) {
		price = price * Slot.Usages0;
	} else if (Item.MaxCharge > 0) {
		price = FloorDiv(price * Slot.Usages0, Item.MaxCharge);
	}

	// modifier from store properties (in percent)
	int mod;
	if (mode == "buy") {
		mod = Store->BuyMarkup;
		if (GemRB::HasFeat(pc, int(Feat::MercantileBackground))) {
			mod += 5;
		}
	} else {
		mod = Store->SellMarkup;
		if (GemRB::HasFeat(pc, int(Feat::MercantileBackground))) {
			mod -= 5;
		}
	}

	// depreciation works like this:
	// - if you sell the item the first time, SellMarkup is used;
	// - if you sell the item the second time, SellMarkup-DepreciationRate is used;
	// - if you sell the item any more times (N), SellMarkup-N*DepreciationRate is used.
	// NB: there is a minimal price of 20 %, regardless of the amount of depreciation
	// If the storekeep has an infinite amount of the item, only SellMarkup is used.
	// The amount of items sold at the same time doesn't matter! Selling three bows
	// separately will produce less gold then selling them at the same time.
	// We don't care who is the seller, so if the store already has 2 items, there'll be no gain
	if (mode == "buy") {
		int count = GemRB::FindStoreItem(Slot.ItemResRef);
		if (count) {
			// jewelry doesn't suffer from deprecation, at least in BG2
			const auto& ItemType = CommonTables::ItemType;
			if (Item.Type == int(ItemType->GetRowIndex("GEM")) ||
			    Item.Type == int(ItemType->GetRowIndex("RING")) ||
			    Item.Type == int(ItemType->GetRowIndex("AMULET"))) {
				count = 0;
			}
			// give at least 20 %
			mod -= count * Store->Depreciation;
			mod = std::max(mod, 20);
		}
	} else {
		// charisma modifier (in percent)
		// a QoL improvement is to grab the best pc for the task
		const int BarteringPC = BestCharmer ? BestCharmer : int(GemRB::GetVar("BARTER_PC"));
		mod += GemRB::GetAbilityBonus(IE_CHR, GemRB::GetPlayerStat(BarteringPC, IE_CHR) - 1, 0);

		// reputation modifier (in percent, but absolute)
		if (RepModTable && !(Store->StoreFlags & SHOP_NOREPADJ)) {
			mod = FloorDiv(mod * RepModTable->QueryFieldSigned<int>(0, FloorDiv(GemRB::GameGetReputation(), 10) - 1), 100);
		}
	}

	int effprice = FloorDiv(price * mod, 100);
	//in bg2 even 1gp items can be sold for at least 1gp
	if (effprice == 0 && Item.Price > 0) {
		effprice = 1;
	}
	return effprice;
}

static void DonateGold()
{
	Window* window = GemRB::GetView<Window>("WINDONAT");

	TextArea* textArea = GetControl<TextArea>(window, 0);
	SetFlags(textArea, IE_GUI_TEXTAREA_AUTOSCROLL);

	Button* button = GetControl<Button>(window, 10);
	if (button) {
		SetAnimation(button, "DONATE", 0, A_ANI_PLAYONCE);
	}

	Control* Field = GetControl(window, 5);
	const int donation = QueryInteger(Field);

	// for some reason temple donations get a boost to rumour generation,
	// even though comparatively they're higher than drink prices and with
	// the default factor of 3, very quickly guarantee a rumour
	AutoTable RumourTable = core->gamedata->LoadTable("donarumr");
	const int RumourFactor = RumourTable->QueryFieldSigned<int>("RUMORRATE", "VALUE");
	const int RumourChance = std::min(RumourFactor * donation, 100); // cap is from the original
	const ieStrRef text = GemRB::GetRumour(RumourChance, Store->TempleRumour);
	GemRB::GameSetPartyGold(GemRB::GameGetPartyGold() - donation);
	int feedbackSound = DEF_DONATE2;
	ieStrRef feedbackString = S("donorfail");
	if (GemRB::IncreaseReputation(donation)) {
		feedbackSound = DEF_DONATE1;
		feedbackString = S("donorgood");
	}

	Append(textArea, feedbackString);
	Append(textArea, u"\n\n");
	if (text != ieStrRef(-1)) {
		Append(textArea, text);
		Append(textArea, u"\n\n");
	}
	GemRB::PlayDefaultSound(feedbackSound);
	UpdateStoreDonateWindow(window);
}

static void InfoHealWindow()
{
	Window* window = GemRB::GetView<Window>("WINHEAL");

	UpdateStoreHealWindow(window);
	const int Index = int(GemRB::GetVarOpt("Index").value()) + int(GemRB::GetVar("TopIndex"));
	const GemRB::StoreCure Cure = GemRB::GetStoreCure(Index).value();
	const GemRB::SpellInfo Spell = GemRB::GetSpell(Cure.CureResRef).value();

	window = LoadWindow(T().windowIDs.at("cureinfo"), T().StoreWindowPlacement);

	SetText(GetControl(window, 0x10000000), Spell.SpellName);

	Button* button = GetControl<Button>(window, 2);
	SetSpellIcon(button, Cure.CureResRef, 1);
	if (GameCheck::IsPST()) {
		button = GetControl<Button>(window, 6);
		SetSpellIcon(button, Cure.CureResRef, 2);
		AliasControls(window, { { "HEALBTN", 3 }, { "HEALTA", 4 } });
	} else {
		AliasControls(window, { { "HEALBTN", 5 }, { "HEALTA", 3 } });
	}

	SetText(GetControlAlias(window, "HEALTA"), Spell.SpellDesc);

	//Done
	button = GetControlAlias<Button>(window, "HEALBTN");
	SetText(button, S("done"));
	OnPress(button, [window](Control*) { window->Close(); });

	ShowModal(window);
}

static void BuyHeal()
{
	Window* window = GemRB::GetView<Window>("WINHEAL");

	const int Index = int(GemRB::GetVarOpt("Index").value()) + int(GemRB::GetVar("TopIndex"));
	const GemRB::StoreCure Cure = GemRB::GetStoreCure(Index).value();
	const int gold = GemRB::GameGetPartyGold();
	const int price = GetRealCurePrice(Cure);
	if (gold < price) {
		ErrorWindow(S("spelltoocostly"));
		return;
	}

	GemRB::GameSetPartyGold(gold - price);
	const int pc = GemRB::GameGetSelectedPCSingle();
	GemRB::SpellInfo Spell = GemRB::GetSpell(Cure.CureResRef).value();
	// for anything but raise/resurrect, the talker should be the caster, so
	// self-targeting spells work properly. Raise dead is an exception as
	// the teleporting to the temple would not work otherwise
	if (Spell.SpellTargetType == 3) { // non-living
		GemRB::ApplySpell(pc, Cure.CureResRef, Store->StoreOwner);
	} else {
		GemRB::ApplySpell(pc, Cure.CureResRef, pc);
	}

	std::string sound;
	if (SpellTable) {
		sound = SpellTable->QueryField(Cure.CureResRef, "SOUND");
	} else if (CureTable) {
		sound = CureTable->QueryField(Cure.CureResRef, "SOUND_EFFECT");
	} else {
		//if there is no table, simply use the spell's own completion sound
		Spell = GemRB::GetSpell(Cure.CureResRef).value();
		sound = Spell.Completion.c_str();
	}
	GemRB::PlaySound(sound.c_str());
	UpdateStoreHealWindow(window);
}

static void GulpDrink(Control* btn)
{
	Window* window = GemRB::GetView<Window>("WINRUMOR");

	TextArea* textArea = GetControl<TextArea>(window, 13);
	SetFlags(textArea, IE_GUI_TEXTAREA_AUTOSCROLL);
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int intox = GemRB::GetPlayerStat(pc, IE_INTOXICATION, true);
	if (intox > 80) {
		Append(textArea, S("toodrunk"));
		Append(textArea, u"\n\n");
		return;
	}

	const int gold = GemRB::GameGetPartyGold();
	const int Index = int(GetValue(btn)) + int(GemRB::GetVar("TopIndex"));
	const GemRB::StoreDrink Drink = GemRB::GetStoreDrink(Index).value();
	if (gold < Drink.Price) {
		ErrorWindow(S("drinktoocostly"));
		return;
	}

	GemRB::GameSetPartyGold(gold - Drink.Price);
	GemRB::SetPlayerStat(pc, IE_INTOXICATION, intox + Drink.Strength);
	const ieStrRef text = GemRB::GetRumour(Drink.Strength, Store->TavernRumour);
	if (text != ieStrRef(-1)) {
		Append(textArea, text);
		Append(textArea, u"\n\n");
	}
	GemRB::PlayDefaultSound(DEF_DRUNK);
	UpdateStoreRumourWindow(window);
}

static void RentConfirm()
{
	const int RentIndex = int(GemRB::GetVarOpt("RentIndex").value());
	const int price = Store->StoreRoomPrices.at(RentIndex).value_or(0);
	const int Gold = GemRB::GameGetPartyGold();
	GemRB::GameSetPartyGold(Gold - price);
	AutoTable RestTable = core->gamedata->LoadTable("restheal");
	const int healFor = RestTable->QueryFieldSigned(TableMgr::index_t(RentIndex), 0);
	// TODO: run GemRB.RunRestScripts ()
	// 18 = check that everyone is close by + don't repeat rests
	const GemRB::RestInfo info = GemRB::RestParty(18, 1, healFor);
	const bool cutscene = info.Cutscene;

	if (RentConfirmWindow) {
		RentConfirmWindow->Close();
		RentConfirmWindow = nullptr;
	}
	if (info.Error) {
		// notify why resting isn't possible
		ErrorWindow(info.ErrorMsg);
	}

	Window* window = GemRB::GetView<Window>("WINRENT");
	if (cutscene) {
		CloseStoreWindow();
	} else if (!info.Error) {
		GemRB::SetToken("HP", ToString(healFor));
		SetText(GetControlAlias(window, "RENTTA"), S("restedfor"));
		GemRB::UnsetVar("RentIndex");
		SetState(GetControl<Button>(window, RentIndex + 4), IE_GUI_BUTTON_ENABLED);
	}
}

static void RentRoom()
{
	const int RentIndex = int(GemRB::GetVarOpt("RentIndex").value());
	const int price = Store->StoreRoomPrices.at(RentIndex).value_or(0);
	const int Gold = GemRB::GameGetPartyGold();
	if (Gold < price) {
		ErrorWindow(S("roomtoocostly"));
		return;
	}

	Window* window = RentConfirmWindow = LoadWindow(T().windowIDs.at("rentconfirm"));

	//confirm
	Button* button = GetControl<Button>(window, 0);
	SetText(button, S("rest"));
	OnPress(button, [](Control*) { RentConfirm(); });
	MakeDefault(button);

	//deny
	button = GetControl<Button>(window, 1);
	SetText(button, S("cancel"));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);

	//textarea
	SetText(GetControl(window, 3), S("confirmrest"));

	ShowModal(window);
}

static void ErrorWindow(ieStrRef strref)
{
	Window* window = LoadWindow(T().windowIDs.at("error"));

	SetText(GetControl(window, 3), strref);

	//done
	Button* button = GetControl<Button>(window, 0);
	SetText(button, S("done"));
	OnPress(button, [window](Control*) { window->Close(); });

	ShowModal(window);
}

// ---------------------------------------------------------------- the store window

void OpenStoreWindow()
{
	Inventory = GemRB::GetView("WIN_INV") != nullptr;

	auto ChangeStoreView = [](GUICommonWindows::TopWinLoader& (*func)()) {
		// WIN_TOP needs to be focused for us to change it (see CreateTopWinLoader)
		if (View* top = GemRB::GetView("WIN_TOP")) {
			Focus(top);
		}

		if (View* PortraitWindow = GemRB::GetView("PORTWIN")) {
			SetDisabled(PortraitWindow, false);
		}
		return func()(nullptr);
	};

	using Opener = GUICommonWindows::TopWinLoader& (*)();
	static const std::array<Opener, 7> openers { OpenStoreShoppingWindow, OpenStoreIdentifyWindow, OpenStoreStealWindow, OpenStoreHealWindow,
						     OpenStoreDonateWindow, OpenStoreRumourWindow, OpenStoreRentWindow };
	std::array<std::function<Window*()>, 7> store_funcs;
	for (size_t i = 0; i < openers.size(); ++i) {
		Opener op = openers[i];
		store_funcs[i] = [ChangeStoreView, op]() { return ChangeStoreView(op); };
	}

	Store = GemRB::GetStore();
	if (!Store) throw std::runtime_error("OpenStoreWindow: no current store");
	//based on shop type, these buttons will change
	const auto store_buttons = Store->StoreButtons;

	// we have to load the "top win" first
	// the code doesn't permit a "normal win" to sit between 2 "top win"
	// normal windows are considered children of the "top win" below them
	Window* topwin = store_funcs.at(store_buttons[0].value())();

	if (GameCheck::IsPST()) {
		CureTable = core->gamedata->LoadTable("speldesc"); //additional info not supported by core
	} else {
		if (!GameCheck::IsIWD2()) { // present from before, resulting in a 10x price increase
			RepModTable = core->gamedata->LoadTable("repmodst");
		}
		SpellTable = core->gamedata->LoadTable("storespl", true);
	}

	if (!Inventory) {
		// pause the game, so we don't get interrupted
		GemRB::GamePause(1, 3);
	}

	GemRB::SetVar("Action", 0);

	Window* window = StoreWindow = LoadWindow(3, T().StoreWindowPlacement);
	SetFlags(StoreWindow, IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	if (GameCheck::IsIWD2()) {
		// IWD2 has weird overlay windows
		SetFlags(StoreWindow, WF_ALPHA_CHANNEL, BitOp::OR);
	}
	AddAlias(window, "WIN_STORE");

	PositionStoreWinRelativeTo(topwin);

	if (View* OptionsWindow = GemRB::GetView("OPTWIN")) {
		SetDisabled(OptionsWindow, true);
	}

	// Done
	Button* button = GetControl<Button>(window, 0);
	SetText(button, S("done"));
	OnPress(button, [](Control*) { CloseStoreWindow(); });
	MakeEscape(button);

	//Store type icon
	if (!GameCheck::IsIWD2()) {
		button = GetControl<Button>(window, 5);
		SetSprites(button, T().storebams.at(Store->StoreType), 0, 0, 0, 0, 0);
	}

	Buttons.assign(T().StoreButtonCount, nullptr);
	for (int i = 0; i < T().StoreButtonCount; ++i) {
		Buttons[i] = button = GetControl<Button>(window, i + 1);
		std::optional<int> Action = store_buttons[i];
		SetVarAssoc(button, "Action", Control::value_t(i));
		// iwd2 has no steal window
		if (GameCheck::IsIWD2() && Action == 2) {
			Action.reset();
		}
		if (Action) {
			SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
			if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
				SetSprites(button, "GUISTBBC", *Action, 1, 2, 0, 0);
			} else if (GameCheck::IsPST()) {
				SetSprites(button, T().storebams.at(*Action), 0, 0, 1, 2, 0);
			} else {
				SetSprites(button, "GUISTBBC", *Action, 0, 1, 2, 0);
			}
			SetTooltip(button, T().storetips.at(*Action));
			auto func = store_funcs.at(*Action);
			OnPress(button, [func](Control*) { func(); });
			SetState(button, IE_GUI_BUTTON_ENABLED);
		} else {
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
			SetTooltip(button, u"");
			OnPress(button, nullptr);
			SetState(button, IE_GUI_BUTTON_DISABLED);
		}
	}
}

}
}
