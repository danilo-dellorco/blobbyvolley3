/*=============================================================================
Blobby Volley 3 - story mode data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Abilities.h"
#include "Color.h"

class IUserConfigReader;

/*! \brief "The great liberation": the story mode against the bots.

	PrivaBlob wants to make blobby volley private. The player frees four
	places, one tournament (chapter) each: three henchmen and a boss with
	2, 3, 4 and 5 powers at once. The final boss is the old emperor, the
	classic blob of Blobby Volley 2: no parts, no powers, the strongest bot.

	Every match has a scene before it and one after a win or a loss. The
	texts are English; translations are free entries of the language files
	(TextManager::translate). The font has no quotes or long dashes.
*/
namespace Story
{
	/// who says a line. The opponent of the match, the player, ...
	enum Who
	{
		HERO,       ///< the player (left blob)
		OPP,        ///< the opponent of the match (right blob)
		PINA,       ///< granny pina, the ally
		SHADOW,     ///< the emperor as a dark silhouette (chapters 1-4)
		NARRATOR,   ///< no blob, centred text
		CARD,       ///< big title card (chapter starts, the end)
		GLITCH,     ///< no text: the screen breaks up and goes silent (the final's reveal)
		EMPEROR,    ///< the emperor beside the match (the dark self's scenes)
		GROW,       ///< no text: a blob grows into a giant (no longer used by the ng+ emperor)
		MERGE,      ///< no text: the dark self and the hero become one (who wins decides which)
		DISSOLVE,   ///< no text: the dark self falls apart, the emperor turns back (his last stand won)
		FALL,       ///< no text: the emperor sinks into the dark (his last stand lost)
		CHAMPION,   ///< the player's own blob, freed for a moment (the last stand won)
		FADE,       ///< no text: the champion fades into light
	};

	struct Line
	{
		Who who;
		const char* text;
	};

	/// colour and parts of a blob (BlobParts names, "none")
	struct Look
	{
		int r, g, b;
		const char* eyes;
		const char* nose;
		const char* mouth;
		const char* extra;
		const char* hat;
	};

	struct Match
	{
		const char* name;
		const char* title;           ///< shown under the name
		Look look;
		const char* script;          ///< bot script in scripts/, without ".lua"
		int skill;                   ///< playing skill 0..100 ("*_bot_skill", ScriptedInputSource::setSkill)
		std::vector<Ability> powers; ///< used at the same time; empty = nobody has powers
		int points;                  ///< points to win
		const char* arena;           ///< background
		int threat;                  ///< 1..10, shown on the map
		std::vector<Line> pre, win, lose;
		int sets;                    ///< sets to win (ng+: 2 = best of 3, ng++: 3 = best of 5), 0 = a single set
		int decidingPoints;          ///< points of the deciding set (ng++: the short fifth), 0 = \c points
	};

	struct Chapter
	{
		const char* title;
		int first, count;            ///< matches of the chapter
		std::vector<Line> intro;     ///< before its first match
		bool final;                  ///< the emperor's chapter
	};

	/// the matches of the story, or their ng+ / ng++ versions while that run is shown (mode())
	const std::vector<Match>& matches();
	/// the matches of the first story, whatever ngPlus() says
	const std::vector<Match>& baseMatches();
	const std::vector<Chapter>& chapters();
	int chapterOf(int match);
	bool isBoss(int match);          ///< last match of a chapter

	const std::vector<Line>& prologue();
	const std::vector<Line>& epilogue();

	const Look& pinaLook();
	const Look& shadowLook();
	const char* pinaName();

	/// the emperor when the player reaches half the points of the final: a
	/// giant for the rest of the match, dark red with fangs
	const Look& awakenedEmperorLook();
	/// what he says then
	const char* awakeningLine();
	/// the talks of the final's cinematic (LocalGameState): the emperor after
	/// his transformation, then the hero and pina after the hero's awakening
	const std::vector<Line>& emperorAwakeningLines();
	const std::vector<Line>& heroAwakeningLines();
	/// shown when the match resumes
	const char* fightLine();
	/// defeat dialogue if emperor was awakened
	const std::vector<Line>& awakenedEmperorLose();
	/// true for the final match (the emperor)
	bool isFinal(int match);

