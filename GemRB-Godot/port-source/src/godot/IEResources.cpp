// SPDX-License-Identifier: GPL-2.0-or-later
#include <filesystem>
#include "Interface.h"
#include "script/ScriptEngine.h"
#include "IEResources.h"
#include "AudioMixer.h"
#include "IEArea.h"

#include <algorithm>

#include "Log.h"
#include "Images.h"
#include "Tables.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static std::string Std(const String& s) { return std::string(s.utf8().get_data()); }
static String Gd(const std::string& s) { return String::utf8(s.c_str(), int64_t(s.size())); }

// GemRB's windows go before the game's variables (~Interface deletes the WindowManager while
// the dictionary lives); here the variables belong to this GameData, so the windows go first
IEResources::~IEResources()
{
	if (gd && ie::core->gamedata == gd.get()) IEArea::release_shared();
}

bool IEResources::open(const String& game_path, const String& gemrb_data_path, const String& game_type, const String& cache_path)
{
	ie::ResourceConfig cfg;
	cfg.gamePath = Std(game_path);
	cfg.gemrbDataPath = Std(gemrb_data_path);
	cfg.gameType = Std(game_type);
	// GemRB InterfaceConfig CachePath ("Cache2", relative to the working folder) and
	// Interface::Init: the cache is emptied at start unless KeepCache
	// an app has no working folder of its own, so it names one
	if (!cache_path.is_empty()) ie::core->config.CachePath = Std(cache_path);
	cfg.cachePath = std::filesystem::absolute(ie::core->config.CachePath).string();
	if (!ie::core->config.KeepCache) {
		std::error_code ec;
		for (const auto& entry : std::filesystem::directory_iterator(cfg.cachePath, ec)) {
			std::filesystem::remove_all(entry.path(), ec);
		}
	}
	ie::core->config.CachePath = cfg.cachePath;
	rm = std::make_unique<ie::ResourceManager>();
	if (!rm->Init(cfg)) {
		rm.reset();
		return false;
	}
	std::string enc = cfg.gameType.size() > 2 && cfg.gameType.compare(cfg.gameType.size() - 2, 2, "ee") == 0 ? "UTF-8" : "ISO-8859-1";
	gd = std::make_unique<ie::GameData>(*rm, cfg.gamePath, cfg.gameType);
	// GemRB Interface::Init opens the string table before the game data that names it
	tlk = std::make_unique<ie::TlkFile>();
	std::string tlkPath = ie::ResolveCasePath(cfg.gamePath, "dialog.tlk");
	if (tlkPath.empty() || !tlk->Open(ie::DataStream::OpenFile(tlkPath), enc)) tlk.reset();
	ie::core->strings = tlk.get();
	ie::core->config.GamePath = cfg.gamePath;
	if (ie::core->config.SavePath.empty()) ie::core->config.SavePath = cfg.gamePath;
	ie::core->config.GameType = cfg.gameType;
	// GemRB's sound driver plugin: the mixer Godot's audio thread reads (GodotSound)
	if (!std::dynamic_pointer_cast<ie::AudioMixer>(ie::core->AudioDriver)) ie::core->AudioDriver = std::make_shared<ie::AudioMixer>();
	ie::core->Init(*gd); // GemRB Interface::Init: the features and tables the game objects read
	// Not in GemRB: the BG2 demo's string table marks no string as tagged, so under bg2's
	// AllStringsTagged = 0 every <TOKEN> would show raw. Treat such a table as bg1's and iwd's.
	if (tlk && !tlk->HasTagMarks()) ie::core->SetFeature(ie::GFFlags::ALL_STRINGS_TAGGED);
	if (tlk) ie::InstallTlkTokens(*tlk); // GemRB makes the TLKImporter (and its tokens) in Init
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

static Ref<Image> ToGodot(const ie::Image& im)
{
	if (im.width <= 0 || im.height <= 0) return Ref<Image>();
	auto rgba = im.ToRGBA();
	PackedByteArray data;
	data.resize(int64_t(rgba.size()));
	std::memcpy(data.ptrw(), rgba.data(), rgba.size());
	return Image::create_from_data(im.width, im.height, false, Image::FORMAT_RGBA8, data);
}

Ref<Image> IEResources::get_bam_frame(const String& resref, int frame) const
{
	if (!rm) return Ref<Image>();
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_BAM);
	ie::BamFile b;
	if (!s || !b.Open(*s)) return Ref<Image>();
	return ToGodot(b.GetFrame(size_t(frame)));
}

