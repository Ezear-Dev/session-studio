# Session Studio: reference for creators

This is the detailed reference. For a first clip, read `Getting-Started.md`.
Version: mod (SessionAnimLoaderNative) v0.32, clip format `sanim` version 1, Session: Skate Sim Steam build of November 2026.

---

## How it works

1. **The Lua half** (`Mods\SessionAnimLoader`) reads the skater's animation state every frame (manual, trick popped, stance,
   on foot, crouch, speed…) and passes it to the DLL.
2. **The DLL** (`Mods\SessionAnimLoaderNative`) hooks the skater mesh's final bone pass. On top of the game's finished pose, it
   adds the clips whose trigger matches. It also records the game's own movement of each move the first time you do it
   (`clips\_figures\*.json`), plus the skeleton (`clips\_skeleton.json`).
3. **The editor** shows those recordings on a mannequin (or as a skeleton) and writes `.sanim` clips into the clips folder. The DLL rescans
   that folder every second and reloads a file whose content changed.

Only your own skater is changed. In a SessionOpenMP session, players who have Session Anim Loader and the same clip files
also see your clips. Multiplayer is experimental: it was tried with two players on v0.21, not on later versions. All
players need the same mod version (v0.24 and later cannot see older ones).

---

## Moves (states) and variants

A clip targets one or more **states** and, for each, **stances** and **feet**.

| State (`trigger.states`) | Editor name | Notes |
|---|---|---|
| `Trick` | flip tricks (Browse > Tricks) | `trigger.trick` = the game's trick name (`KickFlip`, `Treflip`…); empty = every flip trick |
| `Manual`, `NoseManual` | Manual, Nose manual | loop while held |
| `OnFoot` | On foot (standing) | off the board, slow |
| `Walking`, `Running` | Walking, Running | off the board, by speed. **Work in progress** |
| `Riding` | Riding (standing) | on the board, on the ground, nothing else going on |
| `Pushing` | Pushing | a push; falls back to the Riding clip when it has none |
| `Crouch` | Crouch | on the board, crouched; the only ground state with Fakie / Nollie |
| `Landing` | Landing | From the moment a trick returns to the ground (or a landing without trick): 0.8 s, or as long as the landing clip, up to 2 s. Past 0.8 s, pushing, crouching, a new trick or any other move ends it. A landing clip may name its trick (`trigger.trick`): it then plays only after that trick, in that trick's stance, and wins over the generic Landing clip. With a `link` (mod v0.29), it plays only after the trick clip with the same `link` |
| `Dismount` | — | used through the Riding clip's dismount part (below) |
| `Powerslide` | Powerslide | **not checked yet** |
| `Grind` | one card per grind (Backside grinds and Frontside grinds categories), normal and switch; a new clip is a held pose as long as the recording, edited at the middle of the move (Play shows the movement; Manual, Nose Manual and Powerslide clips work the same way) | backside and frontside grinds seen in game (frontside 50-50, 5-0, Suski and Tail never seen, no card); recorded after about 0.5 s of grinding; starts 0.2 s late; frontside clips and switch not checked in game |
| `Grab` | hidden | **not detected reliably**: untested |

**Stances**: `Normal`, `Switch`, `Fakie`, `Nollie` (Fakie / Nollie only for tricks and Crouch).
**Feet**: `regular` (left foot forward), `goofy` (right foot forward), or `any`.

Each (move, stance, feet) is a separate recording, named `<Move>_<RGS|SWS|FKS|NLS>_<regular|goofy>`, done once in game.
The editor's **record again** button asks the DLL to record a move again the next time you do it.

---

**Trick names** (mod v0.27): each time you do a trick, the mod reads the name the game gives it in that stance and keeps
it in `clips\_trick_names.json`. The editor uses it for that variant; a card takes the name of the Normal stance. A
trick not done yet with v0.27 or later shows a name made from its internal name. A trick missing from the editor's list
gets no card.

In Switch and Fakie the game names a late flip with the other foot than its internal name, so a card's Switch and
Fakie columns hold the trick the game shows with the card's foot. A clip's stance list in Advanced still follows the
internal name (`trigger.trick`).

## Which clip plays

Every frame, among the enabled clips whose state, stance and feet match:

