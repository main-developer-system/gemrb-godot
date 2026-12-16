// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB includes/ie_types.h and globals.h: script variables (ieVarsMap, MakeVariable)
// and the bit operations scripts use on flags (BitOp, SetBits).
#pragma once

#include "ie_types.h"

#include <cctype>
#include <list>
#include <unordered_map>

namespace ie {

enum class BitOp : int {
	SET = 0, // gemrb extension
	AND = 1,
	OR = 2,
	XOR = 3,
	NAND = 4 // gemrb extension
};

template<typename T>
inline bool SetBits(T& flag, const T& value, BitOp mode)
{
	switch (mode) {
		case BitOp::OR: flag |= value; break;
		case BitOp::NAND: flag &= ~value; break;
		case BitOp::SET: flag = value; break;
		case BitOp::AND: flag &= value; break;
		case BitOp::XOR: flag ^= value; break;
		default: return false;
	}
	return true;
}

// GemRB CstrHashCI: variable names compare without case
struct VariableHashCI {
	size_t operator()(const ieVariable& v) const noexcept
	{
		size_t h = 0;
		for (char c : v.view()) h = h * 31 + size_t(std::tolower((unsigned char) c));
		return h;
	}
};

inline ieVariable MakeVariable(std::string_view sv)
{
	std::string out;
	for (char c : sv) {
		if (out.size() == 32) break;
		if (!std::isspace((unsigned char) c)) out += c; // the originals ignored whitespace too
	}
	return ieVariable(out);
}

inline ieVariable MakeVariable(const ieVariable& v)
{
	return MakeVariable(v.view());
}

// needs to be insertion ordered (saved games write variables in creation order)
class ieVarsMap {
	using map_t = std::unordered_map<ieVariable, ieDword, VariableHashCI>;
	map_t data;
	std::list<ieVariable> order;

public:
	map_t::iterator begin() noexcept { return data.begin(); }
	map_t::const_iterator begin() const noexcept { return data.begin(); }
	map_t::iterator end() noexcept { return data.end(); }
	map_t::const_iterator end() const noexcept { return data.end(); }
	map_t::const_iterator cend() const noexcept { return data.cend(); }
	map_t::iterator find(const ieVariable& key) { return data.find(key); }
	map_t::const_iterator find(const ieVariable& key) const { return data.find(key); }
	size_t size() const noexcept { return data.size(); }
	ieDword& operator[](const ieVariable& key)
	{
		CreateIfNew(key, 0);
		return data[key];
	}
	void Create(const ieVariable& key, ieDword value = 0)
	{
		data[key] = value;
		order.push_back(key);
	}
	void CreateIfNew(const ieVariable& key, ieDword value)
	{
		if (data.find(key) == data.cend()) Create(key, value);
	}
	void UpdateOrCreate(const ieVariable& key, ieDword value, bool noCreate)
	{
		auto lookup = data.find(key);
		if (lookup != data.cend()) {
			lookup->second = value;
		} else if (!noCreate) {
			Create(key, value);
		}
	}
	void IncrementOrCreate(const ieVariable& key, ieDword value, bool noCreate)
	{
		auto lookup = data.find(key);
		if (lookup != data.cend()) {
			lookup->second += value;
		} else if (!noCreate) {
			Create(key, value);
		}
	}
	const std::list<ieVariable>& keys() const { return order; }
};

} // namespace ie
