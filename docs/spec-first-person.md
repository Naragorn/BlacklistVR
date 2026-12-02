# Spec: should BlacklistVR go first person?

Draft for a decision, 2026-11-28. Decided 2026-11-29: option A, which is built
(`[VR] CameraDistance`, `CameraHeight`; docs/status.md). On 2026-12-02 the rough B of
"The cheapest way to find out" was built too (`[VR] FirstPerson`) and measured in the
harness: following the figure's place only is not enough, the head leans up to 0.4 m
away from it and stands in the picture (docs/status.md). The toggle to play with needs
the head's own place first. The player's question: would a
first-person "full VR" mode make sense, and would it be fun - given how much of the game
happens in third person (takedowns, cover, climbing)?

Every statement is marked: **read** (in the source named), **measured** (in the
executable or a run), **derived**, or **guess**.

## Short answer

Not as a port. A full first-person Blacklist fights the game's design, and the two
people who tried it on this engine family gave up or call it experimental.

What looks worth having is smaller: first person as **a view you switch to** for walking
and aiming, with third person staying the default and coming back by itself for
everything the game animates. Luke Ross's mods do exactly this.

Before building any of it, one or two days buy an answer to the real question - is it
fun here? - with a rough toggle to play with. That is the recommendation: build the
toggle, play twenty minutes, decide then.

## What the game is built on

| Mechanic | What it needs from the camera | Marked |
| --- | --- | --- |
| Cover, cover to cover | You look at a cover spot, press a button, Sam dashes there. You have to see Sam against the cover and the marker on the spot. | read [1][2]; the need is derived |
| Takedowns | Over 90, picked by position, angle and movement; from cover, ledges, above. Two bodies in one animation. | read [3][4]; that they only read from outside is derived |
| Mark and execute | Mark up to three, one button kills all in range. It has a camera of its own (`CameraEntity_MAE`) and a HUD mode. | read [4][5]; the camera class measured |
| Killing in motion | After "execute" Sam keeps moving in slow motion. | read [4] |
| Climbing, ledges, pipes | The shipped first-person view itself drops out for ladders. | read [6] |
| Corner peeking | The camera sees past the corner while Sam stays hidden. A camera in his head loses that. | derived |
| Last known position, sonar, drone, sticky cam | World objects or full-screen views; they do not need Sam in view. | read [4][5]; derived |

How long a takedown or an execution holds the camera: **not known**. Filming them in the
harness and counting frames would tell.

## The game already has first person - for other people

- **Briggs, mission 7 (Transit Yards):** two sections in first person. Elsewhere he is in
  third person. A walkthrough notes the view is first person "except when climbing
  ladders and stuff"; reviews call the sections short and jarring; one player says his
  knife takedowns "knife the air half the time". (read [6][7][8])
- **Spies vs Mercs:** the Merc is first person, the Spy third. The designers gave first
  person to the role that does not climb or take cover. (read [9]; the conclusion derived)
- **In the executable** (measured, RTTI and strings): a single-player first-person pawn
  `AEPlayerSPFPPawn` beside Sam's `AEPlayerPawn`, first-person hands
  (`AEFirstPersonHands`, `Briggs_FPArms`), camera settings of its own
  (`BlacklistCameraSPFirstPerson.ini`), a HUD mode `eHUDMode_FP_Freedom_Briggs`.
- **What that does not prove:** that Sam's pawn can use any of it. Sam's moves are states
  of his own (`UCoverToCoverMkIIState`, `UHandToHandBaseState`,
  `UDeathFromAboveBaseState`, `UMarkExecutionState`, ...); whether they exist on the
  first-person pawn is not known, and the Merc has a different, smaller set.

For Sam himself no first-person mode was found (read [9]); he leaves third person only
for device views - scope, snake cam, sticky cam, drone (derived from class names).

## What others found

**Luke Ross (R.E.A.L. mods), third-person games** (read, mostly through mirrors of his
posts [10]-[16]):

- He offers camera presets: the game's own, "Closer", and first person where it holds up.
- Where first person is offered it steps back by itself: Star Wars Outlaws switches to
  "Closer" for climbing because the character "swings around too erratically".
- Elden Ring first attached the camera to the head, which "bobs up and down like there's
  no tomorrow"; a stabiliser followed; his verdict: "this game is really not made for 1st
  person". UploadVR called first-person combat there "majorly disorienting".
- Horizon: first person "hacked in" with "many problems", recommended "only for moments
  of peaceful exploration".
- Spider-Man 2 got none: "combat system requires full spatial awareness... third person
  is a must".

**UEVR first-person conversions** (read [17]-[20]): the camera is attached to the pawn,
the head mesh hidden. What breaks is always the same - cutscenes and animations made for
an outside camera. The working plugins hand the camera back: Outcast goes to third
person in conversations, cinematics and for two seconds after a melee press; Cronos for
vents and squeezing through gaps.

**Splinter Cell itself:**

- *SCCT Versus VR* (2026, Chaos Theory multiplayer - the same engine family): Merc first
  person, Spy third person as the main mode; Spy first person is "experimental", with
  geometry popping because the game still culls from its third-person camera, walls in
  the face when backed against them, and "odd moments while climbing". (read [21])
- A Chaos Theory first-person mod played with vorpX (2016): the author stopped, because
  of the "need to pop out to 3rd person for many of the interactions". (read [22])
- No first-person or VR mod for Sam in Blacklist or Conviction was found.

**Comfort** (read [23], Oculus Best Practices): "Taking control of the camera away from
the user or causing it to move in ways not initiated by the user can cause simulator
sickness"; no head bobbing. A camera riding Sam's head through a takedown does both.

## What this mod could do, and what it would cost

