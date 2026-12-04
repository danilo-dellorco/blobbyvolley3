-- Kicker: a bot for the soccer rules (rules/soccer.lua).
-- Blobby Volley Enhanced. GPLv2 or later, like Blobby Volley.
--
-- Bots always see the field from the left: our goal is the wall at x = 0,
-- the opponent's goal is the wall at x = CONST_FIELD_WIDTH. y points up.
--
-- Idea: a ball on the ground is pushed horizontally when we run into it
-- (our body sphere is at the height of the ball centre), so the basic move is
-- "get just left of the ball, then run right through it". That is attack and
-- defence at once. High balls are headed, a ball between us and our own goal
-- is jumped over instead of being pushed into our goal.

local GOAL_LINE = 0
local BEHIND = 34          -- how far left of the ball we want to stand
local GUARD_X = 110        -- waiting position in front of our goal

-- ball centre height when it lies on the ground
local function ball_ground_y()
	return CONST_GROUND_HEIGHT + CONST_BALL_RADIUS
end

-- predicted ball position after t steps (uses the engine simulation, which
-- knows the field of the current rules: no net, crossbars, ground bounce)
local function ball_at(t)
	if t <= 0 then
		return ballx(), bally()
	end
	local x, y = estimate(t)
	return x, y
end

-- first moment the ball is low enough to be played and we can be there in time
local function intercept()
	local px = posx()
	for t = 0, 90, 3 do
		local x, y = ball_at(t)
		local spot = x - BEHIND
		if y < ball_ground_y() + 70 and math.abs(spot - px) / CONST_BLOBBY_SPEED <= t + 2 then
			return spot, x, y, t
		end
	end
	local x, y = ball_at(30)
	return x - BEHIND, x, y, 30
end

local function clamp(v, lo, hi)
	if v < lo then return lo end
	if v > hi then return hi end
	return v
end

function OnServe(ballready)
	-- kick-off: stand slightly left of the ball and head it forward
	if moveto(ballx() - 22) and ballready then
		jump()
	end
end

function OnOpponentServe()
	moveto(GUARD_X)
end

function OnGame()
	local bx, by = ballx(), bally()
	local vx, vy = bspeedx(), bspeedy()
	local px, py = posx(), posy()
	local field = CONST_FIELD_WIDTH

	-- 1. wrong side: the ball is between us and our goal
	if bx < px - 10 then
		if math.abs(px - bx) < 95 and by < ball_ground_y() + 60 then
			-- hop over it while running back
			left()
			jump()
		else
			moveto(clamp(bx - BEHIND - 25, GOAL_LINE + 30, field - 40))
		end
		return
	end

	-- 2. header / volley: ball in the air coming down close to us
	local dx = bx - px
	local above = by - py
	if dx > -15 and dx < 70 and above > 40 and above < 170 and vy < 2 then
		moveto(bx - 18)
		jump()
		return
	end

	-- 3. go to the interception point behind the ball and push through it
	local spot, ix, iy, t = intercept()
	spot = clamp(spot, GOAL_LINE + 30, field - 40)

	if px < ix and ix - px < BEHIND + 25 and iy < ball_ground_y() + 40 then
		-- right behind a low ball: run through it towards the goal
		right()
	else
		moveto(spot)
	end

	-- 4. danger: fast ball flying at our goal above our head
	if vx < -3 and bx < 300 and by > py + 80 and math.abs(bx - px) < 140 then
		jump()
	end
end
