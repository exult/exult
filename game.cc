/*
 *  Copyright (C) 2000-2025  The Exult Team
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

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#include "game.h"

#include "Audio.h"
#include "Configuration.h"
#include "data/exult_flx.h"
#include "databuf.h"
#include "exceptions.h"
#include "exult.h"
#include "exult_constants.h"
#include "exult_flx.h"
#include "files/U7file.h"
#include "files/U7fileman.h"
#include "files/utils.h"
#include "font.h"
#include "font_map.h"
#include "gameclk.h"
#include "gamemgr/bggame.h"
#include "gamemgr/devgame.h"
#include "gamemgr/modmgr.h"
#include "gamemgr/sigame.h"
#include "gamewin.h"
#include "istring.h"
#include "items.h"
#include "keys.h"
#include "menulist.h"
#include "mouse.h"
#include "palette.h"
#include "playscene.h"
#include "scene_layer.h"
#include "shapeid.h"
#include "shapes/miscinf.h"

#include <unistd.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <regex>
#include <sstream>

using std::cout;
using std::endl;
using std::ifstream;
using std::string;

bool          Game::new_game_flag = false;
bool          Game::editing_flag  = false;
Game*         game                = nullptr;
Exult_Game    Game::game_type     = NONE;
Game_Language Game::language      = Game_Language::ENGLISH;
bool          Game::expansion     = false;
bool          Game::sibeta        = false;

static char av_name[17] = "";
static int  av_sex      = -1;
static int  av_skin     = -1;

std::string Game::gametitle;
std::string Game::modtitle;
std::string Game::modversion;
std::string Game::menustring;

unsigned int Game::ticks = 0;

Game::Game() {
	try {    // Okay to fail if development game.
		menushapes.load(MAINSHP_FLX, PATCH_MAINSHP);
	} catch (const exult_exception&) {
		if (!is_editing()) {
			throw;
		}
	}
	jive    = false;
	gwin    = Game_window::get_instance();
	win     = gwin->get_win();
	ibuf    = win->get_ib8();
	topx    = (gwin->get_width() - 320) / 2;
	topy    = (gwin->get_height() - 200) / 2;
	centerx = gwin->get_width() / 2;
	centery = gwin->get_height() / 2;
}

Game::~Game() {
	game_type = NONE;
	language  = Game_Language::ENGLISH;
	delete xml;
	while (!xmlstrings.empty()) {
		char* str = xmlstrings.back();
		xmlstrings.pop_back();
		delete[] str;
	}
	U7FileManager::get_ptr()->reset();
	Shapeinfo_lookup::reset();
}

Game* Game::create_game(BaseGameInfo* mygame) {
	mygame->setup_game_paths();
	gametitle    = mygame->get_cfgname();
	modtitle     = mygame->get_mod_title();
	if (const auto* modinfo = dynamic_cast<const ModInfo*>(mygame)) {
		modversion = modinfo->get_mod_version();
	} else {
		modversion.clear();
	}
	menustring   = mygame->get_menu_string();
	game_type    = mygame->get_game_type();
	language     = mygame->get_game_language();
	expansion    = mygame->have_expansion();
	sibeta       = mygame->is_si_beta();
	editing_flag = mygame->being_edited();

	// Need to do this here. Maybe force on for EXULT_DEVEL_GAME too?
	std::string str;
	config->value("config/gameplay/bg_paperdolls", str, "yes");
	sman->set_paperdoll_status(game_type == SERPENT_ISLE || str == "yes");
	config->set("config/gameplay/bg_paperdolls", str, true);
	char buf[256];
	if (!mygame->get_mod_title().empty()) {
		snprintf(buf, sizeof(buf), " with the '%s' modification.", mygame->get_mod_title().c_str());
	} else {
		buf[0] = 0;
	}
	switch (game_type) {
	case BLACK_GATE:
		cout << "Starting a BLACK GATE game" << buf << endl;
		game = new BG_Game();
		break;
	case SERPENT_ISLE:
		cout << "Starting a SERPENT ISLE game" << endl;
		game = new SI_Game();
		break;
	case EXULT_DEVEL_GAME:
		cout << "Starting '" << gametitle << "' game" << endl;
		game = new DEV_Game();
		break;
	case EXULT_MENU_GAME:
		cout << "Starting '" << gametitle << "' game" << endl;
		game = new DEV_Game();
		break;
	default:
		cout << "Unrecognized game type!" << endl;
		game = nullptr;
	}

	cout << "Game path settings:" << std::endl;
	cout << "Static  : " << get_system_path("<STATIC>") << endl;
	cout << "Gamedat : " << get_system_path("<GAMEDAT>") << endl;
	cout << "Savegame: " << get_system_path("<SAVEGAME>") << endl;
	if (is_system_path_defined("<PATCH>")) {
		cout << "Patch   : " << get_system_path("<PATCH>") << endl;
	} else {
		cout << "Patch   : none" << endl;
	}
	cout << endl;

	return game;
}

Game_Language Game::get_game_message_language() {
	std::string   value;
	Game_Language selected = get_game_language();

	for (int i = 0; i < 2; i++) {
		if (i == 0) {
			config->value("config/gameplay/language", value, "");
		} else if (get_game_type() != NONE) {
			config->value("config/disk/game/" + Game::get_gametitle() + "/language", value, "");
		} else {
			continue;
		}

		// make the string lowercase
		Pentagram::tolower(value);
		// Only
		if (value == "en") {
			selected = Game_Language::ENGLISH;
		} else if (value == "fr") {
			selected = Game_Language::FRENCH;
		} else if (value == "de") {
			selected = Game_Language::GERMAN;
		} else if (value == "es") {
			selected = Game_Language::SPANISH;
		} else if (value == "pt") {
			selected = Game_Language::PORTUGUESE;
		}
	}
	return selected;
	;
}

void Game::setup_text() {
	// Check font config to determine if special character translation is needed
	std::string font_config;
	config->value("config/gameplay/fonts", font_config, "original");
	Pentagram::tolower(font_config);
	bool use_special_chars = (font_config == "original" || font_config == "serif");
	set_font_map_use_special_chars(use_special_chars);

	Setup_text(
			get_game_type() == SERPENT_ISLE, has_expansion(), get_game_type() == SERPENT_ISLE && is_si_beta(),
			get_game_message_language(), use_special_chars);
}

void Game::setup_fonts() {
	// Load fonts from config-selected source
	std::string font_config;
	config->value("config/gameplay/fonts", font_config, "original");
	Pentagram::tolower(font_config);

	const char* fname = BUNDLE_CHECK(BUNDLE_EXULT_FLX, EXULT_FLX);
	File_spec   font_source;
	const char* font_patch = nullptr;
	int         vlead      = 0;
	if (font_config == "serif") {
		font_source = File_spec(fname, EXULT_FLX_FONTS_SERIF_VGA);
		font_patch  = PATCH_SERIF_FONTS;
		vlead       = GAME_SI ? -5 : 0;
	} else if (font_config == "disabled") {
		font_source = FONTS_VGA;
		font_patch  = PATCH_FONTS;
		vlead       = GAME_SI ? -10 : -5;
	} else {    // "original"
		font_source = File_spec(fname, EXULT_FLX_FONTS_ORIGINAL_VGA);
		font_patch  = PATCH_ORIGINAL_FONTS;
		vlead       = GAME_SI ? -10 : -5;
	}

	// Reload the Fonts_vga_file fonts (used by conversations and other indexed
	// font users)
	Shape_manager* sman = Shape_manager::get_instance();
	if (sman) {
		sman->reload_fonts(font_source, font_patch);
	}

	// Common fonts for both games
	fontManager.remove_font("SMALL_BLACK_FONT");
	fontManager.add_font("SMALL_BLACK_FONT", font_source, font_patch, 2, 0);
	fontManager.remove_font("TINY_BLACK_FONT");
	fontManager.add_font("TINY_BLACK_FONT", font_source, font_patch, 4, 0);

	// Game-specific fonts
	if (GAME_BG) {
		fontManager.remove_font("NORMAL_FONT");
		fontManager.add_font("NORMAL_FONT", font_source, font_patch, 0, -1);

		fontManager.remove_font("MENU_FONT");
		fontManager.remove_font("GUARDIAN_FONT");
		fontManager.remove_font("END2_FONT");
		fontManager.remove_font("END3_FONT");
		fontManager.remove_font("EXULT_END_FONT");
		fontManager.remove_font("EXULT_AT_FONT");

		if (font_config == "original" || font_config == "serif") {
			fontManager.add_font("MENU_FONT", font_source, font_patch, 16, 1);
			fontManager.add_font("GUARDIAN_FONT", font_source, font_patch, 11, -2);
			fontManager.add_font("END2_FONT", font_source, font_patch, 12, -1);
			fontManager.add_font("END3_FONT", font_source, font_patch, 13, -2, vlead);
			fontManager.add_font("EXULT_END_FONT", font_source, font_patch, 14, -2, vlead);
		} else {
			fontManager.add_font("MENU_FONT", MAINSHP_FLX, PATCH_MAINSHP, 9, 1, 1);
			fontManager.add_font("GUARDIAN_FONT", MAINSHP_FLX, PATCH_MAINSHP, 3, -2);
			fontManager.add_font("END2_FONT", ENDGAME, PATCH_ENDGAME, 4, -1);
			fontManager.add_font("END3_FONT", ENDGAME, PATCH_ENDGAME, 5, -2);
			fontManager.add_font("EXULT_END_FONT", font_source, font_patch, 0, -2);
			fontManager.add_font("EXULT_AT_FONT", File_spec(fname, EXULT_FLX_FONTS_ORIGINAL_VGA), PATCH_ORIGINAL_FONTS, 14, -2);
		}
	}

	if (GAME_SI) {
		fontManager.remove_font("MENU_FONT");
		fontManager.remove_font("SIINTRO_FONT");
		fontManager.remove_font("EXULT_END_FONT");
		fontManager.remove_font("EXULT_AT_FONT");

		if (font_config == "original" || font_config == "serif") {
			fontManager.add_font("MENU_FONT", font_source, font_patch, 17, 1);
			fontManager.add_font("SIINTRO_FONT", font_source, font_patch, 15, 0, vlead);
			fontManager.add_font("EXULT_END_FONT", font_source, font_patch, 14, -2, vlead);
		} else {
			fontManager.add_font("MENU_FONT", MAINSHP_FLX, PATCH_MAINSHP, 9, 1);
			fontManager.add_font("SIINTRO_FONT", INTRO_DAT, PATCH_INTRO, 14, 0, -5);
			fontManager.add_font("EXULT_END_FONT", font_source, font_patch, 0, -2);
			fontManager.add_font("EXULT_AT_FONT", File_spec(fname, EXULT_FLX_FONTS_ORIGINAL_VGA), PATCH_ORIGINAL_FONTS, 14, -2);
		}
	}
}

void Game::show_congratulations(Palette* pal0) {
	Game_clock* clock      = gwin->get_clock();
	int         total_time = clock->get_total_hours();

	if (wait_delay(100)) {
		throw UserSkipException();
	}

	// Paint background black
	gwin->clear_screen(true);
	win->fill8(0);

	std::shared_ptr<Font> exultendfont = fontManager.get_font("EXULT_END_FONT");
	const int             line_height  = exultendfont->get_text_height() + exultendfont->get_ver_lead();
	const int             starty       = (gwin->get_height() - line_height * 8) / 2;

	// Check if we need special @ handling for disabled fonts
	std::string font_config;
	config->value("config/gameplay/fonts", font_config, "original");
	Pentagram::tolower(font_config);
	const bool need_at_fallback = (font_config == "disabled");

	// Helper lambda to draw text with @ fallback when font_config is disabled
	// In disabled mode, @ needs to come from a different font (EXULT_AT_FONT)
	auto draw_with_at_fallback = [&](int x, int y, const char* text) {
		if (!need_at_fallback || !strchr(text, '@')) {
			// No @ or not disabled mode, draw normally
			exultendfont->draw_text(ibuf, x, y, text);
			return;
		}
		// Draw text with @ from EXULT_AT_FONT
		std::shared_ptr<Font> atfont = fontManager.get_font("EXULT_AT_FONT");
		int                   cur_x  = x;
		const char*           ptr    = text;
		char                  buf[2] = {0, 0};
		while (*ptr) {
			buf[0] = *ptr;
			if (*ptr == '@') {
				atfont->draw_text(ibuf, cur_x, y - 3, buf);
				cur_x += atfont->get_text_width(buf);
			} else {
				exultendfont->draw_text(ibuf, cur_x, y, buf);
				cur_x += exultendfont->get_text_width(buf);
			}
			ptr++;
		}
	};

	// Helper to get centered x position
	auto get_centered_x = [&](const char* text) {
		return centerx - exultendfont->get_text_width(text) / 2;
	};

	// calculate the time it took to complete the game
	// in exultmsg.txt it is "%d year s ,  %d month s , &  %d day s"
	// only showing years or months if there were any
	auto messages = get_congratulations_messages();
	for (unsigned i = 0; i < messages.size(); i++) {
		const char* message = get_text_msg(messages[i]);
		// if we are on the line with the time played
		if (i == 2) {
			enum TokenTypes {
				TokenAnd,
				TokenOnly,
				TokenExactly,
				TokenYear,
				TokenYears,
				TokenMonth,
				TokenMonths,
				TokenDay,
				TokenDays,
				TokenHour,
				TokenHours,
				TokenNegativeTime,
				TokenCount
			};

			std::stringstream        reader(message);
			std::vector<std::string> tokens;
			tokens.reserve(TokenCount);
			std::string temp;
			while (std::getline(reader, temp, '|')) {
				tokens.emplace_back(std::move(temp));
			}
			tokens.resize(TokenCount);    // Just in case
			// this is how you would calculate years but since UltimaVII
			// congrats screen has 13 months per year and VI in game calendar
			// states 12 months per year it was decided to keep only months as
			// we don't know which year is correct 8064 hours = 336 days, 672
			// hours = 28 days const int year = total_time/8064; total_time %=
			// 8064; remove the initial 6 hours
			std::string displayMessage;
			displayMessage.reserve(50);
			total_time -= 6;
			if (total_time < 0) {
				displayMessage += tokens[TokenNegativeTime];
			} else {
				const int month = total_time / 672;
				total_time %= 672;
				const int day = total_time / 24;
				total_time %= 24;
				const int hour      = total_time;
				auto      get_token = [&tokens](int value, TokenTypes one, TokenTypes many) {
                    return std::to_string(value) + tokens[value == 1 ? one : many];
				};
				// At least two of month, day, or hour is not zero because hour
				// cannot be zero if day and month are both zero.
				if (month > 0) {
					if (day == 0 && hour == 0) {
						// in the remote chance a player finishes on exactly 0
						// hours, 0 days and X month(s)
						displayMessage += tokens[TokenExactly];
					}
					displayMessage += get_token(month, TokenMonth, TokenMonths);
					// add ampersand or comma if there is more to display.
					if (day > 0 && hour > 0) {
						displayMessage += ", ";
					} else if (day > 0 || hour > 0) {
						displayMessage += tokens[TokenAnd];
					}
				}
				if (day > 0) {
					if (month == 0 && hour == 0) {
						displayMessage += tokens[TokenExactly];
					}
					displayMessage += get_token(day, TokenDay, TokenDays);
					// add ampersand only if there is more to display.
					if (hour > 0) {
						displayMessage += tokens[TokenAnd];
					}
				}
				if (hour > 0 || (month == 0 && day == 0)) {
					// if no days, display hours (this would only happen on
					// exactly 1,2,3 etc months) Here so the player doesn't
					// think we didn't track the hours/days. so 112 days at 2am
					// would display "4 months & 2 hours", 113 days at 2am would
					// display "4 months & 1 day"
					if (month == 0 && day == 0) {
						displayMessage += tokens[TokenOnly];
					}
					displayMessage += get_token(hour, TokenHour, TokenHours);
				}
				displayMessage += '.';
			}
			message = displayMessage.c_str();
			draw_with_at_fallback(get_centered_x(message), starty + line_height * i, message);
		} else {
			draw_with_at_fallback(get_centered_x(message), starty + line_height * i, message);
		}
	}

	// Fade in for 1 sec (50 cycles)
	pal0->fade(50, 1, 0);

	// Display text for 20 seonds (only 8 at the moment)
	for (unsigned int i = 0; i < 80; i++) {
		if (wait_delay(100)) {
			throw UserSkipException();
		}
	}

	// Fade out for 1 sec (50 cycles)
	pal0->fade(50, 0, 0);
}

const char* xml_root = "Game_config";

void Game::add_shape(const char* name, int shapenum) {
	shapes[name] = shapenum;
}

int Game::get_shape(const char* name) {
	if (xml) {
		const string key = string(xml_root) + "/shapes/" + name;
		int          ret;
		xml->value(key, ret, 0);
		return ret;
	} else {
		return shapes[name];
	}
}

void Game::add_resource(const char* name, const char* str, int num) {
	resources[name].str = str;
	resources[name].num = num;
}

const str_int_pair& Game::get_resource(const char* name) {
	auto it = resources.find(name);
	if (it != resources.end()) {
		return it->second;
	} else if (xml) {
		string key = string(xml_root) + "/resources/" + name;
		string str;
		xml->value(key, str, "");
		char* res = newstrdup(str.c_str());
		// This is used to prevent leaks.
		key += "/num";
		int num;
		xml->value(key, num, 0);
		// Add it for next time.
		resources[name].str = res;
		resources[name].num = num;
		xmlstrings.push_back(res);
		return resources[name];
	} else {
		char buf[250];
		snprintf(buf, sizeof(buf), "Game::get_resource: Illegal resource requested: '%s'", name);
		throw exult_exception(buf);
	}
}

/*
 *  Write out game resources/shapes to "patch/exultgame.xml".
 */
