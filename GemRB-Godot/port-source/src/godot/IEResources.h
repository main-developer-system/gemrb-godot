// SPDX-License-Identifier: GPL-2.0-or-later
// Godot-facing wrapper of the resource layer. Thin on purpose: the engine itself stays
// in C++ (iecore); this class exists for tools, tests and debugging from GDScript.
#pragma once

#include "GameData.h"
#include "ResourceManager.h"
#include "TlkFile.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <memory>

namespace godot {

class IEResources : public RefCounted {
	GDCLASS(IEResources, RefCounted)

public:
	~IEResources() override;
	bool open(const String& game_path, const String& gemrb_data_path, const String& game_type, const String& cache_path = "");
	bool exists(const String& resref, int type) const;
	PackedByteArray get_bytes(const String& resref, int type) const;
	String source_of(const String& resref, int type) const;
	Dictionary load_2da(const String& resref) const; // {default, columns, rows:{name:[cells]}}
	Dictionary load_ids(const String& resref) const; // {symbol: value}
	String get_string(int strref, int flags) const;
	int string_count() const;
	// Every resource of a type that can actually be opened (key entries in absent BIFs skipped).
	PackedStringArray list_resources(int type) const;
	Dictionary stats() const;
	const ie::ResourceManager* manager() const { return rm.get(); }
	ie::GameData* game_data() const { return gd.get(); }
	const ie::TlkFile* strings() const { return tlk.get(); }
	// Images, expanded to RGBA for viewing/tools. Runtime rendering stays paletted.
	Ref<Image> get_bam_frame(const String& resref, int frame) const;
	Dictionary get_bam_info(const String& resref) const;
	Ref<Image> get_mos(const String& resref) const;
	Ref<Image> get_tis_tile(const String& resref, int tile) const;
	int get_tis_count(const String& resref) const;
	Ref<Image> get_bmp(const String& resref) const;

protected:
	static void _bind_methods();

private:
	std::unique_ptr<ie::ResourceManager> rm;
	std::unique_ptr<ie::TlkFile> tlk;
	std::unique_ptr<ie::GameData> gd;
};

} // namespace godot
