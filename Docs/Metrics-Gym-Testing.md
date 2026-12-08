# Metrics gym: how to test

The gym is a big grey room of test stations built from the labyrinth's numbers (see
`Source/TheEvergarden/Core/EgMetrics.h` and the "Labyrinth Pipeline Plan" doc). Its job is to
let you feel those numbers, so we can lock them before building any kit pieces or layout.

What's new in the code:

- **Edges are handles.** Every edge of an `EgBlock` is a grippable edge. Reach for a ledge lip
  and the hand closes on the nearest point of it. Holding without squeezing, the hand slides
  along the edge to stay by your shoulder, so moving sideways while hanging shimmies. Squeezing
  pins the hand where it is.
- **Mantling comes from squeezing.** Hang from a lip and squeeze (both hands, since round 2): you pull up.
  (Round 3: hands no longer slide along edges on their own; see Round 3 for shimmying.) Once the lip is
  about level with your shoulders, keep squeezing and the pull turns into a press: you are
  lifted up and over the lip. There is no mantle button. A magenta debug line shows the press.
  The same works on a waist-high ledge from standing.
- **Steps up to 55 cm are walked**, so the 50 cm voxel stairs need no hands.
- **Two edge modes** to compare (your choice to make after trying both):
  - `eg.Edges.All 1` (default): every block edge can be grabbed.
  - `eg.Edges.All 0`: only **marked lips** (the dark strips on top edges) can be grabbed.

## Round 2 (after Daniel's first playtest, 2026-12-08)

- **Edges know what they are.** On Play, every block looks around each of its edges. An edge
  is a lip, for a given floor face, only if that face is open above, the face below it is open
  (no flush neighbour: no seams), and there's more than a step's drop under it (no stairs).
  Each edge serves at most the two orientations that stand on its two faces, so you can no
  longer climb a block's vertical corner. Edges that aren't lips at all are switched off.
  `eg.Tether.Debug 2` shows them: cyan = lip, grey = off.
- **Mantling takes both hands.** One squeezing hand pulls; both hands squeezing fixed handles
  press you up and over.
- **Crouching pick-up.** Hands reach up to 70 cm further toward things below you: a ring on the
  floor, a crate handle, the lip you're standing on (grab it, step off, and you hang from it).
- **Movement input only while walking.** Hanging, falling or jumping, the stick does nothing;
  only hands and momentum move you. (Air control is now 0.)
- **Unclench to reach again.** On a rope, letting go of the squeeze (but still holding) makes the
  hand stretch along the rope again, as when it first grabbed it. Squeeze to pull up, ease off
  to reach higher.
- **Rope tied to a box.** The rope and hands can add at most 400 cm/s to a box per frame
  (`eg.Tether.MaxPushSpeed`), crates use continuous collision so they can't tunnel through
  walls, and they resist spinning more. This targets the jerking, the bouncing and the box
  escaping through the wall; tell me if any of it is still there.

## Round 3

- **Ledges have friction.** A hand on a ledge stays exactly where it closed; your momentum swings
  the body instead of sliding the hand.
- **Shimmy.** Hanging with both hands on one ledge: squeeze R and hold L without squeezing, and
  L reaches left along the ledge. Then squeeze L and ease R: R follows left (stopping 25 cm short
  of L). Repeat to travel left. Start with L squeezed instead and you travel right. Letting go
  with a hand, or hanging with no squeeze for half a second, resets the direction.
- **Mantle needs a deliberate double squeeze**: both hands for 0.3 s, so passing the squeeze from
  hand to hand while shimmying doesn't start one.
- **Tying and crates.** After tying, the rope hand holds 20 cm from the knot (holding the knot
  itself made the rope fight itself). Squeezing a crate's handle only pulls it to 55 cm from your
  shoulder, so it no longer crashes into your body.

## Getting the new code

1. Close the Unreal Editor.
2. In a terminal in the project folder:
   ```
   git fetch
   git switch claude/project-thread-nvupu6
   git pull
   ```
   (Or, once you've merged the pull request on GitHub: `git switch main` then `git pull`.)
3. This adds new source files, so **right-click `TheEvergarden.uproject` and choose
   "Generate Visual Studio project files"** first. Then open `TheEvergarden.sln` and build
   **Development Editor**. If it fails, paste the first errors into the thread.

## Making the gym level

1. File > New Level > **Empty Level**.
2. Drag an **EgMetricsGym** from the Place Actors panel (search "EgMetricsGym") into the level.
   Set its location to 0, 0, 0.
3. In its Details panel, click **Build Gym**. It spawns the stations (in a "MetricsGym" folder)
   and a Player Start.
4. Set the level's GameMode Override to your Evergarden game mode (as in the test room level),
   save the level (for example `Maps/MetricsGym`), and press **Play**.

To change a block, select it and edit **Size Units** (in 50 cm units), **Sheer** (no edges) or
**Mark Top Edges**. Console (` key): `eg.Edges.All 0` / `1`, `eg.Tether.Debug 2` draws every
edge (cyan = grippable, yellow = marked lip, grey = off).

## The stations

You start in the middle of the room, facing the ledges.

| Where | What | What to check |
| --- | --- | --- |
| Ahead | Ledges 50, 100, 150, 200, 250, 300, 350, 500 cm, coloured by band | Which ones feel right to walk, pull over, climb, jump for |
| Ahead, 350 and 500 | A crate in front of each | Drag the crate to the wall, climb it, reach the lip |
| Ahead, 500 | Rope tied on top, hanging down the face | Climb it, then top out over the lip |
| Behind | A step, a 100 cm platform, gaps 100 to 400 cm | The widest gap you can jump reliably |
| Ahead right | 500 cm walls with rungs every 50 and 60 cm | Which spacing climbs better |
| Ahead left | A straight stair and a corner stair, 50 cm steps | Do they walk smoothly, along and diagonally? |
| Behind right | A 200 cm square doorway, stuck open | Walk through: you come out standing on the room's -X wall. Does 200 cm feel big enough? |

## What I need back

Short answers are perfect:

1. **Pull-up and mantle:** does squeezing up and over a lip feel good, too slow, too fast?
   (Speed is `PressSpeed`, 150 cm/s, on the character's Hands component.)
2. **Height bands:** is one storey (250 cm) right as "jump and grab"? Should a standing grab
   reach it?
3. **Gaps:** the widest gap that should be jumpable.
4. **Steps:** do 50 cm steps feel right, or too big?
5. **Edges:** every edge (`eg.Edges.All 1`) or marked lips only (`0`)?
6. **Doorway:** is 200 x 200 cm right?

## Known limits

- Topping out over a lip from a **rope** doesn't press yet (press works on handles and edges).
  Climb the rope until a hand can reach the lip itself, grab the lip, then squeeze.
- A rope can't be tied to an edge yet; tie it to rings.
- Doorway knobs never press, so squeezing a knob won't lift you onto the frame.
- The test room's doorways keep their old 200 x 260 cm size; only the gym's are square.
