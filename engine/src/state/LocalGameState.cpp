/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/


#include "LocalGameStateInternal.h"
#include "MatchHud.h"

using namespace LocalGameInternal;

LocalGameState::~LocalGameState()
{
	mDrawFractionOverride = -1.f;
	getApp().getRenderManager().setMirror(false);
	getIMGUI().setMirror(false);
	if (mLan)
	{
		LanLog::log("match screen closed at step ", mLanStep);
#ifdef BLOBBY_CHEATS
		if (mLanBotTest)
			SDL_SetHint(SDL_HINT_IDLE_TIMER_DISABLED, "0");   // back to the normal screen timeout
#endif
	}
	// a match left before the end: its log goes to the history if it was asked for
	saveHistory(false);
	getApp().getSoundManager().setMusicSpeed(1.0f);
	// the render manager and the input manager outlive this state
	for (int side = 0; side < MAX_PLAYERS; ++side)
	{
		getApp().getRenderManager().setBlobLook(side, 1.f, 1.f);
		getApp().getRenderManager().setBlobSquash(side, 1.f, 1.f);
		getApp().getRenderManager().setBlobClone(side, false, Vector2(), 0.f);
		getApp().getRenderManager().setBlobAura(side, 0.f, Color(0, 0, 0));
		getApp().getRenderManager().setBlobAuraEyes(side, DarkAura::EYES_BOTH);
		getApp().getRenderManager().setBlobSuperAura(side, 0.f, Color(0, 0, 0));
		getApp().getRenderManager().setBlobDivineAura(side, 0.f, Color(0, 0, 0));
	}
	getApp().getRenderManager().setHeavyBall(false);
	getApp().getRenderManager().setSkyballMarker(false);
	getApp().getRenderManager().setBallOffset(Vector2(0, 0));
	getInputMgr().setTouchBlockers({});
	if (fixedOpponent() || mLan)
	{
		// back to the player's own blobs (a LAN match shows the other player's)
		UserConfig config;
		config.loadFile("config.xml");
		getApp().getRenderManager().setBlobParts(RIGHT_PLAYER, BlobParts::fromConfig(config, RIGHT_PLAYER));
		if (mLan || mLastStand)
			getApp().getRenderManager().setBlobParts(LEFT_PLAYER, BlobParts::fromConfig(config, LEFT_PLAYER));
	}
}

LocalGameState::LocalGameState(int storyMatch)
	: mWinner(false), mRecorder(new ReplayRecorder())
{
	mStory = storyMatch;
	mBotAbilities = BotAbilities((unsigned)SDL_GetTicks() * 2654435761u | 1u);
}

LocalGameState* LocalGameState::lastStand(bool resume)
{
	LocalGameState* s = darkSelf(resume);
	s->mLastStand = true;
	return s;
}

Vector2 LocalGameState::lastStandButton(int slot) const
{
	// a row right of the net post, in the other half (the left thumb moves the blob)
	return Vector2(462.f + slot * 66.f, 600.f - 50.f);
}

int LocalGameState::lastStandNextSlot() const
{
	const AbilityState& ab = mMatch->abilities();
	for (int i = 0; i < ab.slots(LEFT_PLAYER); ++i)
		if (ab.ready(LEFT_PLAYER, i))
			return i;
	return 0;
}

LocalGameState* LocalGameState::resumeStory(int storyMatch)
{
	auto* s = new LocalGameState(storyMatch);
	s->mResume = true;
	return s;
}

bool LocalGameState::suspendable() const
{
	return !mLan && !mWatch && ((mStory >= 0 && Story::replay()) || mDarkSelf);
}

bool LocalGameState::suspendNow() const
{
	if (!suspendable() || mWinner || finalRunning() || awakening() || darkSceneRunning() || mPicking || mToss != Toss::OFF)
		return false;
	if (setBreakRunning())
		return true;   // the end of a set
	if (mMatch->getBallActive())
		return false;   // a rally is running
	const bool newSet = mMatch->getScore(LEFT_PLAYER) == 0 && mMatch->getScore(RIGHT_PLAYER) == 0 &&
	                    mSets[LEFT_PLAYER] + mSets[RIGHT_PLAYER] > 0;
	return newSet || mMatch->getServingPlayer() == LEFT_PLAYER;
}

void LocalGameState::suspendMatch()
{
	Story::Suspended s;
	s.mode = Story::mode();
	s.match = mLastStand ? Story::SUSPENDED_LAST_STAND : mDarkSelf ? Story::SUSPENDED_DARK_SELF : mStory;
	for (int side = 0; side < MAX_PLAYERS; ++side)
	{
		s.sets[side] = mSets[side];
		s.score[side] = mMatch->getScore((PlayerSide)side);
	}
	s.server = mMatch->getServingPlayer() == RIGHT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	s.timeMs = mMatch->getMatchTimeMs();
	s.setScores = mSetScores;
	s.ability = (int)mMatch->abilities().ability(LEFT_PLAYER);
	if (mRightBot)
		mRightBot->serveMemory(s.botServeTries, s.botServeWins);
	Story::suspend(s);
	mLog.note(*mMatch, "the match is suspended");
	playSound(SoundManager::WHISTLE, 0.5f);
	switchState(exitState());
}

