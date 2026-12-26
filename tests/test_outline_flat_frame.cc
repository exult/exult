/*
 *  Painting the selection outline of a flat (non-RLE, 8x8 terrain tile) frame must not abort.
 *  Map-edit mode outlines every selected object, and a selected object can be a flat tile.
 *  Run by "make check".
 */
#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif
#include "ibuf8.h"
#include "tiles.h"
#include "vgafile.h"

#include <cstdio>
#include <memory>

static int failures = 0;

static void expect(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

int main() {
	constexpr unsigned char bg = 1;
	constexpr unsigned char fg = 200;
	Image_buffer8           win(40, 40);
	win.fill8(bg);
	unsigned char pixels[c_num_tile_bytes] = {};
	Shape_frame   flat(pixels, c_tilesize, c_tilesize, c_tilesize, c_tilesize, false);
	expect(!flat.is_rle(), "frame is flat");
	// A flat frame is painted with its bottom right corner at (x - 1, y - 1).
	flat.paint_rle_outline(&win, 20, 20, fg);
	for (int y = 12; y < 20; ++y) {
		for (int x = 12; x < 20; ++x) {
			const bool edge = x == 12 || x == 19 || y == 12 || y == 19;
			expect(win.get_pixel8(x, y) == (edge ? fg : bg), "outline is the border of the 8x8 tile");
		}
	}
	expect(win.get_pixel8(11, 11) == bg && win.get_pixel8(20, 20) == bg, "nothing outside the tile");
	// Partly and fully off the buffer must not write out of bounds or abort.
	flat.paint_rle_outline(&win, 2, 2, fg);
	flat.paint_rle_outline(&win, -50, 100, fg);
	return failures ? 1 : 0;
}
