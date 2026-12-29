Food Run
========

Extract the ZIP into a writable folder. Keep the assets folder beside the game.
You need a desktop display and a graphics driver that supports OpenGL 3.3.

- Windows x64 — Open foodrun.exe.
- Linux x86-64 — Run ./foodrun. If needed, run chmod +x foodrun first.
  The Linux build requires glibc 2.35 or newer, as shipped with Ubuntu 22.04.

How to play
-----------

Use A and D or the left and right arrow keys to change lanes. Distance earns
points. Follow the colored rings around food to decide what to collect.

- Green gives 100 points, more speed and one heart, up to three.
- Red slows you down and costs one heart.
- Hitting a cone or barrier ends the run, even with hearts left.

The sky changes between day and night every 5,000 points. At the end of a run,
choose Play Again or Main Menu when the score panel settles.

Menus and controls
------------------

Press Esc or controller Start to pause. Choose Resume, Restart, Graphics or
Quit. Quit lets you return to the main menu, exit to the desktop or cancel.

- Keyboard — W/S or Up/Down selects a row. A/D or Left/Right changes a value.
  Enter or Space confirms. Esc or Backspace goes back.
- Mouse — Point or scroll to select. Left-click to confirm.
- Controller — Use the D-pad in menus, A to confirm and B to go back.

Graphics
--------

Open Options on the title screen or Graphics while paused. Changes appear
immediately. Try a lower quality preset if the game runs slowly. Advanced lets
you adjust shadows, reflections, ambient occlusion, material detail and leaves.

Normal offers resolution scaling and anti-aliasing. Retro keeps the window
shape and draws the world with larger pixels. Both styles keep the menus
and counters at full resolution.

VSync requests one frame per display refresh. Unavailable means the driver
could not enable it. Close the game and delete game.cfg to reset the settings.

License and source
------------------

The original code is available under GNU GPL version 3 or later, without
warranty. See LICENSE. Third-party assets have separate terms, including a
noncommercial license for the road barrier. See THIRD_PARTY_NOTICES.md,
the licenses folder and the license files under assets/models.

Download the matching source ZIP from the same release as the game.
https://github.com/pedrolp22/food-run/releases