1. During a trick, clips of that trick (or of every trick) come first.
2. Then the highest `trigger.priority` wins.
3. Then the most specific one: a named trick > feet set > fewer stances.
4. Then file order.

**Tricks: random draw** (mod v0.31). At each pop, the clips made for that trick that are on, play on that stance and
foot and share the highest priority are drawn at random, whatever else they cover (rules 3 and 4 do not choose between
them). The pick holds until the next pop. The same result never comes out twice in a row for a given trick, stance and
foot, so two choices take turns. One clip alone always plays, as before. A clip of higher priority plays alone. A clip
for every trick is never part of a draw (with a higher priority it still plays instead). Ground states are not drawn
(except grinds, below). A landing with a `link` follows the clip that was drawn.

**Grinds: random draw** (mod v0.32). The clips of one named grind are drawn the same way, once per grind: the pick holds
while the skater stays on the rail (a loss of contact under 0.2 s is the same grind; a pop starts a new one). A clip for
every grind is never part of a draw. **Game animation** is offered for a named grind too.

**Game animation** (a row under the clips of a trick, in the Library drawer with "This variant" and in Browse): switched
on, the game's own animation takes part in that figure's draw, as often as each clip. When it comes out, no clip of yours
plays on the trick, and no landing made for that trick (with or without a `link`); a landing for every landing still
plays. It needs at least one clip of the trick that is on. The choice is saved in the clips folder, in `_random.json`:

```json
{ "gameAnimation": ["KickFlip_RGS_regular"] }
```

In multiplayer, the other players see what was drawn on your side (they need the same clips, as before). The mod's log
has one line per draw (`random trick: ...`, `random grind: ...`).

Browse shows what plays on each variant (variant detail, on the right). **Clip settings** lists the clips of the variant
under **One at random at each pop** (or **at each grind**; those marked "in the draw" take turns), or **Several clips on this variant** (the
one marked "plays").

Between two ground poses, the change is cross-faded for at least the size of the pose gap (up to 0.8 s). A trick
clip's legs are given back to the game after the catch (unless "Move the legs after the catch"); a landing clip's foot moves go on from where its trick left them.

**Trick clips follow the jump** (2026-11-25). The game lets you pop higher or lower. A trick clip keeps the instants
of the game's own events in its recording (`play.markers`: takeoff, catch, landing preparation, ground). In game,
the pop, the flip and the catch play at real speed; the hang time (catch -> landing preparation, yellow on the
timeline) and the last part stretch or shrink so that the clip ends exactly at the ground contact, predicted from
the skater's vertical speed. The landing is a clip of its own, one per trick clip (same timeline, after the violet line), edited over the
trick's recorded ground tail and started at the real contact.

---

## The `.sanim` file

UTF-8 JSON. Unknown top-level fields are kept as they are (the editor writes them back); a wrong value in a known field
makes the game refuse the file, with the reason in `SessionAnimLoader.native.log`. Times are in seconds, angles are quaternions `[x, y, z, w]`
in each bone's local space, the pelvis offset is in cm in component space (Z up).

```json
{
  "format": "sanim",
  "version": 1,
  "name": "KickFlip_RGS_regular",
  "enabled": true,
  "trigger": {
    "states": ["Trick"],
    "trick": "KickFlip",
    "stances": ["normal"],
    "feet": "regular",
    "priority": 0
  },
  "play": { "drive": "time", "duration": 0.63, "loop": false },
  "blend": { "in": 0.25, "out": 0.3 },
  "mode": "additive",
  "mirrorForGoofy": false,
  "tracks": { "AMXX_R_UpperArm": [ { "t": 0, "q": [0, 0, 0, 1], "interp": "smooth" } ] },
  "weights": { "AMXX_R_UpperArm": 1 },
  "pelvis": [ { "t": 0, "offset": [0, 0, -10], "interp": "smooth" } ]
}
```

