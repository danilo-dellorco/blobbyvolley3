/*=============================================================================
Blobby Volley 3 - story mode data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Story.h"

#include <algorithm>
#include <set>
#include <sstream>

#include "BlobParts.h"
#include "UserConfig.h"

namespace Story
{

namespace
{
	using A = Ability;

	/* Difficulty, from the first henchman to the emperor. Every knob grows
	   with the story: the bot script (reduced < com 11 < union <
	   gintonic < hyp), its playing skill (0..100: pauses, misjudged balls and
	   slower moves below 100, see ScriptedInputSource::setSkill) from 15 to
	   95 (97 once he transforms), the points to win and the powers (1 for henchmen, 2/3/4/5 for the
	   bosses). The emperor is the strongest bot, at full skill, no powers. */
	const std::vector<Match>& list()
	{
		static const std::vector<Match> m = {
			// ---------------- chapter 1: the fenced beach -----------------
			{"turnstile", "guardian of the gate",
			 {150, 150, 165, "sleepy", "dot", "flat", "none", "cap"},
			 "reduced", 17, {A::SHRINK}, 5, "sunset.bmp", 1,
			 {{OPP, "ticket, please. no ticket, no beach."},
			  {HERO, "i'm here to play."},
			  {OPP, "playing is extra. but fine: beat me and you may pass. lose, and you pay double."},
			  {OPP, "careful: my power shrinks you. small blob, small chances."}},
			 {{OPP, "the gate... it's open. the boss won't like this."},
			  {PINA, "ha! first gate down. look at those tickets fly away with the wind!"},
			  {PINA, "but salvo the lifeguard saw everything. he guards the water and charges for every splash."}},
			 {{OPP, "that will be two coins. next!"},
			  {PINA, "don't give up, kid. watch how he plays and try again."}}},

			{"salvo", "lifeguard for hire",
			 {240, 120, 60, "round", "none", "grin", "sunglasses", "headband"},
			 "reduced", 22, {A::GIANT}, 6, "sunset.bmp", 2,
			 {{OPP, "whistle! no swimming, no jumping, no fun without a wristband."},
			  {HERO, "where do i get a wristband?"},
			  {OPP, "you don't. wristbands are for privablob members."},
			  {OPP, "and when i defend, i grow huge. nothing gets past me."}},
			 {{OPP, "my whistle... nobody listens to my whistle anymore."},
			  {PINA, "look, kids are coming back to the shore! word travels fast."},
			  {PINA, "next is mister parasol. he rents the shade, and he walls off the court with it."}},
			 {{OPP, "out of the water! and out of the court!"},
			  {PINA, "when he grows, play the ball over him, far from his reach."}}},

			{"mister parasol", "landlord of the shade",
			 {90, 160, 230, "big", "none", "smile", "blush", "party"},
			 "reduced", 30, {A::WALL}, 7, "desert.bmp", 2,
			 {{OPP, "shade: two coins an hour. the court: ten. the air above the court? that's premium."},
			  {OPP, "and if you hit too hard, my wall sends the ball right back. a very exclusive wall."},
			  {HERO, "then i'll hit it where the wall isn't."}},
			 {{OPP, "my parasols... all closed. do you know what you've done? you angered the toll collector."},
			  {PINA, "the toll collector runs this whole beach for privablob. they say he has two powers at once."},
			  {PINA, "he's out in the dunes, counting coins. this is it, kid. free the beach."}},
			 {{OPP, "the sun is free. the shade isn't. bye!"},
			  {PINA, "his wall only lasts a few seconds. wait it out, then attack."}}},

			{"the toll collector", "lord of the turnstiles",
			 {200, 170, 40, "angry", "pig", "grin", "moustache", "tophat"},
			 "reduced", 40, {A::GIANT, A::POWER_SHOT}, 8, "desert.bmp", 3,
			 {{OPP, "so you're the one opening my gates. do you know how many coins you cost me?"},
			  {HERO, "not enough."},
			  {OPP, "cheeky. privablob gave me two powers: a giant body and a burning shot. at the same time."},
			  {OPP, "you can't beat two powers with one."},
			  {PINA, "you can, if you're smarter than both of them. go!"}},
			 {{OPP, "impossible... my beach... my turnstiles..."},
			  {NARRATOR, "the fences fell one by one. that evening the beach was full of nets again."},
			  {PINA, "you did it! the bay is free!"},
			  {SHADOW, "interesting. a blob who plays for nothing. how quaint."},
			  {PINA, "who said that? ...gone. kid, i don't like that voice."},
			  {PINA, "the toll collector dropped a letter: privablob's next office is up in the mountains."}},
			 {{OPP, "that's how business works. pay at the exit."},
			  {PINA, "two powers, but they're not always ready together. wait for the gap."}}},

			// ---------------- chapter 2: the patent peaks -----------------
			{"stamp", "clerk of the patent office",
			 {120, 200, 120, "round", "dot", "flat", "glasses", "none"},
			 "reduced", 42, {A::POWER_SHOT}, 8, "jungle.bmp", 3,
			 {{OPP, "license number? no license? then jumping is forbidden. patent 0001."},
			  {HERO, "you patented jumping?"},
			  {OPP, "and hitting hard. watch my power shot burn into your court. patent 0002."}},
			 {{OPP, "oh no. you jumped without a license. and you won. there's no form for that."},
			  {PINA, "(radio) great! the clerks are confused. now go find the fine print."}},
			 {{OPP, "fine paid. you may now stand still, free of charge."},
			  {PINA, "(radio) his power shot is fast. stay a little further back."}}},

			{"fine print", "nobody reads it, it's always there",
			 {160, 110, 200, "wink", "none", "tongue", "none", "beanie"},
			 "com_11", 47, {A::ORBS}, 9, "jungle.bmp", 4,
			 {{OPP, "article 7: my orbs return every ball i did not approve. article 8: you agreed to everything."},
			  {HERO, "i never signed anything."},
			  {OPP, "you breathed near the court. that counts as a signature."}},
			 {{OPP, "wait... there's a clause: the winner plays for free forever. who wrote that?"},
			  {PINA, "(radio) i did, years ago! ha! now climb: the enforcer of the peaks is waiting in the snow."}},
			 {{OPP, "page 412, paragraph 3: losers start over."},
			  {PINA, "(radio) the orbs only stop balls from your side. aim between them, they turn!"}}},

			{"avalanche", "enforcer of the peaks",
			 {225, 235, 255, "angry", "none", "fangs", "none", "headband"},
			 "Union", 52, {A::SUPER_BLOB}, 9, "snow.bmp", 4,
			 {{OPP, "you made a lot of noise down there. up here, noise brings avalanches."},
			  {OPP, "and when my aura lights up, i run faster and hit harder than you. counsel redtape licensed it to me. legally."}},
			 {{OPP, "fine. go up. counsel redtape will bury you in paper."},
			  {PINA, "(radio) redtape wrote every patent on this mountain. three powers. be careful, kid."}},
			 {{OPP, "the mountain doesn't care about your dreams."},
			  {PINA, "(radio) when he glows he reaches every ball. keep it in play until the aura fades, then attack."}}},

			{"counsel redtape", "owner of the patent on jumping",
			 {60, 60, 95, "angry", "none", "flat", "bowtie", "tophat"},
			 "com_11", 58, {A::WALL, A::SHRINK, A::NINJA}, 10, "snow.bmp", 5,
			 {{OPP, "objection! you are playing a patented game without permission."},
			  {HERO, "blobby volley belongs to everyone."},
			  {OPP, "nothing belongs to everyone. everything belongs to someone. this mountain belongs to privablob."},
			  {OPP, "i have three powers: a wall, a shrinking spell and a clone of myself. all fully licensed."}},
			 {{OPP, "overruled... by a blob without a license."},
			  {NARRATOR, "the patents burned in the fireplace of the mountain hut. that night the snowy courts were full again."},
			  {SHADOW, "you again. you don't understand what you are doing, little blob."},
			  {HERO, "who are you?"},
			  {SHADOW, "someone who was here before the powers. before the hats. before all this noise."},
			  {PINA, "(radio) kid? i heard a voice on the radio... never mind. next stop: the city. that's where privablob's money is."}},
			 {{OPP, "case closed. you lose, plus legal fees."},
			  {PINA, "(radio) three powers, kid. when the wall goes up, don't attack. wait."}}},

			// ---------------- chapter 3: the showcase city ----------------
			{"rocco", "you're not on the list",
			 {75, 75, 80, "angry", "none", "flat", "sunglasses", "none"},
			 "Union", 60, {A::GIANT}, 10, "gym.bmp", 5,
			 {{OPP, "name?"},
			  {HERO, "i'm not on the list."},
			  {OPP, "then you don't come in. and if you try, i get bigger. much bigger."}},
			 {{OPP, "ok, ok. you're on the list now. the list of blobs who beat me."},
			  {PINA, "we're in! look at these courts. all empty, all perfect, all locked."}},
			 {{OPP, "not on the list, not on the court."},
			  {PINA, "he's big, but slow. play fast, into the corners."}}},

			{"lady like", "sponsored by privablob",
			 {255, 120, 200, "big", "none", "tongue", "blush", "party"},
			 "gintonicV9", 64, {A::JETPACK}, 11, "gym.bmp", 6,
			 {{OPP, "hi everyone! today i'm crushing a random blob, sponsored by privablob!"},
			  {OPP, "i fly with my jetpack and the followers love it. like and subscribe!"},
			  {HERO, "are you filming this?"},
			  {OPP, "always. losing on camera would be a disaster. good thing i never lose."}},
			 {{OPP, "...stop recording. stop recording!"},
			  {PINA, "too late! the video is everywhere. a hundred thousand blobs watched you win. for free."}},
			 {{OPP, "thanks for the content, random blob!"},
			  {PINA, "while she's flying she can't defend low balls."}}},

			{"premium", "the subscription",
			 {240, 200, 60, "happy", "none", "grin", "bowtie", "cap"},
			 "gintonicV9", 68, {A::HEAVY_BALL}, 11, "rooftop.bmp", 6,
			 {{OPP, "hello! i'm premium. with me the ball is light. for you, it's heavy."},
			  {OPP, "my heavy ball makes your hits weak. upgrade to premium to remove the effect!"},
			  {HERO, "no thanks."}},
			 {{OPP, "subscription... cancelled? nobody ever cancels!"},
			  {PINA, "the tycoon lives at the top of this tower. he owns every court in the city. four powers, kid."}},
			 {{OPP, "your free trial has ended."},
			  {PINA, "when the ball is heavy, hit it close to the net."}}},

			{"the tycoon", "owner of every court in town",
			 {120, 25, 45, "angry", "none", "fangs", "sunglasses", "crown"},
			 "gintonicV9", 74, {A::POWER_SHOT, A::HEAVY_BALL, A::ORBS, A::SHIELD}, 12, "rooftop.bmp", 7,
			 {{OPP, "do you know what this rooftop is worth? more than your beach, your mountain and your granny."},
			  {PINA, "hey!"},
			  {OPP, "i bought the courts, the balls, the nets. i'll buy you too. how much?"},
			  {HERO, "not for sale."},
			  {OPP, "everything is for sale. even powers. i have four: power shot, heavy ball, guardian orbs, shield."}},
			 {{OPP, "my money... it can't play volleyball."},
			  {NARRATOR, "the glass came down. the city courts opened onto the street, and the street came in to play."},
			  {SHADOW, "enough. you have come further than anyone."},
			  {SHADOW, "the director of privablob is waiting for you in orbit. beat her too, and you will meet me."},
			  {PINA, "in orbit?! kid, i hope you're not afraid of heights."}},
			 {{OPP, "see? money always wins."},
			  {PINA, "four powers, but each one needs time to recharge. count them, and strike in the silence."}}},

			// ---------------- chapter 4: the private orbit ----------------
			{"unit p-1", "court patrol drone",
			 {150, 220, 230, "dizzy", "none", "flat", "none", "none"},
			 "hyp014", 76, {A::JETPACK}, 12, "space.bmp", 7,
			 {{OPP, "intruder detected. unlicensed blob. starting removal protocol."},
			  {OPP, "jetpack: enabled. gravity: optional."}},
			 {{OPP, "error. error. the intruder... plays well. switching to fan mode."},
			  {PINA, "the antenna is next. if we shut it down, the pay-per-view goes dark."}},
			 {{OPP, "intruder removed. have a nice day."},
			  {PINA, "drones are precise, but predictable. vary your shots."}}},

			{"the antenna", "broadcaster of the pay-per-view",
			 {185, 185, 205, "big", "dot", "surprised", "glasses", "beanie"},
			 "gintonicV9", 80, {A::WALL}, 13, "space.bmp", 8,
			 {{OPP, "every match on the planet passes through me. every match has a price. every coin flies up here."},
			  {OPP, "my wall stops everything. even your hopes."}},
			 {{OPP, "signal... lost... the whole planet is watching... for free..."},
			  {PINA, "they're watching you, kid! on every beach, on every screen!"}},
			 {{OPP, "transmission continues. thank you for your money."},
			  {PINA, "the wall stands in the air: low, fast shots go under it."}}},

			{"commander gravity", "head of station security",
			 {45, 115, 65, "angry", "none", "flat", "moustache", "cap"},
			 "hyp014", 84, {A::SHIELD}, 13, "space.bmp", 8,
			 {{OPP, "halt. the director is not seeing visitors. especially visitors who free things."},
			  {OPP, "my shield saves a point. and on this station, gravity obeys me."}},
			 {{OPP, "the director... will see you now."},
			  {PINA, "this is it. the director of privablob. five powers, kid. all at once."}},
			 {{OPP, "back to your rocket."},
			  {PINA, "the shield only saves one point. win that one, then win the next."}}},

			{"the director", "ceo of privablob",
			 {200, 200, 215, "angry", "none", "flat", "glasses", "tophat"},
			 "hyp014", 90, {A::POWER_SHOT, A::NINJA, A::SHRINK, A::WALL, A::SHIELD}, 15, "space.bmp", 9,
			 {{OPP, "so you are the liberator. the one turning my business into a picnic."},
			  {HERO, "it was a picnic before you came."},
			  {OPP, "it was chaos before i came. a free game is worth nothing. i gave it a price, so i gave it value."},
			  {OPP, "power shot, a clone, shrink, wall, shield. five powers. this is what value looks like."},
			  {PINA, "and this is what a free blob looks like. go!"}},
			 {{OPP, "this... was not in the business plan."},
			  {NARRATOR, "the station went silent. on every screen of the planet appeared a single message: free match, everyone welcome."},
			  {OPP, "you think you've won? i only ran privablob. the one who founded it is the one you should fear."}},
			 {{OPP, "value wins. always."},
			  {PINA, "five powers, five recharges. when she has used them, she's just a blob. that's your moment."}}},

			// ---------------- final: the first beach ----------------------
			// the classic blob of blobby volley 2: red, faceless, no powers
			{"the emperor", "founder of privablob",
			 {255, 0, 0, "none", "none", "none", "none", "none"},
			 "hyp014", 95, {}, 15, FINAL_BACKGROUND, 10,
			 {{OPP, "do you know who i am? i was here when blobby volley was two blobs, a ball and a net. nothing else."},
			  {OPP, "i was the emperor of this game. then came the powers. hats. jetpacks. crowns. noise."},
			  {OPP, "i founded privablob to lock the game away. if i couldn't keep it pure, at least nobody would ruin it."},
			  {HERO, "you didn't protect it. you locked it up."},
			  {OPP, "then prove me wrong. on my court, with my rules: no powers. just you, me and the ball."},
			  {PINA, "kid... this is the real game. play it like on the very first day."}},
			 {{OPP, "...ha. ha ha. it's been years since anyone beat me on this sand."},
			  {OPP, "you showed me that the game is truly alive, and in safe hands. maybe it was never in danger. maybe i was."},
			  {OPP, "privablob is dissolved. the courts belong to everyone: the beaches, the mountains, the cities. even the orbit."}},
			 {{OPP, "pure blobby volley. no tricks. that is why it is hard."},
			  {PINA, "no powers to blame, no powers to save you. just timing. you can do it."}}},
		};
		return m;
	}
}

