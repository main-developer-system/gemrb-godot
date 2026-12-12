// SPDX-License-Identifier: GPL-2.0-or-later
#include "IEResources.h"

#include "Log.h"
#include "Tables.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static std::string Std(const String& s) { return std::string(s.utf8().get_data()); }
static String Gd(const std::string& s) { return String::utf8(s.c_str(), int64_t(s.size())); }

bool IEResources::open(const String& game_path, const String& gemrb_data_path, const String& game_type)
{
	ie::ResourceConfig cfg;
	cfg.gamePath = Std(game_path);
	cfg.gemrbDataPath = Std(gemrb_data_path);
	cfg.gameType = Std(game_type);
	rm = std::make_unique<ie::ResourceManager>();
	if (!rm->Init(cfg)) {
		rm.reset();
		return false;
	}
	std::string enc = cfg.gameType.size() > 2 && cfg.gameType.compare(cfg.gameType.size() - 2, 2, "ee") == 0 ? "UTF-8" : "ISO-8859-1";
	tlk = std::make_unique<ie::TlkFile>();
	std::string tlkPath = ie::ResolveCasePath(cfg.gamePath, "dialog.tlk");
	if (tlkPath.empty() || !tlk->Open(ie::DataStream::OpenFile(tlkPath), enc)) tlk.reset();
	return true;
}

bool IEResources::exists(const String& resref, int type) const
{
	return rm && rm->Exists(ie::ResRef(Std(resref)), uint16_t(type));
}

PackedByteArray IEResources::get_bytes(const String& resref, int type) const
{
	PackedByteArray out;
	if (!rm) return out;
	auto s = rm->Get(ie::ResRef(Std(resref)), uint16_t(type));
	if (!s) return out;
	out.resize(int64_t(s->Size()));
	if (s->Size()) std::memcpy(out.ptrw(), s->Data(), s->Size());
	return out;
}

String IEResources::source_of(const String& resref, int type) const
{
	return rm ? Gd(rm->SourceOf(ie::ResRef(Std(resref)), uint16_t(type))) : String();
}

Dictionary IEResources::load_2da(const String& resref) const
{
	Dictionary d;
	if (!rm) return d;
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_2DA);
	if (!s) return d;
	ie::Table2DA t;
	t.Open(*s);
	Array cols;
	for (uint32_t c = 0; c < t.GetColNamesCount(); ++c) cols.push_back(Gd(t.GetColumnName(c)));
	Dictionary rows;
	for (uint32_t r = 0; r < t.GetRowCount(); ++r) {
		Array cells;
		for (uint32_t c = 0; c < t.GetColumnCount(r); ++c) cells.push_back(Gd(t.QueryField(r, c)));
		rows[Gd(t.GetRowName(r))] = cells;
	}
	d["default"] = Gd(t.QueryDefault());
	d["columns"] = cols;
	d["rows"] = rows;
	return d;
}

Dictionary IEResources::load_ids(const String& resref) const
{
	Dictionary d;
	if (!rm) return d;
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_IDS);
	if (!s) return d;
	ie::IdsTable ids;
	ids.Open(*s);
	for (size_t i = 0; i < ids.GetSize(); ++i) d[Gd(ids.GetStringIndex(i))] = ids.GetValueIndex(i);
	return d;
}

String IEResources::get_string(int strref, int flags) const
{
	return tlk ? Gd(tlk->GetString(uint32_t(strref), uint32_t(flags))) : String();
}

int IEResources::string_count() const
{
	return tlk ? int(tlk->Count()) : 0;
}

Dictionary IEResources::stats() const
{
	Dictionary d;
	if (!rm || !rm->Key()) return d;
	int found = 0;
	for (const auto& b : rm->Key()->Bifs()) found += !b.path.empty();
	d["bifs"] = int(rm->Key()->Bifs().size());
	d["bifs_on_disk"] = found;
	d["resources"] = int(rm->Key()->ResourceCount());
	d["sources"] = int(rm->Sources().size());
	d["strings"] = string_count();
	return d;
}

void IEResources::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("open", "game_path", "gemrb_data_path", "game_type"), &IEResources::open);
	ClassDB::bind_method(D_METHOD("exists", "resref", "type"), &IEResources::exists);
	ClassDB::bind_method(D_METHOD("get_bytes", "resref", "type"), &IEResources::get_bytes);
	ClassDB::bind_method(D_METHOD("source_of", "resref", "type"), &IEResources::source_of);
	ClassDB::bind_method(D_METHOD("load_2da", "resref"), &IEResources::load_2da);
	ClassDB::bind_method(D_METHOD("load_ids", "resref"), &IEResources::load_ids);
	ClassDB::bind_method(D_METHOD("get_string", "strref", "flags"), &IEResources::get_string, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("string_count"), &IEResources::string_count);
	ClassDB::bind_method(D_METHOD("stats"), &IEResources::stats);
}
