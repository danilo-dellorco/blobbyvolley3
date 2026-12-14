# Changes to upstream Blobby Volley 2

Base: `danielknobe/blobbyvolley2`, branch `master`, commit in `UPSTREAM_COMMIT`
(version 1.1.1 + later fixes). License: GPL-2.0-or-later, see `COPYING`.
Only `src/` and `deps/{lua,tinyxml}` are vendored; game data lives in
`../assets`.

## Android port

- `src/main.cpp`, `setupPHYSFS()`: on Android the base dir is the APK; mount it
  and `PHYSFS_setRoot(apk, "/assets")` so data is read from `assets/`.
- `src/input_device/TouchInput.cpp`: use the first touch device with a valid
  id (> 0) instead of index 0.

## Blobby Volley Enhanced

- **Graphic styles** (`src/GraphicStyle.{h,cpp}`): styles are archives
  `themes/<name>.zip`; the selected one is mounted with `PHYSFS_mountHandle`
  in front of the base data, so it overrides only the files it contains.
  `flat` (the base data) is the default. Stored as `graphic_style` in
  `config.xml`, applied in `main()` before the render manager is created.
- **Graphic options** (`src/state/OptionsState.*`): "graphic style" entry in
  the right column; the button cycles through the styles, OK applies it
  immediately.
- **Hot reload** (`src/RenderManager.h`, `src/RenderManagerSDL.*`): texture
  loading split out of `init()` into `loadResources()`/`freeResources()`;
  `reloadGraphics()` reloads them without recreating window/renderer and keeps
  the current background and blob colours. A selected background that no
  longer exists falls back to `strand2.bmp`.
- `src/TextManager.*` + `lang_*.xml`: new string `OP_GRAPHIC_STYLE`.
- `src/InputManager.*`, `src/state/State.*`, `src/state/LocalGameState.cpp`:
  `mBackground` set on `SDL_APP_WILLENTERBACKGROUND`; a local match pauses
  when the app is sent to background.
- `src/InputManager.cpp`: no `SDL_InitSubSystem(JOYSTICK)` on Android, like
  the original port (SDL_Init in main already does it).

### UI overhaul

- **Proportional text** (`RenderManager.*`, `RenderManagerSDL.cpp`, `IMGUI.cpp`,
  `state/GameState.cpp`): glyph widths are measured from the font bitmaps when
  they are loaded; `RenderManager::textWidth()` is used for drawing, alignment,
  button hit areas and editbox cursors instead of 24 px per character.
- **Screen mode** (`View.*`, `RenderManagerSDL.*`, `InputManager.cpp`):
  `screen_mode` = `stretch` (classic, the 800x600 frame fills the window) or
  `bands` (correct 4:3 aspect, frame centred, dimmed side bands and visible
  wall lines). The canvas is `View::width()` x 600 with a centred SDL viewport,
  so game logic and UI still work in 800x600. Backgrounds are 1400 px wide and
  centre-cropped.
- **New screens**: `state/NewGameState` (players/bots + strength, rules, speed,
  points, background, then play) replaces "start"; `state/SettingsState`
  (tabs game / graphics / controls / network, applied live, saved on back)
  replaces the old options menus (`OptionState`, `GraphicOptionsState` and
  `MiscOptionsState` were removed; `InputOptionsState` is kept for the
  advanced key / joystick setup). `state/UiKit` provides the touch widgets
  (stepper, toggle, colour stepper, tabs, buttons); `IMGUI::doClickArea`.
- **LAN host** (`state/NetworkSearchState.cpp`): the hosted server offers all
  rule files and six speeds (configured ones first) instead of only the current
  ones, so they can be chosen in the lobby; the host's IP is shown.
- `TextManager` + `lang_*.xml`: strings for the new screens (en, it, de, fr, es, cs).
- **Blob customisation** (`BlobParts.*`, `state/BlobEditorState.*`,
  `RenderManager*`, `BlobbyApp.cpp`): face and accessories are overlay sprites
  `gfx/blob/<category>_<name>_<frame>.bmp` (categories eyes, nose, mouth,
  extra, hat; 99x119 = blob frame padded 12 px left/right and 30 px on top),
  drawn untinted over the blob in game and in menu previews. Options come from
  the files (a style can restyle or add parts); the selection is stored as
  `<left|right>_blobby_<category>` (default: round eyes). Editor reachable from
  Settings -> Graphics -> "customize blob", it also holds the blob colours.
- `main.cpp`, `input_device/JoystickPool.cpp`: accelerometer not exposed / opened as a
  joystick on Android (tilting the phone produced continuous UP input).
- **Pause button** (`state/LocalGameState.cpp`): on-screen pause under the
  timer in local matches. The serving player is marked with a small ball next
  to the score (`state/GameState.cpp`) instead of the "!" glyph.
- **Ball sets** (`RenderManager.*`, `RenderManagerSDL.cpp`, `BlobbyApp.cpp`,
  `state/SettingsState.cpp`): `ball` in config.xml; `default` =
  gfx/ballNN.bmp, others gfx/ball_<name>_NN.bmp (found automatically).
- **Field layout from the rules** (`FieldConfig.h`, `GameLogic.*`,
  `PhysicWorld.*`, `DuelMatch.*`, `state/GameState.*`): Lua globals NO_NET,
  GOAL_DEPTH, GOAL_HEIGHT, BALL_BOUNCE, BACKGROUND. Without net the blobs roam
  the whole field; goals add physical crossbars. Used by `rules/soccer.lua`
  (head-soccer: score by pushing the ball into the wall below the crossbar).
- **Special abilities** (`Abilities.*`, `DuelMatch.*`, `PhysicWorld.*`,
  `GameLogic.*`, `state/LocalGameState.*`): power shot, ninja, jetpack,
  mini blob, heavy ball, slow motion, shield, super wall, giant blob,
  extra touches. Cooldowns are scaled by `ability_cooldown` (percent,
  Settings -> game). A point ends every running ability
  (`AbilityState::endAll`); the shield stays armed 12 s.
  - Power shot: the normal hit up to 1.6x faster, following the aim (at most
    55 degrees up) and turned down only as far as needed to clear the net and
    land in the opponent's half before the back wall; light topspin
    (`PhysicWorld::setBallGravity`) when needed. Not applicable (played
    backwards, impossible) -> stays armed.
    It lets the ball leave the hitter (`ignoreBlobCollision`).
  - Ninja (6 s, in place of the old spin shot, too close to the power shot): a
    shadow blob that plays by itself (`PhysicWorld::cloneInput`, team touches
    from `setTeamTouches`; its touches count among the three). First and second
    touch: a set (under the ball in the own half if the player is not there,
    standing just beyond it so the bounce goes up towards the player). Third
    touch, if the ball would not reach the other court: a smash (behind the
    ball, a held jump timed to meet it about 150 px up). Otherwise it waits on
    the free side of the half. `PhysicWorld` swaps blob and clone state and runs
    the normal blob and ball code for it (`swapClone`, `clampBlob`); drawn by
    the renderer (`setBlobClone`) as a dark translucent silhouette with light
    eyes and no parts, so it is never mistaken for the player.
  - Extra touches (the whole rally, a point ends it): only a touch beyond the normal three uses one of the
    two (`Abilities::NORMAL_TOUCHES`).
  - Shield save: a small "saved!" rising from the floor instead of a banner.
  - Super wall: one-way bar in mid-air 85 px from the net in the own half (in
    front of the goal on fields with goals); the rebound goes up and back like
    a block and the attacker's touches are reset (`IGameLogic::onBlocked`).
  - Giant blob / mini blob (the opponent shrinks) scale the hit shape around
    the feet (`DuelMatch::blobSize`, size 1 keeps the original code path). The
    giant (10 s) also jumps about 12 % higher (`Abilities::GIANT_JUMP`).
  - Jetpack (7 s): while jump is held in the air the blob climbs (capped speed,
    ceiling below the screen top); released it falls (`PhysicWorld::jetpackThrust`).
  - Heavy ball: after the own next touch the opponent's hits send the ball
    at 65 % speed (`PhysicWorld::setHitFactor`) until it is back in the own
    half or a point is scored; meanwhile the ball is drawn as a steel ball
    (`gfx/heavyballNN.bmp`, `RenderManager::setHeavyBall`).
  - Extra touches: the next two counted touches are given back
    (`IGameLogic::giveTouchBack`), for any rule set.
  - A shield save shows "saved!".