namespace
{
	/// ng+: the next stronger bot script
	const char* strongerScript(const char* script)
	{
		const std::string s = script;
		return s == "reduced" ? "com_11" : s == "com_11" ? "Union" : s == "Union" ? "gintonicV9" : "hyp014";
	}

	/* The ng+ versions: +20 skill (100 at most) and the next bot script, best
	   of three sets of two thirds of the points (5 at least), the same powers.
	   The rivals are free blobs now and want their rematch; the emperor is a
	   friend now: on his own beach, at full skill, without powers and without
	   transforming (LocalGameState), only the purest game he has. */
	const std::vector<Match>& plusList()
	{
		static const std::vector<Match> m = [] {
			// what each rival says before its rematch, in the order of the story
			static const char* const pre[] = {
				"no ticket needed anymore. but the emperor says you want a harder game. two sets. after you.",
				"whistle! swimming is allowed now. losing to you again is not. i have been training.",
				"the shade is free now. the rematch is not: it costs you two sets.",
				"ice cream after the match. first i want my rematch. no fee, only pride.",
				"form 0003: request for a rematch. approved, stamped and signed. by me.",
				"new clause: best of three. i wrote it small, but you agreed again.",
				"the mountain is open to everyone now. so i can finally go all out.",
				"one page of rules, and none of them says you win twice. objection sustained.",
				"you are on the list. first name on it. now show me why.",
				"we are live! the rematch everyone asked for. this time i keep the camera on.",
				"everything is free now. even my best game. you get it at no extra cost.",
				"i cannot buy this match. good. i want to earn it.",
				"fan mode: off. rematch protocol: on. difficulty: raised.",
				"the whole planet is watching for free. do not disappoint the audience.",
				"no orders this time. i am here because i like this game. on guard.",
				"no business plan today. only practice. i have had a lot of it.",
			};
			static const char* const win[] = {
				"stronger again. go on, the next one is waiting for you.",
				"two sets, fair and square. i will keep training.",
				"ha. the emperor was right about you.",
			};
			static const char* const lose[] = {
				"one more for me. come back when you are ready.",
				"the rematch is mine. do not take too long to try again.",
				"almost. almost does not win a set.",
			};
			std::vector<Match> v = list();
			const int last = (int)v.size() - 1;
			for (int i = 0; i <= last; ++i)
			{
				Match& x = v[i];
				x.skill = std::min(100, x.skill + 20);
				x.script = strongerScript(x.script);
				x.points = std::max(5, (x.points * 2 + 1) / 3);
				x.sets = 2;
				x.threat = std::min(10, x.threat + 2);
				if (i == last)
					break;
				x.pre = {{OPP, pre[i]}};
				x.win = {{OPP, win[i % 3]}};
				x.lose = {{OPP, lose[i % 3]}};
			}
			// the emperor: a friend now. On his own beach, his own red and size,
			// at full skill, no powers and no transformation
			Match& e = v[last];
			e.skill = 100;
			e.arena = FINAL_BACKGROUND;
			e.title = "your friend, at his best";
			e.pre = {
				{OPP, "all of them again, and stronger. they told me you played as if it were a game. good. it is one."},
				{PINA, "look, kid. no fences, no crowd, no screens. just like the very first day."},
				{OPP, "last time, on this sand, i turned into something dark. i called it evolution. it was fear."},
				{OPP, "today there is nothing to guard and nothing to prove. no transformation, no powers. only the best game i have left."},
				{HERO, "just you, me and the ball."},
				{OPP, "two sets, friend. and do not dare to let me win."}};
			e.win = {
				{OPP, "...two sets. and i played the best blobby volley of my life. thank you for that."},
				{OPP, "forty years i kept this beach. now i know it has a better keeper."},
				{OPP, "take this: the mark of the emperor. it is not a crown. it is a promise to keep the game open to everyone."}};
			e.lose = {
				{OPP, "ha! the old red blob still has a few points in him. breathe, laugh, and come again, friend."},
				{PINA, "he never rushes and never guesses. wait for the ball he cannot reach, then put it there."}};
			return v;
		}();
		return m;
	}

