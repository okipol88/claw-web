# Grab and throw regression checks

Build the web target and load your own CLAW.REZ. Start with La Roca.
Run the tuning checks from the repository root with the following command.

```sh
g++ -std=c++17 tests/ThrowTuning.cpp -o /tmp/throw-test && /tmp/throw-test
```

| Setup | Action | Expected result |
| --- | --- | --- |
| First pair of kegs | Stand beside or on a keg. Hold Z, walk left, stop, then release. | Horizontal carry, planted wind-up, spinning keg and one explosion. |
| Second keg | Hold Ctrl and press Up, then release Up. Repeat in reverse key order. | One toss per chord. Normal attacks work after release. |
| Officer facing a stack | Release toward the stack. Compare a short throw that misses with a direct hit. | Only overlapping crates break. Each releases its own loot once. |
| Two guards | Throw one at the other without a follow-up attack. | Both take impact damage. A surviving target recoils and lands independently. No recursive knockback. |
| Nonlethal hit | Avoid the grounded guard for two seconds after landing. | Intermittent disappearance, then normal behaviour resumes. A wall hit above ground does not start the timer. |
| Repeated throws | Compare a tap with a three-second charge and throw against a nearby wall. | Damage follows horizontal travel. A lethal hit plays the normal death reaction. |
| Ledge | Walk off while holding an enemy. | The actors fall independently without a charged launch. |
| Boss or unsupported actor | Press Z in reach. | No pickup, no suspended AI. |