	/// the final chapter stays hidden (the map shows four chapters) until the
	/// boss of the chapter before it is beaten; then a cinematic reveals it
	int finalChapter();
	bool finalVisible();
	/// the reveal after the last boss before the final: the emperor breaks
	/// into the broadcast and calls the hero to the first beach
	const std::vector<Line>& finalRevealLines();
	/// the reveal is played once (config.xml); true if it is due after a win of \p match
	constexpr const char* CONFIG_FINAL_REVEALED = "story_final_revealed";
	bool revealDue(int match);
	void setRevealed();

	/// the transformed emperor: skill (from 95 before), recharge of his powers,
	/// and the warning glow before he uses one (ms)
	constexpr int EMPEROR_AWAKENED_SKILL = 97;
	constexpr float EMPEROR_COOLDOWN_SCALE = 1.3f;
	constexpr unsigned EMPEROR_TELEGRAPH_MS = 380;
	/// once he transforms the match is no longer best of the chapter's points
	/// (Match::points, 15): he raises the target to 20 and says so
	/// (emperorAwakeningLines). Never reached without the transformation: a
	/// win at the original 15 stands if the player never gets the hero to
	/// half that (checkEmperorAwakening)
	constexpr int EMPEROR_AWAKENED_SCORE_TO_WIN = 20;

	/// part path prefixes of \p look for a side (RenderManager::setBlobParts)
	std::vector<std::string> parts(const Look& look, int side);

	/// matches won so far (matches().size() = story complete), config.xml
	constexpr const char* CONFIG_PROGRESS = "story_progress";
	int progress();
	void setProgress(int won);
	/// the same for the first story, whatever ngPlus() says (settings)
	int baseProgress();
	void setBaseProgress(int won);
	/// the emperor is beaten (the first story)
	bool completed();

	/* New game plus, after the story and started on purpose (the map): every
	   rival again, stronger (skill, bot script), every match best of three
	   sets, new words before and after. The emperor is a giant from the start, but
	   his match stays the classic game: no powers, no advanced serve. It has
	   its own progress; the map shows the story or the ng+ (setNgPlus). Its
	   reward is the emperor's set: his aura for the own blob and his dark
	   beach as a background. */
	constexpr const char* CONFIG_NGPLUS = "story_ngplus";                    ///< the map shows the ng+
	constexpr const char* CONFIG_NGPLUS_STARTED = "story_ngplus_started";
	constexpr const char* CONFIG_NGPLUS_PROGRESS = "story_ngplus_progress";
	constexpr const char* CONFIG_NGPLUS_COMPLETED = "story_ngplus_completed";
	bool ngPlus();                 ///< matches() / progress() are those of the ng+
	void setNgPlus(bool on);
	bool ngPlusStarted();          ///< the emperor's offer was accepted once
	void startNgPlus();            ///< accepts it: started, and the map shows it
	bool ngPlusCompleted();        ///< the transformed emperor is beaten
	/// the emperor offers the ng+ (then the player chooses to start it)
	const std::vector<Line>& ngPlusIntro();
	const std::vector<Line>& ngPlusEpilogue();