	/// the ng++ dark self and granny pina, built on the emperor's match
	Match mirrorMatch();
	Match pinaMatch();

	/* The ng++ versions ("trust"): the rivals two script steps above the
	   story, +30 skill (100 at most), the same powers, best of five sets of
	   two thirds of the points (5 at least) and a short fifth (half of them,
	   4 at least); the player has no powers at all (heroPowers). Then the
	   final in three acts: the emperor (a friend, no powers, no
	   transformation), the dark self as a pure mirror (nobody has powers) and
	   granny pina. */
	std::vector<Match>& ppListMutable()
	{
		static std::vector<Match> m = [] {
			// what each rival says before its match: the planet saw the champion
			// turn dark on the first beach, and they keep their powers until they
			// trust him again
			static const char* const pre[] = {
				"i saw what came out of you on that beach. no powers, or no match.",
				"whistle! i watched the broadcast. a black thing with your face. your hands stay empty. my power stays with me.",
				"i rent shade, and you brought the darkest shade i ever saw. my wall stays up. your powers stay down.",
				"i sell ice cream to kids now. then i saw you on every screen, black as tar. two powers for me, none for you. that is the toll.",
				"form 0004: permit to play without powers. i stamped it myself. you sign, i keep my shot.",
				"new clause, in very small letters: the champion plays bare-handed until we trust him again. you agreed by breathing.",
				"up here we saw it from far away: a black cloud on the first beach. my aura stays on. yours, the dark one, goes off.",
				"objection: the champion is a danger to the game. motion: he plays without powers. motion granted. by me.",
				"you are not on the list. not since that broadcast. earn your name back, without powers.",
				"my followers ask one thing: is the champion still the champion? we are live. show them, no powers.",
				"your subscription to trust: cancelled. renew it bare-handed, one point at a time.",
				"i cannot buy trust. you cannot either. earn it, bare-handed.",
				"threat detected: champion, dark variant. protocol: you, no powers. me, all of mine.",
				"the whole planet saw the dark come out of you, live. now the whole planet watches again. no powers, no cuts.",
				"station security. last time you came up here you were a hero. now i am not sure what you are. hands empty, champion.",
				"five powers for me, none for you. that is the price of what we saw.",
			};
			// and after the win, the trust it gives back
			static const char* const win[] = {
				"...ok. you are still the one who opened my gate.",
				"you played clean. lifeguard's honour: you can swim here anytime.",
				"the shade around you is thinner already. fine. i trust you. a little.",
				"no powers, and you still beat both of mine. keep the change, champion. you have paid.",
				"approved. the dark you carry is not in any of my forms. maybe it never was.",
				"clause fulfilled. i will write a new one: trust restored. in big letters, this time.",
				"the cloud is smaller. i will tell the peaks you came up clean.",
				"objection withdrawn. the court finds you... still yourself. adjourned.",
				"your name is back on the list. first line. like before.",
				"chat is going wild. they trust you again. and so do i.",
				"subscription renewed. lifetime plan. no charge.",
				"i have seen fortunes made and lost. this one you earned. keep it.",
				"threat level: lowered. scanning... the champion. original version.",
				"the ratings say it: they believe in you again. i am turning off the alarm.",
				"you came down to earth and stayed there. welcome back aboard.",
				"value... you showed me what it really is. again.",
			};
			static const char* const lose[] = {
				"not yet. i cannot trust you yet.",
				"the dark is still there. i can see it. try again.",
				"without powers you are just a blob. maybe that is the point. come back.",
			};
			std::vector<Match> v = list();
			const int last = (int)v.size() - 1;   // the emperor
			for (int i = 0; i <= last; ++i)
			{
				Match& x = v[i];
				x.skill = std::min(100, x.skill + 30);
				x.script = strongerScript(strongerScript(x.script));
				// stamp opens the peaks: one step more, else he was the toll
				// collector again (the same script, two skill points apart)
				if (std::string(x.name) == "stamp")
					x.script = strongerScript(x.script);
				x.points = std::max(5, (x.points * 2 + 1) / 3);
				x.sets = 3;
				x.decidingPoints = std::max(4, (x.points + 1) / 2);
				x.threat = std::min(10, x.threat + 4);
				if (i == last)
					break;
				x.pre = {{OPP, pre[i]}};
				x.win = {{OPP, win[i]}};
				x.lose = {{OPP, lose[i % 3]}};
			}
			// the first act: the emperor, a friend, as in the ng+ final
			Match& e = v[last];
			e.skill = 100;
			e.arena = FINAL_BACKGROUND;
			e.title = "the one who knows the dark";
			e.pre = {
				{OPP, "you came back to the first beach with the dark still on you. good: so did i, forty years ago."},
				{PINA, "he never told you, did he? back then he did not come back alone. someone played him every evening."},
				{OPP, "show me how it ends this time. no powers, no transformation. three sets, friend."}};
			e.win = {
				{OPP, "almost gone. almost."},
				{OPP, "the last of it is not mine to take. it is waiting for you over there, in the dark."}};
			e.lose = {
				{OPP, "the shadow on you still plays your weak side. play it back, friend."},
				{PINA, "he never rushes and never guesses. wait for the ball he cannot reach, then put it there."}};
			v.push_back(mirrorMatch());
			v.push_back(pinaMatch());
			return v;
		}();
		return m;
	}