| Field | Values | Meaning |
|---|---|---|
| `mode` | `additive` / `replace` | add the key rotation to the game's pose, or force it |
| `mirrorForGoofy` | bool | with `feet: any`, mirror left / right for the other foot |
| `play.drive` | `time` / `ManualRatio` / `cycle` | clip clock: seconds, the game's manual balance, or the walking stride |
| `play.loop` | bool | loop (ground states only; tricks never loop) |
| `play.hold` | bool | a single pose all the time (held pose) |
| `play.ratioRange` | `[a, b]` | ManualRatio range mapped to the clip (drive `ManualRatio`) |
| `play.legsAfterCatch` | bool, optional | trick clips, mod v0.28: the keys move the legs after the catch too (absent = off: the game takes the legs back). Since 2026-12-09 the same goes for the trick's foot moves (`boardFeet`): off, they end with the legs at the catch. Clip settings > "Move the legs after the catch"; on by default for every new trick clip (since 2026-12-10; before, only late flips and late shove-its); older clips keep what they saved. The preview does not show whether the feet stay on the board in game |
| `play.counterLegPull` | bool, optional | additive clips, mod v0.32: the game pulls the skater's own leg about 45 % toward the pose the mod showed, so leg keys look about twice as strong in game; on, the mod plays the leg keys at 55 % of their angle. "Counter the game's leg pull" at the top of the inspector, shown only on clips that still have leg keys (with a warning that the clip uses the old method). Off unless ticked (absent = off: older clips play as before; measured on a trick in the air, checked by eye on a manual). The game does not copy arm edits (measured); spine and head not measured; the preview is unchanged; an older mod ignores it |
| `pelvisRot` | list, optional | `[{"t", "rot": [x, y, z], "interp"}]`: pelvis turn as a rotation vector (component space, degrees), applied after the offset, the upper body following and the feet kept. Needs mod v0.32 or later; older mods ignore it |
| `boardFeet` | object, optional | mod v0.32: `{"left": {"knee": deg, "slide": [cm, cm], "turn": deg, "lift": deg}, "right": {...}}`, changes made from where the game puts the foot on the board: knee turned about the hip-ankle line (+ out, at most 60), foot slid in the sole's plane (at most 80 cm each way, shortened to what the leg reaches), foot turned flat (at most 90), heel lifted (+, at most 60, the toes stay flat) or toes lifted (-, at most 40). Applied in game after the other mods. `"snap"`: read from older files (Studio no longer has the switch since 2026-12-10). On grinds, manuals, powerslides, grabs, riding and crouch clips (since 2026-12-08), tricks (since 2026-12-09) and landings (since 2026-12-10; a linked landing starts with its trick's foot moves at the trick's end, see Seam; their moves end at the catch unless `play.legsAfterCatch`; a flip's feet leave the deck, so they are free there) the feet are always moved FROM the game's own feet, so in game they keep following the board, and `"snap"` is not used: each foot is seated on the deck by itself when the game's own sole is within 2 cm of it, free from 5 cm (blended between, over at least 0.1 s); never on a deck it cannot be on (since 2026-12-10: a sole more than 5 cm under the deck's surface, free from 8, or a board turned more than 25 deg away from the deck used, free from 35, as when it flips under the feet; a trick clip seats no foot before its landing marker, so from the pop to the landing its feet are the game's plus the moves); a turn, a heel / toe lift or a roll never takes a seated foot off. `"rise"` (cm, -80 to 40 since 2026-12-10, shortened to what the leg reaches; -10 before: older mods refuse a clip under -10) raises the foot as it is, straight along the deck's up (along the sole's normal with no deck), to stand it off the board; a foot slid past the deck's edge goes on where it is pulled (flat or heel up: since 2026-12-10 the tip of a heel-up foot is no longer held inside the deck's outline); off the deck (raised or slid off) its toes straighten between 2 and 5 cm and the heel / toe lift turns the whole shoe (in Studio: the up arrow raises the foot, the third ring lifts the heel or the toes). A clip of those kinds made before, whose legs are posed by keys in `tracks`, still plays as before, but its feet do not follow the board: the warning on the clip offers "Convert to foot moves". A trick's legs are no longer posed by keys in Studio (older trick clips with leg keys still play as before; converting them is approximate on flips: Studio says how far a foot ended from its keyed place). Since 2026-12-10 no kind on the board poses legs with leg keys any more: an older landing (or trick) clip whose legs are posed by keys plays as before, its leg tracks are kept and locked in Studio (Studio offers "Convert to foot moves"). Older files with `snap: false` and settings keep playing the same. Written only when used. Pick a knee or a foot in the view (Pull, Rotate). A side may hold `"keys": [{"t", "knee", "slide", "turn", "lift", "interp"}]` instead of constant values (clips with Held Pose off: the board handles key them; times in [0, duration], increasing). Older mods ignore the keys. Keys and constants may hold `"roll"` (degrees about the shoe's length, at most 30 on the deck since 2026-12-10, the shoe riding on its edge past 8 (older mods: 8); up to 90 off the deck, mod after 2026-12-08) and `"on"` and `"rise"`: in a key, `"on": false` = the foot is free at that time (older landing files: posed by their leg keys; absent = attached to the deck; Studio no longer writes it); as a constant, `true` = attached with every value at zero. Older mods ignore `"rise"`. The preview does not show where the feet end up in game, where other mods move the body during grinds |
| `play.markers` | `{air, catch, land, ground}` s | trick clips: the game's events in the recording (written by the editor) |
| `play.landing`, `play.groundAt` | s | obsolete (lot 5 landing part): read, ignored by the player, split by the converter |
| `play.dismount` | s | riding clips: the part played once when the feet leave the board |
| `keys[].interp` | `smooth` / `linear` / `step` | curve to the next key |
| `weights` | 0..1 per bone | how much of the track applies |
| `link` | text, optional | mod v0.29: the same id in a trick clip and in its landing clip, written by Save. A landing with a `link` plays only after the trick clip with that `link`; a trick clip with a `link` never plays an older named landing without one. Clips without a `link` behave as before. In the editor, an older landing goes with one trick clip without a link (the one that is on, else the first) until Save links them |
| `lockEnds` | bool | editor only (the game ignores it): trick and landing clips keep their start / end at the game's pose |