	/* New game plus plus, "trust": after the good ending (the dark self beaten
	   by the own blob). The whole planet saw the champion turn into something
	   dark; the rivals are afraid of him. Every beach again, the player without
	   powers (the powers fed the dark), the rivals with theirs, stronger (two
	   script steps, +30 skill), best of five with a short fifth set. Every win
	   gives back a rival's trust and takes a piece of the dark aura away
	   (heroDarkness). The final in three acts: the emperor, the dark self as a
	   pure mirror (nobody has powers), then granny pina. Its reward: the
	   divine aura (after the dark self). */
	enum class Mode { STORY, PLUS, PLUSPLUS };
	Mode mode();                   ///< which run the map shows (and matches() / progress() are)
	/// switches the map to \p m (only to a run already started; else to the story)
	void setMode(Mode m);
	/// tools without a config.xml (matchbench): matches() of run \p m, nothing saved
	void overrideMode(Mode m);
	/// a replay of the story (ng+ or ng++): no prologue, no chapter intros, no teasers
	inline bool replay() { return mode() != Mode::STORY; }
	constexpr const char* CONFIG_NGPP = "story_ngpp";                        ///< the map shows the ng++
	constexpr const char* CONFIG_NGPP_STARTED = "story_ngpp_started";
	constexpr const char* CONFIG_NGPP_PROGRESS = "story_ngpp_progress";
	constexpr const char* CONFIG_NGPP_COMPLETED = "story_ngpp_completed";
	bool ngPlusPlus();             ///< matches() / progress() are those of the ng++
	bool ngPlusPlusUnlocked();     ///< the good ending is reached: the ng++ can be offered
	bool ngPlusPlusStarted();
	void startNgPlusPlus();        ///< accepts the offer: started, and the map shows it
	bool ngPlusPlusCompleted();    ///< granny pina is beaten
	/// the matches of the ng++ final (matches() while ngPlusPlus())
	constexpr int PP_EMPEROR = 16, PP_DARK_SELF = 17, PP_PINA = 18;
	/// the emperor's match of the run shown (the last one, PP_EMPEROR in the ng++)
	bool isEmperor(int match);
	/// the classic game (no advanced serve, no rising tempo): the emperor, and
	/// pina's final in the ng++
	bool classicMatch(int match);
	/// the ng++ dark self (a pure mirror, a story match with no powers at all)
	inline bool isMirror(int match) { return ngPlusPlus() && match == PP_DARK_SELF; }
	/// the player may choose a power (never in the ng++: the dark interference)
	inline bool heroPowers() { return !ngPlusPlus(); }
	/// the ng++ dark interference: the player's one power is a random one,
	/// another after every recharge, and it recharges this much slower
	constexpr float INTERFERENCE_COOLDOWN_SCALE = 2.f;
	/// the emperor and pina offer the ng++ (then the player chooses to start it)
	const std::vector<Line>& ngPlusPlusIntro();
	const std::vector<Line>& ngPlusPlusEpilogue();
	/// the dark aura the champion still carries in the ng++ after \p won wins:
	/// its smoke 0..1 and the eyes still on fire (the left one, the right one)
	struct Darkness
	{
		float smoke = 0.f;
		bool eye[2] = {false, false};
		bool any() const { return smoke > 0.01f || eye[0] || eye[1]; }
	};
	Darkness heroDarkness(int won);
	/// the divine aura under that dark (DivineAura, drawn below the shrinking
	/// DarkAura): the light the champion won back so far, 0..1
	inline float heroLight(const Darkness& d) { return d.any() ? 1.f - d.smoke : 0.f; }
	/// the dark self's look of the ng++ mirror follows the player's own blob:
	/// read it again (the map, the scenes and the match call it)
	void refreshHeroLook();
	/// "best of 3 sets" / "best of 5 sets" (English, to translate)
	const char* bestOf(int sets);
	/// the emperor's aura (config "<side>_blobby_aura"): unlocked by his last
	/// stand (emperorAuraUnlocked) and switched on for that side
	bool auraOn(const IUserConfigReader& config, int side);

	/// the original background of Blobby Volley 2 with the crowd and the sponsor
	/// banners: selectable only after the story (meant for the after-story
	/// matches against the LUA monarchs, TODO.md)
	constexpr const char* CLASSIC_BACKGROUND = "classic.bmp";
	/// the original beach of Blobby Volley 2 (palms, rocks, no crowd): the
	/// arena of the final, selectable only after the story
	constexpr const char* FINAL_BACKGROUND = "original.bmp";
	/// the same beach, dark crimson: the arena once the emperor transforms
	/// (tools/assets/EmperorBackground.java), selectable only after the ng+
	constexpr const char* AWAKENED_BACKGROUND = "original_dark.bmp";
	/// the same beach swallowed by the dark (tools/assets/darkfx.py): the
	/// arena of the dark self from the moment it tears out of the hero
	constexpr const char* VOID_BACKGROUND = "original_void.bmp";
	/// the glowing blob, a reward of the story (config "<side>_blobby_glow"):
	/// unlocked and switched on for that side
	bool glowOn(const IUserConfigReader& config, int side);
	/// the colour of the glow around a blob of colour \p blob (brighter)
	Color glowColor(const Color& blob);

	/// removes the classic background from \p list until the story is completed
	void filterBackgrounds(std::vector<std::string>& list);