	const std::vector<Match>& ppList()
	{
		return ppListMutable();
	}

	/// mode(): -1 not read yet (config.xml), else (int)Mode
	int& modeFlag()
	{
		static int f = -1;
		return f;
	}

	int clampProgress(int p, int n)
	{
		return p < 0 ? 0 : (p > n ? n : p);
	}

	int clampProgress(int p)
	{
		return clampProgress(p, (int)list().size());
	}
}

const std::vector<Match>& matches()
{
	switch (mode())
	{
		case Mode::PLUS: return plusList();
		case Mode::PLUSPLUS: return ppList();
		default: return list();
	}
}

const std::vector<Match>& baseMatches()
{
	return list();
}

namespace
{
	const std::vector<Chapter>& baseChapters();
}

const std::vector<Chapter>& chapters()
{
	if (!ngPlusPlus())
		return baseChapters();
	// the ng++: its final has three matches (the emperor, the dark self, pina)
	static const std::vector<Chapter> pp = [] {
		std::vector<Chapter> c = baseChapters();
		c.back().count = (int)ppList().size() - c.back().first;
		return c;
	}();
	return pp;
}

namespace
{
const std::vector<Chapter>& baseChapters()
{
	static const std::vector<Chapter> c = {
		{"the fenced beach", 0, 4,
		 {{CARD, "chapter 1: the fenced beach"},
		  {NARRATOR, "privablob fenced off the beach overnight. turnstiles at the gate, a price on every touch."},
		  {PINA, "start with the turnstile at the gate. beat him and the gate is ours."}},
		 false},
		{"the patent peaks", 4, 4,
		 {{CARD, "chapter 2: the patent peaks"},
		  {NARRATOR, "in the mountains, privablob has patented every move. the jump. the dig. the smash."},
		  {NARRATOR, "whoever plays without a license gets fined. nobody plays anymore."},
		  {PINA, "(radio) i'm too old for the climb, kid. but i'll be on the radio. go show them a move they can't patent."}},
		 false},
		{"the showcase city", 8, 4,
		 {{CARD, "chapter 3: the showcase city"},
		  {NARRATOR, "in the city the courts are behind glass. people watch the games from the street, paying by the minute."},
		  {NARRATOR, "only privablob members may play. everyone else can only look at the ball through the window."},
		  {PINA, "i took the bus! i had to see this with my own eyes. kid, let's break some glass. figuratively."}},
		 false},
		{"the private orbit", 12, 4,
		 {{CARD, "chapter 4: the private orbit"},
		  {NARRATOR, "privablob's last fortress is a space station. from up there it broadcasts every match on the planet, pay-per-view."},
		  {NARRATOR, "if the station falls, blobby volley will be free everywhere."},
		  {PINA, "i got us a ride on a cargo rocket. it smells of fish. focus, kid: this is the hardest part."}},
		 false},
		{"the first beach", 16, 1,
		 {{CARD, "final: the first beach"},
		  {NARRATOR, "a small beach with palms and bare rock, worn smooth by the tide. a net, a ball, no crowd at all. the very first court."},
		  {NARRATOR, "on the other side of the net a red blob is waiting. no hat, no glasses, no powers. nothing at all."}},
		 true},
	};
	return c;
}
}

