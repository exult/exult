/*
 *  Map-editing: dragging a terrain object (an RLE tile stored in its chunk's template in u7chunks) must move
 *  the tile, not copy it.  The drag starts with remove_this(&keep), and the drop's move() has no old chunk, so
 *  remove_this must take the tile out of the template when map-editing.  Outside map-editing nothing changes.
 *  This runs the drag's two template steps with a stand-in template, using the rule the engine uses
 *  (Terrain_tile_leaves_template in chunkter.h), since a full game is needed for the rest.  Run by "make check".
 */

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#include "chunkter.h"

#include <array>
#include <cstdio>

static int failures = 0;

static void expect(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

namespace {
	constexpr int empty = 12;    // ShapeID(12, 0): what remove_this writes when there is no previous flat.
	constexpr int weed  = 314;
	constexpr int grass = 41;
	constexpr int from  = 8 * 16 + 9;
	constexpr int to    = 8 * 16 + 12;

	// A drag of the tile at 'from' to 'to' in one chunk, step by step as Terrain_game_object does it.
	std::array<int, 256> drag(bool map_editor) {
		std::array<int, 256> tiles;
		tiles.fill(grass);
		tiles[from] = weed;
		// Dragging_info::start: remove_this(&keep).
		if (Terrain_tile_leaves_template(true, map_editor)) {
			tiles[from] = empty;
		}
		// Dragging_info::drop: move() with no old chunk only writes the new tile.
		tiles[to] = weed;
		return tiles;
	}
}    // namespace

int main() {
	const auto edited = drag(true);
	expect(edited[to] == weed, "map-editing: the tile is at the drop position");
	expect(edited[from] == empty, "map-editing: the tile is gone from where it was dragged from");
	const auto stock = drag(false);
	expect(stock[from] == weed, "not map-editing: taking an object out keeps its tile, as before");
	expect(Terrain_tile_leaves_template(false, false), "deleting takes the tile out");
	expect(Terrain_tile_leaves_template(false, true), "deleting takes the tile out when map-editing");
	return failures ? 1 : 0;
}
