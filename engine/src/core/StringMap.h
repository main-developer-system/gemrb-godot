// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB Strings/StringMap.h: an unordered map with case-insensitive string keys.
// GemRB keys it with HeterogeneousStringKey so lookups by StringView do not allocate;
// ours keys with std::string and the same case-insensitive hash and compare (CstrHashCI,
// CstrEqCI), with the same member functions.
#ifndef STRING_MAP_H
#define STRING_MAP_H

#include "Common.h"

#include <cctype>
#include <string>
#include <unordered_map>

namespace ie {

// GemRB CstrHashCI
struct CstrHashCI {
	size_t operator()(std::string_view s) const noexcept
	{
		size_t h = 0;
		for (char c : s) h = h * 31 + size_t(std::tolower((unsigned char) c));
		return h;
	}
	// GemRB hashes its fixed strings with it too (ieVariable keys)
	template<typename S>
		requires requires(const S& s) { s.view(); }
	size_t operator()(const S& s) const noexcept { return (*this)(s.view()); }
};

// GemRB CstrEqCI
struct CstrEqCI {
	bool operator()(std::string_view a, std::string_view b) const noexcept
	{
		if (a.size() != b.size()) return false;
		for (size_t i = 0; i < a.size(); ++i) {
			if (std::tolower((unsigned char) a[i]) != std::tolower((unsigned char) b[i])) return false;
		}
		return true;
	}
};

template<typename V, typename HASH = CstrHashCI, typename CMP = CstrEqCI>
class StringMap {
	using Map_t = std::unordered_map<std::string, V, HASH, CMP>;
	Map_t map;

public:
	using value_type = V;

	const V& Set(std::string_view key, V value)
	{
		auto it = map.find(std::string(key));
		if (it == map.end()) {
			it = map.emplace(std::string(key), std::move(value)).first;
		} else {
			it->second = std::move(value);
		}
		return it->second;
	}

	template<typename T>
	auto SetAs(std::string_view key, T value)
	{
		return Set(key, static_cast<V>(value));
	}

	void Merge(StringMap&& other)
	{
		for (auto& kv : other.map) map.insert_or_assign(kv.first, std::move(kv.second));
	}

	void Erase(std::string_view key) { map.erase(std::string(key)); }

	[[nodiscard]] bool Contains(std::string_view key) const { return map.count(std::string(key)) > 0; }

	[[nodiscard]] const V* Get(std::string_view key) const
	{
		auto it = map.find(std::string(key));
		return it == map.end() ? nullptr : &it->second;
	}

	[[nodiscard]] const V& Get(std::string_view key, const V& fallback) const
	{
		const V* v = Get(key);
		return v ? *v : fallback;
	}

	template<typename T>
	[[nodiscard]] T GetAs(std::string_view key, T fallback = V()) const
	{
		const V* v = Get(key);
		return v ? static_cast<T>(*v) : fallback;
	}

	auto size() const { return map.size(); }
	auto begin() const { return map.begin(); }
	auto end() const { return map.end(); }
};

} // namespace ie

#endif
