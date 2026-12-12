# Replay Movies in the browser

Serve your own browser-compatible MP4 files under `videos/` next to the game HTML.
The menu labels come from CLAW.REZ. The videos are separate and optional.
Use H.264 video and AAC audio for broad compatibility. Keep filename case on Linux.

| Menu item | Relative file |
| --- | --- |
| Introduction | `videos/INTRO.mp4` |
| Escape | `videos/ESCAPE.mp4` |
| Out of the Woods | `videos/OUT_OF_THE_WOODS.mp4` |
| The Tavern | `videos/THE_TAVERN.mp4` |
| The Chase | `videos/THE_CHASE.mp4` |
| Reunion | `videos/REUNION.mp4` |
| Tiger Island | `videos/TIGER_ISLAND.mp4` |
| We Meet Again | `videos/WE_MEET_AGAIN.mp4` |
| The Ceremony | `videos/THE_CEREMONY.mp4` |
| Combined Cutscenes | `videos/COMBINED.mp4` |

Combined Cutscenes uses a single precombined file. These names are the web player's convention.
The intro is also attempted on startup. If autoplay is blocked, click or press Enter.

## Smoke test

1. Start without videos. The main menu should appear. Press R and then Enter.
   Check that the missing movie message names `videos/INTRO.mp4`. Press Esc.
2. Add the intro at the path above. Press Enter again. Verify playback and that menu music falls silent.
3. Skip with Esc or tap. Verify that Introduction remains selected and menu music returns.
4. Replay and let the clip finish. Verify the same menu returns. Press Esc to go back to the main menu.
5. Reload with the intro installed. Skip the startup video and check that the main menu opens.