- **Ability input** (`InputManager.*`, `input_device/TouchInput.cpp`): finger
  down events are collected per frame (multi-touch) with double tap detection;
  the ability button sits at the bottom centre over the net post and its area
  is excluded from movement / jump (`setTouchBlockers`); no double tap, it set
  powers off by accident. `RenderManager::setBlobLook`
  draws blobs scaled / translucent.
- **Blobby Volley 3** (`Global.h` `AppTitle`, `../android/` `it.sixpain.blobby3`,
  activity `it.sixpain.blobby3.Blobby` in Kotlin): new name and application id,
  title logo badge "3".
- **Controls** (`state/SettingsState.cpp`): the touch type stepper labels were
  swapped (0 is the finger / "swipe" mode, 1 the arrow keys); "advanced keys"
  only on desktop (on phones it only repeated the touch type). Ball row shows
  the selected ball spinning.
- **Bots and abilities** (`ScriptedInputSource.cpp`): the touches given back by
  the extra touches ability are not counted in the state the scripts see; with
  the jetpack the bot keeps jumping while the ball is above it. Heavy ball
  against the bot: `CONST_BALL_HITSPEED` follows the weakened hit speed every
  step (hyp014 uses it instead of a hard-coded 13.125) and, while the ball is in
  its half, the scripts see at least 2 touches, so they attack towards the net
  instead of letting weak head touches drop back.
- **Vibration** (`Haptics.*`): SDL haptic rumble on hits / ability / point,
  switches in Settings -> Controls (`vibration*` keys).
- **Ability sounds** (`state/LocalGameState.cpp`, `sounds/ability|power|save|block|metal.wav`
  made by `tools/assets/sounds.py`).
- **Power draft** (`ability_draft`): the picker offers 3 random powers.
- **Training** (`rules/training.lua`): no score, cooldowns at 15 %, "change
  power" button.
- **Statistics / achievements** (`Stats.*`, `state/StatsState.*`), **story mode**
  (`Story.*` data, `state/StoryState.*` map and cutscenes, `LocalGameState(match)`
  overrides the players, rules and points on a private copy of the config). Main menu entries for both;
  credits list this edition.
- **Main menu grid** (`state/State.*`, `state/UiKit.*` `ui::tile`): 3 x 2 tiles
  with icons (`gfx/menu_*.bmp`): vs bot (match setup), vs player (submenu online /
  LAN), story, statistics, options, exit. Watch replay and credits moved to
  a "more" tab of the options (`SettingsState::TAB_MORE`), and go back there.
- **Pause menu** (`state/LocalGameState.cpp` `stepPauseMenu`): volume, mute,
  vibration, shadows (applied at once, saved on leaving), resume /
  restart / save replay / quit; the back key resumes.
- **Story looks**: every opponent has its own colour and blob parts
  (`Story::Look`), only for the match and its scenes; the own parts come back after it.
- **Vibration by kind of hit**: light for a set / dig, strong for a spike
  (ball sent flat or down towards the opponent).
- Menu tiles are drawn with one generated panel `gfx/menu_tile.bmp` (flat style;
  the pixel style draws its own on a pixel grid).
- **Game guide** (`state/GuideState.*`, Options -> "..."): pages on rules,
  controls, physics, powers, modes, rule sets and bots with illustrations
  `gfx/guide_*.bmp` (made from the game sprites by `generate.py --only guide`).
  Texts in English and Italian (other languages fall back to English).
- Settings tab bar: tab widths follow the labels ("..." tab is narrow).
- **Story mode** (replaces the tournament): 4 chapters x 4 matches + the final,
  difficulty growing with script, strength, points and powers (see `Story.cpp`).
  Cutscenes (`StorySceneState`): typewriter dialogue, both blobs on the arena
  (`IMGUI::doBlob(..., player)` / `RenderManager::drawBlobOf` draw one side
  with its parts), versus card, retry / map after a loss. Progress in
  `story_progress`.
- **Several abilities per player** (`AbilityState` slots, up to 5), each with its
  own cooldown; bots use every slot, the HUD shows a row of icons for them.
  `consume(side, ability)` ends just the one that did its job.
- **Free translations** (`TextManager::translate`): every language file entry is
  also kept by its English text, so texts that are no UI string (the story) can
  be translated (Italian in `lang_it.xml`, other languages fall back to English).
- **Classic background** (`backgrounds/classic.bmp`, the original Blobby Volley 2
  beach with the sponsor banners): arena of the emperor; hidden from the
  background lists (`Story::filterBackgrounds`) until the story is completed
  (`story_completed`, kept after a restart).
- **Music** (`SoundManager::playMusic`): a looping track mixed in the audio
  callback with a one second cross fade; `BlobbyApp::updateMusic` picks it every
  frame from `State::music()` (menu / match / boss / emperor track: a story boss from its
  versus card on, `sounds/music_*.wav` made by `tools/assets/Music.java`).
  Config `music_menu`, `music_game` (also the boss track),
  `music_volume`; new Settings tab "audio" (volume, mute, music) and a music
  switch in the pause menu.
- **Game speed** (`gamefps`, presets `ui::SPEED_FPS`): Settings -> game and the
  pause menu (applied at once).
- Font: `ù ú û` and capital `È Í` map to the plain letters (Italian "più").
- Settings tabs are icons (`ui::iconTabBar`, `gfx/tab_*.bmp` made by
  `tools/assets/TabIcons.java`): six labels did not fit in one font size.
- "show fps" (`main.cpp`): the frame rate is also drawn at the bottom of the
  screen; before it went only to the window title, invisible on phones.
- **Frame rate apart from the game speed** (`SpeedController`): originally one
  loop iteration = one game step, so the frame rate was the game speed. Now
  the loop runs at `max_fps` (30/60/90/120, Settings -> game) and
  `LocalGameState` does `takeSteps()` game steps per frame (fixed step at
  `gamefps`), drawing `GameState::presentGameUI` interpolated between the last
  two steps (`rememberDrawState`, `stepFraction`). Network game and replay
  keep the old locked loop (`State::lockedToGameSpeed`). Android 15 holds games
  at 60 Hz unless they ask: `RenderManagerSDL::requestFrameRate` calls
  `ANativeWindow_setFrameRate` (looked up with dlsym, API 30+), renewed every
  2 s by `BlobbyApp::step`.
- **Bot skill 0..100** (`ScriptedInputSource::setSkill`, config `*_bot_skill`):
  the original difficulty (`*_script_strength`) only adds tiny errors, even at
  its weakest the bots hardly miss. Below 100 the skill layer adds a pause
  after every touch of the opponent (up to 0.4 s), misjudged balls (read
  40..100 px off while far, the error shrinking as the ball comes closer, up to
  55 % of the balls) and evenly slower moves (up to 30 % fewer
  steps). Match setup presets 25 / 50 / 75 / 100; the story (no more axji)
  goes from 15 (first henchman) to 100 (the emperor). Also fixed: the
  original blob position error was only applied to left-side bots.
