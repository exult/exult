/*
 *  Check that a stat clamped with actor_save_limits.h survives the packing used by Actor::write and the unpacking
 *  used by Actor::read without touching the flags that share its byte. Run by "make check".
 */
#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif
#include "actor_save_limits.h"

#include <cstdio>

using namespace Actor_save_limits;

static int failures = 0;

static void expect(bool ok, const char* what, int stat) {
	if (!ok) {
		std::printf("FAIL: %s (stat %d)\n", what, stat);
		++failures;
	}
}

int main() {
	for (int stat = -300; stat <= 300; ++stat) {
		// Strength: low bits are the stat, the skin colour and freeze flag sit above it (Serpent Isle layout).
		for (int skin = 0; skin < 4; ++skin) {
			for (int freeze = 0; freeze < 2; ++freeze) {
				int packed = stat_field(stat, 0, strength_max_si);
				packed |= (skin & 3) << 5;
				packed |= freeze << 7;
				expect((packed & strength_max_si) == std::clamp(stat, 0, strength_max_si), "SI strength value", stat);
				expect(((packed >> 5) & 3) == skin, "SI strength spilled into skin colour", stat);
				expect(((packed >> 7) & 1) == freeze, "SI strength spilled into freeze flag", stat);
			}
		}
		// Strength, Black Gate layout: skin colour + 1 in the top two bits.
		for (int skin = 0; skin < 3; ++skin) {
			int packed = stat_field(stat, 0, strength_max_bg);
			packed |= ((skin + 1) & 3) << 6;
			expect((packed & strength_max_bg) == std::clamp(stat, 0, strength_max_bg), "BG strength value", stat);
			expect(((packed >> 6) & 3) == skin + 1, "BG strength spilled into skin colour", stat);
		}
		// Intelligence: read, tournament and polymorph flags in bits 5 to 7.
		for (int flags = 0; flags < 8; ++flags) {
			int packed = stat_field(stat, 0, intelligence_max) | (flags << 5);
			expect((packed & intelligence_max) == std::clamp(stat, 0, intelligence_max), "intelligence value", stat);
			expect((packed >> 5) == flags, "intelligence spilled into flags", stat);
		}
		// Combat: Petra flag in bit 7.
		for (int petra = 0; petra < 2; ++petra) {
			int packed = stat_field(stat, 0, combat_max) | (petra << 7);
			expect((packed & combat_max) == std::clamp(stat, 0, combat_max), "combat value", stat);
			expect(((packed >> 7) & 1) == petra, "combat spilled into Petra flag", stat);
		}
		// Health and food are written as a byte and read back signed.
		const auto stored = static_cast<signed char>(stat_field(stat, signed_byte_min, signed_byte_max));
		expect(stored == std::clamp(stat, signed_byte_min, signed_byte_max), "signed byte value", stat);
		// Magic is stored with bit 7 set to flag the new format.
		const int magic = stat_field(stat, 0, magic_max) | 0x80;
		expect((magic & 0x7F) == std::clamp(stat, 0, magic_max), "magic value", stat);
	}
	// The case from the bug report: a stat of 255 must clamp, not wrap.
	expect(stat_field(255, 0, strength_max_si) == strength_max_si, "255 strength", 255);
	expect(stat_field(255, signed_byte_min, signed_byte_max) == signed_byte_max, "255 health", 255);
	if (failures == 0) {
		std::printf("save stat clamp: all checks passed\n");
	}
	return failures == 0 ? 0 : 1;
}