void Game::write_game_xml() {
	const string name = get_system_path("<PATCH>/exultgame.xml");

	U7mkdir("<PATCH>", 0755);    // Create dir. if not already there.
	if (U7exists(name)) {
		U7remove(name.c_str());
	}
	const string  root = xml_root;
	Configuration xml(name, root);
	for (auto& resource : resources) {
		string key = root;
		key += "/resources/";
		key += resource.first;
		const str_int_pair& val = resource.second;
		if (val.str) {
			xml.set(key.c_str(), val.str, false);
		}
		if (val.num != 0) {
			key += "/num";
			xml.set(key.c_str(), val.num, false);
		}
	}
	for (auto& shape : shapes) {
		string key = root;
		key += "/shapes/";
		key += shape.first;
		const int num = shape.second;
		xml.set(key.c_str(), num, false);
	}
	xml.write_back();
}

/*
 *  Read in game resources/shapes.  First try 'name1', then
 *  "exultgame.xml" in the "patch" and "static" directories.
 *  Output: true if successful.
 */
bool Game::read_game_xml(const char* name1) {
	const char* nm;

	if (name1 && U7exists(name1)) {
		nm = name1;
	} else if (!U7exists(nm = "<PATCH>/exultgame.xml")) {
		if (!U7exists(nm = "<STATIC>/exultgame.xml")) {
			return false;
		}
	}
	xml                  = new Configuration;
	const string namestr = get_system_path(nm);
	xml->read_abs_config_file(namestr);
	std::cout << "Reading game configuration from '" << namestr.c_str() << "'." << std::endl;
	return true;
}

