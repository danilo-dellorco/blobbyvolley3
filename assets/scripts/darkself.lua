-- darkself.lua: the dark self, the secret boss after the ng+ (Story::darkSelfMatch)
--
-- The ball reading and the touches are those of hyp014 (the strongest bot:
-- estimate, impact, playto, attack, save, wall). On top of them a player that
-- does not feel scripted:
--  * a mood (aggression 0..1) that drifts during the rally and between the
--    points: the score, the length of the rally, a streak of lost points and
--    plain chance move it. Calm it builds up three touches and places the ball
--    safely; heated it attacks on the first touch, low and hard, or plays a
--    drop shot, or a lob over a blob standing at the net. The plan is chosen
--    again at every touch, so it can change its mind in the middle of a rally;
--  * human timing: it reads the opponent's shot instead of knowing it. After
--    the touch it moves at once towards a first guess, a little off, and
--    corrects it while the ball flies (readShot); a waiting spot that moves
--    with its mood (and a little on its own), never exactly the same twice;
--  * it goes up to block before the attack, not only when the ball is
--    there: with an opponent setting up at the net it may stand at the net
--    and jump with the attacker (blockWish, playBlock). A lob over it is
--    then a real chance: turned to the net, it takes longer to read the
--    ball behind it. Lobbed, it blocks less for a while; blocks that pay,
--    more (learnt like its shots);
--  * a style that lasts a few points and then changes: "build" (three touches,
--    the shadow's set and its smash), "mixed", "pressure" (every ball straight
--    back with the first touch: quick exchanges that raise the tempo). A style
--    that keeps losing points is dropped sooner; one that wins is kept. In the
--    middle of a rally a short burst of quick returns now and then;
--  * it learns which of its shots win points against this opponent and plays
--    them more (and the ones that do not, less); a smash blocked at the net
--    makes it play the shadow's set less and a soft ball over the block more
--    (ScriptedInputSource::watchSmash, __SMASH_BLOCKED);
--  * every power, with a reason: it knows which ones it holds (the wild ones
--    change every time, DarkSelfPowers), what the other blob has running
--    (a wall, orbs, a giant: it lobs, places the ball away; a power shot
--    armed: it waits deeper) and uses its own at the moment they count, not
--    as soon as they are ready.
--
-- The C++ side still plays its serve (advanced serve) and the team play with
-- the ninja's shadow (ScriptedInputSource::teamInput).

SCRIPT_POWERS = true

-- note: These constants are not exactly equal to the one used in the blobby simulation, but changing to exact numbers
-- decreases the strength of the bot

g    = 0.28
pg   = 0.88
v0   = 14.5
y0   = CONST_BLOBBY_GROUND_HEIGHT
v_p  = 4.5
pj   = 0.44
r1   = CONST_BALL_RADIUS
h    = CONST_BALL_RADIUS + CONST_BLOBBY_HEAD_OFFSET + CONST_BLOBBY_HEAD_RADIUS
estt = 0
p    = 0.654
s    = math.random()

function reset()
	est = 0
	imp, imp1, imp2 = 0,0,0
	nettime = 0
	touch = 0
	esto1 = 0
	esto2 = 0
	esto3 = 0
	esto4 = 0
	esto5 = 0
	esto6 = 0
	phase = 0
	valid = 1
	active = 1
	nettime = 0
	y1p = posy()
	x1 = 0
	t2 = 0
end

reset()

function yb(y,vy,t)
	return y+(vy-g/10)*t-1/2*g*t^2
end

function tb(y,vy,height,typ)
	local sgn=0
	if (typ==1) then
		sgn=-1
	else
		sgn=1
	end
	if vy^2/g^2-vy/(5*g)+1/100+2*(y-height)/g<0 then
		return -1
	else
		return -1/10+vy/g+sgn*math.sqrt( vy^2/g^2-vy/(5*g)+1/100+2*(y-height)/g )
	end
end

function time(t)
	return 1/5*math.ceil(5*t)
end

function pos2(x)
	local x1,x2
	x1=v_p*math.ceil((1/v_p)*x)
	x2=v_p*math.floor((1/v_p)*x)
	if (x1<0) or (x2<0) then
		return 0
	else
		if (math.abs(x1-x)<math.abs(x2-x)) then
			return x1
		else
			return x2
		end
	end
end

function pos(x)
	return pos2(x)+(posx()-pos2(posx()))
end

function yp(t)
	return y0+(v0+pj/2+pg/10)*t-1/2*(pg-pj)*t^2
end

function tp(y)
	return (v0+pj/2+pg/10)/(pg-pj)-math.sqrt(((v0+pj/2+pg/10)/(pg-pj))^2-(y-y0)/(1/2*(pg-pj)))
end

function tp2(y1p,v1p)
	if (y1p>146) then
		return (v1p/pg-1/2+math.sqrt((v1p/pg-1/2)^2-(y0-y1p)/pg))
	else
		return 0
	end
end

function time(t)
	return 1/5*math.ceil(5*t)
end


-- </Abschnitt 2>

function collide_with_net(x,y,vx,vy)
	local radius_sum = CONST_BALL_RADIUS + CONST_NET_RADIUS
	local net_x = CONST_FIELD_MIDDLE
	local net_y = CONST_NET_HEIGHT

	local t1=time(math.max(tb(y,vy,net_y-radius_sum,1)-0.2,0))
	local t2=time(tb(y,vy,net_y+radius_sum,1)+0.2)
	local t3=time(math.max(tb(y,vy,net_y+radius_sum,2)-0.2,0))
	local t4=time(tb(y,vy,net_y-radius_sum,2)+0.2)
	local t=-1
	if (t1<t2)
	then
		for testimate=t1,t2,0.2 do
			if (yb(y,vy,testimate)<=CONST_NET_HEIGHT) and (x+vx*testimate >= CONST_BALL_LEFT_NET) then
				return -1
			end
			if ( (yb(y,vy,testimate)-net_y)^2+(x+vx*testimate-net_x)^2 < radius_sum^2)
			then
				t=testimate
				break
			end
		end
	end

	if (t<=0) and (t3<t4)
	then
		for testimate=t3,t4,0.2 do
			if (yb(y,vy,testimate)<=CONST_NET_HEIGHT) and (x+vx*testimate >= CONST_BALL_LEFT_NET) then
				return -1
			end
			if ( (yb(y,vy,testimate)-net_y)^2+(x+vx*testimate-net_x)^2 < radius_sum^2)
			then
				t=testimate
				break
			end
		end
	end

	if (t<=0) or (t>150) then t=-1 end

	return t

end

