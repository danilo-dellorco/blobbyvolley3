# Blobby Volley 3 Classic Physics Manual

This manual describes how the game engine works **without powers**: court geometry, blob movement, ball flight, hits, serve, block, back wall and net. It covers the classic rules, the ones `engine/` inherited from Blobby Volley 2.

The numbers are not estimates:
- the constants come from `engine/src/GameConstants.h`;
- the behaviour comes from `engine/src/PhysicWorld.cpp` and `engine/src/GameLogic.cpp`;
- the tables were computed with a faithful step-by-step copy of the physics (section 14).

To play pure classic, set in Options → Game:
- **Powers: OFF**;
- **Advanced serve: OFF**;
- **Rising tempo: OFF**.

Section 13 explains what changes when these options are on.

---

## 1. Units

- **Space**: pixels of the 800×600 virtual court. The y axis points **down**, so a smaller y means higher up. Where useful I also give the height above the ground, i.e. 500 − y.
- **Time**: the **step** (physics frame). At 100% game speed the physics runs **75 steps per second**, so 1 step ≈ 13.3 ms (`state/LocalGameState.cpp`, "75 = 100%"). At 120% speed there are 90 steps per second: the physics is identical, only the pace changes.
- Every step the physics updates, in this order:
  1. the blobs;
  2. the ball;
  3. the blob-ball contacts, left first, then right;
  4. walls and net;
  5. the net limit for the blobs.

  Code: `PhysicWorld::step`, `PhysicWorld.cpp:258`.

---

## 2. Geometry

| element | value | notes |
|---|---|---|
| court | x from 0 to 800 | vertical walls at x = 0 and x = 800, **no ceiling** |
| ground | y = 500 | the ball's centre touches the ground at y = 468.5 |
| net: post | x = 400, radius 7 (from 393 to 407), from y = 284 down to the ground | **elastic** bounce |
| net: top | sphere of radius 7 centred at (400, 284), i.e. 216 px above the ground | **damped** bounce |
| ball | radius 31.5 (diameter 63) | |
| blob: upper sphere | centre 19 px above the blob's centre, radius 25 | the "head" |
| blob: lower sphere | centre 13 px below the blob's centre, radius 33 | the "body", wider |
| blob on the ground | centre at y = 455.5; top of the head 88.5 px above the ground | the blob is 89 tall |

For the physics **the blob is two overlapping circles**: the drawing does not matter.

When the ball touches a blob, the distance between the ball's centre and the centre of the sphere it hits is:
- **56.5** for the upper sphere (31.5 + 25);
- **64.5** for the lower sphere (31.5 + 33).

The engine checks **the lower sphere first** (`PhysicWorld.cpp:223`). If the ball overlaps both, the lower one counts.

---

## 3. Blob movement

Code: `PhysicWorld::handleBlob`, `PhysicWorld.cpp:170`.

### Horizontal
- Fixed speed **4.5 px/step** (337 px/s). **There is no inertia**: the blob starts and stops instantly, in the air too. You can change direction mid-jump.
- Crossing your own half (from 0 to 360) takes 80 steps, a little over 1 second.
- Limits: the left blob stays between x = 0 and x = **360**, the right one between **440** and 800.
  - In front, at 360, the belly (the lower sphere) touches the net post.
  - Behind, the blob's centre can go **into the wall**, down to x = 0. Half the body enters the wall, so no room is left for the ball between the blob and the wall.

### Jump
- The jump starts at −15.1 px/step. Blob gravity is 0.915 px/step².
- **While you hold jump, gravity is halved** (0.458), both going up **and coming down**.

| jump | height gained | top of the head above ground | air time |
|---|---|---|---|
| held all the way | 249 px | **338 px** | 66 steps (0.88 s) |
| held for 20 steps | 230 px | 318 px | 49 steps |
| held for 10 steps | 188 px | 277 px | 42 steps |
| a tap (1 step) | 132 px | 220 px | 34 steps (0.45 s) |

In practice:
- **You set the height with how long you press.** A short tap barely gets the head over the top of the net (220 px against 216).
- If you hold, you **come down slowly** and stay up longer: useful for blocking. If you release, you come down fast: useful to get back to the ground and play again.
- The jump only starts from the ground. There is no double jump.