void LocalGameState::applyResume()
{
	Story::Suspended s;
	if (!Story::suspendedFor(mLastStand ? Story::SUSPENDED_LAST_STAND : mDarkSelf ? Story::SUSPENDED_DARK_SELF : mStory, s))
		return;
	Story::clearSuspended();   // taken up: it is a match again (suspended again if wanted)
	for (int side = 0; side < MAX_PLAYERS; ++side)
		mSets[side] = s.sets[side];
	mSetScores = s.setScores;
	mMatch->setScore(s.score[LEFT_PLAYER], s.score[RIGHT_PLAYER]);
	applySetPoints();   // the short deciding set of the ng++
	mPrevScore[LEFT_PLAYER] = s.score[LEFT_PLAYER];
	mPrevScore[RIGHT_PLAYER] = s.score[RIGHT_PLAYER];
	mScoreSum = s.score[LEFT_PLAYER] + s.score[RIGHT_PLAYER];
	mMatch->setMatchTimeMs(s.timeMs);
	if (s.ability >= 0 && s.ability < Abilities::count() && mMatch->abilities().enabled())
	{
		mPick[LEFT_PLAYER] = s.ability;
		mMatch->abilities().setAbility(LEFT_PLAYER, (Ability)s.ability);
	}
	// the bot goes on with what it had learned of the player
	if (mRightBot)
		mRightBot->setServeMemory(s.botServeTries, s.botServeWins);
	mPicking = false;
	// no coin toss: the serve is where it was
	mToss = Toss::OFF;
	mMatch->setServingPlayer(s.server == RIGHT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
	// the dark self is already out there: no cinematic again
	if (mDarkSelf && darkSceneRunning())
		finishDarkScene();
	mLog.note(*mMatch, "the suspended match is resumed");
}

LocalGameState* LocalGameState::endless()
{
	auto* s = new LocalGameState();
	s->mEndless = true;
	s->mEndlessOpponent = Endless::opponent();   // the run moves on to the next one when this match is won
	return s;
}

LocalGameState* LocalGameState::training(TrainMode mode, int lesson)
{
	auto* s = new LocalGameState();
	s->mTrainSetup = mode == TRAIN_NONE ? TRAIN_FREE : mode;
	s->mLesson = lesson >= 0 && lesson < Tutorial::COUNT ? lesson : -1;
	return s;
}

const Story::Match& LocalGameState::opponent() const
{
	if (mDarkSelf)
		return mDarkOpponent;
	return mEndless ? mEndlessOpponent : Story::matches().at(mStory);
}

namespace
{
	// serve / receive training: the next serve so many seconds after the serve touch
	constexpr const char* CONFIG_DRILL = "training_repeat";
	constexpr int DRILL_SECONDS[] = {2, 3, 4, 5, 6, 8, 10};
	constexpr int DRILL_COUNT = sizeof(DRILL_SECONDS) / sizeof(DRILL_SECONDS[0]);
	constexpr int DRILL_DEFAULT = 2;   // 4 s
	// a lesson learned: its card this long after the shot (it plays out first)
	constexpr unsigned LESSON_CARD_DELAY = 1200;
}

State* LocalGameState::exitState() const
{
	if (mLan)
		return new LanMatchState();   // it closes the session
	if (mStory >= 0)
		return new StoryState(Story::chapterOf(mStory));
	if (mEndless)
		return new EndlessState();   // a match left before its end loses the run
	if (mDarkSelf)
		return new StoryState(Story::finalChapter());
	if (mTrainSetup != TRAIN_NONE)
		return new TrainingState(mLesson >= 0, mLesson);
	return new MainMenuState();
}

std::shared_ptr<InputSource> LocalGameState::createInputSource( IUserConfigReader& config, PlayerSide side, const DuelMatch* match ) {
	std::string prefix = side == LEFT_PLAYER ? "left" : "right";
	try
	{
		// these operations may throw, i.e., when the script is not found (should not happen)
		//  or has errors
		if (config.getBool(prefix + "_player_human"))
		{
#ifdef BLOBBY_CHEATS
			// test builds: BV_LEFTBOT plays the human's side with a bot (screenshots of its serve)
			if (side == LEFT_PLAYER && std::getenv("BV_LEFTBOT"))
				return std::make_shared<ScriptedInputSource>("scripts/hyp014.lua", side, 0, match);
#endif
			// alone on the keyboard when the other side is a bot
			const std::string other = side == LEFT_PLAYER ? "right" : "left";
			return std::make_shared<LocalInputSource>(getInputMgr().beginGame(side, !config.getBool(other + "_player_human")));
		}
		else
		{
			// rules for another kind of field (e.g. soccer) bring their own bot
			std::string script = config.getString(prefix + "_script_name");
			if (match && match->getLogic() && !match->getLogic()->getField().bot.empty())
				script = match->getLogic()->getField().bot;
			auto bot = std::make_shared<ScriptedInputSource>("scripts/" + script,
														 side, config.getInteger(prefix + "_script_strength"), match);
			// playing skill 0..100 (match setup / story); 100 = the script as it is
			bot->setSkill(config.getInteger(prefix + "_bot_skill", 100));
			return bot;
		}
	} catch (std::exception& e)
	{
		/// \todo REWORK ERROR REPORTING
		std::cerr << e.what() << std::endl;
		return std::make_shared<InputSource>();
	}
}

void LocalGameState::init()
{
	if (mWatch)
	{
		initWatch();
		return;
	}
	// a private copy: a story match overrides who plays and the rules
	// without touching the saved settings
	auto config = std::make_shared<UserConfig>();
	config->loadFile("config.xml");
	int scoreToWin = 0;   // 0 = from config.xml
	if (mLan)
		applyLanConfig(*config, scoreToWin);
	if (fixedOpponent())
	{
		const Story::Match& m = opponent();
		config->setBool("left_player_human", true);
		config->setBool("right_player_human", false);
		config->setString("right_script_name", m.script);
		// the skill layer sets the level; the old reaction delay is off
		config->setInteger("right_script_strength", 0);
		config->setInteger("right_bot_skill", m.skill);
		config->setString("rules", "default.lua");
		// the story has its own fixed settings, whatever the player's own are:
		// powers on, no draft, advanced serve, rising tempo, 120% speed - the
		// emperor plays the original game instead: no powers for anyone
		config->setBool(Abilities::CONFIG_ENABLED, !m.powers.empty());
		config->setBool(Abilities::CONFIG_DRAFT, false);
		config->setBool(Serve::CONFIG, true);
		config->setBool(Abilities::CONFIG_TEMPO, true);
		// (the endless mode: faster wave after wave)
		config->setInteger("gamefps", mEndless ? Endless::gameFps() : 90);   // 120% (UiKit.h: SPEED_FPS, 75 = 100%)
		scoreToWin = m.points;
		// (and pina's final in the ng++)
		if (mStory >= 0 && Story::classicMatch(mStory))
		{
			// his first half is the classic game too: no advanced serve, no
			// rising tempo, on top of no powers above. Both come back on when
			// he transforms (drawEmperor, CINE_TRANSFORM)
			config->setBool(Serve::CONFIG, false);
			config->setBool(Abilities::CONFIG_TEMPO, false);
		}
		// the opponent's own look: colour and face / hat
		config->setInteger("right_blobby_color_r", m.look.r);
		config->setInteger("right_blobby_color_g", m.look.g);
		config->setInteger("right_blobby_color_b", m.look.b);
		config->setBool("right_blobby_oscillate", false);
		getApp().getRenderManager().setBlobParts(RIGHT_PLAYER, Story::parts(m.look, RIGHT_PLAYER));
	}
	// the Training menu: the player (left) against a bot, the rules of the
	// mode; a lesson of the tutorial against a soft bot, with the advanced
	// serve and the powers only where the lesson is about them
	if (mTrainSetup != TRAIN_NONE)
	{
		static const char* const RULES[] = {"default.lua", "training.lua", "serve_training.lua", "receive_training.lua"};
		config->setString("rules", RULES[mTrainSetup]);
		config->setBool("left_player_human", true);
		if (config->getBool("right_player_human", false) || config->getString("right_script_name").empty())
		{
			config->setBool("right_player_human", false);
			config->setString("right_script_name", "hyp014");
		}
		config->setInteger("right_script_strength", 0);
		config->setInteger("match_sets", 1);
		if (mLesson >= 0)
		{
			const Tutorial::Info& lesson = Tutorial::info(mLesson);
			config->setBool("right_player_human", false);
			config->setString("right_script_name", "hyp014");
			// (rising tempo needs long rallies: the bot at full skill sends every ball back)
			config->setInteger("right_bot_skill", lesson.tempo ? 100 : 40);
			config->setBool(Serve::CONFIG, lesson.advancedServe);
			config->setBool(Abilities::CONFIG_ENABLED, lesson.powers);
			config->setBool(Abilities::CONFIG_DRAFT, false);
			config->setBool(Abilities::CONFIG_TEMPO, lesson.tempo);
			config->setInteger("gamefps", 75);
			mCoach.reset(new Tutorial::Coach(mLesson, LEFT_PLAYER));
		}
		else if (mTrainSetup != TRAIN_FREE)
			config->setBool(Serve::CONFIG, true);   // the serve drills are the advanced serve's
	}
#ifdef BLOBBY_CHEATS
	// test builds: BV_BOTVSBOT=1 two bots play each other (to watch; with
	// BV_START=training in the training: no score, quick cooldowns)
	if (std::getenv("BV_BOTVSBOT") && !mLan && mStory < 0)
	{
		for (const std::string side : {"left", "right"})
		{
			config->setBool(side + "_player_human", false);
			config->setString(side + "_script_name", "hyp014");
			config->setInteger(side + "_script_strength", 0);
			config->setInteger(side + "_bot_skill", 100);
		}
	}
	// test builds: BV_GAMEFPS the game speed (75 = 100%, 90 = 120%)
	if (const char* fps = std::getenv("BV_GAMEFPS"))
		if (std::atoi(fps) > 0)
			config->setInteger("gamefps", std::atoi(fps));
#endif
	// the sets of a vs bot match (a LAN match has the host's, applyLanConfig)
	if (!mLan && mStory < 0)
		mSetsToWin = setsToWinOf(config->getInteger("match_sets", 1));
	{
		const std::string rules = config->getString("rules");
		mTrainMode = rules == "training.lua" ? TRAIN_FREE : rules == "serve_training.lua" ? TRAIN_SERVE
		           : rules == "receive_training.lua" ? TRAIN_RECEIVE : TRAIN_NONE;
	}
	mTraining = mTrainMode != TRAIN_NONE;
	mImpactFx = config->getBool(GameFx::CONFIG_IMPACT, true);
	mHideOpponentServe = config->getBool(Serve::CONFIG_HIDE_OPPONENT, false);
	getApp().getRenderManager().getBlood().enable(config->getBool("blood", true));
	mFinalCineOn = config->getBool(GameFx::CONFIG_FINAL, true) && !mTraining;
	// the glowing blob (a reward of the story; never the story's opponent)
	mGlow[LEFT_PLAYER] = Story::glowOn(*config, LEFT_PLAYER);
	mGlow[RIGHT_PLAYER] = !fixedOpponent() && Story::glowOn(*config, RIGHT_PLAYER);
	mAura[LEFT_PLAYER] = Story::auraOn(*config, LEFT_PLAYER);
	if (mLastStand)
	{
		// the player is the transformed emperor: his colour, his face, his fire
		const Story::Look& e = Story::awakenedEmperorLook();
		config->setInteger("left_blobby_color_r", e.r);
		config->setInteger("left_blobby_color_g", e.g);
		config->setInteger("left_blobby_color_b", e.b);
		config->setBool("left_blobby_oscillate", false);
		getApp().getRenderManager().setBlobParts(LEFT_PLAYER, Story::parts(e, LEFT_PLAYER));
		mAura[LEFT_PLAYER] = true;
		mGlow[LEFT_PLAYER] = false;
	}
	mAura[RIGHT_PLAYER] = !fixedOpponent() && Story::auraOn(*config, RIGHT_PLAYER);
	// the dark aura (the reward of the dark self); the dark self has its own
	mDarkAura[LEFT_PLAYER] = Story::darkAuraOn(*config, LEFT_PLAYER);
	if (mLastStand)
		mDarkAura[LEFT_PLAYER] = false;   // the emperor has his own fire
	mDarkAura[RIGHT_PLAYER] = !fixedOpponent() && Story::darkAuraOn(*config, RIGHT_PLAYER);
	// the divine aura (the reward of the ng++): instead of the other auras and the glow
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		mDivine[side] = !mLastStand && !(side == RIGHT_PLAYER && fixedOpponent()) && Story::divineAuraOn(*config, side);
		if (mDivine[side])
			mGlow[side] = mAura[side] = mDarkAura[side] = false;
	}
	// the ng++: the champion's own rewards are dark too; he wears what is left
	// of the dark self's aura (one piece less with every win), the mirror all
	// of it. Against pina the light of the divine aura instead
	if (mStory >= 0 && Story::ngPlusPlus())
	{
		mGlow[LEFT_PLAYER] = mAura[LEFT_PLAYER] = mDivine[LEFT_PLAYER] = false;
		mHeroDarkness = Story::heroDarkness(Story::progress());
		mDarkAura[LEFT_PLAYER] = mHeroDarkness.any();
		if (Story::isMirror(mStory))
		{
			Story::refreshHeroLook();
			mDarkAura[RIGHT_PLAYER] = true;
		}
		if (mStory == Story::PP_PINA)
			mDivine[LEFT_PLAYER] = true;   // whatever the editor says
	}
	if (mDarkSelf)
	{
		mSetsToWin = opponent().sets;
		mDarkAura[RIGHT_PLAYER] = true;
	}
	if (mStory >= 0)
	{
		mSetsToWin = opponent().sets;
		// a match between friends: the ng+ final, the ng++ emperor and pina
		mPlusFinal = Story::replay() && Story::classicMatch(mStory);
	}
	if (mLan)
	{
		// each blob glows as its own phone says (LanPlayer: the sender checks
		// it has unlocked the glows)
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			const LanPlayer& p = side == mLanSide ? mLan->me() : mLan->remote();
			mGlow[side] = p.glow;
			mAura[side] = p.aura;
			mDarkAura[side] = p.darkAura;
			mDivine[side] = false;   // (not in the LAN handshake yet)
		}
	}
	Haptics::reloadSettings();
	PlayerIdentity leftPlayer = config->loadPlayerIdentity(LEFT_PLAYER, false);
	PlayerIdentity rightPlayer = config->loadPlayerIdentity(RIGHT_PLAYER, false);
	// the rainbow glow is a reward of the story (blob editor): not before it.
	// LAN: each phone checks its own blob (LanPlayer::fromConfig), the
	// opponent's rainbow is shown even if this player has not won the story
	if (!Story::completed() && !mLan)
	{
		leftPlayer.setOscillating(false);
		rightPlayer.setOscillating(false);
	}
	// nor in the ng++ (the champion's rewards wait for the divine aura)
	if (mStory >= 0 && Story::ngPlusPlus())
		leftPlayer.setOscillating(false);
	mHeroName = leftPlayer.getName();
	if (mHeroName.empty() || mHeroName == "Left Player")
		mHeroName = getIMGUI().getText(TextManager::TR_YOU);
	if (mLastStand)
		leftPlayer.setName(getIMGUI().textMgr().translate("the emperor"));
	if (fixedOpponent())
		rightPlayer.setName(getIMGUI().textMgr().translate(opponent().name));

	// create default replay name
	setDefaultReplayName(leftPlayer.getName(), rightPlayer.getName());

	// set speed
	SpeedController::getMainInstance()->setGameSpeed( (float)config->getInteger("gamefps") );

	mMatch.reset(new DuelMatch( false, config->getString("rules"), scoreToWin));
	mMatch->setTempoEnabled(config->getBool(Abilities::CONFIG_TEMPO, true));
	// advanced serve (experimental). The first serve is decided by the coin
	// toss (finishCoinToss); training has none: the left player serves
	mMatch->setServeBeta(config->getBool(Serve::CONFIG, true));
	if (mMatch->serveBeta() && mTraining)
		mMatch->setServingPlayer(LEFT_PLAYER);
	else
		mMatch->lockPowers();   // no power on the first serve either
	getInputMgr().setFullField(!mMatch->getLogic()->getField().net);
	std::shared_ptr<InputSource> leftInput, rightInput;
	if (mLan)
	{
		// the match reads the steps of both phones; the own touch is sampled in lanSteps
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
			mLanInput[side] = std::make_shared<LanInputSource>();
		leftInput = mLanInput[LEFT_PLAYER];
		rightInput = mLanInput[RIGHT_PLAYER];
		// each player plays on its preferred side (Settings -> network): in
		// the match the host is left and the guest right; a player that wants
		// the other side sees the match mirrored (including touch zones)
		mLanScreenSide = config->getInteger("network_side") == RIGHT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		mLanMirror = mLanScreenSide != mLanSide;
		getApp().getRenderManager().setMirror(mLanMirror);
		mLanDevice = std::make_shared<LocalInputSource>(getInputMgr().beginGame(mLanScreenSide, true));
#ifdef BLOBBY_CHEATS
		if (mLanBotTest)
		{
			// the bot plays mLanSide directly (the match's own coordinate frame):
			// no screen mirroring to undo, unlike a human's touch (lanMakeStep)
			auto bot = std::make_shared<ScriptedInputSource>("scripts/reduced.lua", mLanSide, 0, mMatch.get());
			bot->setSkill(50);   // medium
			mLanBotDevice = bot;
			// nobody touches the screen in a bot-test match: Android would
			// otherwise time out and lock it (no screen, no match - the
			// bot only ever moves while the activity is in the foreground),
			// undone again in the destructor
			SDL_SetHint(SDL_HINT_IDLE_TIMER_DISABLED, "1");
		}
#endif
		LanLog::log("match start: ", mLan->role() == LanSession::Role::HOST ? "host" : "guest", ", plays ",
		            mLanSide == LEFT_PLAYER ? "left" : "right", ", sees itself ", mLanScreenSide == LEFT_PLAYER ? "left" : "right",
		            mLanMirror ? " (mirrored)" : "", ", touch type ", config->getInteger("blobby_touch_type"), ", gamefps ", config->getInteger("gamefps"),
#ifdef BLOBBY_CHEATS
		            mLanBotTest ? ", BOT TEST (medium bot plays this side)" : "",
#endif
		            "");
		// (the first LanSession::PREFILL steps nobody moves: the session knows them)
	}
	else
	{
		leftInput = createInputSource(*config, LEFT_PLAYER, mMatch.get());
		rightInput = createInputSource(*config, RIGHT_PLAYER, mMatch.get());
		// a lesson with the ball launcher: nobody plays the other side (a ghost)
		if (mLesson >= 0 && Tutorial::hasFeed(mLesson))
			rightInput = std::make_shared<InputSource>();
	}
	mRightBot = std::dynamic_pointer_cast<ScriptedInputSource>(rightInput);   // the final changes its skill
	mMatch->setPlayers(leftPlayer, rightPlayer);
	// the match log: who plays with what (the powers when the match starts, startLog)
	mLogSetup = MatchLog::Setup();
	mLogSetup.mode = mStory >= 0 ? "story" : mEndless ? "endless" : mDarkSelf ? "dark self" : mTraining ? "training" : "match";
	mLogSetup.rules = config->getString("rules");
	mLogSetup.points = mMatch->getScoreToWin();
	mLogSetup.gameFps = config->getInteger("gamefps");
	mLogSetup.abilities = config->getBool(Abilities::CONFIG_ENABLED, true);
	mLogSetup.cooldown = mTraining ? 15 : config->getInteger(Abilities::CONFIG_COOLDOWN, 100);
	mLogSetup.serveBeta = mMatch->serveBeta();
	mLogSetup.tempo = mMatch->tempoEnabled();
	mLogSetup.story = mStory;
	if (mStory >= 0)
		mLogSetup.storyName = Story::matches().at(mStory).name;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const std::string prefix = side == LEFT_PLAYER ? "left" : "right";
		MatchLog::Player& pl = mLogSetup.player[side];
		pl.name = side == LEFT_PLAYER ? leftPlayer.getName() : rightPlayer.getName();
		pl.bot = !config->getBool(prefix + "_player_human");
		if (!pl.bot && side == LEFT_PLAYER)
			pl.name = mHeroName;
		if (pl.bot)
		{
			pl.script = config->getString(prefix + "_script_name");
			if (!mMatch->getLogic()->getField().bot.empty())
				pl.script = mMatch->getLogic()->getField().bot;
			pl.skill = config->getInteger(prefix + "_bot_skill", 100);
			pl.strength = config->getInteger(prefix + "_script_strength");
		}
	}
	mMatch->setInputSources(leftInput, rightInput);
	if (mLesson >= 0 && Tutorial::hasFeed(mLesson))
	{
		const Tutorial::Feed& f = Tutorial::info(mLesson).feed;
		mMatch->setFeed(LEFT_PLAYER, DuelMatch::Feed(Vector2(f.x, f.y), Vector2(f.vx, f.vy), f.onJump));
	}
	applyRulesBackground();
	// every story match has its own arena (the configured one comes back later)
	if (fixedOpponent() &&
	    getApp().getRenderManager().setBackground(std::string("backgrounds/") + opponent().arena))
		mRulesBackground = true;
	if (mLastStand)
	{
		// no scene: the emperor is a giant, the dark self already out there
		mMatch->setForcedGiant(LEFT_PLAYER, true);
		mDarkPhase = 1;   // (finishDarkScene: the dark beach, its look and aura)
		finishDarkScene();
	}
	else if (mDarkSelf)
		startDarkScene();

	mRecorder->setPlayerNames(leftPlayer.getName(), rightPlayer.getName());
	mRecorder->setPlayerColors( leftPlayer.getStaticColor(), rightPlayer.getStaticColor() );
	mRecorder->setGameSpeed((float)config->getInteger("gamefps"));
	mRecorder->setGameRules( config->getString("rules") );

	// special abilities: humans choose before kick-off, bots get a random one
	mHuman[LEFT_PLAYER] = config->getBool("left_player_human");
	mHuman[RIGHT_PLAYER] = config->getBool("right_player_human");
	// serve / receive training: always the same server, again after a few seconds
	if (mTrainMode == TRAIN_SERVE || mTrainMode == TRAIN_RECEIVE)
	{
		mDrillIdx = 0;
		const int seconds = config->getInteger(CONFIG_DRILL, DRILL_SECONDS[DRILL_DEFAULT]);
		for (int i = 0; i < DRILL_COUNT; ++i)
			if (std::abs(DRILL_SECONDS[i] - seconds) < std::abs(DRILL_SECONDS[mDrillIdx] - seconds))
				mDrillIdx = i;
		applyDrill();
	}
	if (config->getBool(Abilities::CONFIG_ENABLED, true))
	{
		mMatch->abilities().setEnabled(true);
		// training: very short cooldowns to try the powers
		mMatch->abilities().setCooldownScale(mTraining ? 0.15f : config->getInteger(Abilities::CONFIG_COOLDOWN, 100) / 100.f);
		const bool draft = config->getBool(Abilities::CONFIG_DRAFT, true) && !mTraining;
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			// LAN: the own power of the last match (always saved as the left one's)
			const Ability saved = Abilities::fromId(config->getString(Abilities::configKey(mLan ? LEFT_PLAYER : side)));
			mPick[side] = mHuman[side] ? (saved == Ability::NONE ? 0 : (int)saved)
			                           : std::rand() % Abilities::count();
			// vs bot: the bot's power may be chosen (config "bot_ability"; else random)
			if (!mHuman[side] && !fixedOpponent())
			{
				const Ability chosen = Abilities::fromId(config->getString("bot_ability"));
				mBotPick = chosen == Ability::NONE ? -1 : (int)chosen;
				if (mBotPick >= 0)
					mPick[side] = mBotPick;
#ifdef BLOBBY_CHEATS
				// test builds: BV_LEFTPOWER / BV_RIGHTPOWER (ids) give each bot its power (recordings)
				if (const char* id = std::getenv(side == LEFT_PLAYER ? "BV_LEFTPOWER" : "BV_RIGHTPOWER"))
				{
					const Ability forced = Abilities::fromId(id);
					if (forced != Ability::NONE)
						mPick[side] = (int)forced;
				}
#endif
			}
			// power draft: a human chooses from 3 random powers
			if (draft && mHuman[side])
			{
				std::vector<int> all(Abilities::count());
				for (int i = 0; i < Abilities::count(); ++i)
					all[i] = i;
				for (int i = 0; i < 3; ++i)
					std::swap(all[i], all[i + std::rand() % (Abilities::count() - i)]);
				mDraft[side].assign(all.begin(), all.begin() + 3);
				mPick[side] = mDraft[side][0];
			}
			mMatch->abilities().setAbility(side, (Ability)mPick[side]);
#ifdef BLOBBY_CHEATS
			// test builds: BV_BOTPOWERS=power,ninja every bot gets these powers
			if (const char* list = std::getenv("BV_BOTPOWERS"))
				if (!mHuman[side] && !fixedOpponent())
				{
					std::vector<Ability> powers;
					std::string all = list;
					for (size_t at = 0; at <= all.size();)
					{
						size_t end = all.find(',', at);
						if (end == std::string::npos)
							end = all.size();
						const Ability a = Abilities::fromId(all.substr(at, end - at));
						if (a != Ability::NONE)
							powers.push_back(a);
						at = end + 1;
					}
					if (!powers.empty())
					{
						mPick[side] = (int)powers.front();
						mMatch->abilities().setAbilities(side, powers);
					}
				}
#endif
		}
		// the story opponent has its own powers (a boss several at once)
		if (fixedOpponent())
		{
			const auto& powers = opponent().powers;
			mPick[RIGHT_PLAYER] = (int)powers.front();
			mMatch->abilities().setAbilities(RIGHT_PLAYER, powers);
			if (mEndless)
				mMatch->abilities().setSideCooldownScale(RIGHT_PLAYER, Endless::cooldownScale());
			// the dark self: the clone (ninja) and three wild powers
			if (mDarkSelf)
				mDarkPowers.setup(mMatch->abilities(), RIGHT_PLAYER);
			// the last stand: the player has the emperor's five powers (no picker)
			if (mLastStand)
			{
				mMatch->abilities().setSideCooldownScale(LEFT_PLAYER, Story::EMPEROR_COOLDOWN_SCALE);   // (before: it scales them)
				mMatch->abilities().setAbilities(LEFT_PLAYER, Story::emperorPowers());
			}
			// the ng++: no power to choose. The dark interference gives the
			// player a random one, another after every recharge, twice as slow
			// (updateInterference); the rivals keep theirs
			if (mStory >= 0 && !Story::heroPowers())
			{
				mMatch->abilities().setSideCooldownScale(LEFT_PLAYER, Story::INTERFERENCE_COOLDOWN_SCALE);   // (before: it scales them)
				mMatch->abilities().setAbilities(LEFT_PLAYER, {(Ability)(std::rand() % Abilities::count())});
				mPick[LEFT_PLAYER] = -1;
				mInterference = true;
				mInterferenceDrawn = false;
			}
		}
		mPicking = (mHuman[LEFT_PLAYER] || mHuman[RIGHT_PLAYER]) && !mLastStand && !(mStory >= 0 && !Story::heroPowers());
	}
	mChat.setup(QuickChat::enabled(*config), mLan.get(), mLanSide, mHuman, mTraining);
	// the tap that started the match is not game input either
	getInputMgr().suppressTouchUntilRelease();

	// statistics: only one human against a bot, not in training
	if (mHuman[LEFT_PLAYER] != mHuman[RIGHT_PLAYER] && !mTraining)
	{
		mStatSide = mHuman[LEFT_PLAYER] ? LEFT_PLAYER : RIGHT_PLAYER;
		mBotSkill = config->getInteger(mStatSide == LEFT_PLAYER ? "right_bot_skill" : "left_bot_skill", 100);
	}

	// the coin toss (after the power picker): a human calls it, bots alone
	// just flip; the whistle comes when the match starts
	if (mTraining)
		playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
	else
	{
		mTossCaller = mHuman[LEFT_PLAYER] ? LEFT_PLAYER : mHuman[RIGHT_PLAYER] ? RIGHT_PLAYER : NO_PLAYER;
		// LAN: the guest (right) calls the toss; without it the rules say who serves
		if (mLan)
			mTossCaller = mLan->settings().coinToss ? RIGHT_PLAYER : NO_PLAYER;
		if (mTossCaller != NO_PLAYER)
			mToss = Toss::CALL;
		else if (mLan)
			playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
		else
			startCoinFlip(std::rand() % 2);
	}
	// a suspended match taken up: its score, its sets, its server
	if (mResume)
		applyResume();
}

/* Serve training: the player serves every time; receive training: the
   opponent does. DRILL_SECONDS after the serve touch the rally stops and the
   next serve starts (DuelMatch::setDrill). With two humans (or none) the left
   one is "the player". */
void LocalGameState::applyDrill()
{
	const PlayerSide me = mHuman[LEFT_PLAYER] || !mHuman[RIGHT_PLAYER] ? LEFT_PLAYER : RIGHT_PLAYER;
	const PlayerSide other = me == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const PlayerSide server = mTrainMode == TRAIN_SERVE ? me : other;
	mMatch->setFixedServer(server);
	// (a lesson: no clock, every serve flies to its end - a skyball takes long)
	mMatch->setDrill(mCoach ? 0 : DRILL_SECONDS[mDrillIdx] * 75);   // 75 steps a second of game time
	if (mMatch->getLogic()->getServingPlayer() != server)
		mMatch->setServingPlayer(server);
}