const std::vector<Line>& prologue()
{
	static const std::vector<Line> l = {
		{NARRATOR, "once upon a time every beach had a net, a ball and two blobs. anyone could play. it was free."},
		{NARRATOR, "then came privablob. fences, turnstiles, tickets. fun is for those who can afford it, they said."},
		{PINA, "kid! over here! they fenced off my court this morning. forty years i kept that net up for everyone."},
		{PINA, "now the beach is theirs, they say. a ball costs a coin, a jump costs two. a smash? members only."},
		{HERO, "nobody can own a game."},
		{PINA, "they can, if nobody beats them at it. privablob's henchmen play for money. you play for fun. that's your edge."},
	};
	return l;
}

const std::vector<Line>& epilogue()
{
	static const std::vector<Line> l = {
		{NARRATOR, "and so blobby volley became free again."},
		{NARRATOR, "the toll collector sells ice cream on the beach now. at fair prices."},
		{NARRATOR, "counsel redtape wrote the rules of the new beach tournament. they fit on a single page."},
		{NARRATOR, "lady like streams the free matches. rocco lets everyone in."},
		{NARRATOR, "and on the first beach, every evening, an old red blob plays with the kids. he still never uses powers."},
		{PINA, "you know, kid, you're the champion now. what will you do?"},
		{HERO, "play. for free."},
		{CARD, "the end"},
		{CARD, "unlocked: the classic background!"},   // see filterBackgrounds()
	};
	return l;
}

int chapterOf(int match)
{
	const auto& c = chapters();
	for (int i = 0; i < (int)c.size(); ++i)
		if (match >= c[i].first && match < c[i].first + c[i].count)
			return i;
	return (int)c.size() - 1;
}

bool isBoss(int match)
{
	const Chapter& c = chapters().at(chapterOf(match));
	return match == c.first + c.count - 1;
}

const Look& pinaLook()
{
	static const Look l = {250, 170, 200, "happy", "none", "smile", "glasses", "none"};
	return l;
}

const Look& shadowLook()
{
	static const Look l = {18, 18, 28, "none", "none", "none", "none", "none"};
	return l;
}

const char* pinaName()
{
	return "granny pina";
}

const Look& awakenedEmperorLook()
{
	static const Look l = {120, 6, 22, "none", "none", "fangs", "none", "none"};
	return l;
}

const char* awakeningLine()
{
	return "if purity cannot break you... then i shall embrace evolution itself to crush you once and for all!";
}

const std::vector<Line>& emperorAwakeningLines()
{
	static const std::vector<Line> l = {
		{OPP, "enough games. you wanted the real blobby volley? then look at what it has become."},
		{OPP, awakeningLine()},
		{OPP, "twenty points now, not fifteen. let's see how far purity gets you."},
	};
	return l;
}

const std::vector<Line>& heroAwakeningLines()
{
	static const std::vector<Line> l = {
		{HERO, "the game evolves with those who love it. i will not let you destroy it!"},
		{PINA, "kid! your power shines with every colour and changes every time. use it, or stack it and fire it with the next one!"},
	};
	return l;
}

const char* fightLine()
{
	return "fight!";
}

const std::vector<Line>& awakenedEmperorLose()
{
	static const std::vector<Line> l = {
		{OPP, "behold the true power of evolution! your purity was never going to match me."},
		{PINA, "he discarded everything he stood for... and he's terrifying. breathe, kid. we can still bring him down."}
	};
	return l;
}

bool isFinal(int match)
{
	return match == (int)matches().size() - 1;
}

std::vector<std::string> parts(const Look& look, int side)
{
	UserConfig c;
	const std::pair<const char*, const char*> list[] = {
		{"eyes", look.eyes}, {"nose", look.nose}, {"mouth", look.mouth}, {"extra", look.extra}, {"hat", look.hat}};
	for (const auto& p : list)
		c.setString(BlobParts::configKey(side, p.first), p.second);
	return BlobParts::fromConfig(c, side);
}

int baseProgress()
{
	UserConfig c;
	c.loadFile("config.xml");
	return clampProgress(c.getInteger(CONFIG_PROGRESS, 0));
}

void setBaseProgress(int won)
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setInteger(CONFIG_PROGRESS, won);
	// a restart does not take the classic background back
	if (won >= (int)list().size())
		c.setBool("story_completed", true);
	c.saveFile("config.xml");
}

int progress()
{
	if (mode() == Mode::STORY)
		return baseProgress();
	UserConfig c;
	c.loadFile("config.xml");
	if (mode() == Mode::PLUSPLUS)
		return clampProgress(c.getInteger(CONFIG_NGPP_PROGRESS, 0), (int)ppList().size());
	return clampProgress(c.getInteger(CONFIG_NGPLUS_PROGRESS, 0));
}

void setProgress(int won)
{
	if (mode() == Mode::STORY)
	{
		setBaseProgress(won);
		return;
	}
	UserConfig c;
	c.loadFile("config.xml");
	// its reward stays, like the one of the story
	if (mode() == Mode::PLUSPLUS)
	{
		c.setInteger(CONFIG_NGPP_PROGRESS, won);
		if (won >= (int)ppList().size())
			c.setBool(CONFIG_NGPP_COMPLETED, true);
	}
	else
	{
		c.setInteger(CONFIG_NGPLUS_PROGRESS, won);
		if (won >= (int)list().size())
			c.setBool(CONFIG_NGPLUS_COMPLETED, true);
	}
	c.saveFile("config.xml");
}

Mode mode()
{
	int& f = modeFlag();
	if (f < 0)
	{
		f = (int)Mode::STORY;
		try
		{
			UserConfig c;
			c.loadFile("config.xml");
			if (c.getBool(CONFIG_NGPP, false) && c.getBool(CONFIG_NGPP_STARTED, false))
				f = (int)Mode::PLUSPLUS;
			else if (c.getBool(CONFIG_NGPLUS, false) && c.getBool(CONFIG_NGPLUS_STARTED, false))
				f = (int)Mode::PLUS;
		}
		catch (...)
		{
			// no config (tools): the story as it is
		}
	}
	return (Mode)f;
}

void setMode(Mode m)
{
	UserConfig c;
	c.loadFile("config.xml");
	if (m == Mode::PLUS && !c.getBool(CONFIG_NGPLUS_STARTED, false))
		m = Mode::STORY;
	if (m == Mode::PLUSPLUS && !c.getBool(CONFIG_NGPP_STARTED, false))
		m = Mode::STORY;
	c.setBool(CONFIG_NGPLUS, m == Mode::PLUS);
	c.setBool(CONFIG_NGPP, m == Mode::PLUSPLUS);
	c.saveFile("config.xml");
	modeFlag() = (int)m;
	if (m == Mode::PLUSPLUS)
		refreshHeroLook();
}

void overrideMode(Mode m)
{
	modeFlag() = (int)m;
}