---

## 4. Ball flight

Code: `PhysicWorld.cpp:280` and `handleBallWorldCollisions`, `PhysicWorld.cpp:623`.

- Ball gravity is **0.287 px/step²**: much lighter than the blob.
- There is no air drag. The trajectory is an exact parabola.
- **There is no ceiling.** The ball can leave the screen at the top: the yellow arrow at the top of the screen shows where it is.
- **Side walls**: the horizontal component is reversed with no energy loss. The trajectory after the bounce is the **mirror** of the one that would have continued past the wall (see section 11).
- **Net post**: here too the horizontal component is reversed without loss, as on a wall. The ball never passes under the net.
- **Net top** (sphere at 400, 284): the ball bounces as off a small ball. The component perpendicular to the impact loses about 16% of its speed, the tangential one about 5%. This is where "net cord" balls come from (section 11).
- **Ground**: ends the rally. The point goes against the side where the ball lands, i.e. x < 400 or x > 400.

### The fastest incoming ball
A ball falling from very high reaches the ground at up to about **19 px/step**, faster than any hit, which always leaves at 13.1 px/step. High, long balls therefore arrive "heavy".

---

## 5. The hit: the fundamental law

Code: `PhysicWorld::handleBlobbyBallCollision`, `PhysicWorld.cpp:214`. This is the most important rule of the game.

> **Every hit sends the ball off at the same speed: 13.12 px/step (984 px/s).
> The direction is the line from the centre of the blob sphere that was hit to the centre of the ball.**

The speed is √(0.75 × 800 × 0.287) = 13.1225. Three counter-intuitive things follow.

1. **The blob's speed is never added to the ball.** Running, jumping hard or arriving in flight does not make the hit stronger. Only **where the ball is relative to the blob at the moment of contact** and which sphere it touches matter. Movement serves to bring the blob to the right spot, not to push.
2. **There are no "soft" and "hard" hits.** There are **steep** hits and **flat** hits.
   - A hit at 80° upwards looks soft: it climbs about 290 px, comes down after about 100 steps (1.3 s), and the defender has all the time in the world.
   - The same hit at 0° or downwards crosses the court in 30 steps (0.4 s) and looks like a cannonball.
   - The perceived "power" is only **the angle**.
3. **The "intensity" computed at contact** is the relative speed between ball and blob, divided by 25, at most 1.4. It is used **only** for the sound volume, the particles and the vibration (`PhysicWorld.cpp:245`). It does not affect the trajectory.

### How to aim: the offset rule

Call **d** the horizontal offset between the ball's centre and the blob's centre at the moment of contact. If the ball touches the **head** (upper sphere), the exit angle θ, measured from the horizontal upwards, is:

`cos θ = d / 56.5`

| offset d (ball ahead by…) | 0 | 5 | 10 | 15 | 19 | 24 | 28 | 32 | 36 | 40 |
|---|---|---|---|---|---|---|---|---|---|---|
| exit angle | 90° (vertical) | 85° | 80° | 75° | 70° | 65° | 60° | 55° | 50° | 45° |

If the ball touches the **body** (lower sphere), the same formula applies with 64.5 instead of 56.5.

- Ball **above the sphere's centre** → it leaves upwards.
- Ball **below the sphere's centre** → it leaves **downwards**. This is the principle of the smash (section 9) and of the ball that dies under the net (section 9).
- Ball **behind** the blob, i.e. with a negative offset → it leaves backwards, towards your wall (section 11).

### Careful: timing changes the angle by a few degrees
The engine detects contact only at the end of a step. A blob rising at 15 px/step can therefore "enter" the ball by a few pixels before the contact is registered. With the same offset, jumping a little earlier or later changes the angle by 5-15°, and sometimes changes the sphere that is hit too.

Example: a ball falling vertically 45 px from the blob's centre. Depending on the jump timing it leaves between 22° and 41° (table in section 6). The game rewards timing, not just position.

---

## 6. Multiple contacts and "squish"

Code: `GameLogic.cpp:50` and `GameLogic.cpp:269`.

