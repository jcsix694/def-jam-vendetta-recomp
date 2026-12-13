<div align="center">

<img src="images/banner.jpg" alt="Def Jam Vendetta Recompiled" width="100%">

**Def Jam Vendetta, the PlayStation 2 fighter, as a native Windows program, built on your PC from your own disc.**

[![Version](https://img.shields.io/github/v/release/jcsix694/def-jam-vendetta-recomp?style=for-the-badge&label=version&color=4f9cff&labelColor=1a1a1c&cacheSeconds=3600)](https://github.com/jcsix694/def-jam-vendetta-recomp/releases/latest)
![Platform: Windows](https://img.shields.io/badge/platform-Windows-4f9cff?style=for-the-badge&logo=windows&logoColor=white&labelColor=1a1a1c)
[![Download](https://img.shields.io/badge/Download-latest-e0243c?style=for-the-badge&logo=github&logoColor=white&labelColor=1a1a1c)](https://github.com/jcsix694/def-jam-vendetta-recomp/releases/latest/download/Def-Jam-Vendetta-Recompiled-Windows.zip)

Made by [@jcsix on X](https://x.com/jcsix) · [jcsix694 on GitHub](https://github.com/jcsix694)

</div>

The original PlayStation 2 code is translated to C++ with [PS2Recomp](https://github.com/ran-j/PS2Recomp) and compiled on your
PC, so your CPU runs the game directly. No emulator. The PS2's graphics chip is redrawn on your graphics card with
Vulkan through [paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs), and the picture is shown with Vulkan
too. **No game files come with it:** you need your own copy of Def Jam
Vendetta (PlayStation 2, USA, **SLUS-20639**) as an `.iso` or `.chd`, and everything made from it stays on your PC.

<img src="images/game-match.jpg" alt="Briggs against Spider in The Face Club, widescreen at 16x" width="100%">

**Contents**
- [Features](#features)
- [Screenshots](#screenshots)
- [Install](#install)
- [Controls](#controls)
- [New in the game](#new-in-the-game)
  - [S-WORD and DABO](#s-word-and-dabo)
  - [The six-sided ring](#the-six-sided-ring)
  - [Cage match](#cage-match)
  - [Hell in a Cell](#hell-in-a-cell)
  - [Match options](#match-options)
  - [Fixes](#fixes)
- [Def Jam Vendetta Recompiled Settings](#def-jam-vendetta-recompiled-settings)
- [Mods](#mods)
  - [The mod kit](#the-mod-kit)
  - [Projects](#projects)
  - [Wrestlers](#wrestlers)
  - [Arenas](#arenas)
  - [Menus, videos and music](#menus-videos-and-music)
  - [Blender plugin](#blender-plugin)
- [Good to know](#good-to-know)
- [Thanks to](#thanks-to)
- [Licence](#licence)

## Features

**Picture**
- Up to 16× resolution, scaled to your screen with AMD FSR
- Widescreen matches at 16:9 with more of the arena (menus and movies stay 4:3)
- Sharp 2D: the HUD, text and menus as sharp as the 3D
- High Poly in every match (the PS2 used lower detail models with 3 or 4 fighters)
- Vulkan on your graphics card, in a window or borderless

**New in the game**
- The Japanese version's content, in new slots: its two wrestlers, S-WORD and DABO, on the end of Choose Fighter and
  unlocked, with their own moves, intros, taunts, victories and voices, and the Japanese version's two songs
- A six-sided ring: a new arena, THE FACE CLUB SIX SIDES, on Choose Stage and unlocked
- Cage match, in every arena, for every battle type and on both ring shapes: climb out to win, shake a climber off,
  throw your opponent into the cage
- Hell in a Cell, in every arena, for every battle type and on both ring shapes: a 20 foot cell round the ring and the
  floor, a door to break down, and a roof to climb onto and fight on, with panels that give way under you
- Match options in Battle: pin, submission, TKO and rope breaks each switched on or off, and Tornado Tag
- The camera style changed in the game, from the pause menu or Options

**Playing**
- Up to 4 players on controllers, plus the keyboard as any player
- Vibration on Xbox-style controllers
- Camera styles: the game's own, WWF No Mercy or Wrestle Kingdom 2
- Match speed: the game's own pace, WWF No Mercy's slower pace or any speed you pick
- Unlock everything, without touching your save
- Two fixes for the original game: every wrestler at their own size, and each body area's defence used (both on, each
  can be switched off)

**Easy to use**
- A settings program that sets everything up from your disc and updates itself
- Your saves stay as memory card files on your PC

**Mods**
- New wrestlers and arenas, each with its own place on Choose Fighter and Choose Stage, or in place of the game's own
- Wrestlers with their own models, skins, attires, movesets, animations and voice lines
- Your own animations: moves, intros, victories and taunts, posed frame by frame, with their own sounds and cameras
- Arenas with their own models, textures, lights, crowd sounds and fly-in camera, with four or six sides
- Themes: the menus' words, pictures, fonts and colours, the game's movies and the game's songs replaced by your own
- Projects: each one has its own mods and its own saves, so the original game and your saves are never touched
- Everything about mods is done in the mod kit, which comes with the game, with a Blender plugin for models
- Share a project and its mods as one zip

## Screenshots

<table>
<tr>
<td width="33%"><img src="images/game-title.jpg" alt="The title screen"></td>
<td width="33%"><img src="images/game-menu.jpg" alt="Battle: up to 4 players"></td>
<td width="33%"><img src="images/game-select.jpg" alt="Choosing a fighter"></td>
</tr>
<tr>
<td><img src="images/game-stage.jpg" alt="Choosing a stage"></td>
<td><img src="images/game-versus.jpg" alt="Briggs versus Spider"></td>
<td><img src="images/game-entrance.jpg" alt="Briggs's entrance"></td>
</tr>
<tr>
<td><img src="images/game-fight2.jpg" alt="Spider and Briggs on the ropes"></td>
<td><img src="images/game-six-fight.jpg" alt="S-WORD and DABO in the six-sided ring, with the WWF No Mercy camera"></td>
<td><img src="images/game-wins.jpg" alt="Spider wins"></td>
</tr>
<tr>
<td><img src="images/game-four.jpg" alt="Four players, with the Wrestle Kingdom 2 camera"></td>
<td><img src="images/game-cell-fight.jpg" alt="Spider lifts Briggs on the roof of the Hell in a Cell"></td>
<td><img src="images/game-cage-fight.jpg" alt="Briggs and Spider in a cage match"></td>
</tr>
</table>

<sub>All taken on PC at the default settings: 16×, Sharp 2D, widescreen (the last two rows also show the other camera styles, the six-sided ring, a cage match and Hell in a Cell).</sub>

## Install

**You need:** Windows 10 or 11 (64-bit) · a graphics card with Vulkan 1.3 (any recent NVIDIA, AMD or Intel Arc card) ·
about 8 GB of free space · the internet once · your own Def Jam Vendetta disc (USA, SLUS-20639) as an `.iso` or `.chd`.

<table>
<tr>
<td width="50%" valign="top">

1. Download [**Def-Jam-Vendetta-Recompiled-Windows.zip**](https://github.com/jcsix694/def-jam-vendetta-recomp/releases/latest/download/Def-Jam-Vendetta-Recompiled-Windows.zip)
   (the latest version, also on the [releases page](https://github.com/jcsix694/def-jam-vendetta-recomp/releases/latest)).
2. Unzip it somewhere short, like your Desktop or `C:\Games`. The build tools can't handle very long folder paths.
3. Open **Def Jam Vendetta Recompiled Settings.exe**.
4. Pick your disc file, or drop it onto the window. It's checked to be the right disc.
5. Press **Next: build the game**. Microsoft's free C++ build tools are installed first if your PC doesn't have them
   (allow Windows' prompt once). The build takes **20 to 30 minutes, once**, and you can keep using your PC.
6. Choose your settings and press **PLAY**. The install folder gets a **Def Jam Vendetta Recompiled** shortcut that
   starts the game straight away. Two shortcuts go on your desktop too, unless you switched that off: the game, and
   **Def Jam Vendetta Recompiled Settings** for the settings.

</td>
<td width="50%" valign="top">
<img src="images/settings-setup1.png" alt="First launch: choose your disc">
<img src="images/settings-setup2.png" alt="First launch: building the game">
</td>
</tr>
</table>

> [!TIP]
> Windows may say *"Windows protected your PC"* because the program isn't code-signed yet. Click **More info**, then
> **Run anyway**.

**Updating:** Def Jam Vendetta Recompiled Settings checks for a new version when it opens and offers it on its Play page. It
downloads the new version, swaps in only what changed and rebuilds the game in a few minutes. Your settings and saves are
kept. Starting the game itself checks too: when a new version is out, a popup asks **Update** or **Play**, once per new
version. Turn both checks off under About › Check for updates automatically.

**Intel graphics built into the processor** (most laptops without their own graphics card) need an up to date Intel
driver. An old one can leave the wrestlers out of the picture or fill it with stripes. The game checks the driver each
time it starts and tells you when it is one known to draw wrong. Windows Update often says an old driver is the newest:
get the driver from Intel's own site for your processor. On some older Intel graphics (a 10th Gen Core i3, for one)
even the newest driver draws it wrong. Then set **Drawn by** to **CPU** on the Graphics page: slower, at the PS2's own
resolution, but drawn right. On CPU, S-WORD and DABO, the cage, the six-sided ring and mods' wrestlers, arenas and
pictures don't show (S-WORD and DABO look like Briggs, the cage can't be seen): they need the graphics card.

## Controls

| PS2 | In a match | Controller (Xbox layout) | Keyboard |
| --- | --- | --- | --- |
| D-pad / left stick | move | D-pad / left stick | Arrow keys / W A S D |
| ✕ Cross | grapple | A | X / Space |
| ○ Circle | run, climb | B | C / Esc |
| □ Square | strike | X | Z / Numpad 0 |
| △ Triangle | climb the cage or the cell | Y | V / Numpad 1 |
| L1 / R1 | dodge / block | LB / RB | Q / E |
| L2 / R2 | | LT / RT | Left Shift / Right Shift |
| Right stick | taunt, Blazin' | right stick | I J K L |
| Start / Select | pause | Menu / View | Enter / Tab |

Xbox-style controllers work out of the box, with vibration, and are given to players in the order Windows lists them.
PlayStation controllers work through Steam or DS4Windows. The keyboard plays as nobody until you pick a player on the
Controls page.

## New in the game

All of this comes with the game as standard, in the original game and in every project. Nothing needs a mod.

### S-WORD and DABO

The Japanese version of Def Jam Vendetta has two wrestlers the USA version doesn't: **S-WORD** and **DABO**. Both are
here as they are on the Japanese disc, in two new slots on the end of Choose Fighter, unlocked from the start. Each has
its own model, select screen pictures, voice lines, intro, taunts and victory, and its own moves, such as S-WORD's
Kross' Ova Zan and DABO's Hitman's License. The Japanese version's two songs come too: "Kross Ova (ZAN)" and "It's My
Turn (Fight!!!)". In a project they can be replaced by mods like any of the game's wrestlers.

<table>
<tr>
<td width="50%"><img src="images/game-select-sword.jpg" alt="S-WORD and DABO on the end of Choose Fighter"><br><sub>The last column of Choose Fighter: S-WORD above DABO.</sub></td>
<td width="50%"><img src="images/game-sword-dabo.jpg" alt="S-WORD versus DABO"><br><sub>S-WORD versus DABO.</sub></td>
</tr>
</table>

### The six-sided ring

**THE FACE CLUB SIX SIDES** is a new arena on Choose Stage, after the game's 12 and unlocked from the start: The Face
Club with a six-sided ring, its ropes and corners following the six sides. Mod arenas can have six sides too.

<img src="images/game-sixsides.jpg" alt="S-WORD and DABO in the six-sided ring, with the WWF No Mercy camera" width="50%"><br><sub>S-WORD and DABO in the six-sided ring, seen with the WWF No Mercy camera.</sub>

### Cage match

In Battle, after picking a battle type on Choose Match, set **MATCH TYPE** to **CAGE MATCH**. A cage stands round the
ring in every arena, on the square ring and the six-sided one, for every battle type.

- **Climb:** push toward the ropes and press △. How fast you climb follows your momentum.
- **Escape:** at the top, tap to fill the bars and go over the top. Out of the cage wins.
- **Stop a climber:** press ✕ toward the cage below them to shake it. Enough shaking leaves them hanging, then
  drops them back into the ring.
- **Throw into the cage:** grab with ✕, then △ with a direction. Close to the cage it's a whip into it; farther
  away, a run and ram. Both can be reversed.
- **Teams:** in a tag or handicap match every member of a team has to get out. With everyone for themselves, the first
  one out wins.

The ways to win are yours to pick: **ESCAPE**, **PIN**, **SUBMISSION** and **TKO**, with **ROPE BREAKS** on or off.
The computer climbs, shakes and throws too.

<table>
<tr>
<td width="50%"><img src="images/game-cagematch.jpg" alt="Choose Match: CAGE MATCH and its ways to win"><br><sub>Choose Match: CAGE MATCH and its ways to win.</sub></td>
<td width="50%"><img src="images/game-cage.jpg" alt="Briggs climbing the cage"><br><sub>Briggs climbing the cage.</sub></td>
</tr>
<tr>
<td><img src="images/game-cage-top.jpg" alt="At the top of the cage: tap to get over"><br><sub>At the top: tap to get over.</sub></td>
<td><img src="images/game-cage-six.jpg" alt="S-WORD climbing the cage on the six-sided ring"><br><sub>The cage on the six-sided ring.</sub></td>
</tr>
</table>

### Hell in a Cell

In Battle, after picking a battle type on Choose Match, set **MATCH TYPE** to **HELL IN A CELL**. A cell 20 feet high
stands on the floor round the ring, with room to fight between the ring and its walls, in every arena, on the square
ring and the six-sided one, for every battle type.

- **The door:** the cell's door is shut. Press ✕ toward it from inside and tap to break it down. Once it's broken,
  walk through it to the floor outside.
- **Climb:** push toward the cell's wall and press △, from inside or outside. From inside the roof is in the way, so
  you climb part way and come back down. From outside you climb right onto the roof. Someone on the floor can shake a
  climber off, as in the cage.
- **The roof:** stand, walk and fight up there. Slams damage its panels, and a panel that breaks drops whoever is on
  it through into the ring. Press △ at the edge of a hole to climb down through it.
- **The edge:** run or whip someone to the roof's edge and they balance there. A strike knocks them off, and a
  grapple that lifts them can throw them off, down to the floor outside.
- **Seeing inside:** while everyone is inside, the walls and the roof facing the camera turn see-through, so the
  fight is never hidden. Once anyone is outside or on the roof, the roof is solid again.

The ways to win are **PIN**, **SUBMISSION** and **TKO**, with **ROPE BREAKS** on or off. Pins and submissions count
anywhere, on the floor and on the roof too. Rope breaks only count in the ring. Climbing never wins a cell match. The
computer breaks the door, climbs to the roof and fights up there too.

<table>
<tr>
<td width="50%"><img src="images/game-cellmatch.jpg" alt="Choose Match: HELL IN A CELL and its ways to win"><br><sub>Choose Match: HELL IN A CELL and its ways to win.</sub></td>
<td width="50%"><img src="images/game-cell-six.jpg" alt="Briggs and Spider in the six-sided cell"><br><sub>The cell on the six-sided ring.</sub></td>
</tr>
<tr>
<td><img src="images/game-cell-levels.jpg" alt="Briggs on the roof of the cell, Spider in the ring"><br><sub>One on the roof, one in the ring.</sub></td>
<td><img src="images/game-cell-roof.jpg" alt="Briggs and Spider fighting on the roof of the cell"><br><sub>Fighting on the roof.</sub></td>
</tr>
</table>

### Match options

Choose Match has a second step in Battle for every battle type. In a **NORMAL** match, **PIN**, **SUBMISSION**,
**TKO** and **ROPE BREAKS** can each be switched on or off (everything on is the game as it always was). Tag Team also
has **TORNADO TAG**: both partners in the ring at once, no tags. Story and Survival keep their own rules.

<img src="images/game-matchoptions.jpg" alt="Choose Match: a normal match's ways to win" width="50%">

The **camera style** has a row in the pause menu and in Options, so it can be changed during a match. It's the same
setting as on the settings program's Gameplay page.

### Fixes

Two bugs in the original game are fixed. Both are on, and each can be switched off on the settings program's
Gameplay page to play it as on the PS2.

- **Size-accurate wrestlers:** wrestlers come in three sizes, small, normal and big. The original game only shows
  them at their sizes when a normal-size wrestler is in the match, and the intros and victories show everyone at one
  size. Now every wrestler is always at their own size, in the fight, the intros and the victories.
- **Defence by body area:** each wrestler has its own defence for the head, body, arms and legs in the game's data,
  but the original game never uses it. It keeps only the whole-body value, and only against hits to the head. Now each
  body area uses its own defence.

## Def Jam Vendetta Recompiled Settings

<table>
<tr>
<td width="50%"><img src="images/settings-display.png" alt="Display"></td>
<td width="50%"><img src="images/settings-graphics.png" alt="Graphics"></td>
</tr>
<tr>
<td><img src="images/settings-controls.png" alt="Controls"></td>
<td><img src="images/settings-gameplay.png" alt="Gameplay"></td>
</tr>
</table>

The settings program sets the game up, picks what to play and holds the settings. Mods are not set up here any more:
a project's mods are managed in the mod kit, opened from the Play page.

- **Play:** what to play, the original game or one of your projects; new projects, copy, rename, delete, a desktop
  shortcut for a project, export one to share and import one. A project shows how many mods it has and whether
  anything needs fixing, with **Open in the mod kit**.
- **Display:** window or borderless, which screen, VSync, and
  widescreen, 4:3 or stretched.
- **Graphics:** graphics card or CPU (CPU shows no mods' or added models and pictures), scale 1× to 16×, Sharp 2D, and FSR, smooth or blocky scaling with sharpening.
- **Sound:** volume and the arena reverb.
- **Controls:** up to 4 players, each player's controller and vibration, which player the keyboard plays as, and what
  every button does.
- **Gameplay:** the camera style in matches (also in the game's pause menu and Options), the match speed (Def Jam
  Vendetta, WWF No Mercy or your own), Unlock everything, and the two fixes (size-accurate wrestlers and defence by
  body area).
- **About:** the version, your game folder and save data in one click, and what it's made with.

## Mods

Mods are played in **projects**. A project is a set of mods with its own saves: the original game never loads mods,
and its saves stay as they are. Everything about mods is done in the **mod kit**, which comes with the game in the
`Mod kit` folder: making them, installing ones someone shared, and deciding what goes where in a project. The settings
program only picks the project and plays it.

<img src="images/settings-play.png" alt="The Play page with a project" width="50%"><br><sub>The Play page: the original game or one of your projects, each with its own saves.</sub>

1. On the settings program's **Play** page, press **+ New project** and give it a name.
2. Press **Open in the mod kit**. The kit opens on that project.
3. In the kit, press **Install a mod…** for a zip someone shared, or make your own wrestler, arena or theme, and
   choose where each goes.
4. Back on the **Play** page, pick the project and press **PLAY**.

If a project has a problem, the Play page says so and **Fix in the mod kit** takes you to it. To share a project with
its mods, use **Export to share…** on the Play page; the other player brings it in with **Import…**.

### The mod kit

The mod kit has two sides. **PROJECTS** manages a project: what is on Choose Fighter, on Choose Stage, and which
themes it uses. **BUILD** makes the things that go into projects: wrestlers, arenas and themes. Its first start asks
for the name you make mods under, and it links itself to the game it came with.

<table>
<tr>
<td width="50%"><img src="images/modkit-name.png" alt="The mod kit's first start: your name"><br><sub>Your name goes into every mod you make, so two people's mods never clash.</sub></td>
<td width="50%"><img src="images/modkit-linked.png" alt="Settings and the linked game"><br><sub>Settings: your name, the preview's wrestlers and ring, and the linked game the kit reads from and adds mods to.</sub></td>
</tr>
</table>

### Projects

On the PROJECTS side, pick a project (or make one with **+ New project**):

- **Roster:** Choose Fighter, slot by slot. A slot holds up to 3 attires, and each can come from anywhere: the game's
  own, a wrestler you made, one you installed, even from different mods. Change or remove any attire, put a whole
  wrestler in a slot, or add a **new slot** after the game's own. S-WORD and DABO are there as the game's own. Each
  attire is a card with its model turning, its profile, and its render, icon and name logo.
- **Stages:** Choose Stage, place by place. A place is the game's arena or one of yours, with **new places** after the
  game's own. The arena is shown in 3-D with its big picture, thumbnail and name strip.
- **Order:** the order of the wrestlers on Choose Fighter and the arenas on Choose Stage, and the wrestler each player's
  cursor starts on.
- **Themes:** one menu theme, one video theme and one music theme, or back to the game's, each seen or heard right
  there: the menus' screens, the videos and the songs.
- **Installed:** everything in the project, each switched on or off or removed, with any problem and its fix.

**Install a mod…** takes a zip someone shared and shows what is in it and where each wrestler or arena will go,
starting on what its maker chose. A project keeps its own copy of everything in it and never changes by itself: when
you change something on the BUILD side, or install a newer zip, the project shows **Update**.

<table>
<tr>
<td width="50%"><img src="images/modkit-projects.png" alt="A project's Roster"><br><sub>Roster: a new slot after the game's 46, with a custom wrestler and one of the game's attires.</sub></td>
<td width="50%"><img src="images/modkit-stages.png" alt="A project's Stages"><br><sub>Stages: THE FACE CLUB SIX SIDES in 3-D with its three pictures, and a custom arena in a new place.</sub></td>
</tr>
<tr>
<td width="50%"><img src="images/modkit-order.png" alt="A project's Order"><br><sub>Order: Choose Fighter's and Choose Stage's order, and where each player's cursor starts.</sub></td>
<td width="50%"><img src="images/modkit-themes.png" alt="A project's Themes"><br><sub>Themes: a custom menu theme and music theme, the videos left the game's, each seen or played here.</sub></td>
</tr>
</table>

### Wrestlers

A wrestler is up to 3 attires, each with a model, a profile and its select screen pictures. It gets a new slot on
Choose Fighter, or takes a game wrestler's place. Everything about it can be your own: its names and size, its stats,
its voice and its intro and win lines, its moveset and combos, its animations, its model and its pictures. Or start
from any of the game's wrestlers and change only what you want.

#### Making a wrestler

<table>
<tr>
<td width="50%"><img src="images/modkit-wrestlers.png" alt="A wrestler and its attires"><br><sub>The wrestler and its attires, with its model turning in the preview.</sub></td>
<td width="50%"><img src="images/modkit-profile.png" alt="A wrestler profile"><br><sub>The profile: names, height and weight, size, voice, and the intro and win lines.</sub></td>
</tr>
</table>

#### Moves and animations

Every slot in the moveset holds one of the game's moves or one of your own, and the preview plays it on the wrestler's
own model. Your own animations are made in the kit: **Create new** starts one from any of the game's moves, of every
kind the game has (grapples, strikes, running attacks, corner and rope moves, aerials, Blazin' moves, taunts, intros and
victories), and everything about it can then be changed:

- **Pose:** click a body part on the wrestler and drag it. Each change is a key, and the frames between are the game's
  or filled in for you. Copy, paste and mirror poses, save your own, or start from ready-made poses and any frame of a
  game animation.
- **Timing:** add and delete frames, set its speed, and place the moments the game reads: when it hits, when the damage
  lands, and the windows for the ropes, ring shakes and screen shakes.
- **Sounds:** the game's sounds at any frame, or copied from one of the game's animations.
- **Camera:** intros and victories get their own camera, key by key, for each corner of the ring.
- **Face and hands:** the faces, eyes, lips and hand shapes, frame by frame.
- **Before and after:** seen joined to what the game plays before and after it, then tried in a real match.

<img src="images/modkit-moveset.png" alt="A profile's moveset with the preview"><br><sub>The moveset: every slot the game has, grouped by situation with its buttons, each move played in the preview on the wrestler's own model. The Fight and Combos tabs hold the stats and the combos.</sub>

<table>
<tr>
<td width="50%"><img src="images/modkit-animations.png" alt="Animations"><br><sub>Your own intros, victories and moves.</sub></td>
<td width="50%"><img src="images/modkit-editor.png" alt="An animation open in the editor"><br><sub>The editor: key poses on a timeline, sounds at their frames, the camera, the face and hands.</sub></td>
</tr>
</table>

#### Models and pictures

<table>
<tr>
<td width="50%"><img src="images/modkit-models.png" alt="Wrestler models"><br><sub>Models in the game's format, made in Blender with the plugin.</sub></td>
<td width="50%"><img src="images/modkit-pictures.png" alt="Select screen pictures"><br><sub>Renders, icons and name logos, any size. The game's own can be saved as PNG to start from.</sub></td>
</tr>
</table>

### Arenas

An arena is its model with its lights, fly-in, sounds and Choose Stage pictures. It gets a new place on Choose Stage,
or takes a game arena's place. Start from any of the game's arenas, the six-sided one too, or from your own model made
in Blender, and change what you want:

- **Ring:** four sides or six, following the model.
- **Lights:** every light the game uses, for the fight, the intros and close-ups and each part of the crowd: its kind,
  where it sits, how far it reaches, and its colour over time, picked on a colour wheel.
- **Fly-in:** the camera's path into the arena before a match, key by key on a timeline, with its cuts.
- **Sounds:** the crowd, the arena's own sounds and the announcer's welcome, picked from the game's recordings.
- **Choose Stage:** its big picture, thumbnail and name strip, any size.

#### The arena

<table>
<tr>
<td width="50%"><img src="images/modkit-arenas.png" alt="An arena"><br><sub>The arena and what it uses, seen with two wrestlers in it.</sub></td>
<td width="50%"><img src="images/modkit-lights.png" alt="An arena's lights"><br><sub>Lights: each set the game uses, for the fight, the intros and close-ups, and the crowd.</sub></td>
</tr>
</table>

#### Fly-ins and sounds

<table>
<tr>
<td width="50%"><img src="images/modkit-flyin.png" alt="The fly-in editor"><br><sub>The fly-in: the camera's path into the arena, key by key on a timeline.</sub></td>
<td width="50%"><img src="images/modkit-sounds.png" alt="A sound set"><br><sub>Sounds: the crowd, the arena's own sounds and the announcer's welcome.</sub></td>
</tr>
</table>

#### Models and pictures

<table>
<tr>
<td width="50%"><img src="images/modkit-arenamodels.png" alt="Arena models"><br><sub>Arena models in the game's format, with their crowd and pictures.</sub></td>
<td width="50%"><img src="images/modkit-stagepictures.png" alt="Stage pictures"><br><sub>Choose Stage's big picture, thumbnail and name strip. The game's own can be saved as PNG.</sub></td>
</tr>
</table>

### Menus, videos and music

Themes change how the game looks and sounds outside the fight. A project uses one of each kind.

- **Menus:** the menus' words, pictures, fonts and colours, page by page, seen in the kit as the game shows them.
- **Videos:** the game's movies replaced by your own video files, by name.
- **Music:** the game's songs replaced by your own audio files, in the menus and in matches, with the part of the
  file to play and the artist, song and album the game shows.

<table>
<tr>
<td width="50%"><img src="images/modkit-menus.png" alt="A menu theme's Main Menu page"><br><sub>A menu theme: each page as the game shows it, with its pictures and words to change.</sub></td>
<td width="50%"><img src="images/modkit-music.png" alt="A music theme"><br><sub>A music theme: every song the game has, each replaced by a file of yours or left the game's.</sub></td>
</tr>
</table>

### Blender plugin

Wrestlers' and arenas' models are made in Blender, version 5.2 or newer. The kit's Blender plugin page downloads the
plugin, which brings the game's models into Blender and exports yours for the kit.

<img src="images/modkit-blender.png" alt="The Blender plugin page" width="50%">

## Good to know

- **Your saves** are memory card files in `files\game\mc0` (About › Open save data). Copy that folder to back them up.
  Each project keeps its own in its folder under `files\projects`.
- **Running slowly?** 16× (the default) needs a fairly strong graphics card: try 8× on the Graphics page.
- **Wrestlers missing or a striped picture?** That is an old graphics driver, seen on Intel graphics built into the
  processor. Update the driver (see [Install](#install)), or set Drawn by to CPU on the Graphics page.
- **S-WORD and DABO look like Briggs, the cage can't be seen, or the six-sided ring is missing?** Drawn by is set to
  CPU. These, and mods' wrestlers, arenas and pictures, are only drawn by the graphics card.
- **Preparing graphics:** the setup and each update prepare the graphics card's shaders (about 2 minutes), so the game
  starts quickly. After a graphics driver update the game prepares them again once, with a "Preparing graphics" popup.
- **Vibration** can also be turned off in the game's own pause menu.
- **Camera styles** (on the Gameplay page, and in the game's pause menu and Options):
  - **Def Jam Vendetta:** the game's own camera, the default.
  - **WWF No Mercy style:** looking down on the ring from the side, without swinging round the fighters.
  - **Wrestle Kingdom 2 style:** the ring seen from a corner, like a diamond. The D-pad and left stick are turned to
    match it, so up still moves up the screen.
  - Intros, entrances and finishers keep the game's own camera in every style.
- **Match speed** (on the Gameplay page): Def Jam Vendetta's own pace (the default) or WWF No Mercy's slower pace.
  Turn on Custom speed to pick any speed from 0.750 to 1.250 with the slider, or type it in. It only changes the fight
  itself, from the moment it starts until the match is decided. Intros, menus and everything after stay at normal
  speed, and the match clock follows the chosen speed.
- **Unlock everything** (on the Gameplay page, off by default): every wrestler, attire, arena and gallery picture for
  every player, with or without a save. Your save is never changed, and anything you unlock while playing is still
  saved, so turning it off puts you back where your save is. S-WORD, DABO and THE FACE CLUB SIX SIDES are unlocked
  either way.
- **Mods:** the original game never loads mods. Make a project on the Play page, then open it in the mod kit.
- **Your settings** are in `files\settings.toml`. Def Jam Vendetta Recompiled Settings writes it, and you can edit it by hand.

<details>
<summary><b>For developers: building from source</b></summary>

<br>

The build translates the game's code from your own disc, so you need one here too. This repository has no game files
or game code. Everything made from your disc (`disc\`, `game\`, `generated\`) stays on your PC and is ignored by git.

Needs Windows, [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) (the "Desktop
development with C++" workload), Python 3 and git. Def Jam Vendetta Recompiled Settings needs the .NET 10 SDK.

```bat
git clone https://github.com/jcsix694/def-jam-vendetta-recomp
cd def-jam-vendetta-recomp
setup.bat                                        :: the submodules, PS2Recomp + our patch, the recompiler
python tools\prepare_disc.py "D:\path\to\Def Jam Vendetta.chd"    :: or the .iso
recomp.bat                                       :: the game's code → C++ (~2 min)
build-fast.bat                                   :: build it (first time ~12 min)
run.bat                                          :: run it
build-settings.bat                               :: Def Jam Vendetta Recompiled Settings
make-release.bat                                 :: a player's zip in dist\ (nothing is published)
```

Clone without `--recurse-submodules`: `setup.bat` fetches only the parts of paraLLEl-GS's own submodules it needs (a
full recursive clone runs into Windows' path-length limit). `prepare_disc.py` checks it's the right disc, then writes
`disc\SLUS-20639.iso` (the game reads its disc by sector) and `game\` (the disc's files). A player's zip has Vendetta
Settings, a portable Python and the source with our patches applied. Its first launch runs `tools\setup_game.py`.

The game reads `settings.toml` from its folder. A switch set before `run.bat` wins over the file:

| Switch | |
|---|---|
| `VENDETTA_SSAA=1/2/4/8/16` | samples per pixel on the graphics card (`scale`) |
| `VENDETTA_GS=cpu` | draw on the CPU instead (the PS2's own resolution) |
| `VENDETTA_FILTER=fsr/bilinear/nearest` | scaling to the window (`filter`), and `VENDETTA_SHARPEN=0..2` for FSR's sharpening |
| `VENDETTA_GPU=<number or name>` | which graphics card, e.g. `nvidia` |
| `VENDETTA_WIDESCREEN=16:9/21:9/16:10/1` | the match's view widened (`shape`) |
| `VENDETTA_UPSCALE_SPRITES=1/0` | Sharp 2D (`sharp_2d`) |
| `VENDETTA_KEYBOARD=1..4/0` | the keyboard's player (`keyboard`, 0 = nobody) |
| `VENDETTA_SPU_INTERP=linear` | the sound chip's voices interpolated linearly instead of the PS2's Gaussian |
| `VENDETTA_CAMERA=vendetta/nomercy/wk2` | the camera style (`camera`) |
| `VENDETTA_UNLOCKALL=1/0` | unlock everything (`unlock_all`) |
| `VENDETTA_MATCH_SPEED=0.75..1.25` | the fight's speed (`match_speed` = `vendetta` 1.0 or `nomercy` 0.86, or `custom_speed` with `custom_match_speed`) |
| `VENDETTA_PRESENT=opengl` | the older OpenGL window instead of the Vulkan one |

F1 shows the debug panel. In the repository: `config\` (the recompiler's inputs: the function map from Ghidra, Sony
library routines bound to the runtime's own, missed function starts), `overrides\` (game-specific runtime code),
`patches\` (our changes to PS2Recomp and paraLLEl-GS), `settings-app\` (Def Jam Vendetta Recompiled Settings, Avalonia on .NET 10),
`third_party\parallel-gs` (submodule), `tools\` (disc preparation, the VU1 recompiler, release and setup scripts,
debugging helpers).

</details>

## Thanks to

- **Def Jam Vendetta** by AKI Corporation, published by EA Sports BIG (2003).
- [**PS2Recomp**](https://github.com/ran-j/PS2Recomp) by ran-j, which translates the PS2 code and runs it.
- [**paraLLEl-GS**](https://github.com/Arntzen-Software/parallel-gs) by Arntzen Software, the PS2's graphics chip on
  your graphics card (with [Granite](https://github.com/Themaister/Granite)).
- [raylib](https://github.com/raysan5/raylib), [Dear ImGui](https://github.com/ocornut/imgui), [FFmpeg](https://ffmpeg.org),
  [Avalonia](https://github.com/AvaloniaUI/Avalonia) and the rest in `THIRD-PARTY-NOTICES.txt`.

## Licence

Copyright (C) 2026 jcsix694 (@jcsix on X). Free software under the **GNU General Public License version 3** (`LICENSE`):
use it, change it and share it. A changed version you share must come with its source, under the same licence.

It has to be the GPL: PS2Recomp (ran-j, GPL-3.0) is built into the game program, and our changes to it (`patches\`) are
under its licence. Our changes to paraLLEl-GS (`patches\parallel-gs-local.diff`) are under its LGPL-3.0+. paraLLEl-GS
(© Arntzen Software AS) is LGPL-3.0+ and uses Granite (© Hans-Kristian Arntzen, MIT). Both are included as submodules.
Every other part and its licence: `THIRD-PARTY-NOTICES.txt`.

The mod kit in the download's `Mod kit` folder is a separate program by the same author that comes with the game. Its
code isn't in this repository, and this licence doesn't cover it.

<sub>Not affiliated with or endorsed by Electronic Arts, EA Sports BIG, AKI Corporation or Def Jam Recordings. Def Jam
Vendetta and its name, logo and artwork belong to their owners. The banner and Def Jam Vendetta Recompiled Settings' pictures are artwork
based on its logo, and the licence doesn't cover them. This repository contains no game code or game files. The
screenshots are of the game running on PC. Please don't open issues asking for game files.</sub>