bool ngPlus()
{
	return mode() == Mode::PLUS;
}

void setNgPlus(bool on)
{
	setMode(on ? Mode::PLUS : Mode::STORY);
}

bool ngPlusStarted()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_NGPLUS_STARTED, false);
}

void startNgPlus()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_NGPLUS_STARTED, true);
	c.setBool(CONFIG_NGPLUS, true);
	c.setBool(CONFIG_NGPP, false);
	c.saveFile("config.xml");
	modeFlag() = (int)Mode::PLUS;
}

bool ngPlusCompleted()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_NGPLUS_COMPLETED, false);
}

const std::vector<Line>& ngPlusIntro()
{
	static const std::vector<Line> l = {
		{OPP, "you again. you freed the game, and still every evening you come back to this sand. like me."},
		{OPP, "so you want to get even better, eh? then let an old friend give you a real challenge."},
		{OPP, "every rival once more, and stronger: they asked for their rematch and i trained them myself. two sets to win, every time."},
		{OPP, "and at the end, me. not the dark thing you fought last time: only me, at my very best. i will not hold back."},
		{HERO, "good. neither will i."},
	};
	return l;
}

const std::vector<Line>& ngPlusEpilogue()
{
	static const std::vector<Line> l = {
		{NARRATOR, "and so the champion became something more: the one the emperor calls his friend, and his equal."},
		// ("ng+ complete" only after the dark self: darkSelfWin)
		{CARD, "unlocked: the dark beach!"},   // see filterBackgrounds() (his aura: his last stand)
	};
	return l;
}

bool auraOn(const IUserConfigReader& config, int side)
{
	return emperorAuraUnlocked() && config.getBool(std::string(side == 0 ? "left" : "right") + "_blobby_aura", false);
}

bool completed()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool("story_completed", false) || c.getInteger(CONFIG_PROGRESS, 0) >= (int)list().size();
}

void filterBackgrounds(std::vector<std::string>& list)
{
	if (!completed())
	{
		list.erase(std::remove(list.begin(), list.end(), std::string(CLASSIC_BACKGROUND)), list.end());
		list.erase(std::remove(list.begin(), list.end(), std::string(FINAL_BACKGROUND)), list.end());
	}
	// the arena of the transformed emperor: the reward of the ng+
	if (!ngPlusCompleted())
		list.erase(std::remove(list.begin(), list.end(), std::string(AWAKENED_BACKGROUND)), list.end());
}

}

namespace Story
{

bool glowOn(const IUserConfigReader& config, int side)
{
	return completed() && config.getBool(std::string(side == 0 ? "left" : "right") + "_blobby_glow", false);
}

Color glowColor(const Color& blob)
{
	// halfway to white, so even a dark blob shines
	return Color((blob.r + 255) / 2, (blob.g + 255) / 2, (blob.b + 255) / 2);
}

}

namespace Story
{

int finalChapter()
{
	const auto& c = chapters();
	for (int i = 0; i < (int)c.size(); ++i)
		if (c[i].final)
			return i;
	return (int)c.size() - 1;
}

bool finalVisible()
{
	// the ng+ and the ng++ hide nothing: the player knows who waits at the end
	return replay() || progress() >= chapters().at(finalChapter()).first;
}

const std::vector<Line>& finalRevealLines()
{
	static const std::vector<Line> l = {
		{HERO, "pina! the station is down. it's over. blobby volley is free!"},
		{PINA, "(radio) kid... wait. the signal. every screen on the planet is... flickering."},
		{GLITCH, ""},
		{SHADOW, "free. free. free. how many times can you say a word before it means nothing?"},
		{SHADOW, "fences, patents, glass, a station in the sky. you broke all of it. and you call that a victory."},
		{SHADOW, "it was a tour, little blob. a tour of everything i built."},
		{HERO, "show yourself!"},
		{SHADOW, "you will see me. where it all began. the first beach. two blobs, a ball, a net. nothing else."},
		{SHADOW, "come alone. no power will save you there. we end this once and for all."},
		{PINA, "(radio) kid? kid! the signal is gone... and so is the voice. i know that beach. i haven't been there in forty years."},
	};
	return l;
}

bool revealDue(int match)
{
	const Chapter& f = chapters().at(finalChapter());
	if (replay() || match != f.first - 1 || progress() > f.first)
		return false;   // not the last boss, or the final already played
	UserConfig config;
	config.loadFile("config.xml");
	return !config.getBool(CONFIG_FINAL_REVEALED, false);
}

void setRevealed()
{
	UserConfig config;
	config.loadFile("config.xml");
	config.setBool(CONFIG_FINAL_REVEALED, true);
	config.saveFile("config.xml");
}

}

namespace Story
{

bool darkSelfUnlocked()
{
	return ngPlusCompleted();
}

bool darkSelfBeaten()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_DARKSELF_BEATEN, false);
}

void setDarkSelfBeaten()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_DARKSELF_BEATEN, true);
	c.saveFile("config.xml");
}

namespace
{
	/// a stable const char* for a part name read from the config (Look keeps pointers)
	const char* intern(const std::string& s)
	{
		static std::set<std::string> names;
		return names.insert(s).first->c_str();
	}
}

Look heroLook()
{
	UserConfig c;
	try
	{
		c.loadFile("config.xml");
	}
	catch (...)
	{
		// no config (tools: matchbench --run ng++): the defaults
	}
	Look l;
	l.r = c.getInteger("left_blobby_color_r", 0);
	l.g = c.getInteger("left_blobby_color_g", 0);
	l.b = c.getInteger("left_blobby_color_b", 255);
	l.eyes = intern(c.getString(BlobParts::configKey(LEFT_PLAYER, "eyes"), BlobParts::defaultFor("eyes")));
	l.nose = intern(c.getString(BlobParts::configKey(LEFT_PLAYER, "nose"), BlobParts::defaultFor("nose")));
	l.mouth = intern(c.getString(BlobParts::configKey(LEFT_PLAYER, "mouth"), BlobParts::defaultFor("mouth")));
	l.extra = intern(c.getString(BlobParts::configKey(LEFT_PLAYER, "extra"), BlobParts::defaultFor("extra")));
	l.hat = intern(c.getString(BlobParts::configKey(LEFT_PLAYER, "hat"), BlobParts::defaultFor("hat")));
	return l;
}

Match darkSelfMatch()
{
	Match m = baseMatches().back();   // the final as the template (texts replaced below)
	m.name = DARK_SELF_NAME;
	m.title = "everything you could become";
	m.look = heroLook();   // identical to the hero, colour too: only its aura and eyes tell them apart
	m.script = "darkself";
	// not a machine: now and then a ball misread, a step late (the skill layer)
	m.skill = 94;
	// slot 0 the ninja (the clone), timed like the rest now; 1 to 3 wild (DarkSelfPowers decides them)
	m.powers = {Ability::NINJA, Ability::POWER_SHOT, Ability::SHIELD, Ability::WALL};
	m.points = DARK_SELF_POINTS;
	m.arena = VOID_BACKGROUND;   // the cinematic starts on the first beach (LocalGameState::startDarkScene)
	m.threat = 10;
	m.sets = 2;
	m.pre = darkSelfBoast();
	m.win = darkSelfWin();
	m.lose = darkSelfLose();
	return m;
}