The mod already decides where each eye's view stands: it takes the game's camera place
and puts the head on top (`SubmitViewHook`, docs/architecture.md). "The view from Sam's
head" is another base place for the same step. The game's own camera would stay where it
is for the game's logic.

| | What you get | New work | Risk | Cost | Model |
| --- | --- | --- | --- | --- | --- |
| A. Closer | The third-person camera nearer and lower, adjustable, as Luke Ross's "Closer". Everything keeps working. | The view's base moved along the camera's own axes; a setting. | Camera inside walls in tight places. | small | Sonnet 5.5, medium |
| B. First person to switch to | A key puts the view in Sam's head for walking and aiming. Third person returns by itself in cover, takedowns, climbing, executions, films. | Where the head is; Sam's head out of the picture; shots traced from the head, not from the game's camera; knowing which state Sam is in. | The state is the unknown: nothing read yet says where the game keeps it. How the switches feel. | medium to large | Opus 5.5, high |
| C. First person throughout | The camera rides the head through every animation, stabilised. | B plus a stabiliser. | Sickness (above); takedowns unreadable. | large | Opus 5.5, high |
| D. Briggs's first-person pawn for Sam | The game's own first-person view and hands. | Finding out whether Sam's moves exist there at all. | Likely they do not (above). | unknown, probably huge | Fable 5.2, high |
| E. Motion controllers, standing | Hands, weapons, roomscale. | A different mod. | - | huge | - |

Unknowns under B, none measured yet:

- **Culling.** SCCT Versus VR sees geometry pop because the game culls from its own
  camera. Here the scene is built from the view the mod submits, so it should not
  (derived, not run).
- **Sam's head and hair** in front of the lens. Hide the mesh, or stand the view a hand
  ahead of it.
- **The shot.** It is traced from the game's camera place (docs/engine.md). From behind
  the shoulder and from the head are different lines at close range.
- **The game's camera** still collides, zooms and swings as if it were looked through.
  Whether any of that leaks into what the player does (cover prompts are picked by what
  is near the reticle on the game's own picture) is not known.

## Would it be fun?

For it:

- Walking through a level and aiming with your head in first person is the strongest
  thing VR does. Aiming by gaze is already there.
- Real leaning and peeking, as far as a seated player leans.

Against it:

- In Blacklist you are in cover much of the time. With B the view would be in third
  person for all of that - first person would be what you see between covers.
- The game tells you what you can do by showing Sam against the world: the marker on the
  next cover, the ledge above, the guard below. From inside his head most of that is
  out of sight.
- The takedowns and executions are the game's show. First person either hides them or
  takes your head for a ride.
- Every switch of view is a small jolt. A stealth run switches all the time.

The guess, and it is one: A gets most of what is wanted - nearer to Sam, more "being
there" - at almost no cost and with nothing broken. B is fun for stretches and tiring
over a mission. C is not fun. Nobody can know before playing it.

## The cheapest way to find out

Build a rough version of A and B together and play it (one to two days; Opus 5.5 at
medium, because of the head's place and the shot's line):

1. A setting for the camera's distance and height against the game's own (A).
2. A key that puts the view at Sam's head height on his figure, a hand forward, level,
   following his place only - not his head's swing (the rough B). No hiding of the
   head, no automatic return: the same key goes back.
3. The shot traced from that place while the view is there.

Then twenty minutes in one mission: walk, aim and shoot, a takedown, a stretch of cover,
a climb. What to judge:

- Is first person better than third here at all, or just different?
- How often did you press the key to go back?
- Does "Closer" already give what you were after?

What this does not show: how automatic switches feel. That only matters if the answer
to the first question is yes.

## Sources

1. itfgaming.com, Splinter Cell Blacklist review
2. bit-tech.net, Splinter Cell Blacklist review, page 2
3. gameranx.com, "Blacklist video showcases non-lethal takedowns"
4. gamesxtreme.com, Blacklist review (article 3806)
5. cbsnews.com, "Review: Splinter Cell Blacklist"
6. gamefaqs.gamespot.com, Blacklist FAQ 67712 (Xbox 360)
7. splintercell.fandom.com/wiki/Isaac_Briggs; primagames.com, mission 7 walkthrough
8. gamefaqs.gamespot.com, board thread 67096973; gamegrin.com, "Blacklist diaries, part five"
9. en.wikipedia.org, "Tom Clancy's Splinter Cell: Blacklist"
10. pcgamer.com, "An Elden Ring VR mod is coming and we have some footage"
11. uploadvr.com, "Elden Ring VR mod gameplay hands-on"
12. Luke Ross, post on Star Wars Outlaws (patreon post 111714124, read through a mirror)
13. Luke Ross, post on Elden Ring 4.2.0 (patreon post 66999345, mirror)
14. Luke Ross, post on Horizon Zero Dawn Remastered (patreon post 140270692, mirror)
15. Luke Ross, "First person for ..." Hogwarts Legacy (patreon.com/realvr/posts/first-person-for-79984541)
16. Luke Ross, post on Spider-Man 2 (patreon post 143066082, mirror)
17. docs.uevr.io/usage/adding_6dof.html
18. github.com/praydog/UEVR, issues 40 and 209
19. github.com/mark-mon/UEVR-outcast-new-beginning
20. github.com/letmein-vr/CRONOS_UEVR, README
21. github.com/damian3k/scct-versus-vr; nexusmods.com/splintercellchaostheory/mods/29
22. reddit.com/r/Games, "Splinter Cell Chaos Theory first person mod" (2016)
23. Oculus VR Best Practices Guide v0.007 (2014), via studylib.net/doc/8421118 and roadtovr.com

The executable's class names and strings were read with `tools/pescan.py` on
`Blacklist_DX11_game.exe` on 2026-11-28.
