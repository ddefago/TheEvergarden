# Rope: corners, self-collision, no stretch — how to test

The rope is the core mechanic, so this pass is about it feeling solid. Four changes:

1. **Rope bends around corners when you pull it.** Before, the rope between two holders was
   measured in a straight line, even when it went over a ledge or around a post. Now it is
   measured the way it actually runs, around every corner it touches. A corner on a crate is
   pushed by the rope's pull, so pulling a rope over a crate drags or lifts the crate.
2. **The rope collides with itself.** It can lie in coils, cross over itself and pile up,
   without passing through.
3. **The rope never stretches.** Every link is held to its length, and the solver keeps
   re-checking until no link is too long. Your hands give way first, not the rope.
4. **The rope never cuts through solids.** Each rope point is swept against the world every
   substep (240 per second). The straight pieces between points are swept too, so the rope
   can't cut across a corner.

A rope that has been still for half a second sleeps and costs nothing until something
could move it: a hand, a crate it's tied to, or a moving object near it.

## Getting the new code (about 5 minutes)

1. Close the Unreal Editor.
2. Open a terminal in the project folder (in File Explorer, right-click the `TheEvergarden`
   folder > **Open in Terminal**) and run:
   ```
   git fetch
   git switch claude/project-thread-m09vgo
   git pull
   ```
   Your local `Config/DefaultEngine.ini` changes are not touched by this branch.
3. Open `TheEvergarden.sln`, configuration **Development Editor**, build (Ctrl+Shift+B).
   (No new files, so you don't need to regenerate project files.)
   If it fails, paste the first few errors from the **Error List** into the thread.
4. Open your test level and press **Play**. You don't need to rebuild the test anchors.

To go back to main later: `git switch main`.

## What you'll see on screen

- One line per rope at the top left: **worst link stretch** in cm. It should read 0.00 (or
  very close) all the time. It turns red above 0.5 cm. If you see red, note what you were doing.
  `(asleep)` means the rope is resting and not being simulated.
- A **yellow line** with yellow dots where the rope between two holders bends around corners:
  that's the path its length is measured along. No yellow means the rope runs straight.

## Things to try

1. **Haul crate over the lip.** Climb onto the ledge, pick up the haul rope's free end and
   walk away from the edge. The yellow path should bend at the lip. The crate should be pulled
   up the face and over the lip, not toward you through the ledge. Before, you could walk
   roughly a ledge-height farther than the rope allowed.
2. **Around the tether post.** Take the loose rope, tie one end to a handle, run the rope
   once around the round post and pull. The pull should come from the post (yellow dot on it),
   and you should be stopped at the length of rope that is left after the wrap. Walk back
   around the post the other way: the bend should unwrap.
3. **Climb rope at the ledge lip.** Hold the climb rope low on the face and walk backward: you
   should be held by the rope going over the lip, not by a straight line to the ring.
4. **Coil it.** Hold the loose rope by one end and walk in small circles so it lies on itself.
   It should pile up in loops and never pass through itself. Pick it up from the middle of the
   pile and shake it.
5. **Drag a rope over a crate.** Tie a rope to an anchor, lay it over a crate, and pull the
   free end. The crate should be pushed by the rope, and the rope should not sink into it.
6. **Try to break it.** Yank, swing, run around corners, jump off the ledge holding a rope.
   Watch the stretch readout and look for the rope cutting into walls, floors or corners.

## Switches for comparing (press the backquote key ` to open the console)

| Command | What it does |
|---|---|
| `eg.Rope.Wrap 0` / `1` | Old straight-line rope length / new corner-following length |
| `eg.Rope.SelfCollision 0` / `1` | Rope passes through itself / collides with itself |
| `eg.Tether.Debug 0` | Hide all debug lines and the stretch readout |

## Known limits

- Two different ropes don't collide with each other yet (only a rope with itself).
- A rope can't bend around the crate it is tied to, or around a character.
- The rope still passes through characters, as before.
- Code: `Source/TheEvergarden/Tether/EgTetherSolver.cpp` (`FindWrapPivots`, `SolveRope`).
