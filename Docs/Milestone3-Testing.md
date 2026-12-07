# Milestone 3: per-object gravity — how to test

Gravity now belongs to each thing, never the room (your ruling). The player, every crate and
every rope carries its own **down** (a `Gravity` component). There are no gravity volumes.
Things with different downs share the room and still pull on each other through hands and ropes.

Portals aren't built yet, so two test stand-ins change a thing's down. Both only do what a
portal crossing will do later: point that one thing's gravity a new way. The new down stays
with the thing after it walks away.

## Getting the new code (about 5 minutes)

1. Close the Unreal Editor.
2. Open a terminal in the project folder (in File Explorer, right-click the `TheEvergarden`
   folder > **Open in Terminal**) and run:
   ```
   git fetch
   git switch claude/project-thread-6tnkgc
   git pull
   ```
   Your local `Config/DefaultEngine.ini` changes are not touched by this branch.
3. Right-click `TheEvergarden.uproject` > **Generate Visual Studio project files**
   (there is a new `Gravity` folder of code).
4. Open `TheEvergarden.sln`, configuration **Development Editor**, build (Ctrl+Shift+B).
   If it fails, paste the first few errors from the **Error List** into the thread.
5. Open your test level, select the **EgTestRoom**, and click **Build Test Anchors** again. Save.
6. Press **Play**.

To go back to main later: `git switch main`.

## What changed in the test room

- The room is closed: **four walls and a ceiling** (12 m high), so every surface can be a floor.
  It has its own light (**RoomLight** on the EgTestRoom) because the ceiling blocks the sun;
  turn its Intensity up or down if it's too dark or bright.
- **Gravity pads**: coloured panels at every edge of the room, two per edge, one on each
  side. Walk into a panel and its surface becomes your floor. Each surface's panels share a
  colour: floor orange, ceiling blue, the wall behind the ledge green, the opposite wall pink,
  and the side walls yellow and teal. (Pads that would be buried in the ledge are left out.)
  Crates that slide into a pad change too.
- **Wall crate**: a crate resting on the teal wall, falling into it (its own sideways down).
- **Ceiling rope**: a rope tied to a ring on the ceiling, hanging to just above the floor.
  It keeps normal gravity.

## Controls (new in bold)

| | Gamepad | Keyboard / mouse |
|---|---|---|
| Move / look / jump | Left stick / right stick / A | WASD / mouse / Space |
| Reach and hold right / left | R1 / L1 (hold) | Right / left mouse (hold) |
| Squeeze right / left | R2 / L2 | E / Q |
| **My down = into the surface I'm looking at** | **D-pad up** | **G** |
| **What I'm looking at (crate, rope) falls my way** | **D-pad right** | **H** |
| **My down back to normal** | **D-pad down** | **R** |
| **Everything's down back to normal** | **D-pad left** | **T** |

A cyan line of text at the top left says what each test key did.

## What to try

1. **Milestones 1 and 2 still work** on the floor, as before. Anything different is a bug.
2. **Walk onto a wall.** Walk into a coloured panel at the bottom of a wall. You should fall
   onto the wall, the body and camera turning over smoothly in about a fifth of a second,
   and then walk, look and jump on the wall as if it were the floor. Stick-up should always
   look toward "your sky".
3. **Up to the ceiling.** Walk up the wall to its top edge and into the blue panel there. Walk
   around the ceiling; the rest of the room hangs above you.
4. **Head over heels.** On the floor, look straight up and press **D-pad up**. You fall to the
   ceiling and flip head over heels on the way. Press **D-pad down** to fall back.
5. **The wall crate.** From the floor, hold one of its lower handles and walk away: you pull it
   off the wall, and when you let go it falls back sideways into the wall. Then go stand on
   the teal wall: now it is just a crate on your floor. Drag it around.
6. **A crate falling your way.** Stand on a wall, look at the floor crate and press
   **D-pad right**: it falls onto your wall. Press **D-pad left** to reset everything.
7. **Ceiling rope, two downs.** Climb the ceiling rope from the floor. Then go stand on the
   ceiling (D-pad up while looking at it) and look at the rope: it hangs "up" toward the
   floor. Hold it, swing it, let it go: it should behave as a rope that falls the other way.
8. **Rope falling your way.** Stand on a wall, look at the loose rope, **D-pad right**: it
   falls onto your wall.
9. **Swing across downs.** From a wall, hold the drag crate's handle (it still falls to the
   floor) and step around: its weight pulls you along the wall toward the floor.

Please note anything that jitters, sticks, snaps or feels wrong, with the step number.

## The open question: standing on something with a different down

I picked a default and flagged it for you: **nothing adopts anyone's gravity on contact.** If
you stand on a crate whose down differs from yours (for example on the side of the floor crate
while you stand on a wall), you keep your down and it keeps its own. It is under your feet by
your down, your weight presses it along your down, and it carries you when it moves. So it
usually slides out from under you. Test 9 and standing on the floor crate from a wall show it.
The alternatives would be "you take the down of what you stand on" or "it takes yours". Tell me
which feels right once you've tried it.

## Known guesses to check

Written without Unreal, so none of this has run yet:

- **It compiles.** New engine calls: `CharacterMovementComponent::SetGravityDirection`, an
  override of `APlayerController::UpdateRotation`, `AddForce` with acceleration change. If 5.8
  renamed one, the error points at it.
- **Camera roll.** The camera now uses a full rotation (with roll) built from your own up.
  If the view twists or wobbles while turning over, say when it happens.
- **Turning speed.** The body turns to its new up at 540 degrees per second (**Gravity Align
  Rate** on the character's movement component). Raise it if it feels floaty, lower it if
  it's jarring.
- **Crates under custom gravity** are pushed by our code every frame instead of the engine's
  gravity. If a crate on a wall jitters or creeps, say so.
- **Pads fire once**, when you first touch them. Standing on a pad that matches your down does
  nothing. Brushing a wall pad while walking past it flips you onto that wall (it's a test tool).
- **Rope gravity** is one direction for the whole rope. Later, a rope through a portal will need
  a different down on each side; the solver already stores gravity per rope particle for that.

## Where things live

- `Gravity/EgGravityComponent` — a thing's own down. Drives the character's movement, pushes
  physics bodies, tells ropes. Read the class comment first.
- `Gravity/EgGravityPad` — the test panel.
- `Character/EgCharacterMovementComponent` — turns the body to stand up in its new gravity.
- `Core/EgPlayerController` — keeps the view relative to your own up.
- `Character/EgCharacter` — walking relative to your floor, and the gravity test keys.
- `World/EgTestRoom` — `BuildMilestone3Props` places pads, the wall crate and the ceiling rope.