bool LocalGameState::useAbility(PlayerSide side, int slot, const std::string& reason)
{
	if (!mMatch->useAbility(side, slot, reason))
		return false;
	// the mystery power: the stacked powers go off together with this one
	if (side == LEFT_PLAYER && mMystery && slot == 0 && !mStack.empty())
	{
		for (Ability a : mStack)
			mMatch->abilities().addAndTrigger(LEFT_PLAYER, a);
		mStack.clear();
		playSound(SND_POWER, 0.8f);
	}
	playSound(SND_ABILITY, 0.6f);
	if (mine(side))
		Haptics::vibrate(Haptics::Event::ABILITY);
	if (side == LEFT_PLAYER || side == RIGHT_PLAYER)
	{
		++mStats.powers[side];
		mRallyPower[side] = true;
	}
	if (side == mStatSide)
	{
		++mPowersUsed;
		mPowersMask |= 1u << (int)mMatch->abilities().ability(side);
	}
	return true;
}

void LocalGameState::afterStep()
{
	for (int s = 0; s < MAX_PLAYERS; ++s)
		if (mHitCooldown[s] > 0)
			--mHitCooldown[s];

	for (const MatchEvent& e : mMatch->getEvents())
	{
		if (e.event == MatchEvent::BALL_HIT_BLOB && (e.side == LEFT_PLAYER || e.side == RIGHT_PLAYER)
		    && mHitCooldown[e.side] == 0)
		{
			// a contact lasts a few steps: one sound / vibration per touch
			mHitCooldown[e.side] = 10;
			if (mine(e.side))
			{
				// a hit that sends the ball flat or down towards the opponent is
				// a spike (strong), anything else a set / dig (light)
				const Vector2 v = mMatch->getBallVelocity();
				const float forward = e.side == LEFT_PLAYER ? v.x : -v.x;
				const bool inAir = mMatch->getBlobPosition(e.side).y < GROUND_PLANE_HEIGHT - 12.f;
				const bool spike = inAir && ((v.y > -3.f && forward > 4.f) || v.length() > 16.f);
				Haptics::vibrate(spike ? Haptics::Event::SPIKE : Haptics::Event::SET);
			}
			if (mMatch->heavyAgainst() == e.side)
				playSound(SND_METAL, 0.7f);
		}
		else if (e.event == MatchEvent::PLAYER_ERROR)
		{
			// the rally is over but nobody scored (classic rules: only the
			// serving side scores, the other one wins the serve): say so
			if (!mTraining && mMatch->getScore(LEFT_PLAYER) + mMatch->getScore(RIGHT_PLAYER) == mScoreSum)
				mSideOut = std::max(1u, (unsigned)SDL_GetTicks());
			mTelegraphSlot = -1;   // a point: no power announced any more
			Haptics::vibrate(Haptics::Event::POINT);
			mLongestRally = std::max(mLongestRally, mRally);
			mRally = 0;
		}
	}

	// sounds of the one-shot ability effects that started in this step
	const AbilityState& ab = mMatch->abilities();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const AbilityState::Fx& fx = ab.fx(p);
		if (fx.save == 75)
			playSound(SND_SAVE, 0.8f);
		if (fx.wallHit == 20 || fx.orbHit == 24)
			playSound(SND_BLOCK, 0.8f);
		if (fx.ballTrail == 50)
			playSound(SND_POWER, 0.8f);
		if (fx.ninjaSet == 25)
			playSound(SND_ABILITY, 0.45f);
		if (fx.extraBoost == 35 || fx.extraBoost == 28)
			playSound(SND_POWER, fx.extraBoost == 35 ? 0.9f : 0.7f);
		// the jetpack's flame sent the ball back and the rocket breaks: the
		// bounce, then a metal clank and a dull thud (the power is gone)
		if (fx.jetExhaustHit == 25)
		{
			playSound(SND_BLOCK, 0.6f);
			playSound(SND_METAL, 0.55f);
			playSound("sounds/bums.wav", 0.35f);
			mJetBroken[p] = std::max(1u, (unsigned)SDL_GetTicks());
		}
	}

	// rally length: net crossings while the ball is in play
	const int side = mMatch->getBallPosition().x < 400 ? -1 : 1;
	if (mMatch->getBallActive() && mBallSide != 0 && side != mBallSide)
		++mRally;
	mBallSide = side;

	if (mStatSide != NO_PLAYER)
	{
		const PlayerSide other = mStatSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		mMaxDeficit = std::max(mMaxDeficit, mMatch->getScore(other) - mMatch->getScore(mStatSide));
	}

	mScoreSum = mMatch->getScore(LEFT_PLAYER) + mMatch->getScore(RIGHT_PLAYER);
	countStats();
	serveEvents();
	skyFlightStep();
	floatFxStep();
	impactStep();
	mServeHitSide = NO_PLAYER;
	recordRally();
}

void LocalGameState::finishMatch()
{
	if (mFinished)
		return;
	mFinished = true;
	saveHistory(true);
	getApp().getSoundManager().setMusicSpeed(1.0f);
	// endless: the next wave (and the record), or the end of the run
	if (mEndless)
		Endless::finish(mMatch->winningPlayer() == LEFT_PLAYER);
	// the dark self beaten by the own blobby: its aura for the own blob, and the
	// ng+ complete. The last stand (as the emperor) only unlocks his aura
	if (mLastStand)
	{
		if (mMatch->winningPlayer() == LEFT_PLAYER)
			Story::setEmperorAuraUnlocked();
	}
	else if (mDarkSelf)
	{
		if (mMatch->winningPlayer() == LEFT_PLAYER)
			Story::setDarkSelfBeaten();
		else
			Story::setLastStandUnlocked();
	}
	// the ng++ mirror beaten: the dark burns into light, the divine aura
	if (mStory >= 0 && Story::isMirror(mStory) && mMatch->winningPlayer() == LEFT_PLAYER)
		Story::setDivineAuraUnlocked();
	if (mStatSide == NO_PLAYER)
		return;
	const PlayerSide other = mStatSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	Stats::MatchRecord r;
	r.won = mMatch->winningPlayer() == mStatSide;
	r.pointsFor = mMatch->getScore(mStatSide);
	r.pointsAgainst = mMatch->getScore(other);
	if (!mSetScores.empty())
	{
		// multi-set: the points of every set, not only the last one
		r.pointsFor = r.pointsAgainst = 0;
		for (const auto& set : mSetScores)
		{
			r.pointsFor += mStatSide == LEFT_PLAYER ? set.first : set.second;
			r.pointsAgainst += mStatSide == LEFT_PLAYER ? set.second : set.first;
		}
	}
	r.maxDeficit = mMaxDeficit;
	r.longestRally = std::max(mLongestRally, mRally);
	r.powersUsed = mPowersUsed;
	r.powersMask = mPowersMask;
	r.smashes = mStats.smashes[mStatSide];
	r.aces = mStats.aces[mStatSide];
	r.bestStreak = mStats.bestStreak[mStatSide];
	r.powerPoints = mStats.powerPoints[mStatSide];
	r.perfects = mStats.perfects[mStatSide];
	r.floats = mServeKinds[0];
	r.spikes = mServeKinds[1];
	r.skyballs = mServeKinds[2];
	r.faults = mStats.faults[mStatSide];
	r.maxTempo = mMaxTempo;
	r.powersOn = mMatch->abilities().enabled();
	r.advancedServe = mMatch->serveBeta();
	r.bestOfThree = mSetsToWin == 2;
	r.normal = !fixedOpponent();
	r.botSkill = mBotSkill;
	if (mStory >= 0 && r.won)
	{
		const int next = mStory + 1;
		if (next > Story::progress())
			Story::setProgress(next);
		r.story = true;
		r.storyBoss = Story::isBoss(mStory);
		r.champion = next >= (int)Story::matches().size();
	}
	mNewAchievements = Stats::record(r);
}

namespace
{
	// same order as enum Ability
	const TextManager::STRING ABILITY_NAME[] = {
		TextManager::AB_POWER, TextManager::AB_NINJA, TextManager::AB_JUMP, TextManager::AB_SHRINK, TextManager::AB_HEAVY,
		TextManager::AB_ORBS, TextManager::AB_SHIELD, TextManager::AB_WALL, TextManager::AB_GIANT, TextManager::AB_SUPER};
	const TextManager::STRING ABILITY_DESC[] = {
		TextManager::AB_POWER_D, TextManager::AB_NINJA_D, TextManager::AB_JUMP_D, TextManager::AB_SHRINK_D, TextManager::AB_HEAVY_D,
		TextManager::AB_ORBS_D, TextManager::AB_SHIELD_D, TextManager::AB_WALL_D, TextManager::AB_GIANT_D, TextManager::AB_SUPER_D};
	static_assert(sizeof(ABILITY_NAME) / sizeof(ABILITY_NAME[0]) == Abilities::count(), "one name per ability");
	static_assert(sizeof(ABILITY_DESC) / sizeof(ABILITY_DESC[0]) == Abilities::count(), "one text per ability");
}

Vector2 LocalGameState::abilityButton(PlayerSide side) const
{
	// bottom centre over the net post, where nothing else is drawn; with two
	// human players one on each side of the post
	const float y = 600.f - 62.f;
	if (mine(LEFT_PLAYER) && mine(RIGHT_PLAYER))
		return Vector2(side == LEFT_PLAYER ? 400.f - 70.f : 400.f + 70.f, y);
	// one human: just beside the post, in the other half, so a finger sliding
	// to the net does not run into it (right of the post for the left player)
	return Vector2(side == LEFT_PLAYER ? 400.f + 70.f : 400.f - 70.f, y);
}

void LocalGameState::stepAbilityPicker()
{
	IMGUI& imgui = getIMGUI();
#ifdef BLOBBY_CHEATS
	// test builds: BV_AUTOTAP keeps the power the picker shows; BV_SETPOINT
	// starts the right player one point short of the set
	if (!mLan && std::getenv("BV_AUTOTAP"))
	{
		mPicking = false;
		if (std::getenv("BV_SETPOINT"))
			mMatch->setScore(0, mMatch->getScoreToWin() - 1);
		if (std::getenv("BV_LEFTBOT"))
		{
			mToss = Toss::OFF;
			mMatch->setServingPlayer(LEFT_PLAYER);
		}
		return;
	}
#endif
	imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.72f);
	imgui.doText(GEN_ID, Vector2(400, 22), TextManager::AB_CHOOSE, TF_ALIGN_CENTER | TF_HIGHLIGHT);

	// Waiting room: show live latency to opponent (updated every 2 seconds)
	if (mLan)
	{
		const unsigned now = SDL_GetTicks();
		if (mPausePingTimer == 0 || now - mPausePingTimer >= 2000 || mPausePingCached < 0)
		{
			mPausePingCached = mLan->roundTrip();
			mPausePingTimer = now;
		}

		std::string latStr;
		Color latColor;
		if (mPausePingCached >= 0)
		{
			latStr = std::to_string(std::max(1, mPausePingCached)) + " ms";
			latColor = mPausePingCached < 50 ? Color(100, 230, 120) : (mPausePingCached < 120 ? Color(255, 200, 50) : Color(240, 80, 80));
		}
		else
		{
			latStr = "...";
			latColor = Color(180, 180, 180);
		}

		const std::string label = imgui.textMgr().translate("latency") + ": " + latStr;
		const int w = RenderManager::textWidth(label, TF_SMALL_FONT);
		imgui.doOverlay(GEN_ID, Vector2(780 - w - 16, 12), Vector2(780, 34), Color(20, 20, 35), 0.75f);
		imgui.doOverlay(GEN_ID, Vector2(780 - w - 16, 32), Vector2(780, 34), latColor, 1.0f);
		imgui.doText(GEN_ID, Vector2(780 - 8, 14), label, TF_ALIGN_RIGHT | TF_SMALL_FONT | TF_HIGHLIGHT);
	}

	const int n = Abilities::count();
	const float pitch = 78.f;
	const bool both = mine(LEFT_PLAYER) && mine(RIGHT_PLAYER);
	float rowY = both ? 70.f : 130.f;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!mine(side))
			continue;
		if (both)
			imgui.doText(GEN_ID, Vector2(400, rowY), side == LEFT_PLAYER ? TextManager::OP_LEFT_PLAYER : TextManager::OP_RIGHT_PLAYER,
			             TF_ALIGN_CENTER | TF_SMALL_FONT);
		const float iconY = rowY + 70;
		std::vector<int> options = mDraft[side];
		if (options.empty())
			for (int i = 0; i < n; ++i)
				options.push_back(i);
		const int count = (int)options.size();
		const float step = count < n ? 120.f : pitch;
		for (int k = 0; k < count; ++k)
		{
			const int i = options[k];
			const Vector2 c(400 + (k - (count - 1) / 2.f) * step, iconY);
			const bool sel = mPick[side] == i;
			const Color frame = Abilities::info((Ability)i).offensive ? Color(232, 86, 78) : Color(60, 140, 230);
			imgui.doOverlay(GEN_ID, c - Vector2(37, 37), c + Vector2(37, 37), sel ? Color(255, 198, 46) : frame, sel ? 1.0f : 0.55f);
			imgui.doOverlay(GEN_ID, c - Vector2(32, 32), c + Vector2(32, 32), Color(10, 10, 24), 0.9f);
			imgui.doImage(GEN_ID, c, abilityIcon(i), Vector2(56, 56));
			if (imgui.doClickArea(GEN_ID, c - Vector2(pitch / 2, 56), c + Vector2(pitch / 2, 56)) && !mLanPicked)
				mPick[side] = i;
		}
		const int i = mPick[side];
		const bool off = Abilities::info((Ability)i).offensive;
		const int seconds = (mMatch->abilities().cooldown((Ability)i) + 37) / 75;
		const std::string kind = imgui.getText(off ? TextManager::AB_ATTACK : TextManager::AB_DEFENCE);
		imgui.doText(GEN_ID, Vector2(400, iconY + 62), imgui.getText(ABILITY_NAME[i]) + " - " + kind,
		             TF_ALIGN_CENTER | TF_HIGHLIGHT);
		imgui.doText(GEN_ID, Vector2(400, iconY + 94), imgui.getText(ABILITY_DESC[i]), TF_ALIGN_CENTER | TF_SMALL_FONT);
		imgui.doText(GEN_ID, Vector2(400, iconY + 118),
		             imgui.getText(TextManager::AB_COOLDOWN) + " " + std::to_string(seconds) + " s",
		             TF_ALIGN_CENTER | TF_SMALL_FONT);
		rowY += both ? 210.f : 0.f;
	}

	// vs bot: a small square for the bot's power (tap: the next one, then random again)
	const bool vsBot = mHuman[LEFT_PLAYER] != mHuman[RIGHT_PLAYER] && !fixedOpponent();
	const PlayerSide botSide = mHuman[LEFT_PLAYER] ? RIGHT_PLAYER : LEFT_PLAYER;
	if (vsBot)
	{
		const Vector2 c(716, 548);
		const float half = 26.f;
		const Color frame = mBotPick < 0 ? Color(150, 150, 170)
		                  : Abilities::info((Ability)mBotPick).offensive ? Color(232, 86, 78) : Color(60, 140, 230);
		imgui.doText(GEN_ID, Vector2(c.x, c.y - half - 24), imgui.textMgr().translate("opponent"), TF_ALIGN_CENTER | TF_SMALL_FONT);
		imgui.doOverlay(GEN_ID, c - Vector2(half + 3, half + 3), c + Vector2(half + 3, half + 3), frame, 0.9f);
		imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(10, 10, 24), 0.9f);
		if (mBotPick < 0)
			imgui.doText(GEN_ID, c - Vector2(0, 14), "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		else
			imgui.doImage(GEN_ID, c, abilityIcon(mBotPick), Vector2(2 * half - 6, 2 * half - 6));
		if (imgui.doClickArea(GEN_ID, c - Vector2(half + 10, half + 10), c + Vector2(half + 10, half + 10)))
			mBotPick = mBotPick + 1 >= Abilities::count() ? -1 : mBotPick + 1;
	}

	if (mLan)
	{
		// LAN: the own power goes to the other phone; the match starts with both
		const TextManager& tm = imgui.textMgr();
		if (!mLanPicked)
		{
#ifdef BLOBBY_CHEATS
			bool autoPlay = false;
			if (mLanBotTest)
			{
				// a short, visible pause before picking (also keeps this from
				// firing within the same frame it was armed)
				if (!mLanBotPickAt)
					mLanBotPickAt = std::max(1u, (unsigned)SDL_GetTicks() + 600);
				if (SDL_GetTicks() >= mLanBotPickAt)
				{
					mPick[mLanSide] = std::rand() % Abilities::count();
					autoPlay = true;
				}
			}
			if (autoPlay || ui::button(imgui, Vector2(400, 548), imgui.getText(TextManager::NG_PLAY), true, 260))
#else
			if (ui::button(imgui, Vector2(400, 548), imgui.getText(TextManager::NG_PLAY), true, 260))
#endif
			{
				mLanPicked = true;
				mLan->sendPick(mPick[mLanSide]);
				UserConfig config;
				config.loadFile("config.xml");
				config.setString(Abilities::configKey(LEFT_PLAYER), Abilities::info((Ability)mPick[mLanSide]).id);
				config.saveFile("config.xml");
				getInputMgr().suppressTouchUntilRelease();
			}
		}
		else
		{
			const int dots = (SDL_GetTicks() / 400) % 4;
			imgui.doText(GEN_ID, Vector2(400, 536), tm.translate("waiting for") + " " + mLan->remote().name + std::string(dots, '.'),
			             TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		}

		const bool isHost = mLan->role() == LanSession::Role::HOST;
		const bool canStart = isHost
			? (mLanPicked && mLan->remotePick() >= 0)
			: (mLanPicked && mLan->hasMatchStarted());

		if (canStart)
		{
			// the same powers, set the same way on both phones
			const PlayerSide other = mLan->remoteSide();
			if (mLan->remotePick() >= 0)
				mPick[other] = std::max(0, std::min(Abilities::count() - 1, mLan->remotePick()));
			AbilityState fresh;
			fresh.setEnabled(true);
			fresh.setCooldownScale(mLan->settings().cooldown / 100.f);
			fresh.setAbility(LEFT_PLAYER, (Ability)mPick[LEFT_PLAYER]);
			fresh.setAbility(RIGHT_PLAYER, (Ability)mPick[RIGHT_PLAYER]);
			mMatch->abilities() = fresh;
			mPicking = false;

			if (isHost)
				mLan->sendStart(mPick[LEFT_PLAYER], mPick[RIGHT_PLAYER]);

			getInputMgr().suppressTouchUntilRelease();
		}
		else if (is_exiting())
			switchState(exitState());
		return;
	}

	if (ui::button(imgui, Vector2(400, 548), imgui.getText(TextManager::NG_PLAY), true, 260))
	{
		UserConfig config;
		config.loadFile("config.xml");
		if (vsBot)
		{
			// the chosen power, or a new random one
			const int bot = mBotPick >= 0 ? mBotPick : std::rand() % Abilities::count();
			mPick[botSide] = bot;
			mMatch->abilities().setAbility(botSide, (Ability)bot);
			config.setString("bot_ability", mBotPick >= 0 ? Abilities::info((Ability)mBotPick).id : "random");
		}
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			// bots keep what they got in init() (a story boss has several)
			if (!mHuman[side])
				continue;
			mMatch->abilities().setAbility(side, (Ability)mPick[side]);
			if (!fixedOpponent())
				config.setString(Abilities::configKey(side), Abilities::info((Ability)mPick[side]).id);
		}
		if (!fixedOpponent())
			config.saveFile("config.xml");
		mPicking = false;
		// endless: from here on leaving the match loses the run
		if (mEndless)
			Endless::beginMatch();
		if (mEmperorAwake)
		{
			getApp().getSoundManager().setMusicSpeed(1.28f);
		}
		getInputMgr().suppressTouchUntilRelease();   // the finger on "play" does not move the blob
	}
	else if (is_exiting())
	{
		switchState(exitState());
	}
}

