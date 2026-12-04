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
--  * human timing: a short reaction after the opponent's touch, a waiting
--    spot that moves with its mood (and a little on its own), never exactly
--    the same twice;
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
react = 0
waitX = 200
waitTimer = 0
ballId = 0
lastVx = 0
powerSeen = {}

local function forgetPlans()
	-- the hyp014 touch functions cache their search per ball estimate: a new
	-- plan for the same ball must search again
	esto1, esto2, esto3, esto4, esto5, esto6 = -1000, -1000, -1000, -1000, -1000, -1000
	imp, x1 = 0, 0
end

-- the mood after a point, and a new temper now and then
local function pointPlayed(won)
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
	local a = mood
	local ox = oppx()
	local tempo = __TEMPO or 0
	local w = {}
	if touch == 0 then
		-- the first touch: mostly built up (three touches), a straight return
		-- now and then; the hotter the mood, the more often
		w.set   = 0.45 + 0.6 * (1 - a)
		w.high  = 0.08 + 0.32 * a
		w.low   = 0.02 + 0.2 * a
		w.place = 0.02 + 0.18 * a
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
	if my_power_active("power") or my_power_active("giant") or my_power_active("jump") then
		-- a power for the attack is on: use it
		w.low = (w.low or 0) + 0.3
		w.high = (w.high or 0) + 0.3
		w.set = (w.set or 0) * 0.4
	end
	-- a blob at the net: over its head; a blob far back: short
	if ox < 520 then w.lob = (w.lob or 0) + 0.25 * a end
	if ox > 660 then w.place = (w.place or 0) + 0.2 * a end
	-- the last touch: a set or a touch to the net would be the fourth
	if touch >= 2 then
		w.set = 0
		w.net = 0
	end
	local new = pick(w) or "high"
	if new ~= plan then forgetPlans() end
	plan = new
end

-- where to put a placed ball: away from the other blob
local function placeTarget()
	local ox = oppx()
	if ox > 640 then
		return 455 + math.random() * 30, 30
	elseif ox < 520 then
		return 740, 40
	elseif ox < 590 then
		return 720, 40
	else
		return 470, 30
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
				elseif own and touch == 1 and plan == "set" and decided(slot, "build", 0.25) then
					why = "more time to build"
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
	reset()
	waitTimer = 0
	moveto(190 + 30 * (mood - 0.5))
end

function OnServe(ballready)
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
	h = CONST_BALL_RADIUS + (CONST_BLOBBY_HEAD_OFFSET or 19) + (CONST_BLOBBY_HEAD_RADIUS or 25)
	if CONST_BLOBBY_V0 then v0 = CONST_BLOBBY_V0 end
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
		reset()
	end

	x, y, vx, vy = ballx(), bally(), bspeedx(), bspeedy()
	if vx ~= lastVx then
		ballId = ballId + 1   -- a new flight: new chances for the powers
		lastVx = vx
		if ballId % 64 == 0 then powerSeen = {} end
	end
	local side = x < CONST_FIELD_MIDDLE and -1 or 1
	if lastSide ~= 0 and side ~= lastSide then crossings = crossings + 1 end
	lastSide = side

	-- the other blob touched it: a moment to react (a human, not a machine)
	local oppT = get_touches(RIGHT_PLAYER)
	if oppT > oppTouchSeen then
		react = math.random(1, 4) + math.floor(3 * (1 - mood) * math.random())
	end
	oppTouchSeen = oppT

	estt, yestt, vxestt, vyestt, tnet, netc = estimate(x, y, vx, vy, 220)
	if (bally() < 140) and (active == 1) then
		active = 0
	elseif (active == 0) and (bally() >= 160) and is_ball_valid() then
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
	if phase == 1 and (planTouch ~= touch or planBall ~= oppTouchSeen) then
		planTouch = touch
		planBall = oppTouchSeen
		placeX = nil
		decide()
	end
	if phase ~= 1 then
		planTouch = -1
	end
	-- a set on this touch: the game plays it with its exact physics
	-- (ScriptedInputSource::lastTouchInput); -1 nothing asked
	if phase == 1 and plan == "set" then __PLAN_SET = touch else __PLAN_SET = -1 end

	if react > 0 and phase ~= 4 and phase ~= 5 then
		react = react - 1
		return
	end

	if (phase == 2) then
		-- waiting for the other one: a spot that follows the mood (and wanders a little)
		waitTimer = waitTimer - 1
		if waitTimer <= 0 then
			local base = 192 + 46 * (mood - 0.5)
			if opp_power_active("power") or opp_power_active("jump") then base = base - 28 end
			waitX = base + (math.random() - 0.5) * 30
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