bool Game::show_menu(bool skip) {
	// Brand-new game in development?
	if (skip || (is_editing() && !U7exists(MAINSHP_FLX))) {
		const bool first = !U7exists(IDENTITY);
		if (first) {
			set_avname("Newbie");
		}
		return gwin->init_gamedat(first);
	}
	IExultDataSource mouse_data(MAINSHP_FLX, PATCH_MAINSHP, 19);
	Mouse            menu_mouse(gwin, mouse_data);

	std::optional<Scene_view> menu_scene;
	menu_scene.emplace(topx, topy, centerx, centery, ibuf, true);
	const int menuy = topy + 120;

	top_menu();
	MenuList* menu = nullptr;
	// Check for mod overrides
	bool force_skip_splash   = false;
	bool menu_credits        = true;
	bool menu_quotes         = true;
	bool menu_endgame        = true;
	bool show_display_string = true;
	if (gamemanager != nullptr) {
		ModManager* current_game_mgr = gamemanager->find_game(Game::get_gametitle());
		if (current_game_mgr != nullptr && !Game::get_modtitle().empty()) {
			ModInfo* mod_info = current_game_mgr->get_mod(Game::get_modtitle(), false);
			if (mod_info != nullptr) {
				if (mod_info->has_force_skip_splash_set()) {
					force_skip_splash = mod_info->get_force_skip_splash();
				}
				if (mod_info->has_menu_credits_set()) {
					menu_credits = mod_info->get_menu_credits();
				}
				if (mod_info->has_menu_quotes_set()) {
					menu_quotes = mod_info->get_menu_quotes();
				}
				if (mod_info->has_menu_endgame_set()) {
					menu_endgame = mod_info->get_menu_endgame();
				}
				if (mod_info->has_show_display_string_set()) {
					show_display_string = mod_info->get_show_display_string();
				}
			}
		}
	}

	constexpr static const std::array menuchoices{0x04, 0x05, 0x08, 0x06, 0x11, 0x12, 0x07};
	static const std::regex           whiteSpace(R"regex([\r\n\t ]+)regex");

	const Vga_file exult_flx(BUNDLE_CHECK(BUNDLE_EXULT_FLX, EXULT_FLX));
	char           npc_name[16];
	snprintf(npc_name, sizeof(npc_name), "Exult");
	bool play     = false;
	bool fadeout  = true;
	bool exitmenu = false;

	do {
		if (!menu_scene) {
			menu_scene.emplace(topx, topy, centerx, centery, ibuf, true);
			top_menu();
		}
		if (menu == nullptr) {
			menu       = new MenuList();
			int offset = 0;
			for (size_t i = 0; i < menuchoices.size(); i++) {
				// Skip menu options based on mod settings
				bool skip_option = false;

				// Skip 0x04 (View Introduction) if mods force_skip_splash
				if (force_skip_splash && i == 0) {
					skip_option = true;
				}

				// Skip 0x06 (Credits), 0x11 (Quotes), 0x12 (End Game)
				// if mods disable these in their cfg
				if ((!menu_credits && i == 3) || (!menu_quotes && i == 4) || (!menu_endgame && i == 5)) {
					skip_option = true;
				}

				if (skip_option) {
					continue;
				}
				if ((i != 4 && i != 5) || (i == 4 && U7exists("<SAVEGAME>/quotes.flg"))
					|| (i == 5 && U7exists("<SAVEGAME>/endgame.flg"))) {
					Shape_frame* f0 = menushapes.get_shape(menuchoices[i], 0);
					Shape_frame* f1 = menushapes.get_shape(menuchoices[i], 1);
					assert(f0 != nullptr && f1 != nullptr);
					auto* entry = new MenuEntry(f1, f0, centerx, menuy + offset);
					entry->set_id(i);
					menu->add_entry(entry);
					offset += f1->get_ybelow() + 3;
				}
			}
			menu->set_selection(2);
		}

		bool created = false;

		if (gamemanager != nullptr) {
			ModManager* current_game_mgr = gamemanager->find_game(Game::get_gametitle());
			if (current_game_mgr != nullptr && !Game::get_modtitle().empty()) {
				ModInfo* mod_info = current_game_mgr->get_mod(Game::get_modtitle(), false);
				if (mod_info == nullptr) {
					// This should be impossible to reach.
					throw exult_exception("Error: current mod is somehow NULL?");
				}
				// Replace carriage returns, line feeds, and spaces with spaces
				// to draw on one line, merging consecutive spaces into one.
				string display_text = std::regex_replace(mod_info->get_menu_string(), whiteSpace, " ");
				if (show_display_string) {
					std::shared_ptr<Font> font = fontManager.get_font("MENU_FONT");
					const int             tw   = font->get_text_width(display_text.c_str());
					const int             th   = font->get_text_height();
					font->draw_text(ibuf, gwin->get_width() - tw - 5, gwin->get_height() - th - 5, display_text.c_str());
				}
			}
		}

		const int choice = menu->handle_events(gwin);
		switch (choice) {
		case -1:    // Exit
#if defined(SDL_PLATFORM_IOS) || defined(ANDROID)
			break;
#else
			pal->fade_out(c_fade_out_time);
			Audio::get_ptr()->stop_music();
			delete menu;
			throw quit_exception();
#endif
		case 0:    // Intro
			pal->fade_out(c_fade_out_time);
			menu_scene.reset();
			if (scene_available("intro")) {
				Audio::get_ptr()->stop_music();
				play_scene("intro");
			} else if (game_type == EXULT_DEVEL_GAME) {
				break;
			} else {
				play_intro();
			}
			break;
		case 2:    // Journey Onwards
			// init_gamedat may raise an error gump, so drop the menu scene first.
			menu_scene.reset();
			created = gwin->init_gamedat(false);
			if (!created) {
				show_journey_failed();
				menu->set_selection(1);
				break;
			}
			exitmenu = true;
			fadeout  = true;
			play     = true;
			break;
		case 1:    // New Game
			// new_game() runs its own scene and may raise an error gump from
			// init_gamedat, so drop the menu scene while it runs.
			menu_scene.reset();
			if (new_game(menushapes)) {
				exitmenu = true;
			} else {
				break;
			}
			fadeout = false;
			play    = true;
			break;
		case 3:    // Credits
			pal->fade_out(c_fade_out_time);
			menu_scene.reset();
			if (scene_available("credits")) {
				Audio::get_ptr()->stop_music();
				play_scene("credits");
				U7open_out("<SAVEGAME>/quotes.flg");
			} else {
				show_credits();
			}
			delete menu;
			menu = nullptr;
			break;
		case 4:    // Quotes
			pal->fade_out(c_fade_out_time);
			menu_scene.reset();
			if (scene_available("quotes")) {
				Audio::get_ptr()->stop_music();
				play_scene("quotes");
			} else {
				show_quotes();
			}
			break;
		case 5:    // End Game
			pal->fade_out(c_fade_out_time);
			menu_scene.reset();
			if (scene_available("endgame")) {
				Audio::get_ptr()->stop_music();
				play_scene("endgame");
			} else if (game_type == EXULT_DEVEL_GAME) {
				break;
			} else {
				end_game(true, false);
			}
			break;
		case 6:    // Return to Menu
			play     = false;
			exitmenu = true;
			fadeout  = true;
			break;
		default:
			break;
		}
	} while (!exitmenu);

	if (fadeout) {
		pal->fade_out(c_fade_out_time);
		gwin->clear_screen(true);
	}
	delete menu;
	Audio::get_ptr()->stop_music();
	return play;
}