/* ---------------------------------------------------------------------------
   Coin toss before kick-off: a golden coin (gfx/coin_blob.bmp, coin_ball.bmp,
   coin_edge.bmp from tools/assets/generate.py, pixel.py, comic.py).

   CALL    the human taps the blob or the ball face (bots alone: skipped)
   FLIP    the coin leaves the thumb, spins up and comes down in the middle
   RESULT  bounce and wobble, the face, who serves; then the coin flies to the
           small ball beside the score of the server and the match starts
   A tap skips ahead, back / escape leaves like in the power picker.
   ------------------------------------------------------------------------- */
namespace
{
	const char* SND_COIN_FLIP = "sounds/coin_flip.wav";
	const char* SND_COIN_LAND = "sounds/coin_land.wav";
	const char* const COIN_FACE[2] = {"gfx/coin_blob.bmp", "gfx/coin_ball.bmp"};
	const char* const COIN_EDGE = "gfx/coin_edge.bmp";
	const char* const FACE_NAME[2] = {"blob face", "ball face"};   // lang_*.xml
	const Color COIN_GOLD(255, 198, 46);

	constexpr float FLIP_MS = 1500.f;   // in the air
	constexpr float LAND_MS = 450.f;    // bounce and wobble
	constexpr float SHOW_MS = 1700.f;   // the result (from the landing)
	constexpr float FLY_MS = 420.f;     // to the serve marker
	constexpr int FLIP_TURNS = 5;
	constexpr float PI_F = 3.14159265f;
	constexpr float COIN_SIZE = 150.f;
	constexpr float TOSS_APEX = 160.f;  // highest point of the flight (y)
	const Vector2 TOSS_FROM(400, 520);
	const Vector2 TOSS_LAND(400, 265);

	float easeInOut(float t)
	{
		t = std::max(0.f, std::min(1.f, t));
		return t * t * (3.f - 2.f * t);
	}
}

Vector2 LocalGameState::serveMarker(PlayerSide side) const
{
	// the same place as GameState::presentHud
	char buf[8];
	snprintf(buf, sizeof(buf), "%02d", mMatch->getScore(side));
	const int w = RenderManager::textWidth(buf);
	return side == LEFT_PLAYER ? Vector2(24 + w + 18, 36) : Vector2(800 - 24 - w - 18, 36);
}

void LocalGameState::drawCoin(const Vector2& c, float size, float angle)
{
	IMGUI& g = getIMGUI();
	const float co = std::cos(angle);
	const float si = std::sin(angle);
	const float h = size * std::fabs(co);
	// the reeded rim shows on one side of the face, as thick as the coin is tilted
	const float thick = size * 0.075f * std::fabs(si);
	const float dir = co * si >= 0.f ? 1.f : -1.f;
	const int layers = std::max(1, (int)(thick / 1.5f));
	for (int i = layers; i >= 0; --i)
	{
		const float y = c.y - dir * thick / 2 + dir * thick * i / layers;
		g.doImage(GEN_ID, Vector2(c.x, y), COIN_EDGE, Vector2(size, std::max(h, 3.f)));
	}
	if (h >= 2.f)
		g.doImage(GEN_ID, Vector2(c.x, c.y - dir * thick / 2), COIN_FACE[co >= 0.f ? 0 : 1], Vector2(size, h));
}

void LocalGameState::startCoinFlip(int call, int face)
{
	mTossCall = call;
	mTossFace = face >= 0 ? face & 1 : std::rand() % 2;
	if (mTossCaller == NO_PLAYER)
		mTossWinner = mTossFace == 0 ? LEFT_PLAYER : RIGHT_PLAYER;
	else if (mTossFace == call)
		mTossWinner = mTossCaller;
	else
		mTossWinner = mTossCaller == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	mToss = Toss::FLIP;
	mTossStart = std::max(1u, (unsigned)SDL_GetTicks());
	mTossLanded = false;
	playSound(SND_COIN_FLIP, 0.7f);
	if (mTossCaller != NO_PLAYER)
		Haptics::vibrate(Haptics::Event::SET);
}

void LocalGameState::finishCoinToss()
{
	mToss = Toss::OFF;
	mMatch->setServingPlayer(mTossWinner);
	playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
	// the finger of the last tap does not move the blob
	getInputMgr().suppressTouchUntilRelease();
}

void LocalGameState::stepCoinToss()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	if (is_exiting())
	{
		switchState(exitState());
		return;
	}
	const unsigned now = SDL_GetTicks();
	const float sec = now / 1000.f;

#ifdef BLOBBY_CHEATS
	// test builds: BV_AUTOTAP calls the toss on its own
	if (mToss == Toss::CALL && !mLan && std::getenv("BV_AUTOTAP"))
		startCoinFlip(0);
