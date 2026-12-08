# Milestone 4: doorways and tokens — how to test

Doorways are pairs of linked portals. Walk into the front of one and you come out of the front
of the other: somewhere else, facing another way, maybe standing on a wall. Everything that
goes through is carried by one transform, so your own **down** turns with you (gravity still
belongs to you, never the room). The camera goes through on its own, a moment after you.

**Tokens** (your rules from today): you start with none. Some doorways are **stuck open** and
can never close. Some are **open and hold a token**: close one to take its token. Some are
**closed**: opening one costs a token. A few **loose tokens** lie around to be found.

## Getting the new code (about 5 minutes)

This branch also contains the rope fixes from the "Fix rope collision gaps" pull request
(it is built on top of them), so you get both.

1. Close the Unreal Editor.
2. Open a terminal in the project folder (in File Explorer, right-click the `TheEvergarden`
   folder > **Open in Terminal**) and run:
   ```
   git fetch
   git switch claude/project-thread-v903t3
   git pull
   ```
   Your local `Config/DefaultEngine.ini` changes are not touched by this branch.
3. Right-click `TheEvergarden.uproject` > **Generate Visual Studio project files**
   (there is a new `Portal` folder of code).
4. Open `TheEvergarden.sln`, configuration **Development Editor**, build (Ctrl+Shift+B).
   If it fails, paste the first few errors from the **Error List** into the thread.
5. Open your test level, select the **EgTestRoom**, and click **Build Test Anchors** again.
   Save. This now also builds a second room (the **annex**) 30 m away past the yellow wall,
   and four doorways.
6. One-time project setting (the view through a doorway needs it): **Edit > Project Settings >
   Engine > Rendering**, search for **global clip plane**, tick **Support global clip plane for
   Planar Reflections**, and restart the editor when it asks. Without it, a doorway shows the
   wall behind its other end instead of the room.
7. Press **Play**.

To go back to main later: `git switch main`.

## What's in the level

The annex is a closed grey room with no way in except through doorways. Doorways are grey
door frames. An open doorway shows the view out of its partner. If it has a **gold ball** on top
of the frame, that's its token and you can close it to take the token. An open doorway with
**no ball** is stuck open. A **closed** one is filled with a grey panel. Loose tokens are gold
balls floating at waist height, turning slowly: walk into one to pick it up.

| Doorway | One end | Other end | Starts |
|---|---|---|---|
| **Main** | Main room floor, near the pink wall (behind you and to the left at the start) | Annex floor | Stuck open |
| **Wall** | Annex floor | Standing sideways on the annex's far wall | Open, holds a token |
| **Ceiling** | Annex floor | Hanging upside down from the annex ceiling | Closed |
| **Shortcut** | Annex floor | Main room, on top of the ledge | Closed |

There's also a new rope tied to a ring on the main room floor, a few steps to the right of the
Main doorway, lying on the floor toward the middle of the room.

Loose tokens: one in the main room (a few steps ahead and to the left of the start), one in a
corner of the annex.

