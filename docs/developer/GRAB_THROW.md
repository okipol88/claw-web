# Grab and throw regression checks

Use a fresh web build and a local CLAW.REZ. Start Level 1. The first pair
of kegs is just before the ladder. Officers patrol the platforms above it.

1. Grab a keg using Ctrl+Up. Check that the rim touches both hands and
   the keg is horizontal. Walk, reverse, then stop. Expect half normal
   running speed, mirrored grips and no replay of the pickup crouch.
2. Repeat with Z on an officer. Hold for several seconds. The officer
   should struggle continuously and never resume patrol or attack overhead.
3. Tap to throw, then compare with a three-second hold on flat ground.
   Allow a 150 ms pickup and at least 150 ms of visible wind-up. The
   350 ms follow-through should begin with release. Horizontal launch
   speed scales from 1x to 4.5x, while vertical speed stays constant per type.
4. Watch the descent. A keg rotates and explodes on impact. The officer
   stays sideways until contact. Check both directions.
5. Keep Z down and walk off the platform at the ladder gap. Claw and
   the captive must separate without a launch impulse. Check that
   contact with the airborne captive does not cost health. Release Z
   after detachment and verify that no second throw occurs.
6. Repeat at a deep drop, while releasing during wind-up and while
   carrying a keg. Check pickup from directly above a keg as well.
   Removing a supporting keg allows only a short descent in place.
7. Test a new grab after landing. Confirm attack, jump, level restart
   and respawn still work without a stuck held actor.

## Charge and impact

While stationary, compare the grip at 0.5, 1.5 and 3 seconds. The torso
leans progressively farther back, feet remain fixed and the held sprite
follows the hands. Walking resumes the original carry cycle. Release while
walking to see the charged pose before the throw.

Measure horizontal displacement from release to first impact in world
pixels. A throw costs 2 HP plus 1 per complete 21 pixels beyond 50, up
to 10 HP at 218 pixels. Test a short throw against a wall and a long
throw on clear ground. Both the thrown enemy and any liftable enemy
directly struck take impact damage. Kegs still explode separately.
A ledge drop costs 1 HP regardless of the previous charge.

## Recovery after a throw

Use a short Z tap on an officer with full health. Watch from the first
floor contact. For two seconds the officer should remain on his back,
move slightly and flicker. Walk past during that time. Check for no
attack or contact damage. The normal hit reaction and AI resume after
recovery. The enemy should be grabbable again.

Try a throw into a wall above the floor. The officer should remain
sideways while falling, take damage once and start recovery on landing.
A lethal hit should proceed directly to death. A keg should explode
without waiting. Restarting the level should clear any recovery in progress.

## Throw Lab

Append `?debug=1` to the game URL. The overlay appears during gameplay.
The maximum slider changes only horizontal launch speed for this session
(3× to 6×). At 3× the endpoint matches v9.2, with the new charge curve.
The normal game uses 4.5×. The default multipliers at 0, 0.5, 1, 2 and
3 seconds are 1, 1.35, 1.8, 3.2 and 4.5, interpolated between points.

The dotted arc uses current grip position, launch velocity and gravity.
It assumes free flight. Walls, enemies, platforms and a change of grip
during wind-up can move the actual impact. The distance shown after
impact measures horizontal world pixels from release. Frame is the
player's sprite image ID. Boxes show physics bounds, including the
carried body's last active bounds translated to its current position.

Use Pause and Step for one simulation tick per click. Quarter speed
changes simulation time only. Return to 1× to resume normal play.
