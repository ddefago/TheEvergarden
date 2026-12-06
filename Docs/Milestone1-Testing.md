# Milestone 1: hands and anchor — how to test

This milestone adds the C++ skeleton and two independent hands that reach for and hold fixed
anchors. Holding is one rule: **a held hand is a maximum distance from the shoulder to the
handle**. Tethering, swinging, hauling yourself up and climbing all come from that rule.

Not in this milestone: crates and dragging, rope, gravity changes, portals, a real character
mesh or animation. The body is a grey cylinder and the hands are small spheres.

## One-time setup (about 5 minutes)

1. Close the Unreal Editor.
2. Right-click `TheEvergarden.uproject` > **Generate Visual Studio project files**.
3. Open `TheEvergarden.sln`, set the configuration to **Development Editor**, and build
   (Ctrl+Shift+B). Or just double-click the `.uproject` and answer **Yes** when it asks to rebuild.
4. In the editor: **File > New Level > Basic**, then save it as `Content/Maps/L_Milestone1`.
5. Delete the level's `Floor` actor (the test room brings its own).
6. In the **Place Actors** panel, search for **EgTestRoom** and drag it in. Set its location to 0,0,0.
7. Select the test room, and in the Details panel under **Evergarden** click **Build Test Anchors**.
   Grey spheres appear: a ladder up the ledge face and onto a post, a ring on the lip to the
   right of the ladder, and a ring on the short post on the floor. A Player Start is added if
   the level had none.
8. **Window > World Settings > GameMode Override** = `EgGameMode`.
9. Save, and press **Play**.

## Controls

| | Gamepad | Keyboard / mouse (stand-in) |
|---|---|---|
| Move / look | Left stick / right stick | WASD / mouse |
| Jump | A | Space |
| Reach and grab right / left | R1 / L1 (hold) | Right / left mouse (hold) |
| Squeeze right / left | R2 / L2 (analog) | E / Q (full squeeze) |

Reaching and grabbing are one action: hold R1 and the hand reaches for the best handle in
view and closes on it the moment it arrives. Keep holding R1 to keep holding; let go to open
the hand. That also means holding R1 while falling catches a handle as you pass it.
Squeeze (R2) is analog and pulls you toward the held handle; the deeper the press, the closer.
Ease off and you slide back out to arm's length.

Debug drawing is on: arm lines are grey (idle), yellow (reaching), green/orange (holding),
and the tether line turns red when it is pulled tight. Console commands:
`eg.Hands.Debug 0`, `eg.Tether.Debug 0` (off) or `eg.Tether.Debug 2` (also shows every handle).

## What to try, and what "working" looks like

1. **Each hand on its own.** Hold R1: only the right hand reaches, toward the nearest handle
   you are looking at, and grabs it. Same for L1. Both together work too.
2. **Tether.** Walk to the short post on the floor, hold R1 to grab its ring,
   then walk away. You stop at arm's length and slide around the post instead of passing it.
3. **Climb.** From the floor, grab the lowest ladder rung, squeeze, grab the next rung with the
   other hand, release the first, squeeze again. Repeat up the ledge face, over the lip
   ring and up the post until you are pulled over the lip and can stand on the ledge.
4. **Haul up.** While hanging from any rung or ring, squeeze R2 fully. You rise toward the handle. Ease off and you drop
   back to arm's length.
5. **Swing.** Once on the ledge, grab the lip ring to the right of the
   ladder, and walk off the edge. You should swing and hang instead of falling.
6. **Bracing.** Hold two rungs at once and hang: you should settle still between them.

Please note anything that jitters, sticks, snaps, or feels wrong, with the step number.

## Known guesses to check

These could not be tested before the pull request was opened (no Unreal in the cloud):

- **It compiles.** Written against the UE 5.4–5.6 APIs for Enhanced Input and Character
  Movement. If 5.8 renamed something, the build error will point at it.
- **Look up/down direction.** If it feels inverted, tick **Invert Look Y** on the character
  (or tell me and I'll flip the default).
- **Climbing over the lip.** This depends on arm length (95 cm), rung spacing (60 cm) and the
  capsule size. If you get stuck under the lip, try `RungSpacing` 50 on the test room and
  rebuild anchors, or raise `ArmLength` on the character's Hands component.
- **Walking under a high anchor** may lift you off the ground into a hang. That follows the
  rule, but it may feel twitchy; `TetherLiftThreshold` on the movement component tunes it.

## Where things live

- `Source/TheEvergarden/Tether/` — `UEgHandleComponent` (something to hold) and
  `UEgTetherSolver` (the one place max-length constraints live).
- `Source/TheEvergarden/Hands/` — `UEgHandsComponent`: the two hands, reach, grasp, squeeze.
- `Source/TheEvergarden/Character/` — `AEgCharacter` and `UEgCharacterMovementComponent`,
  which makes the capsule obey the tethers after each movement step.
- `Source/TheEvergarden/Core/` — game mode, player controller, input built in code.
- `Source/TheEvergarden/World/` — `AEgAnchor` and the `AEgTestRoom` grey box.