	/* The dark self: the secret boss after the ng+. Beaten twice, the emperor
	   gives the hero his mark; the hero grows full of himself (we are the real
	   blobby volley now), the darkness he fed with every win tears out of him
	   (a cinematic in the match: LocalGameState, DarkSelfScene.cpp) and stands
	   on the other side of the net: the player's own blob, grey as ash, in an
	   aura of dark matter. It plays scripts/darkself.lua with the clone (ninja)
	   and three wild powers (DarkSelfPowers). Beating it unlocks its dark
	   aura for the own blob (config "<side>_blobby_darkaura"). */
	constexpr const char* CONFIG_DARKSELF_BEATEN = "story_darkself_beaten";
	constexpr const char* DARK_SELF_NAME = "dark self";
	constexpr int DARK_SELF_POINTS = 12;
	bool darkSelfUnlocked();         ///< the ng+ is completed: the dark self can be played
	bool darkSelfBeaten();
	void setDarkSelfBeaten();
	/// the player's own blob (config.xml, left side): colour and parts
	Look heroLook();
	/// the match against the dark self (built from heroLook())
	Match darkSelfMatch();
	/// the cinematic before the match: the hero boasts to the emperor, ...
	const std::vector<Line>& darkSelfBoast();
	/// ... cries out while the darkness tears out of him, ...
	const std::vector<Line>& darkSelfScream();
	/// ... and faces the dark self
	const std::vector<Line>& darkSelfTalk();
	/// after the match (StorySceneState)
	const std::vector<Line>& darkSelfWin();
	const std::vector<Line>& darkSelfLose();
	/// the dark aura of the own blob: unlocked by the dark self and switched on
	bool darkAuraOn(const IUserConfigReader& config, int side);

	/// the divine aura (config "<side>_blobby_divineaura"): the reward of the
	/// ng++, unlocked when its dark self is beaten, and switched on for that side
	constexpr const char* CONFIG_DIVINE_AURA = "story_divine_aura";
	bool divineAuraUnlocked();
	void setDivineAuraUnlocked();
	bool divineAuraOn(const IUserConfigReader& config, int side);

	/* A long match put aside (the ng+ and the dark self: best of three sets,
	   often 20 minutes): suspended before one of the player's serves or at the
	   end of a set (LocalGameState), resumed later from the map at the same
	   score. One at a time (config "story_suspended"); taken back when it is
	   resumed. */
	constexpr const char* CONFIG_SUSPENDED = "story_suspended";
	constexpr int SUSPENDED_DARK_SELF = -2;   ///< Suspended::match of the dark self
	struct Suspended
	{
		Mode mode = Mode::PLUS;      ///< the run of \c match (format 4; the older ones are the ng+)
		int match = -1;              ///< ng+ / ng++ match, or SUSPENDED_DARK_SELF
		int sets[2] = {0, 0};
		int score[2] = {0, 0};
		int server = 0;              ///< PlayerSide that serves next
		int timeMs = 0;
		int ability = -1;            ///< chosen ability for the player (-1 = none)
		std::vector<std::pair<int, int>> setScores;   ///< the sets already played
		/// what the bot learned of the player's returns so far (serves tried and
		/// rallies won per serve type: ScriptedInputSource::serveMemory), so a
		/// resumed match does not start it from scratch
		int botServeTries[3] = {0, 0, 0};
		int botServeWins[3] = {0, 0, 0};
	};
	void suspend(const Suspended& s);
	/// the suspended match, if there is one
	bool suspended(Suspended& s);
	/// the suspended match of \p match (a match of the run shown, or SUSPENDED_DARK_SELF)
	bool suspendedFor(int match, Suspended& s);
	void clearSuspended();

	/* The emperor's last stand: when the dark self has taken the hero, the
	   emperor storms onto the beach and asks the player to take his place,
	   transformed, with his five powers (LocalGameState::lastStand). Won, the
	   darkness is gone and the emperor stays alone, wondering; it unlocks his
	   aura. Lost: the total defeat. */
	constexpr const char* CONFIG_EMPEROR_AURA = "story_emperor_aura";
	constexpr int SUSPENDED_LAST_STAND = -3;   ///< Suspended::match of the last stand
	bool emperorAuraUnlocked();
	void setEmperorAuraUnlocked();
	/// the map's "as the emperor" button: open once the dark self has beaten the hero
	constexpr const char* CONFIG_LAST_STAND_UNLOCKED = "story_last_stand_unlocked";
	bool lastStandUnlocked();
	void setLastStandUnlocked();
	/// the powers of the transformed emperor
	const std::vector<Ability>& emperorPowers();
	/// he arrives after the dark self has taken the hero, and makes his offer
	const std::vector<Line>& lastStandOffer();
	const std::vector<Line>& lastStandWin();
	const std::vector<Line>& lastStandLose();
}