- After a valid touch, for **11 steps** new contacts by the same blob **do not count as touches** (the "squish").
- **Physically, though, the ball still bounces.** If the blob stays stuck to the ball, every step the ball is relaunched from scratch, always at 13.12 in the new sphere-centre → ball-centre direction.
- When it happens: the blob rises faster than the ball. At the start of a jump it moves at 15 px/step, against the ball's 13.1, and "carries" it for 2-3 steps.
- Effect: at every re-contact the direction **drops towards the horizontal**, i.e. the hit gets flatter. Measured examples: 76° → 63°, 50° → 41°.
- Jumping **into** a ball right after take-off, in the first 2-3 steps of the jump, therefore gives a slightly flatter hit than the same contact taken when the jump has already slowed down.

From the simulation, a ball falling vertically onto the blob and the jump pressed at different moments:

| ball offset | early jump | mid jump | last-moment jump |
|---|---|---|---|
| 5 px | 85° | 84° | 84° |
| 15 px | 74° | 71° | 76° → 63° (2 contacts) |
| 25 px | 54° | 61° | 50° → 41° (2 contacts) |
| 45 px | 37° | 25° | 34-41° |

---

## 7. Rally rules

The rules are in `rules/default.lua` and in `GameLogic.cpp`.

- **At most 3 touches** per side. The 4th touch gives the point to the opponent.
- When you touch the ball, **the opponent's counter goes back to 0**.
- Walls, post and net top **do not count as touches** and do not reset the counter.
- Ball on the ground: point to the other side. Matches go to the chosen number of points, with at least a **2-point lead**.
- Whoever won the point serves.
- **A rule of this engine** that Blobby Volley 2 did not have (`DuelMatch.cpp:877`): the ball can come back into your half without the opponent touching it. For example you send it over, it bounces off the opponent's back wall and crosses the net again. In that case your touches restart from 0. So you do not lose the point for a 4th touch on a ball the opponent never played.
- Bouncing the ball on your own head does not pay off: a vertical hit comes back down after about 92 steps, so every bounce is a new touch and on the 4th you lose the point.

---

## 8. The classic serve

Code: `DuelMatch::resetBall`, `DuelMatch.cpp:1517`.

- The ball appears **still in mid-air** above the serve spot: x = 200 on the left, x = 600 on the right, y = 300.5, i.e. 200 px above the ground.
- It stays still until the server touches it. There is no time limit.
- The blobs are **not moved back to the centre**: the server has to get under the ball from wherever they are.
- The serve is a normal touch and counts as the **1st touch**.
- The head of a standing blob reaches 88 px above the ground and the bottom of the ball is at 168: **you have to jump**. A short tap is enough.

As for every hit, only the offset decides. The table below is for the left side and a **standing** blob that jumps and holds. d is the blob's position relative to the ball: negative means behind, towards your wall.

| blob at d = | angle | where it lands | time | what serve it is |
|---|---|---|---|---|
| −16…−22 | 62-73° | 580-770, direct | 97-101 steps | high, deep lob |
| −24…−36 | 49-60° | bounces off the opponent's back wall, lands at 610-720 | 84-93 steps | long, off the back wall |
| −38…−46 | 33-47° | bounces off the back wall, lands at 570-600 | 68-83 steps | **flat**: the fastest safe serve |
| −48…−50 | 20-26° | grazes the net top, or via the wall | — | risky: the outcome depends on timing |
| −52…−58 | 8-28° | **net or your own court** | — | wrong |
| 0 | 90° | falls back on you | 104 steps | **self-set** (below) |
| +10…+40 | 100-143° | backwards, onto your wall | — | usually a fault, sometimes comes back in |

- **Running gives no power.** A run-up only moves the point where contact happens: a running jump hits the ball about 30 px "earlier". Example: running towards the net and jumping at d = −50, the ball leaves at 67°, like a standing serve at d = −20.
- **Jump length**: holding the jump or not changes the angle by a few degrees, because it changes the contact height.
- **Self-set**: with the blob exactly underneath (d = 0) the ball goes straight up and comes back to the same spot after about 104 steps. You can then hit it a second time, for example smashing it with a jump near the net. The serve becomes a two-touch attack: a classic Blobby tactic.

---

## 9. Smash, flat hits and the "ball that dies under the net"

### Where a hit from under the net lands
The table is for the left side, with the blob at the **top of a held jump** (y = 206), and the sphere hit and exit angle as given.

