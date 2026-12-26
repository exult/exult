/*
 *  Copyright (C) 2026  The Exult Team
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
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 */

#ifndef ACTOR_SAVE_LIMITS_H
#define ACTOR_SAVE_LIMITS_H

#include <algorithm>

/*
 *  The save format packs some stats into fields narrower than the byte they share with flags (strength shares its
 *  byte with the skin colour and the freeze flag, intelligence with read/tournament/polymorph, combat with Petra),
 *  and reads health and food back as signed. A value past the field (the cheat screen allows up to 255) would
 *  spill into those flags: the Avatar came back frozen with a wrong skin colour. Clamp to what the field holds.
 */
namespace Actor_save_limits {
	constexpr int signed_byte_min  = -128;
	constexpr int signed_byte_max  = 127;
	constexpr int strength_max_bg  = 0x3F;
	constexpr int strength_max_si  = 0x1F;
	constexpr int intelligence_max = 0x1F;
	constexpr int combat_max       = 0x7F;
	constexpr int magic_max        = 0x7F;

	// Clamp a stat to the bits of its field in npc.dat.
	constexpr int stat_field(int value, int lo, int hi) {
		return std::clamp(value, lo, hi);
	}
}    // namespace Actor_save_limits

#endif