function estimate(x,y,vx,vy,height,typ)

	local collision=1
	local tw,tn,ts=0,0,0
	local tr,xr,yr,vxr,vyr,n=0,0,0,0,0,0

	while(collision==1) do
		ts = collide_with_net(x,y,vx,vy)
		if (vx>0)
		then
			tw = time((CONST_BALL_RIGHT_BORDER-x)/vx)
			tn = time((CONST_BALL_LEFT_NET-x)/vx)
		else
			tw = time((CONST_BALL_LEFT_BORDER-x)/vx)
			tn = time((CONST_BALL_RIGHT_NET-x)/vx)
		end
		local th=time(tb(y,vy,height,typ))
		local t=10000

		if ((ts>0) and (ts<t)) then t=ts end
		if (((tn>0) and (tn<t)) and (yb(y,vy,tn) < CONST_NET_HEIGHT)) then t=tn end
		if ((tw>0) and (tw<t)) then t=tw end

		if (th>t)
		then
			if (ts>0)
			then
				tr=tr+t
				x=x+vx*t
				y=yb(y,vy,t)
				vy=vy-g*t
				xr=x
				yr=y
				vxr=vx
				vyr=vy
				n=1
				collision=0
			elseif ((t==tn) or (t==tw))
			then
				tr=tr+t
				x=x+vx*t
				y=yb(y,vy,t)
				vx=-vx
				vy=vy-g*t
				collision=1
			end
		else
			tr=tr+th
			vxr=vx
			vyr=vy-g*th
			xr=x+vx*th
			yr=yb(y,vy,th)
			collision=0
		end
	end
	if (tr<0)
	then
		return -1,-1,-1,-1,-1,-1
	else
		return xr,yr,vxr,vyr,tr,n
	end
end


function impact(x,y,vx,vy,xpos,ypos,targety,jum,move)
	local x1,y1,vx1,vy1=0,0,0,0
	local x2,y2,vx2,vy2,t2,nn=0,0,0,0,0,0
	local xpos1=xpos
	local ypos1=ypos
	for t=0,7,0.2 do
		if (jum==1) then
			ypos1=yp(tp(ypos)+t)
		end
		x1=x+vx*t
		if (x1<r1) then x1=2*r1-x1 end
		if (x1>368.5) then x1=2*368.5-x1 end
		y1=yb(y,vy,t)

		local ho = CONST_BLOBBY_HEAD_OFFSET or 19
		local hr = CONST_BLOBBY_HEAD_RADIUS or 25
		if ((xpos1-x1)^2+(ypos1+ho-y1)^2<(r1+hr)^2) then
			local dx=x1-xpos1
			local dy=y1-(ypos1+ho)
			local l=math.sqrt(dx^2+dy^2)
			vx1=dx/l
			vy1=dy/l
			x1=x1+vx1*3
			y1=y1+vy1*3
			vy1=vy1*CONST_BALL_HITSPEED
			vx1=vx1*CONST_BALL_HITSPEED
			x2,y2,vx2,vy2,t2,nn=estimate(x1,y1,vx1,vy1,targety,2)
			break
		end
	end

	return x2,y2,x1,y1,vx1,vy1
end

function playto(position,delta)

	if (math.abs(est-esto5)>0.2) then

		esto5=est
		imp,impt,impf=0,0,0
		x1=0
		t=27
		typ1=60
		typ2=120
		if (position<400) then
			n1=2
			n2=-3
		elseif (position>600) then
			n1=-4
			n2=-11
		else
			n1=-1
			n2=-8
		end
		while (t>=0) do

			if (t==0) then j=0 else j=1 end
			t1f=t
			y1f=yp(t1f)
			t2g=math.floor(tb(y,vy,y1f+h,2))
			y2f=yb(y,vy,t2g)
			vy2f=vy-g*t2g
			x2f,y2f,vx2f,vy2f,t2f,_=estimate(x,y,vx,vy,y2f-vy2f/30,2)
			t1f=math.floor(tp(y2f-h))
			y1f=yp(t1f)
			if (t1f+math.abs(math.ceil((tp2(posy(),vp))))<t2f) and (t2g>1) and (t2f>1) then

				for x1f=pos(x2f)+n1*v_p,pos(x2f)+n2*v_p,-v_p do
					impf,_,xaf,yaf,vxaf,vyaf=impact(x2f,y2f,vx2f,vy2f,x1f,y1f,220,j,0)

					if (impf>position-delta) and (math.abs(posx()-x1f)/v_p+1<t2f) and (x1f>=0) and (x1f<=360) and (x2f<=365) and (impf<position+delta) then
						imp=impf
						x1=x1f
						y1=y1f
						t1=t1f
						x2=x2f
						y2=y2f
						t2=t2f
						vx2=vx2f
						vy2=vy2f
						xa=xaf
						ya=yaf
						vxa=vxaf
						vya=vyaf
						break
					end
					if (impf>position+delta) and ((x1f-pos(x2f))/v_p<0) then break end
				end


			end
			if (imp>position-delta) and (imp<position+delta) then break end
			if (t>15) then t=t-6
			else t=t-3 end
		end
		t2=t2+1

	end

	if (x1>=0) and (imp>0) then
		t2=t2-1
		moveto(x1)
		if (t2<=t1+0.1) and (y1>146) then
			jump()
		end
	else
		if (delta>60) then
			if touch >= 2 then lastTouch() else save() end
		else
			playto(600,100)
		end
	end
end



function save()

	if (math.abs(est-esto3)>0.2) then
		delta=30
		esto3=est
		imp,impt,impf=0,0,0
		x1=0
		t=33
		typ1=60
		typ2=120

		while (t>=0) do
			if (t==0) then j=0 else j=1 end
			t1f=t
			y1f=yp(t1f)
			t2g=math.floor(tb(y,vy,y1f+h,2))

			y2f=yb(y,vy,t2g)
			vy2f=vy-g*t2g

			x2f,y2f,vx2f,vy2f,t2f,_=estimate(x,y,vx,vy,y2f+0.1,2)

			t1f=math.floor(tp(y2f-h))
			y1f=yp(t1f)
			-- 			if (y1f<CONST_NET_HEIGHT-h) then break end
			-- 			(t1f+math.abs(math.ceil((tp2(posy(),vp))))<t2f)
			x1f=pos(x2f)

			if (t2g>1) and (t1f+tp2(posy(),vp)+1<t2f) and (math.abs((x1f-posx())/v_p)<t2f) and (x1f<=360) and (x1f>=0) then

				impf,_,xaf,yaf,vxaf,vyaf=impact(x2f,y2f,vx2f,vy2f,x1f,y1f,220,j,0)
				imp=impf
				x1=x1f
				y1=y1f
				t1=t1f
				x2=x2f
				y2=y2f
				t2=t2f
				vx2=vx2f
				vy2=vy2f
				xa=xaf
				ya=yaf
				vxa=vxaf
				vya=vyaf
				t=-5
			end

			if (t>15) then
				t=t-6
			else
				t=t-3
			end
		end
		t2=t2+1
	end

	if (t2>-1) and (x1>=0) and (x1<=360) and (imp>0) then
		t2=t2-1
		moveto(x1)
		if (t2<=t1+0.1) and (y1>146) then
			jump()
		end
	else moveto(200)
	end