| blob | sphere / angle | where it lands | time |
|---|---|---|---|
| at the net (x 360) | lower −20…−26° | **712-765, direct** | **25-28 steps (0.33-0.37 s)** |
| x 340-350 | lower −17…−23° | 723-765, direct | 26-29 steps |
| x 310 | lower −14° | 766, direct | 31 steps |
| at the net | lower 0° | bounces off the back wall, lands at 572 | 42 steps |
| at the net | lower −10° | bounces off the back wall, lands at 678 | 34 steps |
| at the net | upper 10-30° | bounces off the back wall, then post or ground at 430-590 | 54-75 steps |
| at the net | 50-80° | lob, 490-690 | 95-112 steps |
| x 250, at the top | lower −10° | **grazes the net top**, lands at 468 | 90 steps |
| x 250, at the top | lower −20…−80° | into the net, falls back in your court | — |

**The real smash** is the fastest hit in the game: the ball lands about 0.35 s after contact. How to do it:
1. Jump and hold, as close to the net as you can (x 330-360).
2. Let the ball reach you **at the height of the bottom of the body, in front of you**, when you are at or near the top of the jump. The ball must be a little **below** the centre of the lower sphere: "the ball coming from below taken with the lower part of the blob".
3. It leaves between −14° and −26° downwards, goes over the net and lands **deep** in the opponent's court (x 710-770), without touching the wall.
4. At 4.5 px/step a defender at mid-court (x 600) needs more than 30 steps to reach 750: if they are not already in place, they will not get it.

### The dead smash behind the net: lower circle + net top
This is the deadliest hit in the game: the ball lands **just over the net** (x 495-540) in **17-19 steps**, about 0.24 s. The defender has no time to move. It is also the rarest, because it needs four conditions to line up exactly.

The conditions:
1. **The ball is slow and rising towards the top of the post on the opponent's side.** Typically a weak touch or a bounce that sends it back up along the net, at about 2 px/step towards the net and 6-8 px/step upwards.
2. **The attacker is right at the net** (x 348-360) and **at full stretch**: they pressed jump 28-38 steps earlier, keep holding it and are at the top, y 206-214.
3. **They take the ball with the lower circle** while the ball is just past the net top: ball centre at x 408-418, y 248-254, already **in contact with the sphere at the top of the net**.
4. The ball leaves downwards at −20…−33°. In the same step it **hits the net top**, which deflects it even lower, and it drops straight into the opponent's court, right against the net.

Why it works: in the engine, every step the blob's hit is computed **before** the collision with the net (`PhysicWorld.cpp:293`, then `:336`). A slow ball rising against the net top moves a few pixels into it. The blob hits it at that moment, and the bounce off the net top comes right after, on the hit that has already left.

Without the net top a direct hit cannot drop this steeply. For an angle beyond about −30° the ball would have to be further forward and lower than the blob's body, but the net is there. Indeed, among "clean" contacts that do not touch the net, no hit lands within 130 px of the net in less than 45 steps.

Rarity, from the simulation: out of about a million combinations of slow ball, position and jump timing, the ball dies behind the net in 5. The window is a few pixels and a few steps wide, and it matches the description "slow ball rising from below at the end of the post, taken at full stretch with the lower part".

To play it:
- **stay right at the net** when you see the opponent's ball rising weakly along the post;
- **jump early and hold**, so you are at the top when the ball reaches the top of the net;
- let it rise until it touches the **bottom of your body**, not your head.

### The ball that dies under the net on the blocker's side
The opposite case also exists: the ball dies under the net **on the defender's side**. Here the hit that drops it is the defender's own block.

How it happens:
1. The defender is **right at the net** and jumps **too early**: they are already at the top of the jump, 24-36 steps after pressing it, when the smash arrives.
2. The smash comes flat or downwards (from 0° to −20°).
3. The ball passes **below the centre of their lower sphere**, at "foot" height.
4. By the law of the hit, the ball leaves **downwards and towards the net**, at an angle between −56° and −73°.
5. It hits the post and falls at x 340-360, on the blocker's side, in about 40 steps. The defender is in the air and cannot play it again.

So, for the attacker:

> Against an opponent who jumps early **right at the net**, smash **flat or downwards**: the ball passes under their feet and dies under the net in their court.

Outcome map: the left defender jumps and holds; the number is how many steps **before** the smash they pressed jump. The smash comes from a right blob at the top of its jump at the net.

| defender at | smash | pressed 36-27 steps before | 24 before | 21-12 before | 9-6 before | less than 6 before |
|---|---|---|---|---|---|---|
| **x 360 (at the net)** | −20° | **DIES UNDER THE NET** | **dies under the net** | sent back over | ends in your court | the ball goes over them |
| **x 360** | −10° | **DIES UNDER THE NET** | sent back | sent back | ends in your court | goes over |
| x 345 | −20° / −10° | sent back (downwards, −27…−49°) | sent back | sent back | sent back / your court | goes over |
| x 330 | any | sent back | sent back | sent back | sent back | your court |
| x 310 | any | sent back | sent back | sent back | sent back | your court |

---

## 10. The block: how to block well

The block is a touch like any other. **It counts as the 1st touch** and the ball leaves at 13.12 according to the law of the hit. From the map above:

- **Do not stick to the net.** Stand **15-50 px further back** than the position at the net: for the left blob x between 310 and 345 (at the net is 360), for the right one between 455 and 490 (at the net is 440). From there a block taken at the top of the jump sends the ball back over even against downward smashes. The rebound leaves between −35° and +60°, and a good share of the balls go back over downwards, i.e. they become a counter-attack.
- **Jump early, 12-30 steps before the smash**, and hold: you must already be up when the ball arrives.
- If you jump late, the ball hits the top of your head and leaves **backwards** (95-170°). It ends in your court, or goes onto your wall and comes back, but you have used a touch.
- Stuck to the net and jumping early, you risk the ball dying under the net (section 9).
- Against a rising smash (10-20°), the block almost always sends it back over as a lob (50-75°), unless the jump is late.
- After the block you still have **2 touches**. It often pays to block "soft", with the head, to set the ball for yourself and then attack it.

---

## 11. The back wall and the net top

### The wall behind you: the mirror principle
Walls bounce without loss, so:

> A **backward** hit from x, at angle 180° − θ, follows exactly the trajectory of a **forward** hit from −x at angle θ: it is like hitting from a longer court, hidden behind the wall.

What this means in play:
- **Ball behind you**: no need to turn around. Hit it backwards **while jumping**: with angles between 115° and 165° (ball behind and above you) it bounces off your wall and crosses the net. It lands at 540-770 in 57-105 steps. Many of these hits also touch the opponent's wall.
- **From the ground** the backward hit only works around **120-130°**. Steeper, it falls back in your court; flatter, it hits the wall and goes straight into the net.
- The blob can sink halfway into the wall, so **the ball never gets stuck** between you and the wall if you stay against it.

### The corner hit: the ball squeezed against the wall (`|oB`)
A low ball ends up in the corner, between your wall and your blob. You send it back over **without jumping**: just **walk against the wall**, i.e. towards the ball.

What happens:
1. The ball touches the body and bounces towards the wall.
2. The wall sends it back against the body, and so on 2-4 times in a few steps. The blob keeps pushing.
3. At every contact the ball leaves from the sphere's centre, and goes **backwards and upwards** at 115-145°.
4. The wall mirrors it forwards and the ball crosses the net. It lands at 640-700 in about 77 steps.

In the simulation, with a ball falling into the corner:
- walking against the wall from 100-160 px away, the hit goes over about 6 times in 10;
- standing still, only 2-5 times in 10;
- it works best when the ball arrives low and the blob is 105-160 px from the wall.

Careful: if the ball stays squeezed for more than 11 steps (section 6), the contacts count as **extra touches**. If it was already the 2nd or 3rd touch, you risk the 4th and lose the point.

### The opponent's back wall
- Flat hits, i.e. below about 40°, reach the back in 30-40 steps, bounce and **come back towards the net**. They often land near the net **from behind**, or hit the post and fall at 430-590. The defender therefore has to cover two trajectories: the direct one and the return.
- If the ball comes back into your court off the opponent's wall with no touches, your touches restart from 0 (section 7).

