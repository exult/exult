/*
 *  modversion.h - Dotted version numbers for mods ("1.4.2").
 *
 *  Copyright (C) 2025  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#ifndef MODVERSION_H
#define MODVERSION_H
#include <cstddef>
#include <string_view>
#include <vector>

/*
 *  Parse "N" or "N.N.N..." (decimal numbers separated by single dots).
 *  Output: false if the text is not a valid version; 'out' is then unspecified.
 */
inline bool parse_mod_version(std::string_view text, std::vector<unsigned>& out) {
	out.clear();
	if (text.empty()) {
		return false;
	}
	bool     have_digit = false;
	unsigned value      = 0;
	for (const char c : text) {
		if (c >= '0' && c <= '9') {
			if (value > (0xffffffffU - 9) / 10) {
				return false;    // Would overflow.
			}
			value      = value * 10 + static_cast<unsigned>(c - '0');
			have_digit = true;
		} else if (c == '.' && have_digit) {
			out.push_back(value);
			value      = 0;
			have_digit = false;
		} else {
			return false;
		}
	}
	if (!have_digit) {
		return false;    // Trailing dot.
	}
	out.push_back(value);
	return true;
}

/*
 *  Compare two parsed versions numerically, one component at a time.
 *  Missing components count as 0, so 1.0 == 1.0.0 and 1.10 > 1.9.
 *  Output: <0 if a < b, 0 if equal, >0 if a > b.
 */
inline int compare_mod_versions(const std::vector<unsigned>& a, const std::vector<unsigned>& b) {
	const size_t n = a.size() > b.size() ? a.size() : b.size();
	for (size_t i = 0; i < n; i++) {
		const unsigned x = i < a.size() ? a[i] : 0;
		const unsigned y = i < b.size() ? b[i] : 0;
		if (x != y) {
			return x < y ? -1 : 1;
		}
	}
	return 0;
}

/*
 *  Compare two version strings.
 *  Output: false if either is not a valid version; 'result' is set otherwise.
 */
inline bool compare_mod_versions(std::string_view a, std::string_view b, int& result) {
	std::vector<unsigned> va;
	std::vector<unsigned> vb;
	if (!parse_mod_version(a, va) || !parse_mod_version(b, vb)) {
		return false;
	}
	result = compare_mod_versions(va, vb);
	return true;
}
#endif