end

-- the last touch when no planned shot works: save() takes any contact, so the
-- ball went straight up or into the own back wall and the next touch was the
-- fourth. Here only a contact that sends it over the net counts: from under
-- the ball and further behind it (the ball then flies forwards), the first
-- one that lands on the other side
function lastTouch()

	if (math.abs(est-esto6)>0.2) then
		esto6=est
		imp,impt,impf=0,0,0
		x1=0
		local tt=33
		while (tt>=0) do
			local j = (tt==0) and 0 or 1
			local t1f=tt
			local y1f=yp(t1f)
			local t2g=math.floor(tb(y,vy,y1f+h,2))
			local y2f=yb(y,vy,t2g)
			local x2f,vx2f,vy2f,t2f
			x2f,y2f,vx2f,vy2f,t2f,_=estimate(x,y,vx,vy,y2f+0.1,2)
			t1f=math.floor(tp(y2f-h))
			y1f=yp(t1f)
			if (t2g>1) and (t1f+tp2(posy(),vp)+1<t2f) and (x2f<=365) then
				for k=0,10 do
					local x1f=pos(x2f)-k*v_p
					if (x1f>=0) and (x1f<=360) and (math.abs((x1f-posx())/v_p)<t2f) then
						local xaf,yaf,vxaf,vyaf
						impf,_,xaf,yaf,vxaf,vyaf=impact(x2f,y2f,vx2f,vy2f,x1f,y1f,220,j,0)
						if (impf>CONST_BALL_RIGHT_NET+10) and (impf<780) then
							imp=impf
							x1=x1f
							y1=y1f
							t1=t1f
							x2=x2f
							y2=y2f
							t2=t2f
							break
						end
					end
				end
			end
			if (imp>0) then break end
			if (tt>15) then tt=tt-6 else tt=tt-3 end
		end
		t2=t2+1
	end

	if (x1>=0) and (imp>0) then
		t2=t2-1
		moveto(x1)
		if (t2<=t1+0.1) and (y1>146) then
			jump()
		end
	else
		save()
	end
end




function attack(low,high)

	if (math.abs(est-esto1)>0.2) then
		h2=900
		esto1=est
		imp,impt,impf=0,0,0
		x1=0
		t=27
		typ1=low--60
		typ2=high--120

		while (t>=0) do
			if (t==0) then j=0 else j=1 end
			t1f=t
			y1f=yp(t1f)
			t2g=math.floor(tb(y,vy,y1f+h,2))
			y2f=yb(y,vy,t2g)
			vy2f=vy-g*t2g
			x2f,y2f,vx2f,vy2f,t2f,_=estimate(x,y,vx,vy,y2f-vy2f/30,2)
			t1f=math.floor(tp(y2f-h))
			y1f=yp(t1f)
			if (t1f+math.abs(math.ceil((tp2(posy(),vp))))+2<t2f) and (t2g>1) and (t2f>1) then
				for x1f=pos(x2f)-20*v_p,pos(x2f)-4*v_p,v_p do
					impf,_,xaf,yaf,vxaf,vyaf=impact(x2f,y2f,vx2f,vy2f,x1f,y1f,220,j,0)
					h1=yb(yaf,vyaf,(380-xaf)/vxaf)
					h2=yb(yaf,vyaf,(420-xaf)/vxaf)
					height=CONST_BALL_TOP_NET

					if (impf>432) and (math.abs(posx()-x1f)/v_p+1<t2f) and (x1f>0) and (x2f<361) and (x1f<330) and (h2>height+typ1) and (h1>height+typ1) and (h2<height+typ2) and (h1<height+typ2)then
						imp=impf
						x1=x1f
						y1=y1f
						t1=t1f
						x2=x2f
						y2=y2f
						t2=t2f
						vx2=vx2f
						vy2=vy2f
						xa=xaf
						ya=yaf
						vxa=vxaf
						vya=vyaf
						break
					end
					if (impf>432) and (h2>height+typ2) then break end
				end


			end
			if (imp>0) then break end
			if (t>15) then t=t-6
			else t=t-3 end
		end
		t2=t2+1

	end

	if (x1>0) and (imp>0) then
		t2=t2-1
		moveto(x1)
		if (t2<=t1+0.1) and (y1>146) then
			jump()
		end
	else
		playto(600,100)
	end
end

function wall()

	if (math.abs(est-esto4)>0.2) then
		delta=30
		esto4=est
		imp,impt,impf=0,0,0
		x1=0
		t2=26
		typ1=60
		typ2=120


		t1=t2
		y1=yp(t1)

		t2g=math.floor(tb(y,vy,y1+h,2))
		y2=yb(y,vy,t2g)

		vy2=vy-g*t2g
		x2,y2,vx2,vy2,t2,_=estimate(x,y,vx,vy,y2+vy2/30,2)

		t1=math.floor(tp(y2-h))
		y1=yp(t1)
		x1=pos(x2)-10*v_p


		t2=t2+1

	end

	t2=t2-1
	moveto(x1)
	if (t2<=t1+0.1) and (y1>146) then
		jump()
	end

end





-- ===========================================================================
--  the dark self: mood, plans, timing, powers
-- ===========================================================================

local function clamp(v, lo, hi)
	if v < lo then return lo end
	if v > hi then return hi end
	return v
end

-- weighted choice from a table name -> weight
local function pick(weights)
	local total = 0
	for _, w in pairs(weights) do
		if w > 0 then total = total + w end
	end
	if total <= 0 then return nil end
	local r = math.random() * total
	local last = nil
	for name, w in pairs(weights) do
		if w > 0 then
			r = r - w
			last = name
			if r <= 0 then return name end
		end
	end
	return last
end