const std::vector<Line>& darkSelfBoast()
{
	static const std::vector<Line> l = {
		{EMPEROR, "the mark is yours. wear it with care, champion. it is heavier than it looks."},
		{HERO, "heavier? it feels light. i beat the toll collector, the director, privablob. and you. twice."},
		{HERO, "look at me, emperor. we are the real blobby volley now. not you, not your first beach. me."},
		{EMPEROR, "careful. those are my words, forty years ago. right before i locked the game away."},
		{HERO, "i am nothing like you. i am... more. the game answers to me now. it... it..."},
	};
	return l;
}

const std::vector<Line>& darkSelfScream()
{
	static const std::vector<Line> l = {
		{HERO, "aaargh! what is... happening... it burns... get out of me!"},
	};
	return l;
}

const std::vector<Line>& darkSelfTalk()
{
	static const std::vector<Line> l = {
		{OPP, "out? i have always been here. every win fed me. every time you said: me."},
		{HERO, "...that is me?"},
		{OPP, "the part of you that wants to own the game. the part that would build fences of its own."},
		{HERO, "emperor... help me. please."},
		{EMPEROR, "no, champion. this is your battle, and only yours. i will not step onto that court."},
		{EMPEROR, "i lost to my own dark self forty years ago. you can still win. now i leave you alone with it."},
		{OPP, "two sets. my shadow never leaves me, and my powers change every time. beat yourself, if you can."},
	};
	return l;
}

const std::vector<Line>& darkSelfWin()
{
	static const std::vector<Line> l = {
		{OPP, "you beat... yourself. there is nowhere left for me to go."},
		{HERO, "there is. come back. not to lead me: to remind me."},
		{MERGE, ""},
		{NARRATOR, "the dark self flows back into the champion like a tide going home. the beach is light again."},
		{HERO, "no fences. not even mine. let's play."},
		{CARD, "the dark self is beaten"},
		{CARD, "ng+ complete"},
		{CARD, "unlocked: the dark aura!"},   // see darkAuraOn()
	};
	return l;
}

const std::vector<Line>& darkSelfLose()
{
	static const std::vector<Line> l = {
		{OPP, "see? the game answers to me."},
		{OPP, "and now, so do you. we were never two."},
		{MERGE, ""},
		{HERO, "...yes. the game answers to me now. only to me."},
		{NARRATOR, "the champion is gone. on the first beach a blob plays alone, and nobody dares to cross the net."},
	};
	return l;
}

bool darkAuraOn(const IUserConfigReader& config, int side)
{
	return darkSelfBeaten() && config.getBool(std::string(side == 0 ? "left" : "right") + "_blobby_darkaura", false);
}

}

namespace Story
{

void suspend(const Suspended& s)
{
	std::ostringstream out;
	out << "4 " << (int)s.mode << ' ' << s.match << ' ' << s.sets[0] << ' ' << s.sets[1] << ' ' << s.score[0] << ' ' << s.score[1] << ' '
	    << s.server << ' ' << s.timeMs << ' ' << s.ability << ' ' << s.setScores.size();
	for (const auto& p : s.setScores)
		out << ' ' << p.first << ' ' << p.second;
	for (int k = 0; k < 3; ++k)
		out << ' ' << s.botServeTries[k] << ' ' << s.botServeWins[k];
	UserConfig c;
	c.loadFile("config.xml");
	c.setString(CONFIG_SUSPENDED, out.str());
	c.saveFile("config.xml");
}

bool suspended(Suspended& s)
{
	UserConfig c;
	c.loadFile("config.xml");
	std::istringstream in(c.getString(CONFIG_SUSPENDED, ""));
	int version = 0;
	std::size_t sets = 0;
	Suspended r;
	r.ability = -1;
	if (!(in >> version))
		return false;
	if (version == 1)
	{
		if (!(in >> r.match >> r.sets[0] >> r.sets[1] >> r.score[0] >> r.score[1] >> r.server >> r.timeMs >> sets)
		    || sets > 16)
			return false;
	}
	else if (version >= 2 && version <= 4)
	{
		int m = (int)Mode::PLUS;
		if (version == 4 && (!(in >> m) || m < (int)Mode::PLUS || m > (int)Mode::PLUSPLUS))
			return false;
		r.mode = (Mode)m;
		if (!(in >> r.match >> r.sets[0] >> r.sets[1] >> r.score[0] >> r.score[1] >> r.server >> r.timeMs >> r.ability >> sets)
		    || sets > 16)
			return false;
	}
	else
	{
		return false;
	}
	for (std::size_t i = 0; i < sets; ++i)
	{
		std::pair<int, int> p;
		if (!(in >> p.first >> p.second))
			return false;
		r.setScores.push_back(p);
	}
	if (version >= 3)
	{
		for (int k = 0; k < 3; ++k)
			if (!(in >> r.botServeTries[k] >> r.botServeWins[k]))
				return false;
	}
	const int n = (int)(r.mode == Mode::PLUSPLUS ? ppList() : list()).size();
	if (r.match != SUSPENDED_DARK_SELF && r.match != SUSPENDED_LAST_STAND && (r.match < 0 || r.match >= n))
		return false;
	s = r;
	return true;
}

bool suspendedFor(int match, Suspended& s)
{
	Suspended r;
	if (!suspended(r) || r.match != match)
		return false;
	if (match >= 0 && r.mode != mode())
		return false;   // a match of another run: not on this map
	s = r;
	return true;
}

void clearSuspended()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setString(CONFIG_SUSPENDED, "");
	c.saveFile("config.xml");
}

}

namespace Story
{

bool emperorAuraUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_EMPEROR_AURA, false);
}

void setEmperorAuraUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_EMPEROR_AURA, true);
	c.saveFile("config.xml");
}

bool lastStandUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_LAST_STAND_UNLOCKED, false) || c.getBool(CONFIG_EMPEROR_AURA, false);
}

void setLastStandUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_LAST_STAND_UNLOCKED, true);
	c.saveFile("config.xml");
}

const std::vector<Ability>& emperorPowers()
{
	static const std::vector<Ability> p = {Ability::POWER_SHOT, Ability::NINJA, Ability::SHRINK, Ability::WALL,
	                                       Ability::SHIELD};
	return p;
}

const std::vector<Line>& lastStandOffer()
{
	static const std::vector<Line> l = {
		{EMPEROR, "nooooooo!"},
		{EMPEROR, "not him. not like me. i will not watch the darkness swallow another champion."},
		{EMPEROR, "only one blob on this beach knows that darkness from the inside. me, at my worst."},
		{EMPEROR, "player, lend me your hands. take my transformed body and my five powers, and face it."},
	};
	return l;
}

