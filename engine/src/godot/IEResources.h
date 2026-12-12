// SPDX-License-Identifier: GPL-2.0-or-later
// Godot-facing wrapper of the resource layer. Thin on purpose: the engine itself stays
// in C++ (iecore); this class exists for tools, tests and debugging from GDScript.
#pragma once

#include "ResourceManager.h"
#include "TlkFile.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <memory>

namespace godot {

class IEResources : public RefCounted {
	GDCLASS(IEResources, RefCounted)

public:
	bool open(const String& game_path, const String& gemrb_data_path, const String& game_type);
	bool exists(const String& resref, int type) const;
	PackedByteArray get_bytes(const String& resref, int type) const;
	String source_of(const String& resref, int type) const;
	Dictionary load_2da(const String& resref) const; // {default, columns, rows:{name:[cells]}}
	Dictionary load_ids(const String& resref) const; // {symbol: value}
	String get_string(int strref, int flags) const;
	int string_count() const;
	Dictionary stats() const;

protected:
	static void _bind_methods();

private:
	std::unique_ptr<ie::ResourceManager> rm;
	std::unique_ptr<ie::TlkFile> tlk;
};

} // namespace godot