void Game::journey_failed_text() {
	std::shared_ptr<Font> font = fontManager.get_font("MENU_FONT");
	// "You must start a new game first."
	font->center_text(ibuf, centerx, centery + 30, get_text_msg(0x74A - msg_file_start));
	//"Press ESC to return."
	font->center_text(ibuf, centerx, centery + 42, get_text_msg(0x74B - msg_file_start));
	pal->fade_in(50);
	while (!wait_delay(10))
		;
	pal->fade_out(50);
}

int Game::waitforspeech() {
	Audio* audio = Audio::get_ptr();
	if (!audio->is_speech_playing()) {
		return -1;
	}
	// uh oh speech from ingame is playing. We will wait for it to finish
	//
	// but first grey out the screen

	win->fill_translucent8(0, gwin->get_game_width(), gwin->get_game_height(), 0, 0, Game_singletons::sman->get_xform(8));

	gwin->show(true);

	return audio->wait_for_speech([](int ms) {
		// use this as wait function so input terminates the speech
		// immediately.
		return wait_delay(ms);
	});
}

const char* Game::get_avname() {
	if (av_name[0]) {
		return av_name;
	} else {
		return nullptr;
	}
}

int Game::get_avsex() {
	return av_sex;
}

int Game::get_avskin() {
	return av_skin;
}