`_studio.json` in the clips folder holds two expert settings: `mirrorConv` (per-bone mirror convention overrides) and
`legPostPass` (re-solve the legs after other mods, on by default).

---

## Editor layout

- **Top bar**: Browse / Animate switch (Tab), **Library** drawer (B, Animate only), what is edited, **Record again** (the
  game's movement of the variant shown, recorded anew the next time you do it), **Save** (Ctrl+S),
  **Undo / Redo**, the **game pill** (game and mod state, result of the last save; click for details) and the **...**
  menu (new, open, save as, Studio mode, Preferences, shortcuts, welcome and setup check, guide, folders).
- **Browse**: collections on the left (every trick and ground state by category, **My clips**, **Captures**; search
  Ctrl+K; filters **Recorded** and **Has clips**), one card per move with a dot per stance x feet (green = recorded,
  orange centre = one of your clips is on, white ring = the variant being edited), the variant detail on the right
  (variant grid, which clip plays in game, its clips with an on / off switch, **Game animation** for a trick, **Animate
  this variant**, **New clip for this variant**). **My clips** is a sortable table with filters; right-click a clip for open, rename, duplicate, delete.
- **Animate**: the 3D view with its floating tools (top: Rotate, Pull (IK), Move, local / world rings; top right:
  **Inspector**, **Clip settings**, view options; bottom right: camera), the Inspector card on its right, the timeline
  at the bottom (transport, Auto key, phase ribbon, "Game" row, tracks). Messages about the view sit at the bottom left.
- **Trick and landing** share one timeline (violet line = ground contact). A trick and a new landing show 2 s together
  at most; a landing clip already saved keeps its own length, and an unlocked landing's length can be changed in
  Clip settings.
- **Board** (view options, on by default): the game's visible board as it moved when the movement was recorded (flips
  and spins included; the light arrow marks the nose). Read-only: a clip never changes the board, and in game physics
  moves it a little differently every time. Trucks and wheels are drawn rigid. Movements recorded before mod v0.25
  have no board: use **record again** and do the move in game, or turn on **Approximate board** (a rough guide only).
- **Preferences** (Ctrl+,): Creator / Studio mode, text size, clips folder, backups, welcome at start.
  **Keyboard shortcuts** (F1): every key and mouse gesture.

## Editor tools

