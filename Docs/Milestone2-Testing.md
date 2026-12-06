# Milestone 2: crate and rope — how to test

This milestone adds things that move when you hold them. It is still one rule:
**a held hand is a maximum distance from the shoulder to what it holds**. What changed is
what can be held, and who moves when the rule is pulled tight.

- **Crates** are normal physics objects with a handle on each side. A pull is shared by
  weight: you are 70 kg, a crate is 40 kg (and turns easily around a handle), anchors never move.
- **The rope** is a chain of particles in the same solver. Between any two things that pull on
  it (a knot, a squeezing hand, a hand at the very end) it behaves like a tether as long as the
  rope between them. So a hand on a rope tied to a crate pulls the crate like a very long arm.

## Getting the new code (about 5 minutes)

1. Close the Unreal Editor.
2. Open a terminal in the project folder (in File Explorer, right-click the `TheEvergarden`
   folder > **Open in Terminal**) and run:
   ```
   git fetch
   git switch claude/project-thread-nrl4xv
   git pull
   ```
   Your local `Config/DefaultEngine.ini` changes are not touched by this branch.
3. Right-click `TheEvergarden.uproject` > **Generate Visual Studio project files**.
4. Open `TheEvergarden.sln`, configuration **Development Editor**, build (Ctrl+Shift+B).
   If it fails, paste the first few errors from the **Error List** into the thread.
5. Open your milestone 1 level, select the **EgTestRoom**, and click **Build Test Anchors**
   again. It deletes what it spawned before and adds the new props (see below). Save.
6. Press **Play**.

To go back to main later: `git switch main`.

## What the test room adds

Directions are as seen from the Player Start, facing the ledge.

- **Crate** on the floor, behind you and to the right.
- **Loose rope** lying on the floor further behind you.
- **Climb rope** tied to a ring on top of the ledge, over the lip and down the face, with
  its end on the floor. It is 3.5 m to the left of the ladder.
- **Haul crate** on the floor below the ledge, 7.5 m to the left, with a rope tied to it
  whose free end lies on top of the ledge.

## Controls (new in bold)

| | Gamepad | Keyboard / mouse (stand-in) |
|---|---|---|
| Move / look / jump | Left stick / right stick / A | WASD / mouse / Space |
| Reach and hold right / left | R1 / L1 (hold) | Right / left mouse (hold) |
| Squeeze right / left | R2 / L2 | E / Q |

On a rope:
- **R1 alone**: the rope runs through your fingers. Your hand stays where your arm holds it
  and slides along the rope; once it reaches an end, it holds the end and pulls.
- **R1 + R2**: the hand is fixed on the rope (any squeeze; binary for now) and pulls it toward
  your chest (deeper = closer). Who moves is physics: rope to an anchor pulls you in, rope to a
  light crate pulls the crate to you.
- **Reaching** goes to the closest point of the rope, then slides along it as far as your arm
  allows: not at all on a loose rope, toward the tied end if one end is tied, and toward where
  you look (preferring the longer side) if both ends are tied.
- **Tying**: hold a rope end in one hand and a handle in the other, then squeeze both triggers
  fully. The end is tied to that handle. Doing the same on a knot (the tied end in one hand, its
  handle in the other) unties it. Let go of a trigger before doing it again.

Debug colours: an arm in **cyan** is holding a rope loosely (sliding); green/orange is fixed.
`eg.Tether.Debug 2` also draws each rope particle as a pink dot.

## What to try

1. **Milestone 1 still works.** Tether post, ladder, swing, bracing. The solver under them was
   rewritten, so please check these first. Anything different from before is a bug.
2. **Drag the crate.** Hold a crate handle and walk away: the crate follows, you slow down a
   bit, and it turns to trail behind you. Squeeze to pull it toward you.
3. **Pick up the loose rope.** Look down at it and hold R1 (the hand stoops to reach the
   floor). Walk away with R1 only: the rope runs through your hand until you reach its end,
   then you drag the whole rope. Squeeze to grip mid-rope instead.
4. **Tie it.** Holding an end in one hand, walk to the short post, hold its ring with the other
   hand and squeeze both fully. Pick up the other end, go to the crate, hold a crate handle
   with your free hand, squeeze both. Now drag the crate around the post
   by hand, or pull the rope to reel the crate in.
5. **Climb the rope.** At the climb rope, hold R1: the hand reaches up the rope (toward the
   tied end). Squeeze it to lift off, reach up with the other hand, squeeze, release the
   first, repeat. At the top, squeeze hard to get over the lip.
6. **Slide down.** From the ledge, hold the climb rope near the top and step off. With R1
   only you slide down the rope; squeeze to stop. Hanging still for 30 seconds: no jitter
   or stretch is the goal.
7. **Swing on it.** Hang from the climb rope and walk/jump off the face.
8. **Haul a crate up.** On the ledge top, pick up the free end of the haul rope. Walk away
   from the edge, or reel in hand over hand (reach with the other hand: it slides toward the
   crate, squeeze it, release the first, squeeze, repeat). The crate should be dragged up
   the face and over the lip.
9. **Both hands, one rope.** Any of the above with both hands on the same rope.

Please note anything that jitters, sticks, snaps, stretches, or feels wrong, with the step number.

## Known guesses to check

Written without Unreal, so none of this has run yet:

- **It compiles.** New engine calls: physics impulses and inertia on `UPrimitiveComponent`,
  sphere sweeps, instanced meshes for the rope. If 5.8 renamed one, the error points at it.
- **Crate feel.** Mass 40 kg, handles 80% of the way up. If it tips over too easily or feels
  weightless, change **Mass Kg** or **Handle Height** on the crate.
- **Rope over a lip.** The pull between two holders is measured in a straight line, so a rope
  bent over an edge pulls the crate diagonally into the wall and drags it up the face rather
  than wrapping round the corner. Fine for hauling; wrapping around posts needs more work.
- **Sliding down has no friction.** With R1 only you fall freely along the rope and stop hard
  at the end. A slide speed limit is easy to add if you want one.
- **Rope stiffness.** If the rope looks stretchy when you hang on it, raise `RopeIterations`
  in `EgTetherSolver.cpp`; if it is slow with long ropes, raise **Particle Spacing** on the rope.
- **Stooping** for a rope on the floor is a stand-in (**Rope Stoop Reach** on the hands);
  nothing on the body bends yet.

## Where things live

- `Tether/EgTetherSolver` — now solves everything once per frame: hands, crates (as impulses),
  and rope particles (falling, colliding, being pulled). Read the class comment first.
- `Hands/EgHandsComponent` — reach, hold and squeeze now work on ropes too, plus tying.
- `World/EgCrate` — the crate. `World/EgRope` — sets up a rope, ties it, and draws it.
- `World/EgTestRoom` — `BuildMilestone2Props` places the new props.