// Assume safe
void Game::set_avname(const char* name) {
	strcpy(av_name, name);
}

void Game::set_avsex(int sex) {
	av_sex = sex;
}

void Game::set_avskin(int skin) {
	av_skin = skin;
}

void Game::clear_avname() {
	av_name[0]    = 0;
	new_game_flag = false;
}

void Game::clear_avsex() {
	av_sex = -1;
}

void Game::clear_avskin() {
	av_skin = -1;
}

// wait ms milliseconds, while cycling colours startcol to startcol+ncol-1
// return 0 if time passed completly, 1 if user pressed any key or mouse button,
// and 2 if user pressed Return/Enter
int wait_delay(int ms, int startcol, int ncol, int rotspd) {
	SDL_Event     event;
	static uint32 last_b3_click = 0;
	unsigned long delay;
	int           loops;

	const int loopinterval = (ncol == 0) ? 50 : 10;
	if (!ms) {
		ms = 1;
	}
	if (ms <= 2 * loopinterval) {
		delay = ms;
		loops = 1;
	} else {
		delay = loopinterval;
		loops = ms / static_cast<long>(delay);
	}
	Game_window* gwin      = Game_window::get_instance();
	const int    rot_speed = rotspd << (gwin->get_win()->fast_palette_rotate() ? 0 : 1);

	static unsigned long last_rotate = 0;

	for (int i = 0; i < loops; i++) {
		const unsigned long ticks1 = SDL_GetTicks();
		// this may be a bit risky... How fast can events be generated?
		while (SDL_PollEvent(&event)) {
			switch (event.type) {
			case SDL_EVENT_KEY_DOWN:
				switch (event.key.key) {
				case SDLK_RSHIFT:
				case SDLK_LSHIFT:
				case SDLK_RCTRL:
				case SDLK_LCTRL:
				case SDLK_RALT:
				case SDLK_LALT:
				case SDLK_RGUI:
				case SDLK_LGUI:
				case SDLK_NUMLOCKCLEAR:
				case SDLK_CAPSLOCK:
				case SDLK_SCROLLLOCK:
					break;
				case SDLK_S:
					if ((event.key.mod & SDL_KMOD_ALT) && (event.key.mod & SDL_KMOD_CTRL)) {
						make_screenshot(true);
					}
					break;
				case SDLK_ESCAPE:
					return 1;
				case SDLK_SPACE:
				case SDLK_RETURN:
				case SDLK_KP_ENTER:
					return 2;
				default:
					break;
				}
				break;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				break;
			case SDL_EVENT_MOUSE_BUTTON_UP: {
				if (event.button.button == 3 || event.button.button == 1) {
					if (ticks1 - last_b3_click < 500) {
						return 1;
					}
					last_b3_click = ticks1;
				}
				break;
			}
			default:
				break;
			}
		}
		const unsigned long ticks2 = SDL_GetTicks();
		if (ticks2 - ticks1 > delay) {
			i += (ticks2 - ticks1) / delay - 1;
		} else {
			SDL_Delay(delay - (ticks2 - ticks1));
		}
		if (abs(ncol) > 1 && ticks2 > last_rotate + rot_speed) {
			gwin->get_win()->rotate_colors(startcol, ncol, 1);
			while (ticks2 > last_rotate + rot_speed) {
				last_rotate += rot_speed;
			}
			gwin->get_win()->ShowFillGuardBand();
		}
	}

	return 0;
}