- **Changelog** (`state/ChangelogState.*`, Settings -> "..." -> changelog):
  the changes of every version in pages, from `changelog_<language>.txt`
  (English and Italian; others fall back to English). Version of this edition
  in `Global.h` `BLOBBY3_VERSION`, kept in sync with `VERSION`.
- **Final cinematic** (`LocalGameState::drawEmperor`, phases `CINE_*`): at half
  the points the emperor transforms slowly (dark falls, he grows and turns
  crimson, face and beach change under a flash), talks are typed out and go
  on with a tap (`cineTalk`), the hero awakens (rainbow / pure light), the
  match resumes. Then he plays a giant with five powers, the hero has the
  mystery power (`updateMysteryPower`, `AbilityState::replaceAbility`: a
  rainbow "?" while recharging, a random power when ready). `StormFx`:
  graphic lightning on the dark beach, also in the scenes after a loss.
  Music: `TRIUMPH` (tools/assets/Music.java) after a win, the emperor's
  track after a loss. Story reset moved to Settings -> "...".
- **Final balance**: the emperor plays at skill 98, 92 once transformed
  (`ScriptedInputSource::setSkill` at the end of the cinematic); his powers
  recharge at 130 % (`AbilityState::setSideCooldownScale`) and are announced
  by a growing glow in the power's colour with its icon above his head,
  `Story::EMPEROR_TELEGRAPH_MS` before he uses them. A ball crossing the net
  gives that side its touches back (the shield / wall could return a ball to a
  side that had used its three touches). Glowing blob (`<side>_blobby_glow`,
  blob editor) unlocked by the story. `IMGUI::doGlow`: glows in the gui
  drawing order, so they show above gui backgrounds (story scenes, editor).
- **Impact effects** (`impact_fx`, Settings -> graphics; `LocalGameState::impactStep`):
  a power hit (`Fx::ballTrail`: power shot, super smash) and whatever stops it
  (a blob touch, floor, wall, net, super wall, shield) add a burst (star,
  ring, sparks), a short camera shake and a squash-and-stretch wobble of the
  blob (`RenderManager::setBlobSquash`). Looks only.
- **Camera** (`RenderManager::applyCamera`, SDL only): after the world and its
  effects are drawn the scene is copied out of the render target and drawn back
  zoomed around a point (the fraction of the integer source rect goes into the
  float destination, no jitter); the HUD (IMGUI queue) is drawn later, so it
  stays still. The shake uses the smallest zoom that hides the frame edge.
- **Final point cinematic** (`final_cinematic`, Settings -> graphics, off in
  training): the winning step starts `FINAL_SLOWMO` (the match keeps
  stepping at 0.2x, the camera zooms on the ball, letterbox bars; stops before
  a RESET_BALL), then `FINAL_REPLAY` (the rally recorded since the serve,
  `CineFrame` = match state + blob sizes, shadows, heavy ball, fire trail;
  slower near the point, camera following the ball), then `FINAL_WINNER`
  (zoom on the winner hopping, `drawWinnerWorld`). A tap skips (not in the
  first 0.9 s). New score card for every local match (`drawWinnerCard`):
  trophy, score boxes in the players' colours, time, achievements, confetti
  when a human won; buttons under the field.
- **Jetpack fix**: a power could be started while the ball was dead; its timer
  only runs with the ball in play, so a bot's jetpack never ended, the bot
  hovered and the serve (server on the ground) never came. `useAbility` now
  needs a valid ball, bots do not try then, and a dead ball ends every power
  each step.
- **Guardian orbs** (`Ability::ORBS`, id `orbs`; the old id `slow` is read as
  orbs; slow motion removed): 14 s, three orbs on an ellipse around the blob
  (`PhysicWorld::orbPosition`, kept in the own half and above the floor). A
  ball of the opponent (team touches 0) that hits one bursts it;
  `DuelMatch::orbReturn` sends it back as a soft lob to the middle of the
  other half (no smash: at the net it would be unbeatable), no touch, the
  attacker's touches reset (`onBlocked`). The power ends with the last orb.
  Icon `gfx/ability_orbs.bmp` (`generate.py`, also in the pixel theme).
