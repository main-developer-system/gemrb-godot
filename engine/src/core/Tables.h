// SPDX-License-Identifier: GPL-2.0-or-later
// 2DA tables (GemRB plugins/2DAImporter) and IDS symbol tables (plugins/IDSImporter).
#pragma once

#include "Common.h"
#include "DataStream.h"
#include "ResRef.h"
#include "ie_types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ie {

// GemRB String.h RTrim and LTrim for std::string: whitespace ("\n\t\r ") off one end
inline void RTrim(std::string& string, std::string_view chars = "\n\t\r ")
{
	const size_t pos = string.find_last_not_of(chars);
	if (pos == std::string::npos) {
		// deal with delimiter-only strings
		string.clear();
	} else {
		string.erase(pos + 1);
	}
}

inline void LTrim(std::string& string, std::string_view chars = "\n\t\r ")
{
	string.erase(0, string.find_first_not_of(chars));
}

// GemRB String.h Explode(), ported exactly: whitespace-skipping split on delim;
// with lim > 0, after lim elements the trimmed remainder becomes one last element.
std::vector<std::string> Explode(const std::string& str, char delim, size_t lim = 0);
// GemRB's template form, Explode<STR, RET>(str, delim, lim), on the same split
template<typename STR, typename RET>
std::vector<RET> Explode(const STR& str, char delim = ',', size_t lim = 0)
{
	std::vector<RET> out;
	std::string src;
	if constexpr (requires { str.data(); str.length(); }) {
		src.assign(str.data(), str.length());
	} else {
		src = str.c_str(); // ResRef, ieVariable
	}
	for (const std::string& part : Explode(src, delim, lim)) {
		out.emplace_back(RET(part.c_str()));
	}
	return out;
}

// The table interface is GemRB's TableMgr (core/TableMgr.h), names and overloads
// included, so ported code queries tables as it does there.
class Table2DA {
public:
	using index_t = uint32_t;
	static constexpr index_t npos = index_t(-1);
	using key_t = std::string_view; // GemRB StringView

	bool Open(DataStream& stream);

	/** Returns the actual number of Rows in the Table */
	index_t GetRowCount() const { return index_t(rows.size()); }
	/** Returns the number of Columns in the Table */
	index_t GetColNamesCount() const { return index_t(colNames.size()); }
	/** Returns the actual number of Columns in a row */
	index_t GetColumnCount(index_t row = 0) const { return row < rows.size() ? index_t(rows[row].size()) : 0; }
	/** Returns a pointer to a zero terminated 2da element (missing cells and "*" give the default) */
	const std::string& QueryField(index_t row, index_t column) const;
	/** uses column name and row name to search the field */
	const std::string& QueryField(const key_t& row, const key_t& column) const
	{
		return QueryField(GetRowIndex(row), GetColumnIndex(column));
	}
	const std::string& QueryField(index_t row, const key_t& column) const { return QueryField(row, GetColumnIndex(column)); }
	const std::string& QueryField(const key_t& row, index_t column) const { return QueryField(GetRowIndex(row), column); }
	// any other mix GemRB passes (ResRefs, fixed strings, enums, plain ints)
	template<typename ROW_T, typename COL_T>
	const std::string& QueryField(const ROW_T& row, const COL_T& column) const
	{
		return QueryField(Key(row), Key(column));
	}

	template<typename RET_T, typename ROW_T, typename COL_T>
	RET_T QueryFieldUnsigned(const ROW_T& row, const COL_T& column) const
	{
		return strtounsigned<RET_T>(QueryField(Key(row), Key(column)).c_str());
	}

	template<typename RET_T, typename ROW_T, typename COL_T>
	RET_T QueryFieldSigned(const ROW_T& row, const COL_T& column) const
	{
		return strtosigned<RET_T>(QueryField(Key(row), Key(column)).c_str());
	}
	// the port's int32 shorthand, used by code written before the GemRB interface
	int32_t QueryFieldSigned(index_t row, index_t column) const;

	template<typename ROW_T, typename COL_T>
	ieStrRef QueryFieldAsStrRef(const ROW_T& row, const COL_T& column) const
	{
		auto field = QueryFieldUnsigned<ieDword>(row, column);
		return static_cast<ieStrRef>(field);
	}
	/** Returns default value of table. */
	const std::string& QueryDefault() const { return defVal; }
	index_t GetColumnIndex(const key_t& colname) const;
	index_t GetRowIndex(const key_t& rowname) const;
	template<typename S>
		requires requires(const S& s) { s.c_str(); } && (!std::is_convertible_v<const S&, key_t>)
	index_t GetRowIndex(const S& key) const { return GetRowIndex(key_t(key.c_str())); }
	const std::string& GetColumnName(index_t index) const;
	/** Returns a Row Name, returns NULL on error */
	const std::string& GetRowName(index_t index) const;
	index_t FindTableValue(index_t column, long value, index_t start = 0) const;
	index_t FindTableValue(index_t column, const key_t& value, index_t start = 0) const;
	index_t FindTableValue(const key_t& column, long value, index_t start = 0) const
	{
		return FindTableValue(GetColumnIndex(column), value, start);
	}
	index_t FindTableValue(const key_t& column, const key_t& value, index_t start = 0) const
	{
		return FindTableValue(GetColumnIndex(column), value, start);
	}
	// GemRB passes ResRefs and fixed strings where it means their text
	template<typename T>
		requires requires(const T& t) { t.c_str(); } && (!std::is_convertible_v<const T&, key_t>)
	index_t FindTableValue(index_t column, const T& value, index_t start = 0) const
	{
		return FindTableValue(column, key_t(value.c_str()), start);
	}

private:
	// a row or column given by index, by name, or by a string type GemRB passes as one
	static index_t Key(index_t i) { return i; }
	template<typename I>
		requires std::is_integral_v<I> && (!std::is_same_v<I, index_t>)
	static index_t Key(I i) { return index_t(i); }
	template<typename E>
		requires std::is_enum_v<E>
	static index_t Key(E e) { return index_t(e); }
	static key_t Key(const key_t& s) { return s; }
	static key_t Key(const char* s) { return key_t(s); }
	static key_t Key(const std::string& s) { return key_t(s); }
	template<typename S>
		requires requires(const S& s) { s.c_str(); } && (!std::is_convertible_v<const S&, key_t>)
	static key_t Key(const S& s) { return key_t(s.c_str()); }

	std::string defVal;
	std::vector<std::string> colNames;
	std::vector<std::string> rowNames;
	std::vector<std::vector<std::string>> rows;
};

class IdsTable;
// GemRB SymbolMgr: an IDS table (ours reads them directly)
using SymbolMgr = IdsTable;

class IdsTable {
public:
	bool Open(DataStream& stream);
	int GetValue(const std::string& symbol) const; // -1 if absent
	const std::string& GetValue(int value) const;  // "" if absent
	const std::string& GetStringIndex(size_t index) const;
	int GetValueIndex(size_t index) const;
	size_t GetSize() const { return pairs.size(); }
	int FindString(std::string_view prefix) const; // last index whose symbol starts with prefix
	int FindValue(int value) const;                  // last index with this value
	int GetHighestValue() const;
	void AddSymbol(const std::string& symbol, int value) { pairs.emplace_back(value, symbol); }

private:
	std::vector<std::pair<int, std::string>> pairs;
};

bool EqualsNoCase(const std::string& a, const std::string& b);

using TableMgr = Table2DA; // GemRB's name for the 2DA table interface
using AutoTable = std::shared_ptr<const TableMgr>; // GemRB TableMgr.h

} // namespace ie