#endif
	if (mToss == Toss::CALL && mLan && mTossCaller != mLanSide)
	{
		// LAN: the other player calls it
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.55f);
		g.doText(GEN_ID, Vector2(400, 66), tm.translate("coin toss"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		g.doText(GEN_ID, Vector2(400, 112), mLan->remote().name + " " + tm.translate("calls it..."), TF_ALIGN_CENTER | TF_SMALL_FONT);
		drawCoin(Vector2(400.f, 270.f + 7.f * std::sin(sec * 2.6f)), COIN_SIZE, 0.32f * std::sin(sec * 1.9f));
		int call = 0, face = 0;
		if (mLan->toss(call, face))
			startCoinFlip(call, face);
		return;
	}
	if (mToss == Toss::CALL)
	{
#ifdef BLOBBY_CHEATS
		if (mLanBotTest)
		{
			if (!mLanBotCallAt)
				mLanBotCallAt = std::max(1u, now + 500);
			if (now >= mLanBotCallAt)
			{
				const int face = std::rand() % 2;
				startCoinFlip(face);
				if (mLan)
					mLan->sendToss(mTossCall, mTossFace);
				return;
			}
		}
#endif
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.55f);
		g.doText(GEN_ID, Vector2(400, 66), tm.translate("coin toss"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		std::string ask = tm.translate("call it: blob or ball?");
		if (mine(LEFT_PLAYER) && mine(RIGHT_PLAYER))
			ask = mMatch->getPlayer(mTossCaller).getName() + ", " + ask;
		g.doText(GEN_ID, Vector2(400, 112), ask, TF_ALIGN_CENTER | TF_SMALL_FONT);
		for (int face = 0; face < 2; ++face)
		{
			const Vector2 c(face == 0 ? 250.f : 550.f, 270.f + 7.f * std::sin(sec * 2.6f + face * 1.6f));
			const Vector2 half(COIN_SIZE / 2 + 10, COIN_SIZE / 2 + 10);
			const bool hover = g.isHovered(c - half, c + half);
			g.doGlow(GEN_ID, c, COIN_SIZE * (hover ? 0.95f : 0.8f), COIN_GOLD,
			         (hover ? 0.55f : 0.3f) + 0.08f * std::sin(sec * 3.f + face));
			// a slow sway around the axis, the face always in front
			drawCoin(c, COIN_SIZE * (hover ? 1.06f : 1.f), face * PI_F + 0.32f * std::sin(sec * 1.9f + face * 2.f));
			const bool tapCoin = g.doClickArea(GEN_ID, c - half, c + half);
			const bool tapButton = ui::button(g, Vector2(c.x, 400), tm.translate(FACE_NAME[face]), face == 0, 180);
			if (tapCoin || tapButton)
			{
				startCoinFlip(face);
				if (mLan)
					mLan->sendToss(mTossCall, mTossFace);
				return;
			}
		}
		return;
	}

	const float t = float(now - mTossStart);
	const float target = FLIP_TURNS * 2.f * PI_F + mTossFace * PI_F;
	Vector2 pos = TOSS_LAND;
	float size = COIN_SIZE;
	float angle = target;
	float veil = 0.55f;

	if (t < FLIP_MS)
	{
		// a parabola through TOSS_FROM and TOSS_LAND whose top is TOSS_APEX
		const float u = t / FLIP_MS;
		const float D = TOSS_LAND.y - TOSS_FROM.y;
		const float H = TOSS_FROM.y - TOSS_APEX;
		const float k = (D + 2 * H) + std::sqrt((D + 2 * H) * (D + 2 * H) - D * D);
		pos = Vector2(TOSS_FROM.x + (TOSS_LAND.x - TOSS_FROM.x) * u,
		              TOSS_FROM.y + D * u - k * u * (1.f - u));
		size = COIN_SIZE * (0.45f + 0.55f * u) + 22.f * std::sin(PI_F * u);
		angle = target * u * (2.f - u);   // the spin slows down to the face
	}
	else
	{
		if (!mTossLanded)
		{
			mTossLanded = true;
			mToss = Toss::RESULT;
			playSound(SND_COIN_LAND, 0.8f);
			if (mTossCaller != NO_PLAYER)
				Haptics::vibrate(Haptics::Event::SPIKE);
		}
		const float v = (t - FLIP_MS) / LAND_MS;
		if (v < 1.f)
		{
			// a small bounce and a wobble that dies out
			pos.y -= 24.f * (1.f - v) * std::fabs(std::sin(PI_F * 2.f * v));
			angle = target + 0.55f * (1.f - v) * (1.f - v) * std::sin(PI_F * 3.f * v);
		}
	}

	const float flyStart = FLIP_MS + SHOW_MS;
	const float fly = t > flyStart ? easeInOut((t - flyStart) / FLY_MS) : 0.f;
	if (fly > 0.f)
	{
		Vector2 to = serveMarker(mTossWinner);
		if (mLanMirror)
			to.x = 800.f - to.x;
		pos = pos + (to - pos) * fly;
		size = COIN_SIZE + (22.f - COIN_SIZE) * fly;
		veil *= 1.f - fly;
	}

	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), veil);
	if (fly <= 0.f)
	{
		g.doText(GEN_ID, Vector2(400, 66), tm.translate("coin toss"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		if (mTossCaller != NO_PLAYER)
		{
			const std::string who = mStatSide == mTossCaller ? mHeroName : mMatch->getPlayer(mTossCaller).getName();
			g.doText(GEN_ID, Vector2(400, 112), who + ": " + tm.translate(FACE_NAME[mTossCall]),
			         TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
	}

	if (mToss == Toss::RESULT && fly <= 0.f)
	{
		const float r = (t - FLIP_MS) / 1000.f;
		// a golden burst and sparkles turning around the coin
		const float burst = std::min(1.f, r * 4.f);
		g.doGlow(GEN_ID, pos, COIN_SIZE * (0.7f + 0.35f * burst) + 6.f * std::sin(sec * 4.f), COIN_GOLD,
		         0.75f - 0.3f * burst);
		for (int i = 0; i < 6; ++i)
		{
			const float a = sec * 1.2f + i * PI_F / 3.f;
			const float rad = COIN_SIZE * (0.45f + 0.3f * burst);
			const float tw = 0.6f + 0.4f * std::sin(sec * 7.f + i * 1.7f);
			const float sz = (14.f + 10.f * tw) * burst;
			if (sz >= 2.f)
				g.doImage(GEN_ID, pos + Vector2(std::cos(a) * rad, std::sin(a) * rad * 0.8f), "gfx/fx_star.bmp",
				          Vector2(sz, sz));
		}
	}
	drawCoin(pos, size, angle);

	if (mToss == Toss::RESULT && fly <= 0.f)
	{
		const float r = (t - FLIP_MS) / 1000.f;
		// the face, then who serves, with an arrow towards that side
		g.doText(GEN_ID, Vector2(400, 362), tm.translate(FACE_NAME[mTossFace]) + "!", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		if (r > 0.25f)
		{
			// vs bot the human is "you"; otherwise the name of the server
			const PlayerSide me = mLan ? mLanSide : mStatSide;
			const std::string line = me != NO_PLAYER && mTossWinner == me
				? tm.translate("you won the toss: you serve first")
				: mMatch->getPlayer(mTossWinner).getName() + " " + tm.translate("serves first");
			g.doOverlay(GEN_ID, Vector2(40, 400), Vector2(760, 440), Color(0, 0, 0), 0.4f);
			g.doText(GEN_ID, Vector2(400, 408), line, TF_ALIGN_CENTER | TF_SMALL_FONT);
			const bool towardsLeft = (mTossWinner == LEFT_PLAYER) != mLanMirror;
			const float dir = towardsLeft ? -1.f : 1.f;
			const float bob = 10.f * std::fabs(std::sin(sec * 5.f));
			g.doImage(GEN_ID, Vector2(400 + dir * (COIN_SIZE * 0.72f + bob), TOSS_LAND.y),
			          towardsLeft ? "gfx/pfeil_links.bmp" : "gfx/pfeil_rechts.bmp", Vector2(48, 48));
		}
		g.doText(GEN_ID, Vector2(400, 566), tm.translate("tap to skip"), TF_ALIGN_CENTER | TF_SMALL_FONT);
	}

	// a tap: the coin lands at once / the match starts
	if (fly <= 0.f && g.doClickArea(GEN_ID, Vector2(0, 0), Vector2(800, 600)))
	{
		const unsigned skipTo = mToss == Toss::FLIP ? unsigned(FLIP_MS) : unsigned(flyStart);
		if (now - mTossStart < skipTo)
			mTossStart = now - skipTo;
	}
	if (t >= flyStart + FLY_MS)
		finishCoinToss();
}

bool LocalGameState::serveButtonShown(PlayerSide side) const
{
	if (!mMatch->serveBeta() || !mine(side) || mMatch->server() != side || mMatch->serveStriking())
		return false;
	if (mMatch->serverRepositioning())
		return false;
	const Serve::Phase phase = mMatch->servePhase();
	return phase == Serve::HOLD || phase == Serve::CHARGE || phase == Serve::LOCK;
}

/* The underhand serve's button (in place of the power button, no power on
   the serve): the power key (S, arrow down), the pad's power button or a
   finger on it switch the underhand serve on and off while the arrow swings;
   the jump then fixes the arrow for it. */
void LocalGameState::serveButtonInput()
{
	const Gamepad& pads = getInputMgr().gamepad();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const bool shown = serveButtonShown(side);
		// alone on the keyboard: both power keys (as WASD and the arrows move it)
		const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const bool alone = mine(side) && !mine(other);
		const bool key = getInputMgr().isKeyPressed(side == LEFT_PLAYER ? SDLK_s : SDLK_DOWN) ||
		                 (alone && getInputMgr().isKeyPressed(side == LEFT_PLAYER ? SDLK_DOWN : SDLK_s)) ||
		                 pads.active(Gamepad::POWER, mLan ? -1 : pads.padFor(side));
		const bool press = key && !mServeKeyHeld[side];
		mServeKeyHeld[side] = key;
		if (!shown || mMatch->servePhase() != Serve::HOLD)
			continue;
		bool tapped = false;
		for (InputManager::Tap tap : getInputMgr().taps())
		{
			if (mLanMirror)
				tap.pos.x = 800.f - tap.pos.x;
			const Vector2 d = tap.pos - abilityButton(side);
			tapped = tapped || (std::fabs(d.x) < BUTTON_TOUCH && std::fabs(d.y) < BUTTON_TOUCH);
		}
		if (press || tapped)
		{
			playSound(SND_BLOCK, mMatch->serveUnderChosen() ? 0.25f : 0.45f);
			if (mLan)
				tapPower(side, 0);   // with the next own step: the host switches it (lanPower)
			else
				mMatch->toggleServeUnder(side);
		}
	}
}

void LocalGameState::abilityInput()
{
	serveButtonInput();
	AbilityState& ab = mMatch->abilities();
	if (!ab.enabled())
		return;

	// keyboard: S for the left player, arrow down for the right player; a
	// player alone on the keyboard has both (as WASD and the arrows move it)
	// (the last stand: the first of the emperor's powers that is ready)
	const int leftSlot = mLastStand ? lastStandNextSlot() : 0;
	const bool aloneLeft = mine(LEFT_PLAYER) && !mine(RIGHT_PLAYER);
	const bool aloneRight = mine(RIGHT_PLAYER) && !mine(LEFT_PLAYER);
	const bool keyS = getInputMgr().isKeyPressed(SDLK_s);
	const bool keyDown = getInputMgr().isKeyPressed(SDLK_DOWN);
	if (mine(LEFT_PLAYER) && (keyS || (aloneLeft && keyDown)) && !serveButtonShown(LEFT_PLAYER))
		tapPower(LEFT_PLAYER, leftSlot);
	// Q: stack the revealed mystery power (not A: A moves the blob left)
	if (mHuman[LEFT_PLAYER] && getInputMgr().isKeyPressed(SDLK_q))
		stackPower();
	if (mine(RIGHT_PLAYER) && (keyDown || (aloneRight && keyS)) && !serveButtonShown(RIGHT_PLAYER))
		tapPower(RIGHT_PLAYER);
	// game controller: the buttons of Settings -> controls -> controller
	const Gamepad& pads = getInputMgr().gamepad();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		if (mine(side) && pads.active(Gamepad::POWER, mLan ? -1 : pads.padFor(side)) && !serveButtonShown(side))
			tapPower(side, side == LEFT_PLAYER ? leftSlot : 0);
	if (mHuman[LEFT_PLAYER] && pads.active(Gamepad::STACK, mLan ? -1 : pads.padFor(LEFT_PLAYER)))
		stackPower();

	// touch: every finger that comes down this frame (multi-touch, so the
	// button works while the other thumb keeps moving the blob)
	for (InputManager::Tap tap : getInputMgr().taps())
	{
		if (mLanMirror)
			tap.pos.x = 800.f - tap.pos.x;   // the buttons are drawn mirrored
		if (mMystery && mHuman[LEFT_PLAYER])
		{
			const Vector2 d = tap.pos - stackButton();
			if (std::fabs(d.x) < STACK_TOUCH && std::fabs(d.y) < STACK_TOUCH)
			{
				stackPower();
				continue;
			}
		}
		if (mLastStand && mine(LEFT_PLAYER))
		{
			for (int slot = 0; slot < mMatch->abilities().slots(LEFT_PLAYER); ++slot)
			{
				const Vector2 d = tap.pos - lastStandButton(slot);
				if (std::fabs(d.x) < 32.f && std::fabs(d.y) < 40.f)
					tapPower(LEFT_PLAYER, slot);
			}
			continue;
		}
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			const Vector2 d = tap.pos - abilityButton(side);
			if (mine(side) && !serveButtonShown(side) && std::fabs(d.x) < BUTTON_TOUCH && std::fabs(d.y) < BUTTON_TOUCH)
				tapPower(side);
		}
		// (the double tap anywhere is gone: it set powers off by accident)
	}

	// the transformed emperor warns before a power: it comes after the glow
	const bool telegraph = mEmperorAwake && !awakening();
	if (telegraph && mTelegraphSlot >= 0 && SDL_GetTicks() - mTelegraphStart >= Story::EMPEROR_TELEGRAPH_MS
	    && !mMatch->powersLocked())
	{
		if (ab.ready(RIGHT_PLAYER, mTelegraphSlot))
			useAbility(RIGHT_PLAYER, mTelegraphSlot, "after the warning");
		mTelegraphSlot = -1;
	}

	// a bot script that plays its own powers (darkself.lua): what it asked for
	if (mRightBot && mRightBot->scriptPowers() && !mHuman[RIGHT_PLAYER])
	{
		int slot = 0;
		std::string reason;
		while (mRightBot->takePowerRequest(slot, reason))
			if (ab.ready(RIGHT_PLAYER, slot) && !mMatch->getBallDown() && !mMatch->powersLocked())
				useAbility(RIGHT_PLAYER, slot, "script: " + reason);
	}

	// bots: simple situational rules, for each of their abilities (story
	// bosses have several and use them together)
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	for (int slot = 0; slot < ab.slots(side); ++slot)
	{
		if (side == RIGHT_PLAYER && mRightBot && mRightBot->scriptPowers() && !mHuman[RIGHT_PLAYER])
			break;   // its script decides (above)
		// a LAN bot test plays mLanSide with mHuman still true (so the picker,
		// coin toss, stats side etc. are untouched): let it through here too,
		// or a real bot-vs-bot run would never see a single power used
		bool botControlled = !mHuman[side];
#ifdef BLOBBY_CHEATS
		if (mLanBotTest && side == mLanSide)
			botControlled = true;
#endif
		if (!botControlled || !ab.ready(side, slot) || mMatch->getBallDown() || mMatch->powersLocked())
			continue;
		// the rules are shared with the headless bench (BotAbilities)
		std::string reason;
		const bool use = mBotAbilities.wants(*mMatch, side, slot, reason);
		if (!use)
			continue;
		// an emergency shield cannot wait for the warning
		if (telegraph && side == RIGHT_PLAYER && reason != "emergency")
		{
			// one warning at a time; the power follows in EMPEROR_TELEGRAPH_MS
			if (mTelegraphSlot < 0)
			{
				mTelegraphSlot = slot;
				mTelegraphStart = SDL_GetTicks();
			}
		}
#ifdef BLOBBY_CHEATS
		else if (mLanBotTest && side == mLanSide)
			// the own side's power must travel with the next own network
			// step like a human's tap (lanMakeStep/mLanPower), or it only
			// ever fires in this phone's own simulation - an instant desync
			tapPower(side, slot);
#endif
		else
			useAbility(side, slot, reason);
	}
}

void LocalGameState::applyBlobLook()
{
	applyDarkAuras();
	RenderManager& rm = getApp().getRenderManager();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		// the emperor grows slowly during his transformation
		float size = side == RIGHT_PLAYER && awakening() ? emperorScale() : mMatch->blobSize(side);
		// giant: 3 glimpses of the normal size before it shrinks back (only
		// drawn: it stays a giant until the end)
		if (!(side == RIGHT_PLAYER && awakening()) && mMatch->abilities().active(side, Ability::GIANT))
		{
			const int left = mMatch->abilities().activeLeft(side, Ability::GIANT);
			const int period = Abilities::GIANT_GLIMPSE_STEPS / 3;
			if (left < Abilities::GIANT_GLIMPSE_STEPS && left % period < period / 2)
				size /= Abilities::GIANT_SCALE;
		}
		// mini blob: 3 glimpses (blinks) at start and 3 glimpses at end
		const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		float blobAlpha = 1.f;
		if (mMatch->abilities().active(other, Ability::SHRINK))
		{
			const int left = mMatch->abilities().activeLeft(other, Ability::SHRINK);
			const int total = Abilities::info(Ability::SHRINK).duration;
			const int period = Abilities::SHRINK_GLIMPSE_STEPS / 3;
			if (left > total - Abilities::SHRINK_GLIMPSE_STEPS)
			{
				const int elapsed = total - left;
				blobAlpha = (elapsed % period < period / 2) ? 0.35f : 1.f;
			}
			else if (left < Abilities::SHRINK_GLIMPSE_STEPS)
			{
				blobAlpha = (left % period < period / 2) ? 0.35f : 1.f;
			}
		}
		// the tutorial's ball launcher: the opponent is a ghost the ball goes through
		if (side == RIGHT_PLAYER && mMatch->feeding())
			blobAlpha = 0.3f;
		rm.setBlobLook(side, size, blobAlpha);
		Vector2 pos;
		float state = 0.f;
		const bool clone = mMatch->clone(side, pos, state);
		// the shadow blinks three times before it vanishes
		const int left = mMatch->abilities().activeLeft(side, Ability::NINJA);
		const int period = Abilities::NINJA_BLINK_STEPS / 3;
		const float alpha = left > 0 && left < Abilities::NINJA_BLINK_STEPS && left % period < period / 2 ? 0.2f : 1.f;
		rm.setBlobClone(side, clone, pos, state, alpha);
	}
	rm.setHeavyBall(mMatch->heavyAgainst() != NO_PLAYER);
	rm.setSkyballMarker(mSkyFlight);
}

namespace
{
	/* The aura of a power, flat and pixel like the game: a thin halo of small
	   squares hugging the blob's outline, breathing in 2 px steps, a square
	   lighting up here and there, and a few embers rising from the head. Light
	   (low alpha), so the blob stays the main thing. */
	void drawPixelAura(RenderManager& rm, const Vector2& blobPos, float scale,
	                   const Color& mainCol, const Color& coreCol, float time,
	                   bool grounded = false, float intensity = 1.0f)
	{
		if (intensity <= 0.05f)
			return;
		const int frame = (int)(time * 8.f);            // 8 fps, arcade steps
		const float breathe = (frame / 3) % 2 ? 2.f : 0.f;
		const float rx = (40.f + breathe) * scale;
		const float ry = (47.f + breathe) * scale;
		const Vector2 c = blobPos + Vector2(0.f, 2.f * scale);
		const float half = 2.f;                          // 4 px squares
		const int N = 32;
		for (int i = 0; i < N; ++i)
		{
			const float ang = i * 6.2831853f / N;
			const float sinA = std::sin(ang);
			if (grounded && sinA > 0.62f)
				continue;   // not into the floor
			float x = std::floor((c.x + rx * std::cos(ang)) / 2.f) * 2.f;
			float y = std::floor((c.y + ry * sinA) / 2.f) * 2.f;
			const bool lit = (i + frame) % 8 == 0;
			rm.drawOverlay((lit ? 0.75f : 0.4f) * intensity, Vector2(x - half, y - half), Vector2(x + half, y + half),
			               lit ? coreCol : mainCol);
			// a fainter ring further out, between the squares: the aura fades out
			const float a2 = ang + 3.14159265f / N;
			const float s2 = std::sin(a2);
			if (grounded && s2 > 0.62f)
				continue;
			x = std::floor((c.x + (rx + 7.f * scale) * std::cos(a2)) / 2.f) * 2.f;
			y = std::floor((c.y + (ry + 7.f * scale) * s2) / 2.f) * 2.f;
			rm.drawOverlay(0.18f * intensity, Vector2(x - half, y - half), Vector2(x + half, y + half), mainCol);
		}
		// embers rising from the head
		for (int j = 0; j < 4; ++j)
		{
			const float phase = std::fmod(time * 0.9f + j * 0.25f, 1.f);
			const float ex = std::floor((blobPos.x + (-18.f + j * 12.f) * scale) / 2.f) * 2.f;
			const float ey = std::floor((blobPos.y - (44.f + 34.f * phase) * scale) / 2.f) * 2.f;
			const float h = phase < 0.5f ? 2.f : 1.f;
			rm.drawOverlay(0.6f * (1.f - phase) * intensity, Vector2(ex - h, ey - h), Vector2(ex + h, ey + h), coreCol);
		}
	}
}
void LocalGameState::drawAbilityFx(const FxScene& s, bool labels)
{
	const AbilityState& ab = s.ab;
	RenderManager& rm = getApp().getRenderManager();
	// rising tempo: flat puffs behind the ball, more and redder the faster
	// the rally (also without powers)
	if (s.tempo > 0 && s.ballVel.length() > 1.f)
	{
		const float k = s.tempo / float(Abilities::TEMPO_MAX);
		const Color c = blend(Color(255, 214, 60), Color(232, 70, 50), k);
		for (int i = std::min(s.tempo, 4); i >= 1; --i)
			rm.drawSprite("gfx/fx_puff.bmp", s.ball - s.ballVel.scale(2.2f * i), 34.f - 5.f * i, 0.f, c, (0.35f + 0.4f * k) * (1.f - 0.18f * i));
	}
	if (!ab.enabled())
		return;
	const FieldConfig& field = mMatch->getLogic()->getField();
	const float t = SDL_GetTicks() / 1000.f;
	const float pulse = 0.5f + 0.5f * std::sin(t * 9.f);
	const Vector2 ball = s.ball;
	const Vector2 ballVel = s.ballVel;

	const Color FIRE(255, 120, 30), GOLD(255, 214, 60), CYAN(90, 220, 255), VIOLET(170, 90, 255), SHIELD(60, 150, 255);

	// guardian orbs: a faint orbit and the orbs, bright cores in a cold aura;
	// they blink before they vanish
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!ab.active(side, Ability::ORBS))
			continue;
		const int left = ab.activeLeft(side, Ability::ORBS);
		if (left < 110 && (left / 10) % 2 == 1)
			continue;
		const float k = s.size[side];
		const Vector2 c = s.blob[side] + Vector2(0.f, Abilities::ORB_ORBIT_DY * k);
		for (int i = 0; i < 28; ++i)
		{
			const float a = i * 2.f * 3.14159265f / 28.f;
			const Vector2 p = c + Vector2(std::cos(a) * Abilities::ORB_ORBIT_X * k, std::sin(a) * Abilities::ORB_ORBIT_Y * k);
			if (p.y < GROUND_PLANE_HEIGHT_MAX)
				rm.drawGlow(p, 5.f, CYAN, 0.18f);
		}
		for (int i = 0; i < Abilities::ORB_COUNT; ++i)
		{
			if (!s.orb[side][i])
				continue;
			const Vector2 o = s.orbPos[side][i];
			const float beat = 0.5f + 0.5f * std::sin(t * 7.f + i * 2.1f);
			rm.drawGlow(o, 34.f + 4.f * beat, SHIELD, 0.7f);
			rm.drawGlow(o, 20.f, CYAN, 0.95f);
			rm.drawGlow(o, 10.f + 2.f * beat, Color(235, 250, 255), 1.f);
		}
	}

	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const Vector2 blob = s.blob[side];
		const AbilityState::Fx& fx = ab.fx(side);

		// shield: own floor (volleyball) or own goal mouth (soccer) turns blue
		if (ab.active(side, Ability::SHIELD))
		{
			const float a = 0.22f + 0.1f * pulse;
			if (field.hasGoals())
			{
				const float x0 = side == LEFT_PLAYER ? 0.f : 800.f - field.goalDepth;
				const float x1 = x0 + field.goalDepth;
				rm.drawOverlay(a + 0.15f, Vector2(x0, field.goalTop), Vector2(x1, 500), SHIELD);
				const float edge = side == LEFT_PLAYER ? x1 - 4 : x0;
				rm.drawOverlay(0.85f, Vector2(edge, field.goalTop), Vector2(edge + 4, 500), Color(200, 235, 255));
			}
			else
			{
				const float x0 = side == LEFT_PLAYER ? 0.f : 400.f;
				rm.drawOverlay(a, Vector2(x0, 440), Vector2(x0 + 400, 600), SHIELD);
				rm.drawOverlay(0.8f, Vector2(x0, 497), Vector2(x0 + 400, 503), Color(200, 235, 255));
			}
		}

		// super wall: a glowing bar in mid-air (or in front of the goal)
		if (s.wall[side])
		{
			const float wx = s.wallX[side], wtop = s.wallTop[side], wbottom = s.wallBottom[side];
			rm.drawOverlay(0.18f + 0.08f * pulse, Vector2(wx - 16, wtop), Vector2(wx + 16, wbottom), SHIELD);
			rm.drawOverlay(0.9f, Vector2(wx - 6, wtop), Vector2(wx + 6, wbottom), Color(200, 235, 255));
			rm.drawGlow(Vector2(wx, wtop), 34 + 6 * pulse, CYAN, 0.8f);
			rm.drawGlow(Vector2(wx, wbottom), 34 + 6 * pulse, CYAN, 0.8f);

			// visual cracks on the wall
			const int cracks = s.wallCracks[side];
			if (cracks >= 1)
			{
				// fine crack across middle
				rm.drawOverlay(0.95f, Vector2(wx - 8, wtop + 60), Vector2(wx + 8, wtop + 63), Color(255, 255, 255));
				rm.drawOverlay(0.9f, Vector2(wx - 4, wtop + 63), Vector2(wx + 12, wtop + 76), Color(255, 255, 255));
				rm.drawGlow(Vector2(wx, wtop + 64), 16, Color(220, 245, 255), 0.7f);
			}
			if (cracks >= 2)
			{
				// heavy crack network and flicker
				rm.drawOverlay(0.95f, Vector2(wx - 12, wbottom - 60), Vector2(wx + 8, wbottom - 56), Color(255, 255, 255));
				rm.drawOverlay(0.9f, Vector2(wx + 4, wbottom - 56), Vector2(wx - 8, wbottom - 42), Color(255, 255, 255));
				rm.drawOverlay(0.95f, Vector2(wx - 10, wtop + 110), Vector2(wx + 10, wtop + 114), Color(255, 255, 255));
				rm.drawGlow(Vector2(wx, wbottom - 50), 22 + 6 * pulse, Color(255, 255, 255), 0.9f);
			}
		}
		if (fx.wallHit > 0)
			rm.drawGlow(ball, 50 + (20 - fx.wallHit) * 3, CYAN, fx.wallHit / 20.f);
		if (fx.wallBroken > 0)
		{
			const float k = fx.wallBroken / 25.f;
			const float wx = s.wallX[side], wtop = s.wallTop[side], wbottom = s.wallBottom[side];
			const float midY = (wtop + wbottom) * 0.5f;
			for (int i = 0; i < 8; ++i)
			{
				const float ang = i * 0.785398f;
				const float dist = (1.f - k) * 60.f;
				const Vector2 p(wx + std::cos(ang) * dist, midY + std::sin(ang) * dist * 1.4f + (1.f - k) * 25.f);
				rm.drawOverlay(k * 0.9f, Vector2(p.x - 4, p.y - 4), Vector2(p.x + 4, p.y + 4), Color(210, 245, 255));
				rm.drawGlow(p, 20.f * k, CYAN, k * 0.8f);
			}
		}
		// an orb burst
		if (fx.orbHit > 0)
			rm.drawGlow(fx.orbHitPos, 30.f + (24 - fx.orbHit) * 4.f, CYAN, fx.orbHit / 24.f);

		// power shot armed: flat/pixel burning aura
		const bool isGrounded = blob.y >= GROUND_PLANE_HEIGHT - 4.f;
		if (ab.active(side, Ability::POWER_SHOT))
			drawPixelAura(rm, blob, s.size[side], FIRE, GOLD, t, isGrounded, 1.0f);

		// ninja: the shadow stays plain black (no aura); a ring where it appears
		if (s.clone[side])
		{
			const Vector2 clonePos = s.clonePos[side];
			if (fx.flash > 0)
			{
				const float k = fx.flash / 22.f;
				rm.drawSprite("gfx/fx_ring.bmp", clonePos, 34.f + (1 - k) * 70.f, 0.f, Color(180, 170, 220), k);
			}
		}

		// jetpack: flames under the blob while in the air, pixel warm aura otherwise
		if (ab.active(side, Ability::JETPACK))
		{
			const bool inAir = blob.y < GROUND_PLANE_HEIGHT - 6.f;
			if (inAir)
			{
				const float k = s.size[side];
				const int jf = int(t * 16.f) % 4;
				const float thH = (36.f + jf * 8.f) * k;
				const float thW = (22.f + (jf % 2) * 6.f) * k;
				// exhaust flame column
				rm.drawOverlay(0.85f, Vector2(blob.x - thW * 0.5f, blob.y + 34.f * k),
				               Vector2(blob.x + thW * 0.5f, blob.y + (34.f + thH) * k), FIRE);
				rm.drawOverlay(0.95f, Vector2(blob.x - thW * 0.25f, blob.y + 34.f * k),
				               Vector2(blob.x + thW * 0.25f, blob.y + (34.f + thH * 0.65f) * k), GOLD);
				rm.drawGlow(Vector2(blob.x, blob.y + 34.f * k + thH * 0.4f), 28.f * k, FIRE, 0.65f);
			}
			else
				drawPixelAura(rm, blob, s.size[side], FIRE, GOLD, t, isGrounded, 0.65f);
		}
		if (fx.jetExhaustHit > 0)
		{
			const float k = fx.jetExhaustHit / 25.f;
			rm.drawGlow(Vector2(blob.x, blob.y + 55.f), 65.f + (1.f - k) * 35.f, FIRE, k);
			rm.drawOverlay(k, Vector2(blob.x - 28.f * k, blob.y + 45.f), Vector2(blob.x + 28.f * k, blob.y + 65.f), GOLD);
		}
		// the broken rocket (about a second): the flame sputters out, grey
		// smoke puffs rise from the back of the blob, a few sparks drop off
		if (mJetBroken[side])
		{
			const float since = (SDL_GetTicks() - mJetBroken[side]) / 1000.f;
			constexpr float LIFE = 1.1f;
			if (since >= LIFE)
				mJetBroken[side] = 0;
			else
			{
				const float k = s.size[side];
				const float fade = 1.f - since / LIFE;
				const float back = side == LEFT_PLAYER ? -1.f : 1.f;   // away from the net
				const Vector2 nozzle(blob.x + back * 14.f * k, blob.y + 30.f * k);
				// the flame sputtering: three short flickers, then nothing
				if (since < 0.35f && int(since * 20.f) % 2 == 0)
					rm.drawGlow(nozzle + Vector2(0.f, 10.f * k), 22.f * k, FIRE, 0.7f * (1.f - since / 0.35f));
				for (int i = 0; i < 5; ++i)
				{
					const float born = i * 0.09f;
					if (since < born)
						continue;
					const float a = since - born;
					const float sz = (5.f + 9.f * a) * k;
					const Vector2 p(nozzle.x + back * (6.f + 18.f * a) + (i % 2 ? 4.f : -4.f), nozzle.y - 55.f * a - 4.f * i);
					const Color smoke = i % 2 ? Color(120, 120, 125) : Color(85, 85, 90);
					rm.drawOverlay(0.75f * fade, Vector2(p.x - sz, p.y - sz), Vector2(p.x + sz, p.y + sz), smoke);
				}
				for (int i = 0; i < 4; ++i)
				{
					const float a = std::min(since, 0.6f);
					const Vector2 p(nozzle.x + back * (4.f + 10.f * i) * a + (i - 1.5f) * 5.f, nozzle.y + 8.f + 220.f * a * a + 6.f * i);
					rm.drawOverlay(fade, Vector2(p.x - 2.f, p.y - 2.f), Vector2(p.x + 2.f, p.y + 2.f), i % 2 ? GOLD : FIRE);
				}
			}
		}

		// mini blob: flat/pixel violet haze around the shrunk opponent
		if (ab.active(side, Ability::SHRINK))
		{
			const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
			const int left = ab.activeLeft(side, Ability::SHRINK);
			const int total = Abilities::info(Ability::SHRINK).duration;
			const bool isGlimpse = (left > total - Abilities::SHRINK_GLIMPSE_STEPS) || (left < Abilities::SHRINK_GLIMPSE_STEPS);
			const float intensity = isGlimpse ? (0.6f + 0.4f * pulse) : 0.85f;
			drawPixelAura(rm, s.blob[other], s.size[other], VIOLET, Color(255, 140, 255), t, false, intensity);
		}

		// heavy ball armed: flat/pixel dark aura around the blob
		if (ab.active(side, Ability::HEAVY_BALL))
			drawPixelAura(rm, blob, s.size[side], Color(120, 85, 160), Color(210, 200, 240), t, isGrounded, 0.9f);

		// extra touches: flat/pixel green aura and the touches left over the blob (lasts until next score)
		if (ab.active(side, Ability::EXTRA_TOUCHES))
		{
			const Color GREEN(60, 220, 110);
			drawPixelAura(rm, blob, s.size[side], GREEN, Color(190, 255, 140), t, isGrounded, 0.9f);
			if (labels)
				getIMGUI().doText(GEN_ID, blob - Vector2(0, 92), "+" + std::to_string(ab.extraTouches(side)),
			                  TF_ALIGN_CENTER | TF_HIGHLIGHT);
		}

		// ninja attack, small and light: your reception, the shadow's set, the
		// super smash ready, the smash
		const Color LILAC(190, 170, 240), GOLDEN(255, 214, 90);
		if (fx.ninjaReceive > 0)
		{
			const float k = fx.ninjaReceive / 20.f;
			rm.drawSprite("gfx/fx_ring.bmp", ball, 30.f + 18.f * (1.f - k), 0.f, LILAC, 0.45f * k);
		}
		if (fx.ninjaSet > 0)
		{
			// a little star rising over the ball
			const float k = fx.ninjaSet / 25.f;
			rm.drawSprite("gfx/fx_star.bmp", ball - Vector2(0.f, 34.f + 20.f * (1.f - k)), 16.f, 0.f, LILAC, 0.75f * k);
			rm.drawSprite("gfx/fx_ring.bmp", ball, 30.f + 16.f * (1.f - k), 0.f, LILAC, 0.35f * k);
		}
		if (s.superSmash[side])
		{
			// ready: a light golden aura on the blob, a thin ring hugging the ball
			drawPixelAura(rm, blob, s.size[side], GOLDEN, Color(255, 248, 200), t, isGrounded, 0.7f);
			const float beat = 0.5f + 0.5f * std::sin(t * 8.f);
			rm.drawSprite("gfx/fx_ring.bmp", ball, 72.f + 4.f * beat, 0.f, GOLDEN, 0.35f + 0.2f * beat);
		}
		if (fx.ninjaSmash > 0)
		{
			const float k = fx.ninjaSmash / 30.f;
			rm.drawSprite("gfx/fx_ring.bmp", ball, 44.f + 50.f * (1.f - k), 0.f, GOLDEN, 0.6f * k);
		}
		// one-shot effects
		if (fx.flash > 0)
		{
			const float k = fx.flash / 22.f;
			const Color c = fx.flashOffensive ? FIRE : SHIELD;
			rm.drawSprite("gfx/fx_ring.bmp", blob, 40 + (1 - k) * 90, 0.f, c, k);
		}
		if (fx.ballTrail > 0)
		{
			const float k = fx.ballTrail / 50.f;
			for (int i = 4; i >= 1; --i)
				rm.drawSprite("gfx/fx_puff.bmp", ball - ballVel.scale(2.2f * i), 40.f - 6.f * i, 0.f, FIRE, k * (1.f - 0.2f * i));
		}
		if (fx.jumpTrail > 0)
		{
			const float k = fx.jumpTrail / 30.f;
			for (int i = 1; i <= 3; ++i)
				rm.drawGlow(blob + Vector2(0, 30 + 22 * i), 30 - 5 * i, GOLD, k * (1.f - 0.25f * i));
		}
		if (fx.save > 0)
		{
			// the shield took the point: a blue flash on the ball and a small
			// "saved!" rising from the floor of that half for a second
			const float k = fx.save / 75.f;
			rm.drawGlow(ball, 60 + (75 - fx.save) * 1.5f, SHIELD, k);
			if (fx.save > 20 && labels)
			{
				IMGUI& g = getIMGUI();
				const float rise = (75 - fx.save) * 0.8f;
				const Vector2 c(side == LEFT_PLAYER ? 200.f : 600.f, 440.f - rise);
				rm.drawGlow(c + Vector2(0, 6), 46, SHIELD, 0.5f * k);
				g.doImage(GEN_ID, c - Vector2(56, -6), "gfx/ability_shield.bmp", Vector2(24, 24));
				g.doText(GEN_ID, c + Vector2(10, 0), g.getText(TextManager::AB_SAVED), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
			}
		}
	}
}