- **Ninja block**: only after the player's hit on the shadow's set (the
  shadow's touch was the last one of the attack) that crosses the net, and
  `Abilities::NINJA_BLOCK_DELAY` steps after it (`PhysicWorld::mBlockState`);
  then the shadow stands at the net and jumps when the ball is near it on the
  other side, until the ball comes back. With three touches used it never
  touches the ball (no fourth touch). The shadow lasts 10 s (was 8) and blinks
  3 times, slowly, in its last 2.4 s (`NINJA_BLINK_STEPS`).
- **Bots and power shots** (`ScriptedInputSource`): the scripts now know the
  topspin of a power shot (`IScriptableComponent::setSimulationBallGravity`:
  `CONST_BALL_GRAVITY`, the simulation world, hyp014's own `g`); before, every
  prediction of such a ball was wrong. A ball coming at the bot faster than
  1.1x the normal hit (power shot, ninja super smash) gives a short
  reaction delay (2..4 steps, +8 for a weak bot) and, with a chance of about
  20 % (more for a weak bot), a bad read: the ball seen 110..150 px off until
  it is down. The same chance for every script; at full strength the bots
  return about 80 % of the power smashes on average (`abilitytest`: 47..100 %
  by script).
- **Flat effects** (with `impact_fx`; `RenderManager::drawSprite`,
  `gfx/fx_star|ring|spark|puff.bmp` made by `generate.py --only fx`: white
  fill tinted by the engine, ink outline like the blobs): impact star, shock
  ring and sparks on power hits and their receptions; a normal smash gets a
  thin warm ring around the ball and a 1.6 px shake; the power shot trail is a
  row of puffs.
- **Contact effects** (the `blood` setting, shown as "contact effects";
  `Blood.cpp`): instead of blood drops a small ring on the contact point and
  a few short sparks (flat sprites).
- **Headless ability checks** (`abilitytest.cpp`, target
  `blobby-abilitytest`, not part of the app): jetpack after a point, power
  shot, orbs, ninja block, bots against power shots. On Android: push the
  binary with `libSDL2.so`/`libphysfs.so` and `api.lua`, `bot_api.lua`,
  `rules_api.lua`, `rules/`, `scripts/` and run it with `adb shell`
  (`FileSystem` starts PhysFS without the Java side then).
- **Heavy ball, progressive** (`Abilities::HEAVY_BALL_FACTORS`,
  `DuelMatch::hitFactor`): the victim's reception at 65 % of the normal hit
  speed as before, the second touch at 78 %, the third at 90 % (picked by the
  team's touches so far); it still ends when the ball is back in the
  shooter's half. Before, every touch was at 65 %: the ball could hardly be
  brought over. Bots get the speed of their next hit (`CONST_BALL_HITSPEED`)
  and are told it is their last touch only on the reception.
- **Effects in the final replay** (`LocalGameState::FxScene`, `StepFx`): the
  ability effects (shield, wall, orbs, ninja haze, jetpack, auras, trails,
  super smash glow) are drawn from a scene (`captureScene`) that every replay
  frame keeps, interpolated (`lerpScene`); the one-shot effects of a step
  (impact bursts with their shake, contact sparks, squashes, the smash ring)
  are kept with its frame and fired again when the replay passes it
  (`fireStepFx`). The slow motion runs `afterStep` too.
- **Rising tempo** (experimental, `ball_tempo`, Settings -> game, off by
  default; `DuelMatch::tempo`): a level 0..5 for the rally. A smash over the
  net (sent flat or down, normal or super) raises it by one; so do two direct
  returns (one touch each) in a row and every further one (`tempoCrossed`);
  a set lowers it at its touches: the 2nd touch of a team -1, the 3rd -2 more,
  and breaks the chain (`tempoTouched`); a ball sent back without a touch
  (wall, shield, orb) changes nothing; back to 0 with every serve (its flight
  does not count). The tempo does not change the hits: the ball's clock runs
  faster (`PhysicWorld` ball time scale, `DuelMatch::ballTimeScale` = 1 + 7 %
  a level), so the flights and bounces are the same curves, flown faster; the
  contact intensity (sound, sparks) grows with it. Bots get the ball's speed
  and gravity per step at that clock (exact for their predictions). Shown by
  flat puffs behind the ball (yellow to red) and five pips right of the time.
- **Rising tempo, kinds of touches** (`DuelMatch` BALL_HIT_BLOB, `tempoCrossed`):
  a smash is a hit sent flat or down forward (v.y > -3, forward > 4) or a
  power shot (a wider angle made the tempo rise too often). A direct smash or a block (a
  first touch at the net) raises the tempo at once, also right after the
  opponent's set; other direct returns need two in a row; an attack of
  several touches closed by a smash raises it too. The ninja's touches and
  smashes never slow it. A touch backwards off the back wall straight over is
  a direct return. At most one rise every `TEMPO_RAISE_GAP` (15) steps, so
  blocks bouncing between both blobs at the net count once.
- **No double tap** (`InputManager::addTap`, `LocalGameState::abilityInput`,
  settings, pause menu, guide): powers only from the button, on touch only
  with a finger coming down on it (`doClickArea` there is desktop only: a
  finger lifting over the button while moving the blob set the power off).
- **Side out notice**: a rally won without a point (classic rules: only the
  serving side scores) shows "side out: serve changes" for 1.6 s.
- **Rising tempo, point**: a point resets the tempo (and the ball's clock) in
  the same step. Bots: the fast-ball surprise counts the ball's clock too (at
  the highest tempo they return about half of the normal smashes,
  `abilitytest`).
- **Ninja sequence effects** (`AbilityState::Fx` `ninjaReceive`,
  `ninjaSet`, `ninjaSmash`); the super smash is armed only by the sequence
  player -> shadow (`DuelMatch::mFirstTouchByPlayer`); the power shot fires
  only on a hit in the air (`DuelMatch::powerShot`), a ground touch leaves it
  armed; flat pixel auras for the powers (`drawPixelAura` in
  `LocalGameState.cpp`) instead of glows.
- **Ability button**: with one human it sits just beside the net post in the
  other half (right of the post for the left player), no longer over the
  post; only a finger that comes down on it belongs to it
  (`InputManager::mButtonFingers`, by finger id): a finger sliding over the
  button towards the net keeps moving the blob.
- **Lighter auras and ninja effects**: `drawPixelAura` is a thin halo of 4 px
  squares hugging the blob's outline (breathing in 2 px steps, a square lit
  here and there, a fainter ring further out, a few embers from the head);
  the ninja shadow has no aura again (plain black); the ninja attack effects
  are small: a ring at the reception, a little star over the shadow's set, a
  light golden aura and a thin ring on the ball while the super smash is
  ready, a ring at the smash.
- **Heavy ball**: the victim's touches at 65 / 72 / 82 % (was 65 / 78 / 90 %).
- **Advanced serve (beta, config `advanced_serve_beta`)** (`Serve.h`,
  `DuelMatch::serve*`, `IGameLogic::onToss/onServiceFault`): the server holds
  the ball on its head (a little towards the net) and walks in its serve zone
  (x <= 280) while a power gauge swings (82-step triangle wave, counted in game
  steps); jump locks it (auto-lock at 0.5 after 5 s), 15 steps later the ball
  is tossed straight up (top at y ~ 150). The server then has ONE touch: a
  second one before the ball is over the net, or the ball down in its half, is
  a service fault (scored by the rules as the ball on its ground). The power
  scales the speed of that touch (float 0.82, 0.88..1.18 linear, spike 1.25,
  cap 1.28; float/spike ball gravity 0.9/1.1); a flight shorter than 49 steps
  is slowed down (anti ace). No ability for the server during the serve.
  Bots: `ScriptedInputSource::serveInput/planToss` play every bot's serve
  (the scripts know nothing of it): a power by level, the toss simulated with
  the real physics for the place and moment of the touch, errors by skill;
  the receiving bot gets a reaction delay by skill. HUD and effects in
  `LocalGameState::drawServeHud/drawServeFx/serveEvents` (impact bursts,
  squash, `fx_ring`/`fx_spark`, recorded in `StepFx`). Local matches with a
  net only; replays of such matches play the classic serve (like tempo).
  Headless checks: `BV_SERVE=1 blobby-abilitytest` (the binary gets an rpath
  to `/data/local/tmp/bv` on Android).
- **Touch: every touch device**: `TouchInput` and the calibration read the
  fingers of all touch devices (only the mouse's simulated touches are left
  out); before only the first device with a positive id was read, and a phone
  (or an emulator) with several touch devices ignored the real screen.
- **Follow finger mapping** (`TouchZone.h`): one affine map shared by the game
  and the calibration screen, to the real blob limits (0..360 / 440..800 with
  a net, 33..767 without); zones (movement, dead band, jump) identical in both;
  range at least 12 % of the screen, net edge at most 60 %; presets in one
  table (classic now 0-45 %: 1:1 with the screen in stretch mode).
- **Bots play with their ninja shadow** (`ScriptedInputSource::teamInput`,
  meant to grow into the 2v2 team play): the touches go by role. First touch:
  the bot receives with a pass from the ground towards the shadow (the
  shadow's own set rule), not a ball straight back; second touch: the
  shadow's, the bot keeps clear, does not jump and waits at an attack spot
  near the net (the shadow sets to where the player stands); third touch on
  the shadow's set: the bot smashes with the shadow's timing (the super smash
  fires). If the shadow cannot reach the ball, or the ball is too fast to get
  under on foot, the script plays. `BV_TEAM=1 blobby-abilitytest`: 19/20
  super smashes for every bot (0/20 before; the scripts took the second
  touch themselves).
- **Coin toss** (`LocalGameState::stepCoinToss`): after the power picker a
  golden coin decides the first serve (before: always the left player). The
  human (the left one with two humans) calls blob or ball, bots alone just
  flip; the winner gets `DuelMatch::setServingPlayer` (classic and advanced
  serve alike), the whistle comes then. Not in training. Sprites
  `gfx/coin_{blob,ball,edge}.bmp` from `generate.py`/`pixel.py`/`comic.py`
  (`--only coins`); the flip squashes a face vertically over stacked rims.
  Sounds `coin_flip.wav`, `coin_land.wav` (`sounds.py coin_flip coin_land`).
- **Match log** (`MatchLog.*`): `DuelMatch::setLog` feeds it every
  step (`stepEnd`: serves, touches with their kind, net, walls, points with
  the reason and a trace of the last 2 s: positions and inputs every 3 steps)
  and where a power is used (`useAbility(side, slot, reason)`: a bot's reason)
  or does its job (`powerFx`: power shot fired / kept and why, shield saved,
  orb burst, wall blocked, heavy ball, ninja set, super smash). Two formats
  from the same entries: `technical()` JSON lines (format `bv3-matchlog`),
  `human(lang)` a plain account rally by rally (English / Italian, only the
  characters of the game font). No graphics: the bench writes the same logs.
- **Match history** (`MatchHistory.*`, `state/MatchHistoryState.*`, Settings
  -> "..." -> match history): only when asked ("save log" next to "save
  replay", pause menu and end of the match: `saveLogButton`) `LocalGameState`
  writes `<base>.jsonl`, `.txt` and the replay `.bvf` at the end of the match
  or when it is left (at once if pressed after the end); kept: 40 matches, 12
  with the replay. Plain files in the app's
  external files folder (`/sdcard/Android/data/it.sixpain.blobby3/files/history`,
  `adb pull` works). The screen lists them, shows the account (drag to
  scroll), watches the replay, shares the text or the JSON (Android share
  sheet through JNI, `MatchHistory::share`; the clipboard elsewhere), deletes.
- **Ball marker** (`RenderManagerSDL::drawBallArrow`): the 5x5 blinking dot
  over the ball is a yellow arrow with a dark rim (readable on any
  background), shown only while the ball is above the screen. With a skyball
  in the air (`LocalGameState::skyFlightStep` -> `setSkyballMarker`) it blinks,
  half of the time visible, until the ball is back in the picture. The skyball
  rises as a blue comet (`drawSkyComet`). Its top is `Serve::SKY_TOP` = -750
  (was -450); coming down its fall speed is held at `SKY_FALL_MAX`
  (`DuelMatch::skyFallStep`, counted by `skyShot` / `Serve::skyFlightSteps` and
  by the bots' serve search), so it re-enters as fast as the old, lower one.
- **Ground float** (`DuelMatch::serveShot`, `Serve::FLOAT_GROUND_*`): a perfect
  float met from the ground leaves flat at its own pace on the lowest line
  that clears the net, so it breaks past the net (before: a lob, or into the
  net when met from behind the ball).
- **Final arena**: the original Blobby Volley 2 beach `backgrounds/original.bmp`
  (crimson `original_dark.bmp` once the emperor transforms); `classic.bmp`
  (crowd, sponsors) is kept for the after-story matches.
- **Replays of whole matches** (`FrameTape.*`, `LocalGameState::watch`): the
  old replays recorded the inputs and simulated again without the powers,
  the advanced serve or the tempo, so they went their own way after the first
  power. Now every step's `TapeFrame` (match state + `FxScene` of the powers +
  serve / tempo / time) goes into a `FrameTape` (each frame XOR the previous
  one, zlib while recording; the step's one-shot effects `StepFx` as extra
  bytes). `LocalGameState` in watch mode draws the frames like the replay of
  the final point (`drawFrame`, `fireStepFx`): no simulation. Controls: play /
  pause, speed 0.25x..4x, previous / next rally, tap the bar to jump, marks at
  the points. "Save replay" writes `replays/<name>.bvf`; the replay list shows
  `.bvr` (network games, old player) and `.bvf`. Links zlib (`-lz`, NDK).
- **Bot powers in one place** (`BotAbilities.*`): the rules of
  `LocalGameState::abilityInput` moved out, shared with the bench, each with
  a reason for the log. Shield: emergency only when the ball comes down in
  the own half where the bot cannot get to it anywhere on its way
  (`reachable`: on foot or with a jump, walls bounce) in its last 30 steps;
  preventive at the first attack of the opponent in a rally (16 %, 28 %
  behind by 2, 60 % at the opponent's match point; later attacks 1/5 of it).
  Power shot armed when jumping at a ball over the head or for the third touch.
- **Shield save** (`DuelMatch::shieldStep/shieldSave`): the ball is caught
  `SHIELD_HEIGHT` (50 px) above the floor, where it is drawn, unless the blob
  (or its shadow) is within `SHIELD_BLOB_NEAR` of it; it goes up (vy -15)
  towards the middle of the own half and the saver's touches start again.
  Before it bounced off the floor with the incoming pace (into the net, the
  wall) with the touches still counted, and for hyp014 a ball on the floor
  is a dead ball (`bally() < 140`: it stops playing): the bots lost every
  saved point (bench: 3 of 3; now about half the saved rallies are won).
- **Power shot only on a real attack** (`DuelMatch::powerShot`): a jump of at
  least `POWER_SHOT_MIN_HEIGHT` (70 px), the ball not behind the blob's centre
  (`POWER_SHOT_BEHIND`) and above it; at most `POWER_SHOT_MAX_UP` (0.30 rad)
  upwards (was 0.96: with topspin that was the strange lob). Never on a touch
  of the ninja's shadow. Otherwise it stays armed (logged with the reason).
- **Receiving the advanced serve** (`ScriptedInputSource::receiveAssist`):
  with the lower jump hyp014 (own jump model) jumped at hard serves passing
  over it, they hit the back wall and came down in front of it: the director
  lost 25 % of the serves as aces, up to 5 in a row (bench `--deep`). Until
  its first touch the bot now goes to where the ball first comes down to head
  height (walls bounce) and does not jump; the script plays it from 8 steps
  before. Its misreads (skill, fast ball) move that spot. Bench: 2 % aces.
- **Headless match bench** (`matchbench.cpp`, target `blobby-matchbench`,
  `tools/bench/run_bench.ps1`, `tools/bench/analyze.py`): whole bot vs bot
  matches (any scripts / skills / powers, a story opponent, advanced serve,
  tempo, a fixed server, `--lock`/`--deep` serves via `BV_LOCKTARGET` /
  `BV_SERVEDEEP`), the match log of each, watchdog notes (ball / blob out of
  the field, NaN), a summary; analyze.py: point reasons, aces by power and
  depth, powers by reason, power shot / shield outcomes, streaks.
- **Touch settings read from config.xml** (`InputManager::beginGame`,
  `InputOptionsState`): the settings screen and the calibration save
  `blobby_touch_type`, `touch_min_x`, `touch_max_x` in config.xml, but the game
  read them from inputconfig.xml: the arrow keys never worked (always swipe)
  and the calibrated touch area was ignored.
- **LAN match in lockstep** (`LanSession`, `state/LanMatchState`,
  `LocalGameState::lan`): the host (left) opens a RakServer on
  `LanSession::PORT` (BLOBBY_PORT + 1), found by a broadcast ping
  (`LanFinder`); the guest (right) joins. HELLO (protocol, version, player:
  name, colour, BlobParts) / WELCOME (the host's `LanSettings`: rules, points,
  speed, powers, cooldown, draft, advanced serve, tempo, coin toss). Both
  phones then run the whole `LocalGameState` with the host's settings: every
  step needs both inputs; the own one is made `delaySteps()` ahead (half
  the worst recent round trip + 12 ms, 3..20 steps) and a step is played only
  when the other's is here (a phone that has played less than the other one
  plays up to 3 extra steps a frame). The steps travel UNRELIABLE every frame,
  each packet with all the own steps not yet confirmed (and the send time /
  echo for the round trip): RakNet's reliable stream (5 packets in flight,
  acks held back, resends after 150 ms or more, head-of-line blocking) made
  the first version stop every moment on Wi-Fi. A power tap travels in its step (`Step::power`) and
  fires before it on both phones. The power pick (`ID_LAN_PICK`, then the same
  fresh `AbilityState` on both) and the coin toss (the guest calls, its face
  travels) come before step 0; pause stops only the steps, so it is a plain
  message. The host sends a checksum every 60 steps (`lanHash`), the guest
  shows "out of sync" if its own differs. Rematch when both ask (the session
  is reset at that point of the ordered stream). The old LAN list
  (DedicatedServer, no powers) is behind "classic servers".
- **Deterministic trigonometry** (`DetMath.h`): the simulation (DuelMatch,
  PhysicWorld) uses `det::sin/cos/atan2` (Taylor series in double, + - * /
  and sqrt only) instead of the C library, whose last bits may differ between
  Android versions and would split a lockstep match. Same float results as
  the library in a 288k-sample check.
- **Set scores** (`MatchSets.h` `setScoresText`, `MatchLog.*`, `MatchHistory.*`,
  `state/MatchHistoryState.cpp`, `state/LocalGameState.*`): a multi-set match
  kept only the last set's score (`nextSet` starts it again from 0:0), so the
  log, the saved matches and the statistics showed that one. Every set's
  final score is now recorded (`LocalGameState::mSetScores` / `setScores()`,
  filled by `recordSet` in `nextSet` and, for the LAN guest, in `takeSets`)
  and passed to `MatchLog::setEnd`: the log's "end" line has
  `"set_scores":[[15,12],[9,15]]` (old logs have none), its title is the sets
  won, the text account, the saved match list / detail and the winner card
  (result and statistics page) show "set scores: 15-12  9-15  15-13"; the
  points of the card and of the totals (`Stats`) are summed over the sets.
- **Touch arrows** (`TouchArrows.*`, `input_device/TouchInput.cpp`,
  `Haptics.*`, `state/SettingsState.*`, pause menu): the arrow keys touch
  scheme draws its arrows (left / right in the own half, jump in the other,
  lit while pressed) at the bottom of its zones; Settings -> controls ->
  "show arrows" (`touch_arrows_visible`, on; also in the pause menu) and
  "arrow vibration" (`touch_arrows_haptic`, off: `Haptics::Event::ARROW`, a
  short tick on a new press, under the master vibration switch).
- **Chat and emotes** (`state/QuickChat`, `LanMatchState` lobby, `LanSession`
  `ID_LAN_CHAT`, Settings -> network "chat and emotes", config `quick_chat`,
  default on): 8 emotes (`gfx/emote_*.bmp` from `tools/assets/emotes.py`: the
  font has no emoji) and 8 short phrases. LAN: once both phones are connected
  a lobby shows a chat log, a line to type (the IMGUI edit box, the phone's
  keyboard on a tap), one-tap emotes / phrases and "ready"; the match starts
  when both are ready (a phone with the chat off sends READY "off" and goes
  straight to the match). `ID_LAN_CHAT` (kind TEXT / QUICK / READY + a
  string) goes reliable on the ordered channel, outside the steps, so the
  simulation never sees it; unknown kinds / keys are ignored, a quick message
  travels as its key (each phone translates it). In a match (`MatchChat`,
  `LocalGameState::stepQuickChat`): a small button left of the pause button
  (a touch blocker, never mirrored) opens a picker; the message pops up as a
  speech bubble over the sender's blob for 2.3 s (in the scene's mirrored
  gui, so the guest sees it over the right blob; beside the blob on the
  winner screen). Bots (also story) answer now and then: a point won / lost
  (~30 %), a long rally, a power, the end of the match, a player's emote;
  at least 6.5 s apart, with their own random numbers. Nothing in the
  cinematics, in replays or with two humans on one phone (no button).
- **The dark self** (`Story` dark self data, `DarkSelf.*`, `DarkAura.*`,
  `state/DarkSelfScene.cpp`, `scripts/darkself.lua`, `StoryState`
  `DARK_WIN` / `DARK_LOSE`): the secret boss after the ng+. Winning the ng+
  final leads (until it is beaten) straight into `LocalGameState::darkSelf()`;
  the ng+ map offers it again once the ng+ is complete. A cinematic on the
  field before the power picker: the hero boasts to the emperor, flickers
  between a blinding glow and black while the dark aura tears out of him and
  the ground quakes, cries out, splits (a copy of him leaps over the net, the
  emperor fades away), the talk, "fight!". The dark self is the player's own
  blob (`Story::heroLook`), ash grey (`Story::darkSelfColor`: about 12 % of
  the saturation), in an aura of dark matter (`DarkAura`: curved swaying
  spikes `gfx/fx_tendril*.bmp` from `tools/assets/darkfx.py`, haze, motes;
  `IMGUI::doSprite` for the editor). Best of 3 sets to 12. Its powers
  (`DarkSelfPowers`, also `blobby-matchbench --rpowers dark`): the ninja in a
  permanent slot (`AbilityState::setPermanent`: always on, survives the
  points) and two wild slots that draw a new random power after every
  recharge ("?" on the HUD meanwhile). Beating it sets
  `story_darkself_beaten` and unlocks the dark aura for the own blob (blob
  editor, `<side>_blobby_darkaura`, `Story::darkAuraOn`).
- **Powers for bot scripts** (`ScriptedInputSource`, `bot_api.lua`): a script
  with `SCRIPT_POWERS = true` plays its own powers: `power_count`,
  `power_id(slot)`, `power_ready`, `power_cooldown`, `find_power`,
  `use_power(slot, reason)` (queued, `takePowerRequest`, used by the game and
  the bench instead of `BotAbilities`), `my_power_active` / `opp_power_active`
  (`*_left`), `extra_touches`, `clone_pos`, `my_size` / `opp_size`,
  `heavy_against`, `game_tempo`; `CONST_SCORE_TO_WIN`; `__RESUMED` = 1 after
  steps the game played for the bot (serve, team play). `darkself.lua`:
  hyp014's ball reading, a mood (aggression) that drifts with the score, the
  rally, streaks and chance, a plan re-chosen at every touch (set, high /
  low attack, placement away from the opponent, lob over a wall / orbs),
  a short reaction after the opponent's touch, a wandering waiting spot, and
  a reason for every power. The bot's jump smash on the ninja's set is left
  to the script when the set comes down more than 125 px from the net (no
  fast flight lands in from there).
- **Set break** (`LocalGameState::startSetBreak` / `stepSetBreak`): between
  two sets of a local match (not LAN): the last 2.5 s of the rally that won
  the set at 135 % speed, then a card with who took it, every set's score
  and the sets; a tap skips either.
- **Shield save under a jumping blob**: the saved ball ignores the own blob
  until the top of its curve (it was hit from below and sent straight down).
- **Rising tempo**: level 1 needs 6 progress units (was 3); a duel at the
  net adds 1 / 2 units instead of jumping to level 1.
- **Rainbow glow** (`state/BlobEditorState`): the rainbow is no longer a
  colour of the colour row but a choice of the glow row (off / glow /
  rainbow / emperor's aura / dark aura): the blob's colour cycles and it
  glows. Unlocked with the glow by the story (`Story::completed`); the
  colour underneath is kept. A rainbow set before is ignored in matches and
  LAN until then (`LocalGameState::init`, `LanSession`).
- **Suspended matches** (`Story::Suspended`, config `story_suspended`,
  `LocalGameState::suspendMatch` / `applyResume`): the matches of the ng+
  and the dark self (best of three sets) can be put aside from the pause
  menu, or from the card between two sets, but only before one of the
  player's own serves or at the start of a new set; the map then offers
  "resume" with the sets and the score, and the match goes on at that score,
  with that server, from that time (no talk, no coin toss, no cinematic).
  One at a time; taken back when resumed. The restart of the dark self
  restarts the dark self (it started a normal match).
- **The ng+ emperor** is the classic red emperor as a giant from the first
  point on the first beach (no transformation, no storm). The dark self's
  cinematic starts there; under the flash of the split the beach goes dark
  (`backgrounds/original_void.bmp`) and gusts of black wind
  (`gfx/darkwind.bmp`) blow across it for the whole match
  (`RenderManager::addUnderlay`: over the background, behind everything).
- **Endings of the dark self** (`StorySceneState` `DARK_WIN` / `DARK_LOSE`,
  `Story::MERGE`): won, the dark self leaps back into the hero under a flash
  of light and the beach is light again; lost, it takes him (the hero keeps
  the dark aura and the eyes of black fire).
- **The emperor's last stand** (`LocalGameState::lastStand`,
  `StorySceneState` `LAST_WIN` / `LAST_LOSE`, `Story::lastStand*`,
  `Story::DISSOLVE` / `FALL`): after the loss the emperor storms onto the
  beach and offers (yes / no) to let the player play him: the transformed
  emperor (his face and colour, a giant, his fire), with his five powers,
  one touch button each (`lastStandButton`; S / the pad fire the first one
  ready), against the dark self. Won: the dark self falls apart, the
  emperor turns back and wonders if this was the game he wanted; it unlocks
  his aura (`story_emperor_aura`, `Story::emperorAuraUnlocked`; no longer
  the ng+). Lost: the emperor sinks into the dark, the total defeat. The ng+
  emperor offers a challenge to get better and grows into a giant in his
  talk (`Story::GROW`). `drawBlobOf` draws the size of `setBlobLook`.
- **New advanced serve** (`Serve.h`, `DuelMatch::serveInput` / `toss` /
  `tossVelocity` / `underhandShot`, `ScriptedInputSource::serveInput`,
  `LocalGameState::drawServeHud`): HOLD shows an arrow swinging from behind
  to ahead of the ball (`Serve::aim`, `AIM_PERIOD`); a press of jump fixes
  it (CHARGE, a new phase; the blob stands still); while jump is held the
  gauge swings 0 -> 1 -> 0 as an arc around the ball; the release is the
  toss: its height from the gauge (`tossHeight`), its lean from the arrow,
  always coming down in the own court short of the net. The strength of the
  touch is the server's (`Serve::hitSpeed`: how fast the toss falls, the
  run-up, the jump), capped at `SPEED_CAP`, with `MIN_FLIGHT` kept; the
  perfect float / spike are the ends of the gauge as before. No new state
  fields (during CHARGE `power` holds the fixed arrow), so LAN snapshots and
  saved replays keep their layout. Bots choose an arrow by style and release at
  the power they want; they plan the touch around where a leaning toss
  comes down. Also: `DuelMatch::step` walks the events by index (a handler
  adding events could leave the range-for's reference dangling).
- **Underhand serve button, swing, float drift & skyball polish** (`Serve.h`,
  `DuelMatch.*`, `RallyState.*`, `LocalGameState.*`, `RenderManager*`,
  `ScriptedInputSource.cpp`, `hyp014.lua`, `darkself.lua`):
  - Underhand serve moved from the green arrow stretch to a toggle via the
    green power button (`toggleServeUnder`, `serveButtonShown` /
    `serveButtonInput`; `lanPower` in LAN); releasing jump starts an animated
    underhand swing (`strikeStep` / `strikeTotal`, `RenderManager::setBallOffset`)
    into `underhandShot` (raw velocity `underVelocity`, no auto-aim; bots pick
    clean landing arcs; top of gauge launches the skyball).
  - Float serve: `0` angular velocity in flight, randomized sway phase/speed,
    deterministic vertical float (`Serve::floatMove`), break guaranteed before
    landing (`FLOAT_BREAK_BEFORE`) with sharper drop (`FLOAT_DROP_GRAVITY` /
    `FLOAT_DROP_VY`).
  - Skyball: `skyLongStep` ignores back-wall bounces once the ball is back in
    sight (`pos.y + BALL_RADIUS >= 0`), keeping it in play.
  - Own back wall during toss triggers an immediate `SERVICE_FAULT`.
  - `hyp014.lua` and `darkself.lua`: wake up from `active == 0` when a valid
    ball returns above `bally() >= 160` (shield saves, underhand serves).
- **Training menu & Tutorial** (`state/TrainingState.*`, `Tutorial.*`,
  `state/State.cpp`, `state/UiKit.*` `ui::menuButton`, `state/GuideState.cpp`,
  `state/NewGameState.cpp`, `state/SettingsState.cpp`, `tools/assets/generate.py`):
  - Main menu switched from 3x2 tiles to 3x2 wide buttons (`ui::menuButton`)
    with a dedicated Training entry (`gfx/menu_training.bmp`) and corner door exit.
  - `TrainingState` offers Tutorial, Free Training (`training.lua`), Serve
    Training (`serve_training.lua`), Receive Training (`receive_training.lua`),
    and the Game Guide (moved out of Settings -> More; Back returns to Training).
  - `Tutorial::Coach`: guided lessons persisted in `config.xml`
    (`tutorial_<id>`), in three sections (`Tutorial::Section`): the basics
    (move, jump, over the net, pass, classic serve), the physics (the angle
    of the hit, off the back wall, the corner squeeze, the block, the dead
    ball as an optional challenge) and advanced and new (smash, rising
    tempo, powers, the advanced serve, perfect float, perfect spike,
    underhand, skyball, receive). `TrainingState` lists the sections, then
    the lessons of one; the lesson card adds a wrapped "how to" hint until
    the first success.
  - The physics lessons and the smash use the ball launcher
    (`DuelMatch::setFeed`): every rally starts with the same ball, waiting
    `FEED_HANG` steps at the launcher (or launched by the player's jump),
    the next one `FEED_AFTER` steps after the ball is dead; the opponent is
    an idle ghost (`ignoreBlobCollision`, drawn at alpha 0.3). The balls and
    the marks to wait on come from `../doc/PHYSICS.md`; `BV_TUTORIAL=1
    blobby-abilitytest` checks that each shot is doable in the engine.
  - The reward of every lesson, the challenge included
    (`Tutorial::allLearned`): the graduate's cap, `hat_graduate`
    (`tools/assets/blobparts.py`, also in the comic and pixel themes),
    hidden in the blob editor until then.
  - Serve & receive drills support `DuelMatch::ForcedServe` (`FORCE_NONE` ..
    `FORCE_UNDER`), selectable on screen.
- **LAN pause ask & network stability** (`LanSession.*`, `NetworkMessage.h`,
  `LocalGameState.*`, `raknet/ReliabilityLayer.cpp`, `raknet/SocketLayer.cpp`):
  - `ID_LAN_PAUSE_ASK`: requesting pause during a rally asks the opponent
    (accept immediately or play on until the next serve).
  - `LanSession::repeatPreMatch` resends pre-match state on unreliable channel 1
    (`sendLoose`) and host re-sends `ID_LAN_START` on late `ID_LAN_PICK`.
  - `ReliabilityLayer::IsExpiredTime`: guard `currentTime > TIMEOUT_TIME` to
    prevent unsigned wraparound at app startup; `SocketLayer::CreateBoundSocket`
    sets `SO_REUSEADDR` only when `port != 0`.
- **Android lifecycle, audio & graphics fixes** (`main.cpp`, `BlobbyApp.*`,
  `SoundManager.*`, `SpeedController.cpp`, `GraphicStyle.cpp`, `InputManager.*`):
  - `SDL_APP_TERMINATING` stops the loop (`mRunning = false`); on Android `main()`
    joins the hosted server thread and returns cleanly instead of `atexit(SDL_Quit)` / `exit()`.
  - `BlobbyApp::updateMusic` defers music loading by 2 frames (`mStartupFrames`);
    `SoundManager` caches loaded tracks (`mMusicCache`) and tracks `mAudioLocked`
    per instance; `GraphicStyle::apply` resets stale style state if PhysFS was
    re-initialized across an Android exit/relaunch; `InputManager` updates
    `mTouchPos` on finger down/motion/up; `SpeedController` uses `SDL_GetTicks()`.
- **Test APK** (`tools/assets/test_icon.py`): the Gradle debug build type is
  a separate `it.sixpain.blobby3.test` ("Blobby TEST") app with a red TEST
  badge on its launcher icons, so it installs alongside the release app
  (icons and name in `../android/app/src/debug/res`).
- **Export / import of the user data** (`Zip.*`, `Backup.*`,
  `state/BackupState.*`, Settings -> more -> "export / import data"): a zip
  with `manifest.json`, `config.xml`, `inputconfig.xml`, the replays and the
  match history. Saved to Download/Blobby through MediaStore (Android 10+, JNI)
  or to the app / Documents folder. Import validates everything first (manifest,
  format, XML, file names), keeps the old settings in `backup_before_import/`,
  then the app exits (`Backup::requestExit`; on Android `main.cpp` calls
  `_exit` shortly after `main` returns, so no stale statics survive). In the
  Gradle app "choose a file..." opens the system picker
  (`Blobby.pickBackup`, result in
  `Java_it_sixpain_blobby3_Blobby_nativeBackupPicked`): it reads zips written by
  another package too.
- **Dependencies from source** (`CMakeLists.txt`, Android): SDL 2.28.3
  (shared) and PhysFS 3.2.0 (static) are
  built from `third_party/SDL2-src` and `physfs-src` for every ABI.
  `tools/build/fetch_deps.ps1` patches SDL's
  `ALooper_pollAll` to `ALooper_pollOnce` (unavailable since NDK r27).
- **Windows build** (MSVC, `../tools/build/build_windows.ps1`, `vcpkg.json`
  for SDL2 / PhysFS / zlib): `NOMINMAX` and `WIN32_LEAN_AND_MEAN` on Windows
  (`windows.h` from RakNet broke `std::min` / `std::max`); `PlatformFiles.*`
  for the plain files outside PhysFS (match history, backup zips): UTF-8 paths,
  POSIX or the wide Win32 calls, the Documents folder from
  `SHGetKnownFolderPath` (also when moved to OneDrive) or `$XDG_DOCUMENTS_DIR`;
  the match history in the PhysFS write dir on desktop too (the test folder in
  `blobby-abilitytest`); `data/` next to the executable is searched whatever
  the working dir (`main.cpp`); `Abilities.cpp` moved to the sources shared
  with `blobby-server`, which needs it; `win/res.rc` + `win/blobby.ico` (from
  `../art/icon_1024.png`) for the icon of both executables.
- **Desktop defaults and pointer** (`main.cpp` `applyDesktopDefaults`,
  `InputManager::toggleFullscreen`, `BlobbyApp::step`): the defaults in
  `data/` are the phone's (full screen, touch for both blobs), so on a
  computer the first start writes `fullscreen` false (once, marked by
  `desktop_defaults`) and, without key bindings of the player's own, the
  keyboard for both blobs. F11 or Alt+Enter switches window / full screen
  (`SDL_WINDOW_FULLSCREEN_DESKTOP`, no mode change) and saves it. Every screen
  that is not a match shows the mouse pointer (many touch-first screens never
  asked for it, so it vanished); in a match the power picker and the coin
  toss ask for it too.
- **Dedicated server: Blobby 3 match, RakNet packet fix** (`server/NetworkGame.*`,
  `server/NetworkPlayer.*`, `NetworkMessage.*`, `state/NetworkState.*`,
  `state/MatchHud.*`, `raknet/RakPeer.cpp`, `raknet/ReliabilityLayer.cpp`,
  `raknet/NetworkTypes.cpp`):
  - `ProcessNetworkPacket`: the offline ping branch (`ID_UNCONNECTED_PING*`)
    only for the 1-byte ping or a sender without a connection. It took every
    datagram starting with 0x01 / 0x02 for a ping, also the packets 1, 2, 257,
    258... of a connection (they start with the packet number): lost here,
    answered with an `ID_PONG` the other side read as a reliable packet
    (garbage messages, split `ID_RULES` stuck, LAN handshakes failing now and
    then). `CreateInternalPacketFromBitStream` drops a datagram shorter than
    its claimed length in release builds too.
  - Data before the guest's `ID_NEW_INCOMING_CONNECTION`: the game gets a
    synthetic one first (the late real one is dropped), so the dedicated
    server knows the client.
  - `NetworkGame`: powers enabled and armed by `ID_SERVER_PICK`, a power tap
    kept until the match reads it (`ServerInputSource`), sets
    (`ID_SERVER_SET`, a 2.5 s break, 0:0 again), the BlobParts look in
    `ID_ENTER_SERVER` / `ID_GAME_READY` after the classic fields
    (`writeBlobLook` / `readBlobLook`).
  - `NetworkGameState` draws the Blobby 3 HUD (`MatchHud`, shared with
    `LocalGameState`): power button and the opponent's power, serve arrow
    and gauge, tempo, sets and the set banner; the "full field" touch flag is
    refreshed when the server's rules arrive (soccer online).
  - `PlayerID::toString` prints the IPv4 bytes in order; the Windows `syslog`
    of `blobby-server` flushes every line (redirected output).
  - `blobby-abilitytest`: `BV_SERVERMATCH` (a whole match on a dedicated
    server) and `BV_LANPAIR` (LAN between two processes or machines).
- **The ng++, "trust"** (`Story::Mode`, `Story::ppList`, `Story::heroDarkness`,
  `StoryState`, `LocalGameState`, `DivineAura.*`, `tools/assets/divinefx.py`):
  a third run after the good ending (`Story::ngPlusPlusUnlocked`: the dark
  self beaten by the own blob). The map's run button cycles story / ng+ /
  ng++ (`Story::setMode`, configs `story_ngpp*`); the emperor and pina offer
  it once (`StorySceneState::Kind::NGPLUSPLUS`). The sixteen rivals two script
  steps above the story, +30 skill, their own powers, best of five sets of
  two thirds of the points and a short fifth (`Match::decidingPoints`,
  `LocalGameState::applySetPoints`, shown on the versus card and the set
  card); the player has no powers (`Story::heroPowers`: no picker, no
  button). The final in three acts (`PP_EMPEROR`, `PP_DARK_SELF`,
  `PP_PINA`): the emperor (a friend, classic game), the dark self as a pure
  mirror (darkself.lua with no powers on either side, `Story::isMirror`),
  granny pina (hyp014 at 100, classic game). The champion wears what is left
  of the dark aura, one piece less per win (`heroDarkness`: the left eye,
  the smoke, the right eye; `RenderManager::setBlobAuraEyes` shows the
  blob's own eye for a freed side, half the eyes sprite), his glows and the
  rainbow off. Beating the mirror unlocks the divine aura
  (`story_divine_aura`, `<side>_blobby_divineaura`, a choice of the blob
  editor's glow; white veils of light, `IMGUI::doSprite` with tint / add
  blends), worn against pina. Suspended matches have format 4 with the run
  (`Suspended::mode`). Achievement "trust regained". Test builds: Settings
  "ng++: unlock / to the final (debug)"; `matchbench --run ng++`.