### The net top: "net cord" balls
- The top is a circle: a ball that grazes it bounces, losing about 10-15% of its speed, and changes direction.
- A flat hit slightly downwards (about −10°) from mid-court **at the top of the jump** grazes the net and lands **just over** (x ≈ 470). It is the only way to drop the ball near the opponent's net, but it is slow (about 90 steps).
- A few degrees lower (−20°) the ball comes back into your court.
- A ball that hits the **post** on your side comes back without losing speed and is still playable. The rally goes on and the touch counter stays as it was.

---

## 12. Hits from the ground (receive and set)

Blob **standing on the ground**, header, left side. Each cell says where the ball lands. "yours" means it does not cross the net. An asterisk (*) means the ball first bounces off the opponent's wall; an exclamation mark (!) that it grazes the net top.

| blob at x \ offset (angle) | 40 (45°) | 36 (50°) | 32 (55°) | 28 (60°) | 24 (65°) | 19 (70°) | 15 (75°) | 10 (80°) | 5 (85°) |
|---|---|---|---|---|---|---|---|---|---|
| 40 | 727* | 725 | 689 | 632 | 563 | yours | yours | yours | yours |
| 80 | 716* | 765 | 729 | 672 | 603 | 516 | yours | yours | yours |
| 120 | 485! | 735* | 769* | 712 | 643 | 556 | yours | yours | yours |
| 160 | yours | 693* | 731* | 752 | 683 | 596 | 497 | yours | yours |
| 200 | yours | yours | 693* | 749* | 723 | 636 | 537 | yours | yours |
| 240 | yours | yours | yours | 709* | 763 | 676 | 577 | 577! | yours |
| 280 | yours | yours | yours | yours | yours | 716 | 617 | 511 | yours |
| 320 | yours | yours | yours | yours | yours | yours | yours | 551 | 691* |

How to read it:
- From the ground the ball only crosses with hits **between 45° and 80°**, so always as a lob: 85-100 steps of flight.
- **The further you are from the net, the flatter you must hit** (ball further ahead of you). The closer you are, the more vertical. Near the net, a flat hit from the ground always ends in the post.
- On the receive it often pays to **set the ball for yourself**: ball almost above your head, offset 0-10, leaving at 80-90°. Then attack with the 2nd or 3rd touch while jumping.

---

## 13. Options that change the classic game

| option | what changes |
|---|---|
| **Game speed** | only the steps per second (100% = 75). The trajectories are identical |
| **Rising tempo** | a rally with smashes, blocks and direct returns raises the tempo up to 5 levels. Each level makes the ball's "time" run 3.5% faster, up to +17.5%. **The trajectories stay the same**, the ball just travels them faster. The blobs do not speed up. Every point resets the tempo to the base level (`DuelMatch.cpp:562`, `Abilities.h:107`) |
| **Advanced serve** | replaces the serve of section 8. The ball starts in hand, with the power bar and the toss, then the special serves (float, spike, underhand, skyball). The server has **a single touch**: a second touch, the ball landing in their own court, the net or their own back wall is a fault. The receiver **jumps at 70%** when in the front part of the court, until they touch the serve (`DuelMatch.cpp:1558`, `Serve.h`) |
| **Powers** | powers, flying walls, ninja, heavy ball and so on: outside the classic game |

---

## 14. How the numbers were obtained

- The tables come from a Python copy of the physics in `PhysicWorld.cpp`, step by step: same constants and same order of operations (blobs, ball, contacts, walls and net, limits).
- The engine computes in single-precision floating point, the copy in double. The differences are fractions of a pixel and do not change the results.
- The scenarios tried are:
  - 13 serve positions;
  - about 45,000 single contacts, including those with the ball already touching the net top;
  - about 2.6 million dynamic situations, with jumps at different times and slow or fast balls from different directions.

Code references:
- constants: `engine/src/GameConstants.h`;
- blob: `PhysicWorld.cpp:170`;
- hit: `PhysicWorld.cpp:214`;
- walls and net: `PhysicWorld.cpp:623`;
- net limit for the blobs: `PhysicWorld.cpp:361`;
- touches and squish: `GameLogic.cpp:50`, `GameLogic.cpp:269`;
- rules: `assets/rules/default.lua`;
- classic serve: `DuelMatch.cpp:1517`.
