# Rope fixes 2: posts, doorway frames, easier tying — how to test

From your playtest: the rope sometimes went crazy against thin vertical things (the doorway
frame post, the short post with the ring), and tying a rope to a box was very fiddly.

## Why the rope went crazy

The character and crates (the "heavy" layer) were told how far apart the rope allows them to
be by measuring the rope's path around corners, or straight through a doorway. Around a thin
post, the real rope (a chain of points) wraps less tightly than that measurement, so it was
asked to be a few cm longer than it is. The rope refuses to stretch, so the rope's collision
and its length fought every frame, and the rope shook and whipped.

The fixes:

1. **The rope tells the character and crates when they've gone too far.** If the rope can't
   reach where a hand is, the hand (or a tied crate) is held back by that amount next frame,
   and the limit is let go again once the rope can give it. This works for any shape, posts,
   doorway frames and doorways, because it uses what the rope actually did, not a measurement.
2. **Finer rope:** a point every 8 cm instead of every 15 cm, so it wraps a 20 cm post snugly.
3. **No more flinging:** a rope point pushed out of something keeps the speed it had instead of
   being launched, and rope points have a speed limit as a last guard.

## Easier tying

- You only need to squeeze **both triggers about halfway** (was 90%).
- The rope hand can be up to **60 cm** from the end (was 30 cm). If both ends are that close,
  the nearer one is used.
- When the hands are set up to tie, a **green line** joins the rope end and the handle. Orange
  means a double squeeze will **untie** that knot instead.
- After tying, nothing more happens until you let a trigger go most of the way. Before, a
  trigger wobbling around 90% could tie and then immediately untie.
- "Tied" / "Untied" flashes on screen.

Doorway knobs still need a full squeeze, as before.

## Getting the new code

1. Close the Unreal Editor.
2. In a terminal in the project folder:
   ```
   git fetch
   git switch claude/project-thread-m09vgo
   git pull
   ```
3. Open `TheEvergarden.sln`, build **Development Editor** (no new files, so you don't need to
   regenerate project files). If it fails, paste the first errors into the thread.
4. Open your test level, select the **EgTestRoom**, click **Build Test Anchors** (so the ropes
   come back with the finer spacing), save, and press **Play**.

## Things to try

1. **The post with the ring.** Tie a rope to the ring, wrap it around the post, pull hard,
   walk around it both ways, yank it. It should never shake or whip.
2. **Doorway frame.** Take a rope through a doorway and pull it sideways so it bends around the
   frame post. Walk back and forth across the doorway.
3. **Tie to a box.** Rope end in one hand, a crate handle in the other, squeeze both halfway.
4. **Untie.** Let go of a trigger, then squeeze both again with the same hands on the same knot.

The readout at the top left now also shows **held back**: how many cm the rope is keeping you
(or a crate) short. It's normally 0, goes up a little when the rope is wrapped tight around
something thin, and comes back down after you let go. The stretch number should stay at 0.00.
