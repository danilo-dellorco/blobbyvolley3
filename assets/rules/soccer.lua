__AUTHOR__ = "Blobby Volley Enhanced"
__TITLE__  = "Blobby Soccer"

-- Head-soccer style: no net, goals at both walls. Push the ball into the
-- opponent's goal (the wall behind them, below the crossbar). The ball may
-- bounce and roll on the ground, touches are unlimited.

-- field layout (read by the engine, see FieldConfig.h)
NO_NET      = true
GOAL_DEPTH  = 56     -- crossbar length from the wall (px)
GOAL_HEIGHT = 280    -- crossbar height (rules coordinates: y up, ground at 100)
BALL_BOUNCE = 0.72   -- the ball loses more speed on the ground than in volleyball
BACKGROUND  = "soccer.bmp"
BOT         = "kicker"   -- computer players use the soccer bot (scripts/kicker.lua)

-- first to SCORE_TO_WIN goals wins
function IsWinning(lscore, rscore)
	return lscore >= SCORE_TO_WIN or rscore >= SCORE_TO_WIN
end

function OnBallHitsPlayer(player)
end

function OnBallHitsGround(player)
end

function OnBallHitsNet(player)
end

-- the wall on `player`'s side is that player's goal line
function OnBallHitsWall(player)
	if bally() < GOAL_HEIGHT then
		-- goal: the opponent scores, the conceding player kicks off
		mistake(player, player, 1)
	end
end

function OnGame()
end

function HandleInput(player, left, right, up)
	return left, right, up
end