void LocalGameState::drawAbilityHud()
{
	IMGUI& imgui = getIMGUI();
	const AbilityState& ab = mMatch->abilities();
	std::vector<std::pair<Vector2, Vector2>> blockers;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	for (int slot = 0; slot < (mine(side) && !(mLastStand && side == LEFT_PLAYER) ? std::min(1, ab.slots(side)) : ab.slots(side)); ++slot)
	{
		const Ability a = ab.ability(side, slot);
		if (a == Ability::NONE)
			continue;
		if (mLastStand && side == LEFT_PLAYER && mine(side))
		{
			// the emperor's five powers: a row of buttons, one touch each
			const Vector2 c = lastStandButton(slot);
			const float half = 26.f;
			const bool ready = ab.ready(side, slot) && !mMatch->powersLocked();
			const bool active = ab.slotActive(side, slot);
			const Color frame = active ? Color(255, 198, 46) : (ready ? Color(255, 120, 90) : Color(60, 60, 80));
			imgui.doOverlay(GEN_ID, c - Vector2(half + 3, half + 3), c + Vector2(half + 3, half + 3), frame, ready || active ? 0.95f : 0.6f);
			imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(24, 6, 10), 0.85f);
			imgui.doImage(GEN_ID, c, abilityIcon((int)a), Vector2(2 * half, 2 * half));
			const float left = ab.cooldownLeft(side, slot);
			if (!ready && !active && left > 0)
				imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, -half + 2 * half * left), Color(0, 0, 0), 0.65f);
			const Vector2 touch(32.f, 40.f);
			blockers.emplace_back(c - touch, c + touch);
			if (imgui.doClickArea(GEN_ID, c - touch, c + touch) && BLOBBY_ON_DESKTOP)
				tapPower(side, slot);
			continue;
		}
		// humans: big button in the bottom corner; bots: small status icons at
		// the top (a boss shows a row of them)
		const int n = ab.slots(side);
		const float pitch = 54.f;
		const float rowX = side == LEFT_PLAYER ? std::max(150.f, 28.f + (n - 1) * pitch / 2) : std::min(650.f, 772.f - (n - 1) * pitch / 2);
		if (serveButtonShown(side))
			continue;   // the underhand serve's button is there (drawServeButton)
		const Vector2 c = mine(side) ? abilityButton(side) : Vector2(rowX + (slot - (n - 1) / 2.f) * pitch, 82);
		const float half = mine(side) ? BUTTON_HALF : 22.f;
		// no power on the serve: the button waits (no pulse) until the reception
		const bool ready = ab.ready(side, slot) && !mMatch->powersLocked();
		const bool active = ab.slotActive(side, slot);
		const Color frame = active ? Color(255, 198, 46) : (ready ? Color(255, 255, 255) : Color(60, 60, 80));
		const float border = ready && !active ? 3 + 2 * (0.5f + 0.5f * std::sin(SDL_GetTicks() / 160.f)) : 3;
		imgui.doOverlay(GEN_ID, c - Vector2(half + border, half + border), c + Vector2(half + border, half + border),
		                frame, ready || active ? 0.95f : 0.6f);
		imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(10, 10, 24), 0.85f);
		if (mDarkSelf && side == RIGHT_PLAYER && !mDarkPowers.drawn(slot))
		{
			// a wild power of the dark self while it recharges: a dark "?"
			imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(60, 56, 80), 0.6f);
			imgui.doText(GEN_ID, c - Vector2(0, 13), "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		}
		else if (mInterference && side == LEFT_PLAYER && !mInterferenceDrawn)
		{
			// the dark interference while it recharges: a dark "?", flickering
			const float flicker = 0.5f + 0.5f * std::sin(SDL_GetTicks() / 90.f) * std::sin(SDL_GetTicks() / 37.f);
			getApp().getRenderManager().drawGlow(c, half * 1.6f, Color(70, 20, 110), 0.35f + 0.25f * flicker);
			imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(40, 12, 60), 0.6f + 0.2f * flicker);
			imgui.doText(GEN_ID, c - Vector2(0, 13), "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		}
		else if (mMystery && side == LEFT_PLAYER && !mMysteryRevealed)
		{
			// the mystery power while it recharges: a glowing rainbow "?". Keyed
			// to the real mMysteryRevealed, not the local `ready` above: that one
			// also goes false while powersLocked() (no power on a serve), which
			// used to flash the "?" back on an already-revealed power at every
			// serve change even though nothing about it had actually reset
			const Color osc = getApp().getRenderManager().getOscillationColor();
			getApp().getRenderManager().drawGlow(c, half * 1.7f, osc, 0.55f);
			imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), osc, 0.35f);
			imgui.doText(GEN_ID, c - Vector2(0, 13), "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		}
		else
			imgui.doImage(GEN_ID, c, abilityIcon((int)a), Vector2(2 * half, 2 * half));
		// cooldown: a dark curtain shrinking from the top
		const float left = ab.cooldownLeft(side, slot);
		if (!ready && !active && left > 0)
			imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, -half + 2 * half * left), Color(0, 0, 0), 0.65f);
		if (mine(side))
		{
			const Vector2 touch(BUTTON_TOUCH, BUTTON_TOUCH);
			blockers.emplace_back(c - touch, c + touch);
			// mouse (desktop only); touches are handled in abilityInput(), only a
			// finger coming down on the button (a finger lifting over it while it
			// moves the blob used to set the power off)
			if (imgui.doClickArea(GEN_ID, c - touch, c + touch) && BLOBBY_ON_DESKTOP)
				tapPower(side);
		}
	}
	// the mystery power: the stack button, the stacked powers, a discarded one
	if (mMystery && mHuman[LEFT_PLAYER])
	{
		RenderManager& rm = getApp().getRenderManager();
		const Vector2 c = stackButton();
		const bool can = canStack();
		const Color osc = rm.getOscillationColor();
		if (can)
			rm.drawGlow(c, STACK_HALF * 1.8f, osc, 0.5f);
		imgui.doOverlay(GEN_ID, c - Vector2(STACK_HALF + 3, STACK_HALF + 3), c + Vector2(STACK_HALF + 3, STACK_HALF + 3),
		                can ? osc : Color(60, 60, 80), can ? 0.95f : 0.6f);
		imgui.doOverlay(GEN_ID, c - Vector2(STACK_HALF, STACK_HALF), c + Vector2(STACK_HALF, STACK_HALF), Color(10, 10, 24), 0.85f);
		imgui.doText(GEN_ID, c - Vector2(0, 13), "+", TF_ALIGN_CENTER | (can ? TF_HIGHLIGHT : TF_NORMAL));
		const Vector2 touch(STACK_TOUCH, STACK_TOUCH);
		blockers.emplace_back(c - touch, c + touch);
		if (imgui.doClickArea(GEN_ID, c - touch, c + touch) && BLOBBY_ON_DESKTOP)
			stackPower();

		// the stack: a row of small icons above the ability button
		const Vector2 b = abilityButton(LEFT_PLAYER);
		const int n = (int)mStack.size();
		for (int i = 0; i < n; ++i)
		{
			const Vector2 p(b.x + (i - (n - 1) / 2.f) * 30.f, b.y - BUTTON_HALF - 26.f);
			imgui.doOverlay(GEN_ID, p - Vector2(14, 14), p + Vector2(14, 14), osc, 0.9f);
			imgui.doImage(GEN_ID, p, abilityIcon((int)mStack[i]), Vector2(26, 26));
		}

		// a duplicate came out: it is thrown away
		if (mDiscardFx && SDL_GetTicks() - mDiscardFx < 1400)
		{
			const float a = 1.f - (SDL_GetTicks() - mDiscardFx) / 1400.f;
			const Vector2 p = b - Vector2(0, BUTTON_HALF + 62.f + 20.f * (1.f - a));
			imgui.doOverlay(GEN_ID, p - Vector2(18, 18), p + Vector2(18, 18), Color(200, 40, 40), 0.9f * a);
			imgui.doImage(GEN_ID, p, abilityIcon((int)mDiscarded), Vector2(30, 30));
			imgui.doText(GEN_ID, p + Vector2(0, 22), imgui.getText(TextManager::AB_DUPLICATE), TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
	}
	if (mLanMirror)
		for (auto& r : blockers)
			r = std::make_pair(Vector2(800.f - r.second.x, r.first.y), Vector2(800.f - r.first.x, r.second.y));
	getInputMgr().setTouchBlockers(std::move(blockers));
}


void LocalGameState::step_impl()
{
	if (mWatch)
	{
		stepWatch();
		return;
	}
	IMGUI& imgui = getIMGUI();
	applyBlobLook();
	// mirrored LAN view: the menus are drawn as usual, the scene and its HUD
	// mirrored; the scene is flipped by the camera, once a frame, at the end
	imgui.setMirror(false);
	struct MirrorCamera
	{
		RenderManager& rm;
		bool on;
		~MirrorCamera() { if (on) rm.applyCamera(Vector2(400, 300), 1.f); }
	} mirrorCamera{getApp().getRenderManager(), mLanMirror};

	if (mLan)
	{
		mLan->poll();
		if (mLan->takeRematch())
		{
			// the session is already the next match's: nothing more from this one
			// (its step count would tell the other phone it is far behind)
			LanLog::log("rematch: the next match starts");
			switchState(LocalGameState::lan(mLan
#ifdef BLOBBY_CHEATS
			                                , mLanBotTest
#endif
			                                ));
			return;
		}
		// the own steps again, also in the pause and before kick-off (the round trip, the confirmations).
		// During ability picking before kick-off, rate-limit to 10Hz to avoid socket flooding.
		const unsigned nowTick = SDL_GetTicks();
		if (!mPicking || (mLastPickFlush == 0 || nowTick - mLastPickFlush >= 100))
		{
			mLan->flush(mLanStep);
			if (mPicking)
				mLastPickFlush = nowTick;
		}
		if (lanGone())
			return;
		lanMatchInfo();
		// the other player paused / resumed (not before kick-off)
		bool paused = false;
		if (mLan->takePause(paused) && !mPicking && mToss == Toss::OFF && !mWinner && !finalRunning())
		{
			mLanRemotePause = paused;
			mPauseAsked = mRemoteAsksPause = false;
			if (paused)
			{
				mResumeAt = 0;   // (paused again in the 3 2 1)
				if (!mMatch->isPaused())
					mMatch->pause();
			}
			else if (mMatch->isPaused())
			{
				// back to the field, the match on after a 3 2 1 (the same on both)
				mResumeAt = std::max(1u, (unsigned)SDL_GetTicks() + 3000);
				mResumeShown = 0;
			}
		}
		// a pause asked during a rally (or withdrawn / declined)
		bool ask = false;
		if (mLan->takePauseAsk(ask))
		{
			if (ask)
				mRemoteAsksPause = !mMatch->isPaused();
			else
			{
				mRemoteAsksPause = false;
				if (mPauseAsked)
				{
					mPauseAsked = false;
					mPauseDeclined = std::max(1u, (unsigned)SDL_GetTicks());
				}
			}
		}
		// the asked pause comes by itself before the next serve
		if (mPauseAsked && !mMatch->isPaused() && pauseFree())
			setPaused(true);
	}

	if (darkSceneRunning())
	{
		stepDarkScene();
		return;
	}
	if (mPicking)
	{
		imgui.setMirror(mLanMirror);
		presentGameUI();
		imgui.setMirror(false);
		stepAbilityPicker();
		imgui.doCursor();
		return;
	}
	if (mToss != Toss::OFF)
	{
		imgui.setMirror(mLanMirror);
		presentGame();   // the blob colours (no step has run yet: no events)
		presentGameUI();
		imgui.setMirror(false);
		stepCoinToss();
		imgui.doCursor();
		return;
	}

	if(!mErrorMessage.empty())
	{
		displayErrorMessageBox();
	}
	else if (mSaveReplay)
	{
		if ( displaySaveReplayPrompt() )
		{
			// the replay of the whole match with the powers (FrameTape), not
			// the old input recording: that one played without the powers and
			// went its own way after the first one
			try
			{
				if (!replayName().empty() && mTape)
				{
					const std::vector<uint8_t> data = mTape->save(tapeHeader());
					FileWrite file("replays/" + replayName() + ".bvf");
					file.write((const char*)data.data(), data.size());
					file.close();
					mSaveReplay = false;
				}
			}
			catch (std::exception& e)
			{
				mErrorMessage = std::string("Could not save replay: ") + e.what();
			}
		}
	}
	else if (mMatch->isPaused())
	{
		// the frozen game (score, time) first, so the pause menu covers it
		imgui.setMirror(mLanMirror);
		presentGameUI();
		drawAbilityFx();
		imgui.setMirror(false);
		if (mResumeAt)
		{
			lanResumeCountdown();
			return;
		}
		stepPauseMenu();
		imgui.doCursor();
		return;
	}
	else if (mWinner)
	{
		drawWinnerCard();
	}
	else if (finalRunning())
	{
		stepFinal();
	}
	else if (is_exiting())
	{
		if (mSaveReplay)
		{
			mSaveReplay = false;
			getIMGUI().resetSelection();
		}
		else if (mMatch->isPaused())
		{
			switchState(exitState());
		}
		else
		{
			requestPause();
		}
	}
	else if (is_backgrounding()
#ifdef BLOBBY_CHEATS
	         && !mLanBotTest
#endif
	        )
	{
		// app sent to background (Android): pause instead of running unattended
		// (a bot test is the deliberate exception: see SDL_HINT_IDLE_TIMER_DISABLED
		// in init() - nobody is there to ever tap it unpaused again)
		if (!mMatch->isPaused())
			setPaused(true);
	}
	else if (setBreakRunning())
	{
		// between two sets: the replay and the card (drawn below)
	}
	else if (awakening() || darkSceneRunning())
	{
		// the emperor transforms: the match waits for the cinematic (drawEmperor)
	}
	else
	{
		updateMysteryPower();
		updateInterference();
		darkPowersStep();
#ifdef BLOBBY_CHEATS
		// test builds: BV_SUSPENDTEST suspends the match the first moment it may
		if (std::getenv("BV_SUSPENDTEST") && suspendNow() && mMatch->getMatchTimeMs() > 3000)
		{
			suspendMatch();
			return;
		}
#endif
		if (!mLog.started())
			startLog();

		// the frame rate is not the game speed: as many game steps as the
		// game speed asks for since the last frame (often 0 or 1, sometimes
		// 2); the frame drawn interpolates between the last two steps
		abilityInput();   // taps of this frame, once
		if (mLan)
			lanSteps();   // the steps both phones have the inputs for
		else
		{
			const int steps = SpeedController::getMainInstance()->takeSteps();
			// (a lesson learned: the rally plays out LESSON_CARD_DELAY ms, then waits under its card)
			const bool lessonCard = mLessonDone && SDL_GetTicks() - mLessonDone >= LESSON_CARD_DELAY;
			for (int i = 0; i < steps && !mWinner && !finalRunning() && !setBreakRunning() && !lessonCard; ++i)
				playStep();
		}
	}

	imgui.setMirror(mLanMirror);   // the scene and its HUD (the menus above are not mirrored)
	// the colours of the final's cinematic (the steps set the players' own)
	applyFinalColors();
	applyBlobSquash();
	if (setBreakRunning())
	{
		stepSetBreak();
		return;
	}
	if (finalRunning())
	{
		drawFinal();
		return;
	}
	if (mWinner)
		drawWinnerWorld();
	else
	{
		queueFloatFx();
		presentGameUI();
	}
	drawGlows();
	drawAbilityFx();
	drawImpactFx(mMatch->getBallPosition());
	getApp().getRenderManager().getBlood().step(getApp().getRenderManager());
	drawServeFx(mMatch->getBallPosition());
	drawSmashSpot();
	drawEmperor();
	// the MOVE lesson: the spot to walk to, a pulsing mark on the sand
	if (mCoach && mCoach->marker() >= 0.f)
	{
		RenderManager& rm = getApp().getRenderManager();
		const float x = mCoach->marker();
		const float pulse = 0.5f + 0.5f * std::sin(SDL_GetTicks() * 0.008f);
		rm.drawOverlay(0.5f + 0.35f * pulse, Vector2(x - 26.f, 496.f), Vector2(x + 26.f, 506.f), Color(255, 214, 60));
		rm.drawOverlay(0.7f, Vector2(x - 2.f, 440.f - 10.f * pulse), Vector2(x + 2.f, 496.f), Color(255, 214, 60));
	}
	applyGameCamera();

	// on-screen pause button (touch screens have no escape key)
	if (!mMatch->isPaused() && !mWinner && !mSaveReplay && mErrorMessage.empty() && !awakening())
	{
		const Vector2 c(400, 74);
		imgui.doOverlay(GEN_ID, c - Vector2(26, 22), c + Vector2(26, 22), Color(0, 0, 0), 0.45f);
		imgui.doImage(GEN_ID, c, "gfx/btn_pause.bmp", Vector2(36, 36));
		// rising tempo: five pips right of the time, lit up to the level
		MatchHud::tempoPips(imgui, *mMatch);
		if (imgui.doClickArea(GEN_ID, c - Vector2(46, 40), c + Vector2(46, 40)) ||
		    getInputMgr().gamepad().pressed(Gamepad::PAUSE))
			requestPause();
		if (mLan)
			drawPauseAsk();
		TouchArrows::draw(imgui);   // touch arrow keys: the arrows in their zones (under the power button)
		drawAbilityHud();
		drawServeButton();
		drawServeHud();
		drawSets();
		if (mLan)
			lanStatus();

		// a rally won without a point (classic rules): the serve changes sides
		if (mSideOut && SDL_GetTicks() - mSideOut < 1600)
		{
			const float k = 1.f - (SDL_GetTicks() - mSideOut) / 1600.f;
			const Vector2 c(400, 150);
			imgui.doOverlay(GEN_ID, c - Vector2(150, 22), c + Vector2(150, 22), Color(0, 0, 0), 0.55f * std::min(1.f, 3.f * k));
			imgui.doText(GEN_ID, c - Vector2(0, 12), imgui.textMgr().translate("side out: serve changes"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		}

#ifdef BLOBBY_CHEATS
		// cheat (story): tap score area to add +1
		if (mStory >= 0)
		{
			imgui.doText(GEN_ID, Vector2(96, 26), "+1", TF_SMALL_FONT | TF_HIGHLIGHT);
			if (imgui.doClickArea(GEN_ID, Vector2(0, 0), Vector2(140, 65)))
				debugAddPoint(LEFT_PLAYER);

			imgui.doText(GEN_ID, Vector2(704, 26), "+1", TF_SMALL_FONT | TF_HIGHLIGHT | TF_ALIGN_RIGHT);
			if (imgui.doClickArea(GEN_ID, Vector2(660, 0), Vector2(800, 65)))
				debugAddPoint(RIGHT_PLAYER);
		}
#endif

		// a lesson of the tutorial: its task on top (the training's buttons under it)
		const float lessonShift = mCoach ? mLessonCardBottom - 100.f : 0.f;
		if (mCoach)
		{
			drawLesson();
			if (!mCoach)
				return;   // left for the tutorial / the next lesson
		}
		// training: try another power at any time
		if (mTraining && mMatch->abilities().enabled() && (mHuman[LEFT_PLAYER] || mHuman[RIGHT_PLAYER]))
		{
			const Vector2 t(400, 120 + lessonShift);
			imgui.doOverlay(GEN_ID, t - Vector2(96, 16), t + Vector2(96, 16), Color(0, 0, 0), 0.5f);
			imgui.doText(GEN_ID, t - Vector2(0, 10), TextManager::TRAIN_CHANGE, TF_ALIGN_CENTER | TF_SMALL_FONT);
			if (imgui.doClickArea(GEN_ID, t - Vector2(96, 18), t + Vector2(96, 18)))
				mPicking = true;
		}
		// serve / receive training: the time until the next serve (a tap
		// changes it); while it runs, a bar empties under it
		if ((mTrainMode == TRAIN_SERVE || mTrainMode == TRAIN_RECEIVE) && !mCoach)
		{
			const Vector2 t(400, (mMatch->abilities().enabled() ? 160 : 120) + lessonShift);
			const std::string label = imgui.textMgr().translate("again after") + " " + std::to_string(DRILL_SECONDS[mDrillIdx]) + " s";
			imgui.doOverlay(GEN_ID, t - Vector2(96, 16), t + Vector2(96, 16), Color(0, 0, 0), 0.5f);
			imgui.doText(GEN_ID, t - Vector2(0, 10), label, TF_ALIGN_CENTER | TF_SMALL_FONT);
			const int left = mMatch->drillLeft();
			if (left >= 0 && mMatch->drillSteps() > 0)
			{
				const float k = left / float(mMatch->drillSteps());
				imgui.doOverlay(GEN_ID, t + Vector2(-90, 11), t + Vector2(-90 + 180 * k, 14), Color(255, 214, 60), 0.9f);
			}
			if (imgui.doClickArea(GEN_ID, t - Vector2(96, 18), t + Vector2(96, 18)))
			{
				mDrillIdx = (mDrillIdx + 1) % DRILL_COUNT;
				mMatch->setDrill(DRILL_SECONDS[mDrillIdx] * 75);
				UserConfig config;
				config.loadFile("config.xml");
				config.setInteger(CONFIG_DRILL, DRILL_SECONDS[mDrillIdx]);
				config.saveFile("config.xml");
				playSound(SND_BLOCK, 0.3f);
			}
		}
		// serve / receive training (advanced serve): force every serve to one
		// of the special serves, to practise them or practise against them
		// (the bot serves them in the receive training; a tap: the next one)
		// (not in a lesson: the serve lessons ask for the serve itself)
		if ((mTrainMode == TRAIN_SERVE || mTrainMode == TRAIN_RECEIVE) && mMatch->serveBeta() && !mCoach)
		{
			static const char* const FORCED[DuelMatch::FORCE_COUNT] = {
				"serve: free", "serve: perfect float", "serve: perfect spike", "serve: skyball", "serve: underhand"};
			const DuelMatch::ForcedServe f = mMatch->forcedServe();
			const Vector2 t(400, (mMatch->abilities().enabled() ? 160 : 120) + 40 + lessonShift);
			imgui.doOverlay(GEN_ID, t - Vector2(110, 16), t + Vector2(110, 16), Color(0, 0, 0), 0.5f);
			imgui.doText(GEN_ID, t - Vector2(0, 10), imgui.textMgr().translate(FORCED[f]),
			             TF_ALIGN_CENTER | TF_SMALL_FONT | (f != DuelMatch::FORCE_NONE ? TF_HIGHLIGHT : 0));
			if (imgui.doClickArea(GEN_ID, t - Vector2(110, 18), t + Vector2(110, 18)))
			{
				mMatch->setForcedServe(DuelMatch::ForcedServe((f + 1) % DuelMatch::FORCE_COUNT));
				playSound(SND_BLOCK, 0.3f);
			}
		}
	}

	stepQuickChat();

#ifdef BLOBBY_CHEATS
	// cheat (story): keys 1 and 2 add +1
	if (mStory >= 0 && !mWinner)
	{
		if (getInputMgr().isKeyPressed(SDLK_1) && !mDebugKey1Down)
		{
			mDebugKey1Down = true;
			debugAddPoint(LEFT_PLAYER);
		}
		else if (!getInputMgr().isKeyPressed(SDLK_1))
		{
			mDebugKey1Down = false;
		}

		if (getInputMgr().isKeyPressed(SDLK_2) && !mDebugKey2Down)
		{
			mDebugKey2Down = true;
			debugAddPoint(RIGHT_PLAYER);
		}
		else if (!getInputMgr().isKeyPressed(SDLK_2))
		{
			mDebugKey2Down = false;
		}
	}
#endif
}

void LocalGameState::reloadInputDevices()
{
	if (mLan)
	{
		mLanDevice = std::make_shared<LocalInputSource>(getInputMgr().beginGame(mLanScreenSide, true));
	}
	else
	{
		auto left = mMatch->getInputSource(LEFT_PLAYER);
		auto right = mMatch->getInputSource(RIGHT_PLAYER);
		const bool alone = !(mHuman[LEFT_PLAYER] && mHuman[RIGHT_PLAYER]);
		if (mHuman[LEFT_PLAYER])
			left = std::make_shared<LocalInputSource>(getInputMgr().beginGame(LEFT_PLAYER, alone));
		if (mHuman[RIGHT_PLAYER])
			right = std::make_shared<LocalInputSource>(getInputMgr().beginGame(RIGHT_PLAYER, alone));
		mMatch->setInputSources(left, right);
	}
}

void LocalGameState::stepPauseMenu()
{
	IMGUI& g = getIMGUI();
	if (!mPauseLoaded)
	{
		mPauseConfig.loadFile("config.xml");
		mPauseVolume = (int)std::lround(mPauseConfig.getFloat("global_volume", 1.f) * 10);
		mPauseMute = mPauseConfig.getBool("mute");
		mPauseVibration = mPauseConfig.getBool(Haptics::CONFIG_ENABLED, true);
		mPauseShadow = mPauseConfig.getBool("show_shadow", true);
		mPauseMusic = mPauseConfig.getBool("music_game", true);
		mPauseTouchType = mPauseConfig.getInteger("blobby_touch_type", 0);
		mPauseArrows = mPauseConfig.getBool(TouchArrows::CONFIG_VISIBLE, true);
		mPauseTouchPreset = mPauseConfig.getInteger("touch_preset", 0);
		mPauseTouchMinX = mPauseConfig.getFloat("touch_min_x", TouchZone::DEFAULT_MIN);
		mPauseTouchMaxX = mPauseConfig.getFloat("touch_max_x", TouchZone::DEFAULT_MAX);
		TouchZone::sanitize(mPauseTouchMinX, mPauseTouchMaxX);
		mPauseLoaded = true;
	}
	auto store = [this]()
	{
		mPauseConfig.setBool("music_game", mPauseMusic);
		mPauseConfig.setFloat("global_volume", mPauseVolume / 10.f);
		mPauseConfig.setBool("mute", mPauseMute);
		mPauseConfig.setBool(Haptics::CONFIG_ENABLED, mPauseVibration);
		mPauseConfig.setBool("show_shadow", mPauseShadow);
		mPauseConfig.setInteger("blobby_touch_type", mPauseTouchType);
		mPauseConfig.setInteger("touch_preset", mPauseTouchPreset);
		mPauseConfig.setFloat("touch_min_x", mPauseTouchMinX);
		mPauseConfig.setFloat("touch_max_x", mPauseTouchMaxX);
		mPauseConfig.saveFile("config.xml");
		Haptics::reloadSettings();
		reloadInputDevices();
		mPauseLoaded = false;
	};

	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.7f);
	ui::title(g, g.getText(TextManager::PAUSE_TITLE));

	// LAN: live latency badge in header (updated every 2 seconds)
	if (mLan)
	{
		const unsigned now = SDL_GetTicks();
		if (mPausePingTimer == 0 || now - mPausePingTimer >= 2000 || mPausePingCached < 0)
		{
			mPausePingCached = mLan->roundTrip();
			mPausePingTimer = now;
		}

		std::string latStr;
		Color latColor;
		if (mPausePingCached >= 0)
		{
			latStr = std::to_string(std::max(1, mPausePingCached)) + " ms";
			latColor = mPausePingCached < 50 ? Color(100, 230, 120) : (mPausePingCached < 120 ? Color(255, 200, 50) : Color(240, 80, 80));
		}
		else
		{
			latStr = "...";
			latColor = Color(180, 180, 180);
		}

		const std::string label = g.textMgr().translate("latency") + ": " + latStr;
		const int w = RenderManager::textWidth(label, TF_SMALL_FONT);
		g.doOverlay(GEN_ID, Vector2(780 - w - 16, 12), Vector2(780, 34), Color(20, 20, 35), 0.75f);
		g.doOverlay(GEN_ID, Vector2(780 - w - 16, 32), Vector2(780, 34), latColor, 1.0f);
		g.doText(GEN_ID, Vector2(780 - 8, 14), label, TF_ALIGN_RIGHT | TF_SMALL_FONT | TF_HIGHLIGHT);
	}

	// quick settings, applied at once
	const float step = 42.f;
	float y = 52.f;

	// Controls: Touch type (Swipe vs Arrow keys)
	const std::string types[2] = {g.getText(TextManager::OP_TOUCH_DIRECT), g.getText(TextManager::OP_TOUCH_ARROWS)};
	mPauseTouchType = std::max(0, std::min(1, mPauseTouchType));
	if (ui::stepper(g, y, g.getText(TextManager::OP_TOUCH_TYPE), types[mPauseTouchType], mPauseTouchType, 2))
	{
		mPauseConfig.setInteger("blobby_touch_type", mPauseTouchType);
		mPauseConfig.saveFile("config.xml");
		reloadInputDevices();
	}
	y += step;

	if (mPauseTouchType == 0)
	{
		mPauseTouchPreset = std::max(0, std::min(TouchZone::PRESET_COUNT - 1, mPauseTouchPreset));
		const int prevPreset = mPauseTouchPreset;
		const std::string presetStr = g.textMgr().translate(TouchZone::presetKey(mPauseTouchPreset));
		if (ui::stepper(g, y, g.textMgr().translate("touch area:"), presetStr, mPauseTouchPreset, TouchZone::PRESET_COUNT)
		    && mPauseTouchPreset != prevPreset)
		{
			TouchZone::presetRange(mPauseTouchPreset, mPauseTouchMinX, mPauseTouchMaxX);
			mPauseConfig.setInteger("touch_preset", mPauseTouchPreset);
			mPauseConfig.setFloat("touch_min_x", mPauseTouchMinX);
			mPauseConfig.setFloat("touch_max_x", mPauseTouchMaxX);
			mPauseConfig.saveFile("config.xml");
			reloadInputDevices();
		}
		y += step;
	}
	else
	{
		if (ui::toggle(g, y, g.textMgr().translate("show arrows"), mPauseArrows))
		{
			mPauseConfig.setBool(TouchArrows::CONFIG_VISIBLE, mPauseArrows);
			mPauseConfig.saveFile("config.xml");
			TouchArrows::reloadSettings();
		}
		y += step;
	}

	std::string vol = std::to_string(mPauseVolume * 10) + "%";
	int volume = mPauseVolume;
	if (ui::stepper(g, y, g.getText(TextManager::OP_VOLUME), vol, volume, 11))
	{
		mPauseVolume = volume;
		getApp().getSoundManager().setVolume(mPauseVolume / 10.f);
	}
	y += step;
	if (ui::toggle(g, y, g.getText(TextManager::OP_MUTE), mPauseMute))
		getApp().getSoundManager().setMute(mPauseMute);
	y += step;
	if (ui::toggle(g, y, g.getText(TextManager::ST_MUSIC_GAME), mPauseMusic))
	{
		mPauseConfig.setBool("music_game", mPauseMusic);
		mPauseConfig.saveFile("config.xml");
		getApp().reloadMusicSettings();
	}
	y += step;
	ui::toggle(g, y, g.getText(TextManager::ST_VIBRATION), mPauseVibration);
	y += step;
	if (ui::toggle(g, y, g.getText(TextManager::OP_SHOW_SHADOW), mPauseShadow))
		getApp().getRenderManager().showShadow(mPauseShadow);

#ifdef BLOBBY_CHEATS
	// cheat (story): buttons to add +1 point to me or opponent
	if (mStory >= 0)
	{
		const std::string heroName = mMatch->getPlayer(LEFT_PLAYER).getName();
		const std::string oppName = mMatch->getPlayer(RIGHT_PLAYER).getName();
		if (ui::button(g, Vector2(260, 336), "+1 " + heroName, false, 240))
		{
			debugAddPoint(LEFT_PLAYER);
			return;
		}
		if (ui::button(g, Vector2(540, 336), "+1 " + oppName, false, 240))
		{
			debugAddPoint(RIGHT_PLAYER);
			return;
		}
	}
#endif

	// LAN: who paused
	if (mLan && mLanRemotePause)
		g.doText(GEN_ID, Vector2(400, 362), mLan->remote().name + " " + g.textMgr().translate("paused the match"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);

	// what to do
	if (ui::button(g, Vector2(260, 404), g.getText(TextManager::PAUSE_RESUME), true, 240) || is_exiting() ||
	    getInputMgr().gamepad().pressed(Gamepad::PAUSE))
	{
		store();
		setPaused(false);
		getInputMgr().suppressTouchUntilRelease();   // nor the one on "resume"
		return;
	}
	// LAN: no restart (a rematch at the end of the match); endless: no second try
	if (!mLan && !mEndless && ui::button(g, Vector2(540, 404), g.getText(TextManager::PAUSE_RESTART), false, 240))
	{
		store();
		// a training (free, serve / receive drill, a lesson) starts again as
		// that training, not as a normal match
		switchState(mLastStand ? LocalGameState::lastStand() : mDarkSelf ? LocalGameState::darkSelf()
		            : mTrainSetup != TRAIN_NONE ? LocalGameState::training(mTrainSetup, mLesson)
		            : new LocalGameState(mStory));
		return;
	}
	// unified match save: logs and replay tape into history; beside it, in the
	// long matches (ng+, dark self), suspend: only before an own serve or
	// between two sets (greyed out otherwise)
	if (suspendable())
	{
		saveMatchButton(Vector2(260, 470), 240);
		if (ui::button(g, Vector2(540, 470), g.textMgr().translate("suspend match"), false, 240, suspendNow()))
		{
			store();
			suspendMatch();
			return;
		}
	}
	else
		saveMatchButton(Vector2(400, 470), 260);
#if defined(BLOBBY_CHEATS) || !defined(NDEBUG)
	if (mLan && ui::button(g, Vector2(660, 536), g.textMgr().translate("send report"), false, 200))
	{
		LanLog::log("report sent from the pause menu");
		lanStatLine();
		MatchHistory::share("Blobby Volley 3 LAN report", LanLog::report());
	}
#endif
	if (ui::button(g, Vector2(400, 536), g.getText(TextManager::PAUSE_QUIT), false, 240))
	{
		store();
		switchState(exitState());
	}
}

void LocalGameState::debugAddPoint(PlayerSide side)
{
	mMatch->addScore(side, 1);
	playSound(SoundManager::IMPACT, 0.9f);
	Haptics::vibrate(Haptics::Event::POINT);

	if (side == LEFT_PLAYER)
		checkEmperorAwakening();

	if (mMatch->winningPlayer() != NO_PLAYER && !nextSet())
	{
		mWinner = true;
		mWinStart = std::max(1u, (unsigned)SDL_GetTicks());
		finishMatch();
		mRecorder->record(mMatch->getState());
		mRecorder->finalize(mMatch->getScore(LEFT_PLAYER), mMatch->getScore(RIGHT_PLAYER));
		if (mMatch->isPaused())
			mMatch->unpause();
	}
}

const char* LocalGameState::getStateName() const
{
	return "LocalGameState";
}


State::Music LocalGameState::music() const
{
	if (mDarkSelf)
	{
		if (mWinner && mMatch->winningPlayer() == LEFT_PLAYER)
			return Music::TRIUMPH;
		return Music::DARK;   // the emperor's track, slowed down: his shadow, not him
	}
	// the ng++ mirror: the dark self's track
	if (mStory >= 0 && Story::isMirror(mStory))
	{
		if (mWinner && mMatch->winningPlayer() == LEFT_PLAYER)
			return Music::TRIUMPH;
		return Music::DARK;
	}
	// the ng+ final: the emperor is a friend now, a match for the joy of it
	if (mPlusFinal)
	{
		if (mWinner && mMatch->winningPlayer() == LEFT_PLAYER)
			return Music::TRIUMPH;
		return Music::FRIEND;
	}
	if (mStory >= 0 && Story::isFinal(mStory))
	{
		// the emperor's own dark track; a triumph once he is beaten
		if (mWinner && mMatch->winningPlayer() == LEFT_PLAYER)
			return Music::TRIUMPH;
		return Music::EMPEROR;
	}
	return mStory >= 0 && Story::isBoss(mStory) ? Music::BOSS : Music::MATCH;
}

void LocalGameState::lessonStep()
{
	if (!mCoach || mLessonDone)
		return;
	const int before = mCoach->progress();
	mCoach->step(*mMatch);
	if (mCoach->progress() > before && !mCoach->done())
		playSound(SND_BLOCK, 0.5f);
	if (mCoach->done())
	{
		const bool before = Tutorial::allLearned();
		Tutorial::setLearned(mLesson);
		Stats::sync();
		mTutorialReward = !before && Tutorial::allLearned();
		mLessonDone = std::max(1u, (unsigned)SDL_GetTicks());
		playSound(SND_POWER, 0.8f);
	}
}

void LocalGameState::drawLesson()
{
	IMGUI& g = getIMGUI();
	const Tutorial::Info& lesson = Tutorial::info(mLesson);
	// the task: title, what to do, how many so far; until the first one is
	// done also how to do it (then the card shrinks: it covers the sky)
	const float width = 460.f, lineH = 17.f, y0 = 104.f;
	const std::vector<std::string> task = wrapText(g.textMgr().translate(lesson.task), TF_SMALL_FONT, width);
	std::vector<std::string> how;
	if (lesson.how && mCoach->progress() == 0 && !mLessonDone)
		how = wrapText(g.textMgr().translate(lesson.how), TF_SMALL_FONT, width);
	const float yHow = y0 + 40.f + lineH * task.size() + 6.f;
	const float y1 = how.empty() ? y0 + 45.f + lineH * task.size() : yHow + lineH * how.size() + 4.f;
	mLessonCardBottom = y1;
	g.doOverlay(GEN_ID, Vector2(150, y0), Vector2(650, y1), Color(10, 10, 24), 0.8f);
	g.doOverlay(GEN_ID, Vector2(150, y0), Vector2(154, y1), lesson.optional ? Color(200, 120, 230) : ui::ACCENT, 1.f);
	g.doText(GEN_ID, Vector2(170, y0 + 8), g.textMgr().translate(lesson.title), TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(630, y0 + 12),
	         std::to_string(std::min(mCoach->progress(), lesson.goal)) + " / " + std::to_string(lesson.goal),
	         TF_ALIGN_RIGHT | TF_SMALL_FONT | TF_HIGHLIGHT);
	for (std::size_t i = 0; i < task.size(); ++i)
		g.doText(GEN_ID, Vector2(170, y0 + 40.f + lineH * i), task[i], TF_SMALL_FONT);
	for (std::size_t i = 0; i < how.size(); ++i)
		g.doText(GEN_ID, Vector2(170, yHow + lineH * i), how[i], TF_SMALL_FONT | TF_HIGHLIGHT);
	if (!mLessonDone)
		return;

	// learned: the shot plays out first (its flight, the effects), then the
	// card, then the next lesson or back to the list
	if (SDL_GetTicks() - mLessonDone < LESSON_CARD_DELAY)
		return;
	const float since = (SDL_GetTicks() - mLessonDone - LESSON_CARD_DELAY) / 1000.f;
	const float k = std::min(1.f, since / 0.25f);
	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.4f * k);
	g.doOverlay(GEN_ID, Vector2(200, 200), Vector2(600, 420), Color(10, 10, 24), 0.92f * k);
	g.doOverlay(GEN_ID, Vector2(200, 200), Vector2(600, 205), ui::ACCENT, k);
	if (k < 0.5f)
		return;
	g.doText(GEN_ID, Vector2(400, 222), g.textMgr().translate("learned!"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(400, 262), g.textMgr().translate(lesson.title), TF_ALIGN_CENTER | TF_SMALL_FONT);
	// the last lesson of all (the challenge too): the reward
	if (mTutorialReward)
		g.doText(GEN_ID, Vector2(400, 284), g.textMgr().translate("unlocked: the graduate's cap!"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
	const int next = mLesson + 1;
	if (next < Tutorial::COUNT && ui::button(g, Vector2(400, 316), g.textMgr().translate("next lesson"), true, 280))
	{
		mCoach.reset();
		switchState(LocalGameState::training(Tutorial::info(next).mode == Tutorial::Mode::SERVE ? TRAIN_SERVE
		            : Tutorial::info(next).mode == Tutorial::Mode::RECEIVE ? TRAIN_RECEIVE : TRAIN_FREE, next));
		return;
	}
	if (ui::button(g, Vector2(400, next < Tutorial::COUNT ? 376.f : 330.f), g.textMgr().translate("tutorial"), false, 280))
	{
		mCoach.reset();
		switchState(new TrainingState(true, mLesson));
	}
}
