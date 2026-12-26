/*
 *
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
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
/*
 *	Standarr the armourer in Monitor keeps offering "Pomdirgun" after the
 *	Avatar has asked about him (reported by KnightCaptainU7, Conquests issue
 *	#19).
 *
 *	When flag POMDIRGUN_IS_DEAD is set, Standarr's conversation adds the
 *	answer "Pomdirgun". Every other topic is removed once it has been asked
 *	about, but the Pomdirgun topic calls UI_add_answer where it should remove
 *	the answer, so it stays in the list for ever. The original function can't
 *	be patched from outside, so this is a copy of its talk event (9) with
 *	that one topic removed like the rest. All other events use the original.
 *
 *	retail function: 0x44E
 */
extern void standarrBuyWeapons 0x867 ();
extern void standarrBuyArmour 0x866 ();
extern void standarrSellArmour 0x868 ();

void Standarr object#(0x44E) () {
	if (event != STARTED_TALKING) {
		Standarr.original();
		return;
	}
	var title = getPoliteTitle();
	if (gflags[AVATAR_IS_KNIGHT]) {
		title = "Knight";
	}
	var met = STANDARR->get_item_flag(MET);
	STANDARR->run_schedule();
	STANDARR->clear_item_say();
	UI_show_npc_face0(STANDARR, 0);
	if (met) {
		say("What dost thou wish of me, " + title + "?");
	} else {
		say("I am Standarr the Armourer. What dost thou wish of me?");
		STANDARR->set_item_flag(MET);
	}
	if (gflags[ASK_STANDARR_ABOUT_BREASTPLATE] && !gflags[KNOWS_BREAST_PLATE_OWNER]) {
		add("strange breastplate");
	}
	if (gflags[ASKED_STANDARR_ABOUT_BRUNT]) {
		add("Brunt");
	}
	if (gflags[ASKED_STANDARR_ABOUT_QUESTS]) {
		add("Quests of Courage");
	}
	if (gflags[PROVED_MARSTEN_IS_TRAITOR]) {
		add("Marsten");
	}
	if (gflags[HAVE_HELM_OF_MONITOR]) {
		add("Helm of Monitor");
	}
	if (gflags[GOBLIN_SIMON_DEAD]) {
		add("Simon");
	}
	if (gflags[POMDIRGUN_IS_DEAD]) {
		add("Pomdirgun");
	}
	add(["buy", "bye"]);
	converse (0) {
	case "Pomdirgun" (remove):
		say("I envy thee the chance to kill Pomdirgun. I hope thou didst make him suffer!");
	case "Helm of Monitor" (remove):
		say("Thanks to thee for liberating the Helm of Monitor from the Goblins. Thou hast truly earned the title of Champion Knight.");
	case "Simon" (remove):
		say("Simon was a Goblin spy! I would never have suspected...");
	case "Marsten" (remove):
		say("Before he was arrested I worked for Marsten. He was, after all, acting Lord of Monitor. I created a new type of weapon for him. A highly combustible powder that exploded when it came in contact with fire. Thou shouldst keep thine eye open for it. It would be a disaster if it ever fell into the hands of the Goblins.");
	case "Quests of Courage" (remove):
		say("We Knights on occasion go on what we call Quests of Courage. Many times they involve going into the woods on Goblin raids. Other times they involve entering the depths of a dungeon called Furnace. That place is filled with a withering heat and many monsters live there. Recently, a Knight and good friend of ours named Pendar went off on a quest to Furnace in search of a treasure of which he had heard rumors. He hath not returned, and we worry about him and wonder if we shall ever see him again. Perhaps, he is spending his	treasure! Ha!");
	case "Brunt" (remove):
		say("Let me tell thee, when in the trade of blacksmith, one doth develop his muscles. I am no weakling, I can assure thee. But this fellow Brunt who did accompany the sage Batlin through town could probably hoist me with his weak arm. Not the brightest of fellows, mind thee. But strong as an ox! He bested me in the tournament, but not by skill. By sheer muscle.");
	case "buy":
		if (STANDARR->get_schedule_type() == BLACKSMITH) {
			say("Wouldst thou be interested in buying or selling?");
			var choices = ["nothing", "buying", "selling"];
			var pick = choices[chooseFromMenu2(choices)];
			if (pick == "buying") {
				say("Wouldst thou care to buy weapons or armour?");
				choices = ["weapons", "armour"];
				pick = choices[chooseFromMenu2(choices)];
				if (pick == "weapons") {
					standarrBuyWeapons();
					add("buy weapons");
				} else {
					standarrBuyArmour();
					add("buy armour");
				}
			} else if (pick == "selling") {
				say("I buy only armour, friend, and I do not haggle on the price.");
				standarrSellArmour();
				add("sell armour");
			} else {
				say("Another time, perhaps.");
			}
		} else {
			say("Return when my shop is open, and we can talk business.");
		}
	case "buy weapons":
		standarrBuyWeapons();
	case "buy armour":
		standarrBuyArmour();
	case "sell armour":
		standarrSellArmour();
	case "strange breastplate" (remove):
		if (hasItemCount(PARTY, 1, SHAPE_BREAST_PLATE, QUALITY_ANY, 0)) {
			say("I recognize this!  This is the ornamental breastplate that I made for Kylista, priestess of Fawn.");
			gflags[KNOWS_BREAST_PLATE_OWNER] = true;
		} else {
			say("I am familiar with the making of many types of weapon and armour. A pity thou dost not have it with thee. Without looking at it, I can tell thee no more.");
		}
	case "bye":
		UI_remove_npc_face0();
		UI_remove_npc_face1();
		delayedBark(AVATAR, "@Stay well!@", 0);
		delayedBark(STANDARR, "@Farewell!@", 3);
		break;
	}
	UI_clear_answers();
}
