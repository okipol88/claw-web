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
   speed scales from 1x to 3x, while vertical speed stays constant per type.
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
