-- training: try the special abilities. Nobody scores, the match never ends
-- and there is no limit of touches; a ball on the floor is served again.

__AUTHOR__ = "Blobby Volley 3"
__TITLE__  = "training"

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
	-- no point: the other player serves
	mistake(player, opponent(player), 0)
end

function OnGame()
end

function HandleInput(player, left, right, up)
	return left, right, up
end