// (in these two the emperor is on the left, where the player was: he
// speaks as HERO, LocalGameState names him)
const std::vector<Line>& lastStandWin()
{
	static const std::vector<Line> l = {
		{NARRATOR, "the last point falls. the dark self shudders, and the darkness tears apart like smoke in the wind."},
		{DISSOLVE, ""},
		{CHAMPION, "emperor... it's me. you brought me back, if only for a moment."},
		{CHAMPION, "thank you. keep the courts open for everyone, will you? goodbye."},
		{FADE, ""},
		{HERO, "it is over. the beach is quiet again."},
		{HERO, "i won. with powers, with rage, with everything i swore to keep away from this game."},
		{HERO, "and the champion is gone with it."},
		{HERO, "...was this the game i wanted?"},
		{CARD, "the emperor's last stand"},
		{CARD, "unlocked: the emperor's aura!"},   // see emperorAuraUnlocked()
	};
	return l;
}

const std::vector<Line>& lastStandLose()
{
	static const std::vector<Line> l = {
		{OPP, "even you. even the one who built the fences."},
		{HERO, "forgive me... champion... i could not..."},
		{FALL, ""},
		{NARRATOR, "the dark self stands alone on the first beach. no ball crosses the net anymore. nobody plays."},
		{CARD, "total defeat"},
	};
	return l;
}

}

namespace Story
{

namespace
{
	Match mirrorMatch()
	{
		// the dark self once more, the last veil of the dark: no clone, no
		// powers on either side, the player's own look (refreshHeroLook)
		Match m = darkSelfMatch();
		m.title = "the last veil";
		m.powers = {};
		m.points = std::max(5, (DARK_SELF_POINTS * 2 + 1) / 3);
		m.sets = 3;
		m.decidingPoints = std::max(4, (m.points + 1) / 2);
		m.pre = {
			{OPP, "back again. but look at me: no clone. no powers. no excuses."},
			{OPP, "just you, and what you did with them."},
			{HERO, "i am not here to beat you. i am here to take you home. for good."}};
		m.win = {
			{OPP, "no powers... and you still won. there is nothing left of me to feed."},
			{HERO, "then do not feed. shine."},
			{NARRATOR, "the last veil of dark burns away, and where it burned there is light: white, quiet, cold as the morning."},
			{CARD, "unlocked: the divine aura!"},   // see divineAuraOn()
			{PINA, "kid... i have seen that light only once before. come to the first beach. it is my turn."}};
		m.lose = {
			{OPP, "a mirror never loses. it just waits."},
			{PINA, "it plays exactly like you. so stop playing like you. surprise yourself."}};
		return m;
	}

	Match pinaMatch()
	{
		// the true final: granny pina, who never played in the whole story
		Match m = baseMatches().back();
		m.name = "granny pina";
		m.title = "champion of the first beach, forty years ago";
		m.look = pinaLook();
		m.script = "hyp014";
		m.skill = 100;
		m.powers = {};
		m.points = 10;
		m.sets = 3;
		m.decidingPoints = 5;
		m.arena = FINAL_BACKGROUND;
		m.threat = 10;
		m.pre = {
			{OPP, "i have not been there in forty years, i told you once. that was not the whole truth."},
			{OPP, "forty years ago i was the champion of this beach. and every evening a red blob crossed the net to lose to me."},
			{EMPEROR, "and to win, once or twice. she taught me everything. then the dark took me, and she put her net away."},
			{OPP, "i watched you fall, kid. i watched the whole planet watch. now show an old woman you are still you."},
			{HERO, "no powers, no dark. just the game."},
			{OPP, "three sets. and don't you dare let me win."}};
		m.win = {
			{OPP, "ha! my knees... forty years, and i still love this game. thank you, kid."},
			{OPP, "you know what trust is? this: a net, a ball, and someone you are glad to see on the other side."}};
		m.lose = {
			{OPP, "the old granny still has a few tricks. again, kid. as many times as you want."},
			{EMPEROR, "she always plays the ball you did not expect. i lost to her for ten years. you have time."}};
		return m;
	}
}

bool ngPlusPlus()
{
	return mode() == Mode::PLUSPLUS;
}

bool ngPlusPlusUnlocked()
{
	return darkSelfBeaten();
}

bool ngPlusPlusStarted()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_NGPP_STARTED, false);
}

void startNgPlusPlus()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_NGPP_STARTED, true);
	c.setBool(CONFIG_NGPP, true);
	c.setBool(CONFIG_NGPLUS, false);
	c.saveFile("config.xml");
	modeFlag() = (int)Mode::PLUSPLUS;
	refreshHeroLook();
}

bool ngPlusPlusCompleted()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_NGPP_COMPLETED, false);
}

bool isEmperor(int match)
{
	return match >= 0 && match == (ngPlusPlus() ? PP_EMPEROR : (int)matches().size() - 1);
}

bool classicMatch(int match)
{
	return isEmperor(match) || (ngPlusPlus() && match == PP_PINA);
}

const std::vector<Line>& ngPlusPlusIntro()
{
	static const std::vector<Line> l = {
		{PINA, "kid. we need to talk. the whole planet saw what came out of you on the first beach."},
		{OPP, "it went back inside. it did not go away. you carry it now, as i carried mine."},
		{PINA, "the rivals were your friends. now they are afraid of you. they keep their powers, just in case."},
		{OPP, "the powers are what fed it. so here is the test: every beach again, and you play without powers. they keep theirs."},
		{PINA, "every win gives you back someone's trust, and takes a little of the dark away. i will be watching."},
		{OPP, "five sets every time, the last one short. and at the end... we will see who is waiting."},
		{HERO, "bare-handed, then."},
	};
	return l;
}

const std::vector<Line>& ngPlusPlusEpilogue()
{
	static const std::vector<Line> l = {
		{NARRATOR, "every rival trusts the champion again. every beach has its net, and nobody is afraid to cross it."},
		{NARRATOR, "on the first beach, every evening, an old red blob and an old pink one play against the kids. they lose on purpose. sometimes."},
		{HERO, "no fences. no dark. let's play."},
		{CARD, "ng++ complete"},
	};
	return l;
}

Darkness heroDarkness(int won)
{
	/* One piece of the dark for every win (NG_PLUS_PLUS.md): the left eye
	   first, then the smoke thins rival by rival (the tentacles go with it),
	   the right eye after the third win; after the sixteen rivals only a veil
	   is left, after the emperor a breath of it, and the dark self takes the
	   rest (then the divine aura). */
	Darkness d;
	if (won >= PP_DARK_SELF + 1)
		return d;
	d.eye[0] = won < 1;
	d.eye[1] = won < 3;
	const int rivals = PP_EMPEROR;   // 16
	if (won >= rivals + 1)
		d.smoke = 0.12f;
	else if (won >= rivals)
		d.smoke = 0.2f;
	else
		d.smoke = 1.f - 0.75f * won / rivals;
	return d;
}

void refreshHeroLook()
{
	ppListMutable()[PP_DARK_SELF].look = heroLook();
}

const char* bestOf(int sets)
{
	return sets >= 3 ? "best of 5 sets" : "best of 3 sets";
}

bool divineAuraUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	return c.getBool(CONFIG_DIVINE_AURA, false);
}

void setDivineAuraUnlocked()
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setBool(CONFIG_DIVINE_AURA, true);
	c.saveFile("config.xml");
}

bool divineAuraOn(const IUserConfigReader& config, int side)
{
	return divineAuraUnlocked() && config.getBool(std::string(side == 0 ? "left" : "right") + "_blobby_divineaura", false);
}

}