- **Pull (IK)** on hand, elbow, shoulder (a foot or a knee on the board: the board handles), and on the back (Lower / Mid / Upper back: the pelvis and the spine bones up to that one share one smooth bend), the neck or head (both tilt); the pelvis also turns with rings (Rotate), the feet staying; "chest follows the hand" (off by default); elbow swivel slider; for a foot on the board, the knee slider is the clip's knee turn, -60 to 60, + away from the other leg. **Lock knee** (Clip settings, off by default, not saved in the clip): moving a foot leaves its knee in place; a foot on the board then moves on a circle of the deck, and stops at the nearest point elsewhere.
- **Rotate** with local or world rings; precise pitch / yaw / roll in Studio mode.
- **Pelvis**: offset with the feet kept planted; the legs bend or stretch (limited to their reach).
- **Body**: the character of the 3D view is `body.glb`, next to `SessionStudio.exe`. Without that file (or if it does
  not fit the game's skeleton) a simple built-in mannequin is shown. Neither is your own skater: check in game.
- **Shoulder**: the game mesh has no twist bones, so an arm raised very high or twisted can crush the shoulder in game.
  The inspector shows the arm's raise and twist (no warning colour); **Fix the shoulder** moves part of the raise to the
  clavicle and part of the twist to the wrist, hand kept in place.
- **Mirror** a bone's pose to the other side; **Copy to another variant** (left / right swapped when needed).
- **Timeline**: groups by limb (unfold for single bones), select / Shift / box select, drag keys, delete, interpolation,
  zoom (Ctrl + wheel, or wheel on the ruler), pan (Shift + wheel, middle drag), Home / End, frame step (arrows), keys snap to a 1/60 s grid.
  Editor playback: **Loop** (L; editor only, the clip file is unchanged) and speed x1 / x0.5 / x0.25.
  **Empty rows too** also lists the bones without keys.
- **Copy the game's pose**: copies the recorded game pose at the "Game" slider time to the playhead, for the picked
  bone and its children (or every editable bone); a key right away with Auto key on.
- **Lock start and end** (Add mode trick and landing clips): locked instants are keyed at the game's pose after every
  edit. Trick: start locked, end locked unless the trick has an enabled landing clip for all its variants (legs never
  locked at a trick's end). Landing: end locked; start free when opened on its own. A trick end posed beyond 3 degrees / 1 cm when the trick
  loses its landing cover is kept (warning) until it is brought back. Changing the length moves the locked end key.
- **Seam** (trick and your unlocked landing on one timeline): the start of the landing is what is seen at the end of
  the trick (keyed changes, pelvis and foot moves; legs given back after the catch count as the game's). It follows every change and
  undo of the trick, only the landing's keys at 0 are written, and it is locked there. Saving writes both files.
- **Copy / paste** inside the open clip, or across the two parts of that timeline: a pose (your change, keyed like a normal key) or keys (spacing and
  interpolation kept, snapped to frames, keys past the end skipped).
- **End warnings**: parts more than 3 degrees / 1 cm from the game's pose at a trick or landing end, or a landing
  start different from its trick's end. Legs are ignored at a trick's end.
- **Backups**: every save copies the previous version to `Documents\SessionStudio\backups\<clip>\` (20 kept per clip).
  Deleting a clip (Browse > My clips, or the Library drawer) moves the file there too.

---

## Logs

| File (in `Win64`) | What it tells |
|---|---|
| `SessionAnimLoader.native.log` | DLL version, install state (`installation: …`, hooked or refused), every clip (re)load or refusal with its reason, recordings |
| `UE4SS.log` (lines `[SessionAnimLoader]`) | the Lua side: states seen, tricks recognised, keys |

The editor reads `SessionAnimLoader.native.log` to show the game state and the reload result of your last save.

---

## Limits

- Grabs: not detected reliably. Grinds: frontside clips and switch not checked in game yet. Walking / running: work in progress. Powerslide: not checked.
- The hook depends on this game build: after a game update the DLL may refuse to install (logged, nothing breaks).
- The editor shows a character model (`body.glb`), a built-in mannequin or the bones, not your own skater, and the game adds its own physics and blending.
- Other players see your clips only with Session Anim Loader and identical clip files.

## Licence

Session Studio and Session Anim Loader are free software under the GNU General Public License version 3. The native
mod reuses the UE4SS ABI header of SessionOpenMP and ExpandedTricks' hook method; see `THIRD-PARTY-NOTICES.txt`.
