# Milestone 4: doorways and tokens — how to test

Doorways are pairs of linked portals. Walk into the front of one and you come out of the front
of the other: somewhere else, facing another way, maybe standing on a wall. Everything that
goes through is carried by one transform, so your own **down** turns with you (gravity still
belongs to you, never the room). The camera goes through on its own, a moment after you.

Doorways can be open or closed. A fixed number of **tokens** exists: one per doorway that is
open when play starts. Close a doorway to take its token; open another to put it there.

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
6. Press **Play**.

To go back to main later: `git switch main`.

## What's in the level

The annex is a closed grey room with no way in except through doorways. Doorways are grey
door frames. An **open** doorway shows the view out of its partner and has a gold ball (its
token) on top of the frame. A **closed** one is filled with a grey panel and has no ball.

| Doorway | One end | Other end | Starts |
|---|---|---|---|
| **Main** | Main room floor, near the pink wall (behind you and to the left at the start) | Annex floor | Open |
| **Wall** | Annex floor | Standing sideways on the annex's far wall | Open |
| **Ceiling** | Annex floor | Hanging upside down from the annex ceiling | Closed |
| **Shortcut** | Annex floor | Main room, on top of the ledge | Closed |

So there are 4 doorways and 2 tokens. In the annex, the four floor doorways stand around the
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

Yellow text at the top left says what happened ("Doorway closed. Tokens in hand: 1 of 2").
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
1. In the annex, look at the **Ceiling** doorway and press Y/F. **Expect:** red "No token to
   open this doorway. Close another doorway first."
2. Close the **Wall** doorway (Y/F, or its knob). **Expect:** grey panel, gold ball gone,
   "Tokens in hand: 1 of 2".
3. Open the **Ceiling** doorway. Walk through. **Expect:** you come out upside down on the
   ceiling, standing on it.
4. Try the **Shortcut** too: close one of the open doorways first. It takes you onto the main
   room's ledge.
5. Try closing **Main** while you're in the annex, and opening Shortcut instead: the way home
   changes.

### 4. Things that refuse to close
1. Stand in a doorway (half-way through) and press Y/F on it. **Expect:** "Something is
   standing in the doorway."
2. Hold the knob of a doorway (R1) and walk backwards through that same doorway, still holding.
   Then try to close it. **Expect:** "Something is held through this doorway. Let go first."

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

### 6. Ropes (not supported yet)
1. Carry a rope to a doorway, or walk through holding one. **Expect:** ropes stop at the
   opening like at a glass pane, and a hand holding a rope lets go when you go through. A crate
   with a rope tied to it doesn't go through either.

## Known gaps and open questions

- **Ropes don't go through doorways yet.** That needs the rope solver to run "through" a
  doorway, and I want the rope fixes from the other thread to settle first. It's the next step.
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
