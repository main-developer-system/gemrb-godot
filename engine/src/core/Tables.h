// SPDX-License-Identifier: GPL-2.0-or-later
// 2DA tables (GemRB plugins/2DAImporter) and IDS symbol tables (plugins/IDSImporter).
#pragma once

#include "Common.h"
#include "DataStream.h"
#include "ResRef.h"
#include "ie_types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ie {

// GemRB String.h Explode(), ported exactly: whitespace-skipping split on delim;
// with lim > 0, after lim elements the trimmed remainder becomes one last element.
std::vector<std::string> Explode(const std::string& str, char delim, size_t lim = 0);

class Table2DA {
public:
	using index_t = uint32_t;
	static constexpr index_t npos = index_t(-1);

	bool Open(DataStream& stream);

	index_t GetRowCount() const { return index_t(rows.size()); }
	index_t GetColNamesCount() const { return index_t(colNames.size()); }
	index_t GetColumnCount() const { return GetColNamesCount(); } // TableMgr::GetColumnCount(row = 0)
	index_t GetColumnCount(index_t row) const { return row < rows.size() ? index_t(rows[row].size()) : 0; }
	// Missing cells and "*" return the table default, as in GemRB.
	const std::string& QueryField(index_t row, index_t column) const;
	const std::string& QueryField(const std::string& row, const std::string& column) const;
	const std::string& QueryDefault() const { return defVal; }
	int32_t QueryFieldSigned(index_t row, index_t column) const;
	// TableMgr::QueryFieldSigned<T>
	template<typename T>
	T QueryFieldSigned(index_t row, index_t column) const { return T(QueryFieldSigned(row, column)); }
	index_t GetRowIndex(const std::string& key) const;
	index_t GetRowIndex(const ResRef& key) const { return GetRowIndex(key.Str()); }
	index_t GetRowIndex(const char* key) const { return GetRowIndex(std::string(key)); }
	// TableMgr::QueryFieldUnsigned<T> / QueryFieldAsStrRef
	template<typename T>
	T QueryFieldUnsigned(index_t row, index_t column) const { return strtounsigned<T>(QueryField(row, column).c_str()); }
	ieStrRef QueryFieldAsStrRef(index_t row, index_t column) const { return static_cast<ieStrRef>(QueryFieldUnsigned<ieDword>(row, column)); }
	index_t GetColumnIndex(const std::string& key) const;
	const std::string& GetColumnName(index_t i) const;
	const std::string& GetRowName(index_t i) const;
	index_t FindTableValue(index_t col, long val, index_t start = 0) const;
	index_t FindTableValue(index_t col, const std::string& val, index_t start = 0) const;

private:
	std::string defVal;
	std::vector<std::string> colNames;
	std::vector<std::string> rowNames;
	std::vector<std::vector<std::string>> rows;
};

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

} // namespace ie
