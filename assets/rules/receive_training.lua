-- receive training: the opponent serves every time; a few seconds after the serve
-- the next one starts, whatever happens (the engine: DuelMatch::setDrill).
-- Nobody scores, the match never ends, no limit of touches.

__AUTHOR__ = "Blobby Volley 3"
__TITLE__  = "receive training"

function IsWinning(lscore, rscore)
	return false
end

function OnBallHitsPlayer(player)
end

function OnBallHitsWall(player)
end

function OnBallHitsNet(player)
end

function OnBallHitsGround(player)
	-- no point; the same server again (the engine keeps it fixed)
	mistake(player, opponent(player), 0)
end

function OnGame()
end

function HandleInput(player, left, right, up)
	return left, right, up
end