Dictionary IEResources::get_bam_info(const String& resref) const
{
	Dictionary d;
	if (!rm) return d;
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_BAM);
	ie::BamFile b;
	if (!s || !b.Open(*s)) return d;
	Array frames, cycles;
	for (size_t i = 0; i < b.FrameCount(); ++i) {
		const auto& f = b.FrameInfo(i);
		frames.push_back(Rect2i(f.x, f.y, f.w, f.h));
	}
	for (size_t c = 0; c < b.CycleCount(); ++c) {
		PackedInt32Array seq;
		for (size_t n = 0; n < b.CycleSize(c); ++n) seq.push_back(b.CycleFrame(c, n));
		cycles.push_back(seq);
	}
	d["frames"] = frames; // Rect2i(xpos, ypos, w, h)
	d["cycles"] = cycles;
	d["color_key"] = int(b.ColorKey());
	return d;
}

Ref<Image> IEResources::get_mos(const String& resref) const
{
	if (!rm) return Ref<Image>();
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_MOS);
	ie::MosFile m;
	if (!s || !m.Open(*s)) return Ref<Image>();
	return ToGodot(m.GetImage());
}

Ref<Image> IEResources::get_tis_tile(const String& resref, int tile) const
{
	if (!rm) return Ref<Image>();
	ie::TisFile t;
	if (!t.Open(rm->Get(ie::ResRef(Std(resref)), ie::RES_TIS))) return Ref<Image>();
	return ToGodot(t.GetTile(uint32_t(tile)));
}

int IEResources::get_tis_count(const String& resref) const
{
	if (!rm) return 0;
	ie::TisFile t;
	if (!t.Open(rm->Get(ie::ResRef(Std(resref)), ie::RES_TIS))) return 0;
	return int(t.TileCount());
}

Ref<Image> IEResources::get_bmp(const String& resref) const
{
	if (!rm) return Ref<Image>();
	auto s = rm->Get(ie::ResRef(Std(resref)), ie::RES_BMP);
	ie::BmpFile b;
	if (!s || !b.Open(*s)) return Ref<Image>();
	return ToGodot(b.GetImage());
}

PackedStringArray IEResources::list_resources(int type) const
{
	PackedStringArray out;
	if (!rm || !rm->Key()) return out;
	std::vector<std::string> names;
	for (const auto& [k, loc] : rm->Key()->Resources()) {
		if (k.type != uint16_t(type)) continue;
		if (!rm->Get(k.ref, k.type)) continue;
		names.push_back(k.ref.Str());
	}
	std::sort(names.begin(), names.end());
	for (const auto& n : names) out.push_back(String(n.c_str()));
	return out;
}

void IEResources::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("list_resources", "type"), &IEResources::list_resources);
	ClassDB::bind_method(D_METHOD("get_bam_frame", "resref", "frame"), &IEResources::get_bam_frame);
	ClassDB::bind_method(D_METHOD("get_bam_info", "resref"), &IEResources::get_bam_info);
	ClassDB::bind_method(D_METHOD("get_mos", "resref"), &IEResources::get_mos);
	ClassDB::bind_method(D_METHOD("get_tis_tile", "resref", "tile"), &IEResources::get_tis_tile);
	ClassDB::bind_method(D_METHOD("get_tis_count", "resref"), &IEResources::get_tis_count);
	ClassDB::bind_method(D_METHOD("get_bmp", "resref"), &IEResources::get_bmp);
	ClassDB::bind_method(D_METHOD("open", "game_path", "gemrb_data_path", "game_type", "cache_path"), &IEResources::open, DEFVAL(""));
	ClassDB::bind_method(D_METHOD("exists", "resref", "type"), &IEResources::exists);
	ClassDB::bind_method(D_METHOD("get_bytes", "resref", "type"), &IEResources::get_bytes);
	ClassDB::bind_method(D_METHOD("source_of", "resref", "type"), &IEResources::source_of);
	ClassDB::bind_method(D_METHOD("load_2da", "resref"), &IEResources::load_2da);
	ClassDB::bind_method(D_METHOD("load_ids", "resref"), &IEResources::load_ids);
	ClassDB::bind_method(D_METHOD("get_string", "strref", "flags"), &IEResources::get_string, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("string_count"), &IEResources::string_count);
	ClassDB::bind_method(D_METHOD("stats"), &IEResources::stats);
}
