// SPDX-License-Identifier: GPL-2.0-or-later
#include "Tables.h"

#include "Log.h"

#include <climits>
#include <cstdlib>
#include <strings.h>

namespace ie {

static constexpr const char* kWS = "\n\t\r ";

bool EqualsNoCase(const std::string& a, const std::string& b)
{
	return strcasecmp(a.c_str(), b.c_str()) == 0;
}

std::vector<std::string> Explode(const std::string& str, char delim, size_t lim)
{
	std::vector<std::string> elements;
	elements.reserve(lim + 1);
	size_t beg = str.find_first_not_of(kWS);
	size_t cur = beg;
	for (; cur < str.length(); ++cur) {
		if (str[cur] != delim) continue;
		if (str[beg] == delim) {
			elements.emplace_back();
		} else {
			elements.emplace_back(str, beg, cur - beg);
		}
		beg = str.find_first_not_of(kWS, cur + 1);
		if (lim && elements.size() == lim) {
			break;
		} else if (beg == std::string::npos) {
			elements.emplace_back();
			break;
		} else if (str[beg] == delim) {
			cur = beg - 1;
			continue;
		}
		cur = beg;
	}
	if (beg != std::string::npos && beg != cur) {
		size_t last = str.find_last_not_of(kWS);
		if (last != std::string::npos && last >= beg) {
			elements.emplace_back(str, beg, last - beg + 1);
		}
	}
	return elements;
}

// GemRB strtosigned<int>: strtol base 0, clamped to int range.
static int ToSigned(const char* s, char** end = nullptr)
{
	long v = std::strtol(s, end, 0);
	if (v > INT_MAX) return INT_MAX;
	if (v < INT_MIN) return INT_MIN;
	return int(v);
}

// ---------------------------------------------------------------- Table2DA

bool Table2DA::Open(DataStream& str)
{
	str.CheckEncrypted();
	std::string line;
	str.ReadLine(line);
	size_t first = line.find_first_not_of(kWS);
	if (line.compare(first == std::string::npos ? line.size() : first, 8, "2DA V1.0") != 0) {
		// GemRB complains but carries on (iwd2 exptable.2da, some creature tables).
		Log(LogLevel::Warning, "2DAImporter", "Bad signature (" + str.filename + ")! Complaining, but not ignoring...");
	}
	str.ReadLine(line);
	auto pos = line.find_first_of(' ');
	defVal = pos != std::string::npos ? line.substr(0, pos) : line;

	auto nextLine = [&]() -> bool {
		while (str.ReadLine(line)) {
			if (line[0] != '#' && line[0] != '/') return true; // line[0] is '\0' when empty
		}
		return false;
	};

	nextLine();
	size_t end = line.find_first_not_of(kWS);
	if (end != std::string::npos) colNames = Explode(line.substr(end), ' ');

	while (nextLine()) {
		pos = line.find_first_of(' ');
		if (pos == std::string::npos) {
			if (line.empty()) continue;
			rowNames.emplace_back(line); // row with a name but no data (iwd music.2da)
			rows.emplace_back();
			continue;
		}
		rowNames.emplace_back(line.substr(0, pos));
		size_t lim = colNames.size() > 1 ? colNames.size() - 1 : 1;
		rows.emplace_back(Explode(line.substr(pos + 1), ' ', lim));
		auto& row = rows.back();
		if (!row.empty() && row.back().empty()) row.pop_back(); // trailing space artifact
	}
	return true;
}

const std::string& Table2DA::QueryField(index_t row, index_t column) const
{
	if (rows.size() <= row || rows[row].size() <= column) return defVal;
	if (rows[row][column] == "*") return defVal;
	return rows[row][column];
}

const std::string& Table2DA::QueryField(const std::string& row, const std::string& column) const
{
	return QueryField(GetRowIndex(row), GetColumnIndex(column));
}

int32_t Table2DA::QueryFieldSigned(index_t row, index_t column) const
{
	return ToSigned(QueryField(row, column).c_str());
}

Table2DA::index_t Table2DA::GetRowIndex(const std::string& key) const
{
	for (index_t i = 0; i < rowNames.size(); ++i) {
		if (EqualsNoCase(rowNames[i], key)) return i;
	}
	return npos;
}

Table2DA::index_t Table2DA::GetColumnIndex(const std::string& key) const
{
	for (index_t i = 0; i < colNames.size(); ++i) {
		if (EqualsNoCase(colNames[i], key)) return i;
	}
	return npos;
}

static const std::string kBlank;

const std::string& Table2DA::GetColumnName(index_t i) const { return i < colNames.size() ? colNames[i] : kBlank; }
const std::string& Table2DA::GetRowName(index_t i) const { return i < rowNames.size() ? rowNames[i] : kBlank; }

Table2DA::index_t Table2DA::FindTableValue(index_t col, long val, index_t start) const
{
	for (index_t row = start; row < GetRowCount(); ++row) {
		const std::string& s = QueryField(row, col);
		char* endp = nullptr;
		long v = ToSigned(s.c_str(), &endp); // GemRB valid_signednumber
		if (endp != s.c_str() && v == val) return row;
	}
	return npos;
}

Table2DA::index_t Table2DA::FindTableValue(index_t col, const std::string& val, index_t start) const
{
	for (index_t row = start; row < GetRowCount(); ++row) {
		if (EqualsNoCase(QueryField(row, col), val)) return row;
	}
	return npos;
}

// ---------------------------------------------------------------- IdsTable

bool IdsTable::Open(DataStream& str)
{
	str.CheckEncrypted();
	std::string line;
	// GemRB reads at most 9 chars of the first line and rewinds unless it is "IDS..."
	str.ReadLine(line, 10);
	if (line.empty() || line[0] != 'I') str.Seek(0);

	while (str.ReadLine(line)) {
		if (line.empty() || line[0] == '#') continue;
		auto parts = Explode(line, ' ', 1);
		if (parts.size() < 2) continue;
		int val = ToSigned(parts[0].c_str());
		for (auto& c : parts[1]) {
			if (c >= 'A' && c <= 'Z') c = char(c + 32);
		}
		pairs.emplace_back(val, std::move(parts[1]));
	}
	return true;
}

int IdsTable::GetValue(const std::string& symbolIn) const
{
	// GemRB callers pass fixed buffers padded with NULs; the symbol ends at the first
	const std::string symbol(symbolIn.c_str());
	for (const auto& p : pairs) {
		if (EqualsNoCase(p.second, symbol)) return p.first;
	}
	return -1;
}

const std::string& IdsTable::GetValue(int value) const
{
	for (const auto& p : pairs) {
		if (p.first == value) return p.second;
	}
	return kBlank;
}

const std::string& IdsTable::GetStringIndex(size_t index) const
{
	return index < pairs.size() ? pairs[index].second : kBlank;
}

int IdsTable::GetValueIndex(size_t index) const
{
	return index < pairs.size() ? pairs[index].first : 0;
}

int IdsTable::FindString(std::string_view prefix) const
{
	for (int i = int(pairs.size()); i--;) {
		if (strncasecmp(pairs[i].second.c_str(), std::string(prefix).c_str(), prefix.size()) == 0) return i;
	}
	return -1;
}

int IdsTable::FindValue(int value) const
{
	for (int i = int(pairs.size()); i--;) {
		if (pairs[i].first == value) return i;
	}
	return -1;
}

int IdsTable::GetHighestValue() const
{
	if (pairs.empty()) return -1;
	int m = pairs.back().first;
	for (const auto& p : pairs) {
		if (p.first > m) m = p.first;
	}
	return m;
}

} // namespace ie