mood = 0.45 + math.random() * 0.25   -- aggression 0 calm .. 1 heated
temper = 0.5                         -- how fast the mood swings (changes a little every point)
lostRow, wonRow = 0, 0
lastOwn, lastOpp = 0, 0
plan = "set"
planTouch = -1
planBall = -1
crossings = 0
lastSide = 0
oppTouchSeen = 0
waitX = 200
waitTimer = 0
ballId = 0
lastVx = 0
powerSeen = {}

-- the style of play: it lasts a few points (styleLeft), then a new one
style = "mixed"
styleLeft = math.random(2, 4)
styleLost = 0
burst = 0              -- quick returns still to play in a burst (any style)
-- what its shots won (learnt during the match): plan -> {tries, wins}
shotScore = {}
lastShot = nil         -- the plan of the touch that last sent the ball over
planReal = -1
teamUse = 0.7
teamFor = -1
-- reading the opponent's shot (readShot): steps left, the first guess's
-- error and how many steps the read takes in all
readLeft, readErr, readTotal = 0, 0, 1
-- the block before the attack: decided once per opponent possession
-- (blockDecided), whether it is at it, its jump (0 not yet, 1 going up, 2
-- done); lastBlock: the opponent's last ball found it blocking (credited to
-- "block" when the point ends); blockShy: lobbed, it holds back for a few attacks
blockDecided = false
blocking = false
blockJumped = 0
lastBlock = false
blockShy = 0
-- variety inside a rally: the shots it already sent over in this one (a
-- player does not play the same ball five times), and its answer to an
-- attack that came back (rallyMood: heated or careful for a while)
rallyShots = {}
rallyMood = 0
-- the opponent's habits: where its balls came down in this half (short at
-- the net, the middle, deep), learnt during the match (a little prior each).
-- On the other side it guesses the next one now and then and goes there
-- before the touch (a player who reads the other one): right, it is there
-- first; wrong, it is on the wrong foot (readShot)
oppZones = {short = 1.5, mid = 2, deep = 1.5}
guess = nil
guessDecided = -1

local function zoneOf(lx)
	if lx > 275 then return "short" end
	if lx < 135 then return "deep" end
	return "mid"
end

local function newStyle(avoid)
	local lead = getScore() - getOppScore()
	local w = {build = 1.0, mixed = 1.0, pressure = 0.7}
	-- behind: more risks (pressure), ahead: steadier
	if lead < -2 then w.pressure = w.pressure + 0.6 end
	if lead > 2 then w.build = w.build + 0.5 end
	-- the rising tempo is on its side when it won the fast rallies
	local fast = shotScore["fast"]
	if fast and fast[1] >= 3 then
		local rate = (fast[2] + 1) / (fast[1] + 2)
		w.pressure = w.pressure * (0.4 + 1.4 * rate)
	end
	if avoid then w[avoid] = w[avoid] * 0.25 end
	local s = "mixed"
	local total = w.build + w.mixed + w.pressure
	local r = math.random() * total
	if r < w.build then s = "build" elseif r < w.build + w.mixed then s = "mixed" else s = "pressure" end
	return s
end
style = ({"build", "mixed", "mixed", "pressure"})[math.random(1, 4)]

local function credit(key, won)
	if key == nil then return end
	local e = shotScore[key]
	if e == nil then e = {0, 0}; shotScore[key] = e end
	e[1] = e[1] + 1
	if won then e[2] = e[2] + 1 end
end

-- how well a plan has worked (1 = unknown or average)
local function shotFactor(key)
	local e = shotScore[key]
	if e == nil or e[1] < 2 then return 1 end
	local rate = (e[2] + 1) / (e[1] + 2)
	return 0.55 + 0.9 * rate
end

local function forgetPlans()
	-- the hyp014 touch functions cache their search per ball estimate: a new
	-- plan for the same ball must search again
	esto1, esto2, esto3, esto4, esto5, esto6 = -1000, -1000, -1000, -1000, -1000, -1000
	imp, x1 = 0, 0
end

-- the mood after a point, and a new temper now and then
local function pointPlayed(won)
	rallyShots = {}
	rallyMood = 0
	if won then
		wonRow = wonRow + 1
		lostRow = 0
		-- on a run it keeps doing what works, a bit bolder
		mood = mood + 0.04 + 0.03 * math.random()
	else
		lostRow = lostRow + 1
		wonRow = 0
		-- a lost point: annoyed (bolder) or shaken (careful), by temper
		if math.random() < temper then
			mood = mood + 0.08 + 0.06 * lostRow
		else
			mood = mood - 0.1
		end
	end
	if math.random() < 0.25 then
		temper = 0.3 + 0.5 * math.random()
	end
	-- what won or lost it: the last shot it sent over, and the style
	credit(lastShot, won)
	if crossings >= 4 then credit("fast", won) end
	-- the block: did it pay? Lobbed (or beaten past it), shy for a while
	if lastBlock or blocking then
		credit("block", won)
		if not won then blockShy = math.random(2, 4) end
	end
	lastBlock = false
	blocking = false
	blockJumped = 0
	blockDecided = false
	readLeft = 0
	guess = nil
	guessDecided = -1
	lastShot = nil
	burst = 0
	styleLeft = styleLeft - 1
	if won then
		styleLost = math.max(0, styleLost - 1)
	else
		styleLost = styleLost + 1
	end
	-- a style that keeps losing goes at once; the others after a few points
	-- (one that keeps winning a little longer)
	if styleLost >= 2 or styleLeft <= 0 then
		if won and styleLost == 0 and math.random() < 0.5 then
			styleLeft = math.random(1, 2)
		else
			style = newStyle(styleLost >= 2 and style or nil)
			styleLeft = math.random(2, 5)
			styleLost = 0
		end
	end
	-- the score talks too: ahead it plays it safe, behind it takes risks
	local lead = getScore() - getOppScore()
	mood = mood - 0.03 * clamp(lead, -4, 4)
	-- the other one at set point: no gifts
	local target = CONST_SCORE_TO_WIN or 15
	if getOppScore() >= target - 1 then mood = mood - 0.15 end
	if getScore() >= target - 1 then mood = mood + 0.1 end
	-- back towards the middle, slowly: nobody stays furious forever
	mood = clamp(mood + (0.55 - mood) * 0.2, 0.05, 0.95)
	crossings = 0
end