So there are 4 doorways and 3 tokens (Wall's and the two loose ones), and you start with 0. In the annex, the four floor doorways stand around the
middle of the room, all facing the middle.

A doorway only works from the front (the side its knob is on). From behind, it's just a frame
and you can walk through it like any frame.

## Controls (new in bold)

| | Gamepad | Keyboard / mouse |
|---|---|---|
| Move / look / jump | Left stick / right stick / A | WASD / mouse / Space |
| Reach and hold right / left | R1 / L1 (hold) | Right / left mouse (hold) |
| Squeeze right / left | R2 / L2 | E / Q |
| **Open or close the doorway you look at** (stand-in) | **Y** | **F** |
| Gravity test keys (from milestone 3) | D-pad | G H R T |

The real way to open or close a doorway is its **knob**: the small ball on the front of the
left-hand post (as you face the doorway), at hand height. Hold it (R1) and squeeze it all the way (R2). Y / F does the
same from anywhere you can see the doorway, to save time while testing.

Yellow text at the top left says what happened ("Doorway closed, token taken. Tokens in hand: 1").
Red text says why something was refused.

## What to try

### 1. Seamless crossing
1. From the start, turn around and walk through the **Main** doorway near the pink wall.
2. **Expect:** no jump, flash or pop. Your body goes through first; for a moment you see it
   through the doorway, then the camera follows it in. You're in the annex, walking on.
3. Turn around: the doorway behind you shows the main room. Walk back through.
4. Walk around the back of the doorway frame. **Expect:** from behind it's an ordinary frame;
   you see the room behind it and walking through does nothing.
5. Stop half-way through and look from the side. **Expect:** your half that's gone through
   shows up on the other side.

### 2. Walk onto a wall
1. In the annex, walk through the **Wall** doorway.
2. **Expect:** you come out standing on the far wall, which is now your floor. No falling, no
   sudden turn of the view: you keep looking the same way relative to your body.
3. Look "up" at the annex floor, now a wall beside you.
4. Walk back through. **Expect:** back on the floor, the same smooth way.

### 3. Tokens
1. Before picking anything up, go into the annex and press Y/F at the **Ceiling** doorway.
   **Expect:** red "No token to open this doorway. Find one, or close a doorway that holds one."
2. Press Y/F at **Main**. **Expect:** "This doorway is stuck open."
3. Close the **Wall** doorway (Y/F, or its knob). **Expect:** grey panel, gold ball gone,
   "Doorway closed, token taken. Tokens in hand: 1".
4. Open the **Ceiling** doorway. **Expect:** "Tokens in hand: 0", and a gold ball appears on its
   frame. Walk through: you come out upside down on the ceiling, standing on it.
5. Walk into the loose token in the annex corner. **Expect:** it disappears, "Found a token.
   Tokens in hand: 1". Open **Shortcut** with it: it takes you onto the main room's ledge.
6. Pick up the main room's loose token too, then open Wall again. Now all four are open and you
   hold 0. Close any one except Main to get a token back.

### 4. Things that refuse to close
1. Stand half-way through the **Wall** doorway (open) and press Y/F on it. **Expect:** "Something is
   standing in the doorway."
2. Hold the knob of the **Wall** doorway (R1) and walk backwards through it, still holding.
   Then try to close it. **Expect:** "A rope or a hold runs through this doorway. Clear it first."

### 5. Holding things through a doorway
1. Hold an open doorway's knob (R1) and walk through it, keep holding. **Expect:** you get to
   the other side and stop at arm's length from the knob as if the doorway weren't there: your
   arm is held back through the doorway. The debug tether line points at where the knob would
   be on your side.
2. In the annex, grab the crate by a handle and walk backwards through the **Wall** doorway.
   **Expect:** the crate follows you through and lands on the wall with you, falling the same
   way you do.
3. Push a crate through a doorway on its own. **Expect:** it comes out the other side, turned
   with the doorway, and falls toward its new down.

### 6. Ropes through doorways
Use the new rope by the Main doorway (tied to a floor ring).
1. Pick up its free end (R1) and walk through Main into the annex, holding it. **Expect:** your
   hand keeps holding. The rope runs out of the doorway behind you, and looking back through the
   doorway you see it continue on the main room floor to its ring. No gap, no jump at the opening.
2. Keep walking away in the annex until the rope goes tight. **Expect:** it stops you at the
   rope's length measured through the doorway, as if the doorway weren't there.
3. Main is stuck open, so use **Wall** for this one: carry the end through Wall (if it's open),
   drop it there, come back to the annex floor and try to close Wall (Y/F). **Expect:** "A rope
   or a hold runs through this doorway. Clear it first." and it stays open, even though you
   let go of the rope (the rope itself is through it).
4. Drop the end in the annex, go back through, and pull the rope back from the main room side
   (grab it near the ring and walk away). **Expect:** the rope slides back out of the doorway
   and comes home whole.
5. Tie the free end to the annex crate (rope end in one hand, crate handle in the other, squeeze
   both). Go back to the main room and pull the rope. **Expect:** the crate is hauled through the
   doorway and comes out on your side.
6. With the rope through both Main and Wall (step 3), look at the part past Wall. **Expect:** the part past the second doorway
   falls toward the wall (each piece of rope keeps the down of the side it's on).
7. Climb: from the annex, hold the rope where it comes out of the doorway and pull yourself
   toward it. **Expect:** you're pulled toward the doorway, like toward a ring.

## Known gaps and open questions

- **Ropes through doorways, first pass.** Things to watch for:
  - Rope wrapping around corners is switched off for any length of rope that runs through a
    doorway: there the length is measured straight (through the doorway). A rope pulled tight
    around a corner *and* through a doorway may feel slightly too long.
  - The rope only bumps into itself where both pieces are on the same side of the doorways
    they've passed. Two loops of the same rope meeting from different doorways can pass through
    each other.
  - A rope edge-on against a doorway's frame may show a small kink right at the opening.
  - If the rope looks "doubled" or flickers at a doorway, tell me which doorway and what you were
    doing; turn on the debug lines (same key as before) and send a screenshot.
- **A doorway seen through another doorway** shows a slightly wrong (stale) picture. This is
  the recursion question still open from the design.
- **Brightness through a doorway** may not match the room exactly (exposure). If it looks off,
  select a portal, open **Advanced** under Evergarden > Portal, and try another **Capture
  Source** (Final Color LDR or Final Color HDR). Tell me which looks right.
- The view-through material is built in code when playing in the editor. A packaged build
  would need a small material asset (described on the EgPortal class); not needed for now.
- Each open doorway in view costs a second render of the scene. Fine for a test level; we'll
  need culling and lower resolution later.
- Something big standing right behind a doorway's back is felt by your body for a moment as
  you step in (collision happens in the real place). Give doorways about a metre of empty space
  behind them.