-- the plan for the touch to come (chosen at every touch: it can change its
-- mind in the middle of a rally)
local function decide()
	-- the mood drifts during the rally. A long one makes it a little impatient,
	-- but not for ever: before, long rallies pushed it to full aggression and
	-- it sent every ball straight back with its first touch
	mood = clamp(mood + (math.random() - 0.5) * 0.12 + 0.006 * math.min(8, math.max(0, crossings - 4)), 0.05, 0.95)
	local a = clamp(mood + rallyMood, 0.05, 0.95)
	rallyMood = rallyMood * 0.7
	local ox = oppx()
	local tempo = __TEMPO or 0
	local w = {}
	-- a burst of quick returns now and then in a long rally (more often in the
	-- mixed style): it pushes the tempo up and the other one back
	if touch == 0 and burst == 0 and style ~= "build" and crossings >= 2 then
		local chance = (style == "mixed") and 0.12 or 0.05
		if math.random() < chance + 0.1 * a then burst = math.random(2, 4) end
	end
	local quick = style == "pressure" or burst > 0
	if touch == 0 and quick then
		-- straight back with the first touch, every time
		w.set   = 0.06
		w.high  = 0.5 + 0.2 * a
		w.low   = 0.25 + 0.3 * a
		w.place = 0.25
		if burst > 0 then burst = burst - 1 end
	elseif touch == 0 then
		-- the first touch: mostly built up (three touches), a straight return
		-- now and then; the hotter the mood, the more often
		w.set   = 0.45 + 0.6 * (1 - a)
		w.high  = 0.08 + 0.32 * a
		w.low   = 0.02 + 0.2 * a
		w.place = 0.02 + 0.18 * a
		if style == "build" then w.set = w.set + 0.4 end
		-- the game got fast (rising tempo): calm it down with a set
		w.set = w.set + 0.25 * tempo
	elseif touch == 1 then
		w.high  = 0.4
		w.low   = 0.05 + 0.45 * a
		w.place = 0.12 + 0.25 * a
		w.net   = 0.2 * (1 - a)
		-- or one more set: the third touch attacks (slower, harder to read)
		w.set   = 0.1 + 0.3 * (1 - a) + 0.15 * tempo
	else
		-- the last touch: over the net first of all, placed only when heated
		w.safe  = 0.85
		w.place = 0.15 * a
	end
	-- what the other blob has running
	if opp_power_active("wall") or opp_power_active("orbs") then
		-- a smash would come straight back: over it, away from it
		w.low = 0
		w.high = (w.high or 0) * 0.3
		w.lob = 0.5
		w.place = (w.place or 0) + 0.4
	end
	if opp_power_active("giant") or opp_size() > 1.05 then
		w.place = (w.place or 0) + 0.5
		w.lob = (w.lob or 0) + 0.2
	end
	if opp_size() < 0.95 then
		-- it is small: a hard ball it can hardly reach
		w.low = (w.low or 0) + 0.3
		w.high = (w.high or 0) + 0.2
	end
	if my_size() < 0.95 or heavy_against() == 0 then
		-- shrunk or with a heavy ball: build it up, no risks
		w.set = (w.set or 0) + 0.4
		w.low = (w.low or 0) * 0.3
	end
	if opp_power_active("super") then
		-- the other one runs and jumps more for a few seconds: no gifts, the
		-- ball away from it, built up, until its aura fades
		w.place = (w.place or 0) + 0.3
		w.set = (w.set or 0) + 0.2
		w.lob = (w.lob or 0) * 0.5
	end
	if my_power_active("power") or my_power_active("giant") or my_power_active("jump") then
		-- a power for the attack is on: use it
		w.low = (w.low or 0) + 0.3
		w.high = (w.high or 0) + 0.3
		w.set = (w.set or 0) * 0.4
	end
	-- a blob at the net: over its head; a blob far back: short
	if ox < 520 then w.lob = (w.lob or 0) + 0.25 * a end
	if ox > 660 then w.place = (w.place or 0) + 0.2 * a end
	-- extra touches running (+2): it takes its time, a set or two more,
	-- before the attack (they are given back: touch counts without them)
	if extra_touches() > 0 and touch < 2 then
		w.set = (w.set or 0) + 0.5 + 0.3 * (1 - a)
	end
	-- the shots that won points against this one, more; the others, less
	for k, v in pairs(w) do
		if k ~= "set" then w[k] = v * shotFactor(k) end
	end
	-- not the same ball again and again in one rally: what it played here
	-- already, less (the last one most of all); the safe ball over is no shot
	for k, v in pairs(w) do
		local n = rallyShots[k] or 0
		if k ~= "safe" and n > 0 then
			w[k] = v / (1 + 0.6 * n)
			if k == lastShot then w[k] = w[k] * 0.6 end
		end
	end
	-- and now and then a whim: one shot it fancies on this touch
	if math.random() < 0.15 then
		local keys = {}
		for k, v in pairs(w) do if v > 0 then keys[#keys + 1] = k end end
		if #keys > 0 then
			local k = keys[math.random(1, #keys)]
			w[k] = w[k] * 2.5
		end
	end
	-- the last touch: a set or a touch to the net would be the fourth
	if touch >= 2 then
		w.set = 0
		w.net = 0
	end
	local new = pick(w) or "high"
	if new ~= plan then forgetPlans() end
	plan = new
end

-- how much it wants the shadow on the next ball (ScriptedInputSource::
-- teamInput reads __TEAM_USE when the ball comes into the half): a style
-- that builds up, a lot; quick returns, little; less after its smashes were
-- blocked; and never quite the same
local function teamWish()
	local u = 0.72
	if style == "build" then u = 0.85 elseif style == "pressure" then u = 0.2 end
	if burst > 0 then u = math.min(u, 0.25) end
	u = u - 0.12 * (__SMASH_BLOCKED or 0)
	u = u - 0.2 * (mood - 0.5)
	-- what the smash with the shadow won so far
	u = u * shotFactor("team")
	u = u + (math.random() - 0.5) * 0.2
	return clamp(u, 0.05, 0.95)
end

-- how much it wants to block this attack before it comes: the hotter, the
-- more; pressing styles more; what its blocks won so far; shy after a lob
local function blockWish()
	local w = 0.2 + 0.45 * mood
	-- the other one keeps attacking short at the net: up to the block more
	local tot = oppZones.short + oppZones.mid + oppZones.deep
	w = w + 0.25 * (oppZones.short / tot - 0.3)
	if style == "pressure" then w = w + 0.12 elseif style == "build" then w = w - 0.04 end
	w = w * shotFactor("block")
	-- a super blob jumps over the block; a giant one reaches past it
	if opp_power_active("super") or opp_size() > 1.05 then w = w * 0.5 end
	if blockShy > 0 then
		w = w * 0.3
		blockShy = blockShy - 1
	end
	-- the other one at set point: steadier at home
	local target = CONST_SCORE_TO_WIN or 15
	if getOppScore() >= target - 1 then w = w * 0.6 end
	return clamp(w, 0, 0.7)
end

-- the opponent is setting up an attack near the net (its ball, touched, high
-- and close to the net, the opponent close to it too)
local function attackAtNet()
	local bx, by, bvy = ballx(), bally(), bspeedy()
	local ox = oppx()
	return bx > CONST_FIELD_MIDDLE and bx < CONST_FIELD_MIDDLE + 200
	   and ox < CONST_FIELD_MIDDLE + 175 and get_touches(RIGHT_PLAYER) >= 1
	   and by > CONST_NET_HEIGHT + 40 and is_ball_valid()
end

-- at the net, up with the attacker: it jumps when the other one jumps at a
-- ball close to it (or the ball drops at the net), and holds the jump
local function playBlock()
	moveto(362)
	local ground = CONST_BLOBBY_GROUND_HEIGHT or 144.5
	local atNet = posx() > 340
	local bx, by = ballx(), bally()
	local oppUp = oppy() > ground + 18
	if atNet and blockJumped == 0 and posy() < ground + 1 then
		if (oppUp and math.abs(bx - oppx()) < 110) or (bx < CONST_FIELD_MIDDLE + 70 and by < CONST_NET_HEIGHT + 120 and bspeedy() < 0) then
			blockJumped = 1
		end
	end
	if blockJumped == 1 then
		if posy() < ground + 1 or vp > 0 then
			jump()   -- up, all the way
		else
			blockJumped = 2   -- on its way down: one jump per attack
		end
	end
end

-- the opponent just touched the ball: the first look at it. It moves at once,
-- towards a guess a little off (more for a fast ball, much more when it was
-- at the net blocking: the ball goes behind it), and sees it better step by
-- step. A human reads the shot; the old script waited a moment, then knew
local function readShot(wasBlocking)
	local speed = math.sqrt(bspeedx() ^ 2 + bspeedy() ^ 2)
	local fast = clamp(speed / 10, 0.5, 1.5)
	readTotal = math.random(3, 6) + math.floor(3 * (1 - mood) * math.random())
	local err = (14 + 26 * math.random()) * fast
	local sign = math.random() < 0.5 and -1 or 1
	if wasBlocking then
		-- it was ready for the smash at the net: it guesses short, and has to
		-- turn round to find the ball behind it
		readTotal = readTotal + math.random(7, 12)
		err = err * 1.6
		sign = 1
	elseif guess ~= nil then
		-- it had guessed where this one would go: the ball coming over
		local lx = estimate(ballx(), bally(), bspeedx(), bspeedy(), 220)
		if lx > 0 and lx < CONST_FIELD_MIDDLE then
			if zoneOf(lx) == guess then
				readTotal = math.max(1, readTotal - 2)   -- read right: off at once
				err = err * 0.6
			else
				-- the wrong foot: leaning the wrong way, a moment to turn round
				readTotal = readTotal + math.random(3, 7)
				err = err * 1.4
				if guess == "short" then sign = 1 elseif guess == "deep" then sign = -1 end
			end
			guess = nil
		end
	end
	readLeft = readTotal
	readErr = sign * err
end

-- where to put a placed ball: away from the other blob
local function placeTarget()
	-- away from the other blob, but not the same spot every time
	local ox = oppx()
	local r = math.random()
	if ox > 640 then
		return 450 + math.random() * 50, 30
	elseif ox < 520 then
		return 705 + math.random() * 55, 40
	elseif ox < 590 then
		if r < 0.25 then return 455 + math.random() * 30, 30 end   -- short, in front of it
		return 690 + math.random() * 60, 40
	else
		if r < 0.25 then return 730 + math.random() * 40, 40 end   -- deep, behind it
		return 455 + math.random() * 40, 30
	end
end

local function playPlan()
	if plan == "set" then
		playto(320, 30)
	elseif plan == "high" then
		attack(60, 120)
	elseif plan == "low" then
		attack(30, 60)
	elseif plan == "place" then
		if placeX == nil then placeX, placeD = placeTarget() end
		playto(placeX, placeD)
	elseif plan == "lob" then
		playto(760, 40)
	elseif plan == "net" then
		playto(380, 20)
	else
		playto(600, 100)
	end
end

-- ----------------------------------------------------------------- powers

-- where and when the ball comes down (to the height of a blob on the ground)
local function landing()
	local xr, _, _, _, tr = estimate(ballx(), bally(), bspeedx(), bspeedy(), CONST_GROUND_HEIGHT + CONST_BALL_RADIUS + 4, 2)
	return xr, tr
end

-- one draw per situation and power (a human does not press a button on
-- every frame it could): \p chance once per ball (trajectory)
local function decided(slot, key, chance)
	local id = slot .. ":" .. key .. ":" .. ballId
	if powerSeen[id] == nil then
		powerSeen[id] = math.random() < chance
	end
	return powerSeen[id]
end

local function pressure()
	-- 0 nothing at stake .. 1 the other one at set point
	local target = CONST_SCORE_TO_WIN or 15
	local p = 0.3 + 0.08 * math.max(0, getOppScore() - getScore())
	if getOppScore() >= target - 1 then p = 1 end
	return clamp(p, 0, 1)
end

local function powers()
	if not power_count or power_count() == 0 then return end
	local bx, by, bvx, bvy = ballx(), bally(), bspeedx(), bspeedy()
	local own = bx < CONST_FIELD_MIDDLE
	local towards = bvx < 0
	local ox = oppx()
	local oppT = get_touches(RIGHT_PLAYER)
	local landX, landT = landing()
	local dist = math.abs(est - posx())
	-- about to hit the ball over: in the own half, coming down, close
	local attackSoon = own and bvy < 0 and dist < 70 and by < 330 and by > 180 and plan ~= "set"
	attackSoon = attackSoon or (own and touch >= 2 and dist < 80 and bvy < 0 and by < 320)
	-- the other one is about to hit it over
	local oppAttack = (not own) and math.abs(bx - ox) < 120 and by < 340 and (oppT >= 1 or bx < 560)
	-- an attack flying in
	local incoming = towards and bx > 300 and bx < 520 and math.abs(bvx) > 4

	for slot = 0, power_count() - 1 do
		if power_ready(slot) then
			local id = power_id(slot)
			local why = nil
			if id == "power" then
				if attackSoon and decided(slot, "atk", 0.45 + 0.5 * mood) then why = "attack" end
			elseif id == "heavy" then
				if attackSoon and decided(slot, "atk", 0.6) then why = "before my attack" end
			elseif id == "shrink" then
				if (not own) and bvx > 3 and bx < 520 and decided(slot, "fly", 0.4 + 0.4 * mood) then
					why = "my attack flies"
				elseif oppAttack and decided(slot, "opp", 0.25) then
					why = "opponent at the ball"
				end
			elseif id == "jump" then
				if own and by > 380 and bvy < 2 and math.abs(landX - posx()) < 140 and decided(slot, "high", 0.35 + 0.4 * mood) then
					why = "high ball, high smash"
				elseif own and landX ~= nil and landX < posx() - 90 and by > 330 and decided(slot, "over", 0.7) then
					why = "over my head"
				end
			elseif id == "orbs" then
				if oppAttack and decided(slot, "opp", 0.35 + 0.4 * pressure()) then why = "opponent attacks" end
			elseif id == "wall" then
				if oppAttack and bx < 600 and decided(slot, "opp", 0.35 + 0.4 * pressure()) then why = "attack at the net" end
			elseif id == "giant" then
				if incoming and decided(slot, "in", 0.35 + 0.4 * pressure()) then
					why = "attack coming"
				elseif my_size() < 0.95 and decided(slot, "small", 0.8) then
					why = "shrunk: grow back"
				end
			elseif id == "extra" then
				if own and touch >= 2 and (by < 260 or est < 220) and decided(slot, "third", 0.8) then
					why = "bad third touch"
				elseif own and touch <= 1 and plan == "set" and style ~= "pressure"
				       and decided(slot, "build", 0.3 + 0.25 * (1 - mood)) then
					-- two more touches: sets to wait for the other one to leave
					-- its spot (or for the shadow), then the attack
					why = "patience: two more touches"
				end
			elseif id == "shield" then
				local reach = landX ~= nil and landT ~= nil and landT > 0 and landX < CONST_FIELD_MIDDLE - CONST_BALL_RADIUS
				if reach and (towards or own) and landT < 34 then
					local need = math.abs(landX - posx()) / CONST_BLOBBY_SPEED
					local cx = clone_pos()
					local cloneNear = cx ~= nil and math.abs(cx - landX) < 60
					if need > landT + 2 and not cloneNear then why = "emergency" end
				end
				if why == nil and oppAttack and pressure() >= 1 and decided(slot, "prev", 0.5) then
					why = "set point: just in case"
				end
			elseif id == "super" then
				-- a defence: legs and air for a hard ball coming, or one falling far away
				if incoming and math.abs(bvx) > 5 and decided(slot, "def", 0.5 + 0.3 * pressure()) then
					why = "hard ball coming"
				elseif own and touch == 0 and dist > 160 and decided(slot, "far", 0.7) then
					why = "ball far: legs"
				end
			elseif id == "ninja" then
				if incoming and decided(slot, "in", 0.6) then why = "attack coming" end
			end
			if why then
				use_power(slot, why)
			end
		end
	end
end

-- ----------------------------------------------------------------- the game

function OnOpponentServe()
	-- the real step (the super blob runs faster): the touch grid follows it
	if CONST_BLOBBY_SPEED then v_p = CONST_BLOBBY_SPEED end
	reset()
	waitTimer = 0
	moveto(190 + 30 * (mood - 0.5))
end

function OnServe(ballready)
	-- the real step (the super blob runs faster): the touch grid follows it
	if CONST_BLOBBY_SPEED then v_p = CONST_BLOBBY_SPEED end
	-- (the advanced serve is played by the game; this is the classic one)
	reset()
	if (math.abs(pos2(posx())-posx())>1) then
		moveto(400)
	else
		if serveB == nil then
			local r = math.random()
			serveB = r < 0.3 and 8 or (r < 0.65 and -10 or -5)
		end
		local a = 198 + serveB * v_p
		if (math.abs(posx()-a)<2) then
			jump()
			serveB = nil
		else
			moveto(a)
		end
	end
end

function OnGame()
	-- the real step (the super blob runs faster): the touch grid follows it
	if CONST_BLOBBY_SPEED then v_p = CONST_BLOBBY_SPEED end
	h = CONST_BALL_RADIUS + (CONST_BLOBBY_HEAD_OFFSET or 19) + (CONST_BLOBBY_HEAD_RADIUS or 25)
	if CONST_BLOBBY_V0 then v0 = CONST_BLOBBY_V0 end
	-- the super blob: a quicker jump, a little higher (its own gravity)
	local gf = CONST_BLOBBY_GRAVITY_FACTOR or 1
	pg = 0.88 * gf
	pj = 0.44 * gf
	if CONST_BLOBBY_GROUND_HEIGHT then y0 = CONST_BLOBBY_GROUND_HEIGHT end

	-- the game played for us for a while (serve, the shadow's set): the
	-- touch plans count steps, search them again
	if __RESUMED == 1 then forgetPlans() end

	-- the score: a point was played
	local own, opp = getScore(), getOppScore()
	if own ~= lastOwn or opp ~= lastOpp then
		if own > lastOwn then pointPlayed(true)
		elseif opp > lastOpp then pointPlayed(false) end
		if own < lastOwn or opp < lastOpp then crossings = 0 end   -- a new set
		lastOwn, lastOpp = own, opp
	end

	yp2 = y1p
	y1p = posy()
	vp = y1p - yp2

	if (math.abs(imp1-imp)>0.1) then
		imp2 = imp1
		imp1 = imp
	end

	esttold = estt
	toucho = touch
	touch = touches()
	if (touch < toucho) then
		-- a new rally, or extra touches given back (+2): the count went down
		local t0 = touch
		reset()
		touch = t0
	end

	x, y, vx, vy = ballx(), bally(), bspeedx(), bspeedy()
	if vx ~= lastVx then
		ballId = ballId + 1   -- a new flight: new chances for the powers
		lastVx = vx
		if ballId % 64 == 0 then powerSeen = {} end
	end
	local side = x < CONST_FIELD_MIDDLE and -1 or 1
	if lastSide ~= 0 and side ~= lastSide then crossings = crossings + 1 end
	-- the opponent's ball came over: where it comes down (its habits)
	if lastSide == 1 and side == -1 and get_touches(RIGHT_PLAYER) >= 1 then
		local lx = estimate(x, y, vx, vy, 220)
		if lx > 0 and lx < CONST_FIELD_MIDDLE then
			local z = zoneOf(lx)
			oppZones[z] = oppZones[z] + 1
			-- recent balls count more (it adapts when the other one changes)
			for k, v in pairs(oppZones) do oppZones[k] = v * 0.93 end
		end
	end
	-- sent over: which shot was it (for what it wins)
	if lastSide == -1 and side == 1 then
		if (__TEAM_ACTIVE or 0) == 1 then lastShot = "team" else lastShot = plan end
		rallyShots[lastShot] = (rallyShots[lastShot] or 0) + 1
	end
	-- its attack came back: like a player, it gets fired up or careful for
	-- the next balls (not the same answer every time)
	if lastSide == 1 and side == -1 and (lastShot == "high" or lastShot == "low" or lastShot == "place") then
		if math.random() < 0.5 + 0.3 * (mood - 0.5) then
			rallyMood = 0.12 + 0.12 * math.random()
		else
			rallyMood = -(0.12 + 0.12 * math.random())
		end
	end
	lastSide = side

	-- the other blob touched it: it reads the shot (a human, not a machine)
	local oppT = get_touches(RIGHT_PLAYER)
	if oppT > oppTouchSeen then
		-- (a set on its own side keeps the block up: the phase ends it below
		-- once the ball comes over)
		readShot(blocking)
		lastBlock = blocking
		if blockJumped == 2 then blockJumped = 0 end
	end
	if oppT < oppTouchSeen then
		-- its possession is over: the next one is a new decision
		blocking = false
		blockJumped = 0
		blockDecided = false
	end
	oppTouchSeen = oppT
	-- its own attack under way: the block of the last ball is history
	if touch >= 2 then lastBlock = false end
	-- a new wish for the shadow while the ball is on the other side
	if x > CONST_FIELD_MIDDLE and teamFor ~= ballId then
		teamFor = ballId
		teamUse = teamWish()
	end
	__TEAM_USE = teamUse

	estt, yestt, vxestt, vyestt, tnet, netc = estimate(x, y, vx, vy, 220)
	-- (a float flies high all the way: it does not wait for it to come down)
	if (bally() < 140) and (active == 1) and (__FLOAT or 0) == 0 then
		active = 0
	elseif (active == 0) and (bally() >= 160 or (__FLOAT or 0) == 1) and is_ball_valid() then
		-- low by the floor but still in play, high again (a shield save, an
		-- underhand serve from the hands, a skyball served with no touch
		-- counted): play on, it no longer stands still for the rally
		local t0 = touch
		reset()
		touch = t0
	end
	if (math.abs(esttold-estt)<0.1) then
		est = estt
	end

	if (active == 1) then
		if (phase == 4) and ((est > CONST_BALL_RIGHT_NET) or (est < CONST_BALL_LEFT_NET)) then
			nettime = 10
			phase = 5
		elseif (phase == 5) and (nettime > 0) then
			nettime = nettime - 1
		else
			if (est > CONST_BALL_RIGHT_NET) then
				phase = 2
			elseif (est < CONST_BALL_RIGHT_NET) and (est > CONST_BALL_LEFT_NET) then
				if (est < 400) and (math.abs(bspeedx()) < 1) then
					phase = 99
					wall()
				else
					if (yb(y, vy, (r1-x)/vx) > 220) then
						phase = 6
					else
						phase = 4
					end
				end
			else
				phase = 1
			end
		end
	else
		phase = 0
	end
	if (math.sqrt((ballx()-400)^2+(bally()-CONST_NET_HEIGHT)^2)<(r1+7)) and (math.sqrt((bspeedx())^2+(bspeedy())^2)<2) then phase = 3 end

	-- the powers come first: they are no movement
	powers()

	-- a new touch to play: a plan for it
	local real = __REAL_TOUCHES or touch
	if phase == 1 and (planTouch ~= touch or planBall ~= oppTouchSeen or planReal ~= real) then
		planTouch = touch
		planBall = oppTouchSeen
		planReal = real
		placeX = nil
		decide()
	end
	if phase ~= 1 then
		planTouch = -1
	end
	-- a set on this touch: the game plays it with its exact physics
	-- (ScriptedInputSource::lastTouchInput); -1 nothing asked
	if phase == 1 and plan == "set" then __PLAN_SET = touch else __PLAN_SET = -1 end

	-- still reading the shot: towards the guess, which gets better each step
	if readLeft > 0 then
		readLeft = readLeft - 1
		if phase == 1 or phase == 6 then
			moveto(clamp(est + readErr * (readLeft + 1) / readTotal, 30, 365))
			return
		end
	end

	-- an attack being set up at the net on the other side: block it before it comes?
	if phase == 2 and attackAtNet() and not blockDecided then
		blockDecided = true
		blocking = math.random() < blockWish()
	elseif phase ~= 2 then
		blocking = false
		blockJumped = 0
	end

	-- the other one has the ball: a guess of its next ball now and then (by
	-- its habits), once per touch of it; it goes there before the hit
	if phase == 2 and not blocking and oppT >= 1 and guessDecided ~= oppT then
		guessDecided = oppT
		guess = nil
		local want = 0.3 + 0.35 * mood + (style == "pressure" and 0.1 or 0)
		if math.random() < want then
			local w = {}
			for k, v in pairs(oppZones) do w[k] = v ^ 1.4 end
			guess = pick(w)
			if guess == "short" then guessX = 285 + 35 * math.random()
			elseif guess == "deep" then guessX = 80 + 35 * math.random()
			else guessX = 185 + 40 * math.random() end
		end
	end
	if phase ~= 2 and phase ~= 1 and phase ~= 6 then guess = nil end
	if oppT == 0 then guessDecided = -1 end

	if (phase == 2) and blocking then
		guess = nil
		playBlock()
	elseif (phase == 2) and guess ~= nil then
		moveto(guessX)
	elseif (phase == 2) then
		-- waiting for the other one: a spot that follows the mood (and wanders a little)
		waitTimer = waitTimer - 1
		if waitTimer <= 0 then
			-- hot, it stands further forward (it wants the net); calm, deeper
			local base = 190 + 110 * (mood - 0.5)
			if opp_power_active("power") or opp_power_active("jump") then base = base - 28 end
			waitX = base + (math.random() - 0.5) * 55
			waitTimer = math.random(40, 95)
		end
		moveto(waitX)
	elseif (phase == 1) then
		playPlan()
	elseif (phase == 4) then
		if (tnet <= tp(393)-4) or (nettime > 0) then jump() end
		if (math.abs(posx()-360)/v_p+2 <= tnet) then
			left()
		else
			right()
		end
	elseif (phase == 5) then
		right()
		jump()
	elseif (phase == 6) then
		save()
	elseif (phase == 3) then
		if (posx() > 300) then
			jump()
		end
		right()
	end

	if ((x1 == 0) or (imp == 0)) and (phase == 1) then
		moveto(est)
	end
	if ((x1 == 0) or (imp == 0)) and (phase == 6) then
		moveto(200)
	end
end
