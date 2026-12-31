# Shinobi-X (Saturn, EU MK-81082): data formats for the PS1 port

All values are big-endian. Findings come from the disc files and from disassembling `A.BIN` and `SHINOBI.PPB`.

## Status

| Data | Status |
|---|---|
| Disc file system, CD audio | Done: `extract_disc.py` |
| LZSS compression | Done: every packed file unpacks to its exact last byte |
| Stage maps, tiles, palettes, scroll setup | Done for 18 sections |
| Sound (.SND) | Done: `extract_sound.py` writes MIDI and WAV, `make_ps1_sound.py` makes VH, VB and SEQ. FM instruments are calculated from the chip's registers and not yet compared by ear with a real Saturn. The echo of the effect program is carried over (see Sound). Not carried over: vibrato (controller 1) |
| Sprites (.SPR, .PBC, SHOU.CHR) | Done: `convert_sprites.py` decodes the player, 24 enemies and bosses, stage objects and shared items. Some object palettes and item palettes not settled |
| Collision/attributes | Done: solid quarters and the kind of ground |
| Player movement, fighting and camera | Done: agrees with the original code tick by tick, moving platforms included, and with all three kinds of magic |
| Enemies | All of stages 7-1, 7-2, 2-1, 2-2, 3-1, 3-2, 4-1, 4-2, 5-1, 5-2, 6-1, 6-2, 1-1, 1-2, 8-1, 8-2, 9-1 and 9-2: ninja (ways 0, 2-12; 3 and 11 only as they are in 5-2), green ninja, flying heads, both swordsmen, fighter, staff fighter, the Hannya, Sakyou, Ukyou, the winged creature, the soldier, the mutant, the man with the sickle, the dancer, the ninja with grenades, the snake, the master, Koryu, the hawk, the man with the ball, the robot, the capsules, Kazuma, same check. Not yet: the ninja's ways 3 and 11 in other stages |
| Objects and items | The objects of stages 7-1, 7-2, 2-1, 2-2, 3-1, 3-2, 4-1, 4-2, 5-1, 5-2, 6-1, 6-2, 1-1, 1-2, 8-1, 8-2, 9-1 and 9-2 and the items done, same check |
| PS1 program | Logo, intro, title, options with sound test, all 18 stages (7-1 to 9-2), the ending with its staff roll, status display, pause screen, lives, game over, at 50 fps in an emulator. Not yet tried on a console. Score, stage-clear screen, continues and optional saving on the memory card included. The demos after the title too, a build flag (DEMOS) |
| Movies (.CPK) | Standard Sega FILM / Cinepak. 26 movies, about 24 minutes, almost all 24 fps, 320 x 176 or 320 x 224. `make_movies.py` writes STR (and uncompressed AVI); all 26 are on the disc. The original never plays DEMO_7; the port does, before DEMO_8, unless the build flag MOVIE7 is 0 |

## Files

| Files | Contents |
|---|---|
| A.BIN | Resident program, loads at 0x06004000 |
| SHINOBI.PPB | Main game program (LZSS), loads at 0x06040000 |
| DIRECTOR.PPB | Second program overlay (LZSS), loads at 0x06040000 |
| STAGEn_1 / STAGEn_2 | Main section and second section of stage n: .CHR tiles, .MAP map, .SPR sprites |
| STAGEn.SND, KAZUMA.SND | Sound data |
| *.PBC | Boss phase and screen graphics, raw textures in the order of a texture table in the program |
| MANU2.PBC, MANU3.PBC | No reference to these names in A.BIN, SHINOBI.PPB or DIRECTOR.PPB; apparently unused |
| SHOU.CHR | 491 separate LZSS blocks, 960 to 8448 bytes each: the player's frames, 8 bits per pixel, streamed one at a time |
| *.CPK | Cinepak movies |
| TITLE.PCM, ENDING.PCM | Not files: directory entries that point at CD-audio tracks 2 and 3. Keep as CDDA |

## LZSS

Unpacker: `0x06004EE8` in A.BIN. Works on 16-bit words with a 4096-word window that starts as zeros.

- `u32` header: bit 31 set; low 31 bits = output size in words, minus 1
- `u16` flags, bit 15 first. 1 = literal word. 0 = copy word `v`: distance `v >> 4` words, length `(v & 15) + 3`

## .MAP (unpacked; loads at 0x002B0000)

| Offset | Contents |
|---|---|
| 0x0000, 0x0400, 0x0800 | Attribute words for layers 0, 1, 2; index = `(tile word & 0xFFF) >> 1`; an index of 0x200 or more has no attribute |
| 0x0C00, 0x0E00, 0x1000 | 256-colour palettes for layers 0, 1, 2. Saturn BGR555 |
| 0x1200 | Three `u32` offsets, relative to 0x1220, to each layer's blocks |
| 0x1220 | Blocks: 32 x 32 tile words, 0x800 bytes each (512 x 512 pixels) |

Attribute word, bits 0-3: shape number into the table at `0x060A8BCC`, giving the solid 8 x 8 quarters of the tile (4 top left, 8 top right, 1 bottom left, 2 bottom right).

Tile word: bit 15 = horizontal flip, bit 14 = vertical flip, bit 13 = in front (priority), bits 12 and 0 = VDP2 palette / colour-calculation bits, bits 11-1 = tile number.

Tile address in .CHR = `(((word & 0xFFE) << 2) | (layer << 12)) * 32`

## .CHR (unpacked; 0x60000 bytes to VDP2 VRAM)

16 x 16 tiles, 8 bits per pixel, 256 bytes each: four 8 x 8 cells in the order top-left, top-right, bottom-left, bottom-right. Colour 0 is transparent.

## Stage setup (in SHINOBI.PPB)

- `0x060A8BF4`: 18 setup routines, in the order 7-1, 7-2, 2-1, 2-2, 3-1 ... 6-2, 1-1, 1-2, 8-1, 8-2, 9-1, 9-2
- This is the order of play, not the order of the file names: finishing a section adds 1 to the stage number (0x0602528E). The game begins with the files 7 (night, temple walls), then 2, 3, 4, 5, 6, 1, 8, 9. So "1-1" in these notes means the file name; the player sees it as the seventh stage
- `0x060CF054` / `0x060CF09C`: matching .CHR and .MAP file-name pointers
- Each layer: block layout (`u8` width, `u8` height, block numbers, 0xFF = empty), origin, and scroll rate (0x100 = moves with the camera)
- `stage_layers.py` runs those routines and writes everything to `stages.json`
- Coordinates are 16.16 fixed point with 0x0400 as the origin

## .SND

- 0x00-0x7F: SDK-style sound area map: `u32` type / bank / address, `u32` size. Types: 0 tone, 1 sequence, 2 DSP program, 3 DSP work RAM
- From 0x80: `u16` type and bank, then an LZSS block, repeated

Banks: 0 effects shared by all stages, 1 music instruments (some effects use them too), 2 music, 3 effects of the stage. Sequences pick the tone bank with controller 32.

Music (sequence bank 2; named in a sound test in DIRECTOR.PPB): 0 stage start, 1 stage clear, 2 the player dies, 3 first section of the stage, 4 second section. The game starts number 3 + (section & 1).

Sound numbers (0x06007D02): 0-5 music, table 0x0600EF44; 0x100 up, table 0x0600EF74; 0x200 up, table 0x0600F0F4. 8 bytes each: `u16` bank, sequence, priority.

The tempo list's ticks added up are the exact length of a looping sequence. All 22 of them end there: a good check for a converter.

Sequence: `u16` ticks per beat, tempo count, offset of the events, offset of the tempo loop; then tempos (`u32` ticks, `u32` microseconds per beat). Events:

| Byte | Meaning |
|---|---|
| 0x00-0x7F | Note: channel in bits 0-4, then key, velocity, length, time. Bit 6 adds 256 to the length, bit 5 to the time |
| 0x81 | Play earlier events again: `u16` offset, `u8` count. The commands 0x88-0x8F do not count, they belong to the event after them |
| 0x82 | Loop point (first = start, second = end), with its time |
| 0x83 | End |
| 0x88-0x8B; 0x8C-0x8F | Add 0x200, 0x800, 0x1000, 0x2000 to the next length; 0x100, 0x200, 0x800, 0x1000 to the next time |
| 0xBx, 0xCx, 0xEx | Controller, program, pitch bend (one byte, 64 = middle), each with its time |

The time of an event is how long to wait before it, since the event before (as in MIDI), although it is written behind the event. With the time taken as the wait after the event everything is one event too early: then about 1950 notes of the music are double, the same key twice at once. None is, this way.

LibSnd has no channels: letting a key go stops all voices of the tune with this key and program, and bend, volume and side go to all voices of the program. Many effects play one instrument on two to five channels. So make_ps1_sound.py (`share`) gives such a channel keys of its own in the program, with a bend that never changes put into their pitch, or a copy of the program if its bend, volume or side moves. A note begins without bend in LibSnd, so the bend is sent again after it. A sample that is played more than two octaves up has a second version with half of the samples, only for those keys: played low it whistles.

Tone bank: `u16` offsets of the mixer, velocity curves (10 bytes each), pitch envelopes and vibratos, then of the voices. Voice: `u8` bend range, volume, layers - 1 (0xFF = empty), volume bias; then 32 bytes per layer: low key, high key, sound chip registers 0x00-0x15, output level and pan, base key, fine tuning (1/256 semitone), two FM sources (numbers of layers in the same voice), velocity curve, pitch envelope, vibrato.

Mixer: 18 bytes, one for each output of the effect processor: level (bits 7-5) and side (bits 4-0). Only two are in use: 0xEF = full, left, 0xFF = full, right. Register 0x14 of a layer has the level it is sent to the effects with (bits 0-2, steps of 6 dB, 0 = not at all). The sound effects of bank 3 are never sent.

Effect program (type 2, 1344 bytes): 32 bytes name ("Level 2 DSP.EXB"), 32 bytes with the size of the memory, 64 coefficients, 64 delays, 128 steps of 8 bytes. All stages have the same 22 steps, a stereo echo with different numbers:

    in = input * c5
    left = memory, 7938 samples ago (180 ms); right = 11263 samples ago (255 ms). Stage 5: 7166 and 9878
    each one through a low-pass: 0.41 * two neighbours + 0.18 * its last output
    memory = in + c9 * (both), c9 = 0.25
    output left = (left * c10 + in * c11) * c12, right the same with c13

On the PS1 (SOUND.C, EchoSet) the reverb unit does the same with its own registers: two delay lines of 255 ms, 22 KB of sound memory. The level is one per stage, chosen by make_ps1_sound.py for the notes of its music.

Tone layers that use FM (SCSP modulation level of 5 or more):

| Bank 1 of | FM layers | Voices affected |
|---|---|---|
| Stage 1, Stage 9, Kazuma | 3-4 | 1 |
| Stage 5 | 8 | 3 |
| Stages 2, 6, 7 | 20-22 | 7 |
| Stages 3, 4, 8 | 0 | 0 |

Bank 2 also holds one FM voice of 4 layers. The effect banks (3) hold 8-bit samples and no FM.

## Sprites

No 3D models have turned up: everything decoded so far is pre-drawn 2D art.

- `.SPR` loads at VDP1 VRAM + 0x4740. Textures are raw, 4 bits per pixel or 8 (some limited to 128 colours); width is a multiple of 8
- Texture table: `u32` count, then 8 bytes each: `u16` offset / 32, `u16` size / 32, `u16` colour mode (0 = 16 colours, 24 = 128, 32 = 256), `u8` width / 8, `u8` height
- `0x06006E08` registers a texture, `0x06005C30` loads a palette, `0x06005C8C` loads one with an RGB offset (night tint in stage 7)

| Table | Contents |
|---|---|
| 0x060A92A0 | Enemy numbers per stage: 5 slots of `u16`, stages in setup-routine order |
| 0x060A920C | Loader routine for each enemy number |
| 0x060A9158, 0x060A916C | Each slot's VRAM base and palette bank |
| 0x060A93A0 | Frame bank and animation table for each enemy number |
| 0x060D2FF8 | Stage-object texture table for each stage; loaded at .SPR + 0x8000 |
| 0x060CB190 | Player textures: 507 entries of `u32` offset in SHOU.CHR, `u16` width, `u16` height (16 are blank) |
| 0x060A5314, 0x060CA690 | Player frame bank (534 frames) and animation table (81) |
| 0x060CC168 | Player palette, 256 colours, loaded at colour 0x400 |

- Frame bank: `u16` offsets to frames. Frame: `u16` part count, then 8 bytes per part: `u16` texture, `s16` x, `s16` y, `u16` flip bits. x and y are added to the object position
- Animation: `u16` frame, `u16` duration in 60ths of a second. The European version converts with `(d * 0xD5 + 0x80) >> 8`, so it was timed for 50 Hz. 0xFFFF = forever. Commands: 0xFFxx end, 0xFExx go to step, 0xFDxx set the low 4 flags, 0xFCxx add flags, 0xFBxx the step to skip to when flag 0x80 is set (such as the pictures of stopping after a run; they come after the go-to), 0xFAxx play sound. In a frame number, 0x8000 = this picture does its own moving, 0x4000 = the player may turn during it
- `convert_sprites.py` runs the game's own loader routines in a small SH-2 interpreter (`sh2.py`) and records what they register
- Koryu, Ukyou, Hannya and Kazuma swap texture sets between phases; the frame ranges for each phase were assigned by checking the assembled frames

## Ground

Each 16 x 16 map cell has an attribute word: bits 0-3 pick which 8 x 8 quarters are solid, bits 4-6 the kind of ground (table at 0x060CA7E4):

| Kind | Bits | Stops |
|---|---|---|
| 0 | 0x1F | All sides; can be hung from |
| 1 | 0x12 | Floor only; can be hung from |
| 2 | 0x02 | Floor only (thin: down + jump drops through) |
| 3 | 0x10 | Nothing; can be hung from |
| 4 | 0x2F | All sides; hurts |
| 5 | 0x0F | All sides |

Bits: 1 roof, 2 floor, 4 wall on the left, 8 wall on the right, 0x10 bars, 0x20 hurts.

## Player movement

Player record at 0x060EA404: +2 flags, +6 state (also the animation number), +8 x, +0xC y, +0x10 touching, +0x1A ticks in the air, +0x30 x speed, +0x34 y speed (up is positive), +0x58 animation. Main routines: 0x06042918 think, 0x06042E6E states, 0x06040DE8 steer, 0x060450EC move and collide, 0x06044704 camera.

16.16 fixed point, pixels per tick, 50 ticks a second:

| | Value | Pixels |
|---|---|---|
| Walk | 0x2B200 | 2.7 |
| Run; in the air | 0x43280; 0x34C40 | 4.2; 3.3 |
| Guard walk; crawl | 0x21940; 0x0E640 | 2.1; 0.9 |
| Jump, running; standing | 0x73200; 0x69880 | 7.2; 6.6 |
| Somersault; wall jump up; sideways | 0x94000; 0x5FF00; 0x39900 | 9.3; 6.0; 3.6 |
| Gravity; fastest fall | 0x06F00; 0x80000 | 0.43; 8 |

Holding jump keeps the speed for up to 10 ticks. The somersault needs a vertical speed under 2. A second press within 13 ticks runs. A jump pressed up to 7 ticks before landing counts.

Flag 0x10 at +4 makes the game hold right by itself (0x060463E4). Stage 1-1 sets it at x 13152, and ends in the area (13272, 416)-(13312, 480).

Two ticks in a row stuck between two things (touch bit 0x400) kill him. So does falling 736 pixels below the top of the view.

## Hit areas

After the parts of each frame in a frame bank: 10 bytes per area, `u16` kind, `s16` x0, y0, x1, y1, ended by 0xFFFF. Kinds: 0 body, 1 guard, 2 weapon, 3 weak spot. Mirrored with the sprite. Test routine: 0x06048EC4; the middle of the shared part is where the spark goes.

- A sword hits when its weapon area touches a body or weak area: 2 damage to an enemy, 1 to the player. A shuriken does 1
- A guard only counts when the two face each other
- A shuriken that meets the weapon area of an attacking player turns around
- Player: 8 / 6 / 4 health on the three difficulties (0x06014448), 20 shurikens, 80 ticks of safety after a hit
- The sword stops at walls (0x060459A8)

## Enemies

- Places: 0x060D11E4, one list per stage (setup-routine order), 8 bytes each: `u16` kind, `s16` x, `s16` y, `u8` way, `u8` item (255 = none), ended by 0xFFFF. Kinds from 0x1000 up are objects. Stage 1-1 has 32 ninjas and 6 fighters
- Record: 120 bytes, 192 of them at 0x060EC7AC, same layout as the player's. Routine for each kind: 0x060A9178
- Kind 1, ninja (0x0608FC78). Way 0 waits, 2 hides and attacks three times, 4 and 10 drop from above, 7 leads a squad of four (way 8) that throws in turn. 2, 4 and 10 come back
- Kind 3, fighter (0x0609E330): 3 health, plans by distance, jumps away from a sword swung nearby
- Kind 4, staff fighter (0x06067406): 2 health. Way 0 leaps, way 1 thrusts. In 1-1 he only comes out of the doors
- Ninja way 12 (0x0608F668) hides on a boat and leaps when the player is within 192 pixels
- Speed of enemy shurikens: 0x060C0944, one per stage
- Random numbers (0x0602DDF6): seed = seed * 5 + 0x3573
- Shurikens and sparks use the shared textures with frame banks 0x060ACC08 and 0x060ACDE6

Stage 7-1 adds:

- Ninja way 5 (0x0608E4C6): waits 100 pixels below the stage, leaps up through the bridge when the player is within 250 pixels
- Ninja way 6 (0x0608E9A0): 2 health, colours 2 and 3 of the set; throws every 150 ticks, and jumps from every second shuriken
- Kind 2, swordsman (0x060963DA): 2 health. Walks, leaps from 120 pixels. Way 1 waits in the trees and drops down within 236 pixels
- Kind 15, swordsman B (0x0606FFF4): 2 health. Way 0 runs, leaps from 200 pixels, takes 2 health. Way 1 walks, leaps from 240, takes 1, colours 2
- The sum for a leap is 0x06097200, shared with the staff fighter: slowest and fastest start, and how far above the player it goes

Stage 7-2 adds (checked the same way):

- Kind 24, the Hannya (0x060A01D2): 15 / 20 / 25 health. States: 0 comes, 1 floats, 2 throws two horns, 3 ends that, 4 spins and flies, 5 turns, 6 fire, 7 dies. Only hit area 3, the mouth, can be hurt; area 1 stops the sword from both sides. What he does next: 0x060C6260 (does he act at all), 0x060C6280 (2, 3 or 4). Way 1 = smoke, way 2 = a bit of him
- His weapons are flying weapons 16 (0x060A1614, a pillar of fire: six columns 75 pixels apart, none below him) and 17 (0x060A143C, a horn that explodes)
- Colours: 256 at 0x060E89D4, at 0x060E8BD4 when he comes and dies, at 0x060E8DD4 in the dark. They fade by one step of 32 a tick. The last two rows of 16 belong to the smoke and the fire
- Frames 0-42, 64 and 86-95 use the first texture set, the others HANNYA2.PBC. On the PS1 both fit in video memory together

Stage 2-1 adds (checked the same way):

- Ninja way 9 (0x060922A8): like way 0, but when the player is within 96 x 80 pixels he jumps to another floor one time in three, and can fall through floors back to his own. All ninjas in this stage throw after 33 ticks, not 50
- Kind 35, green ninja (0x0609542A): 1 health. Waits until the player is at his place, comes in from the left edge, and calls a second one from the right. Table of what the two carry: 0x060C1BAE
- Kind 34, flying head (0x0608C16C): 2 health, bite 2. Appears within 160 pixels, spits fire (flying weapon 40, no guard), comes back after 400 ticks. Way 1 and 2 are the four flames that circle it at 32 pixels
- Kind 33, Sakyou (0x06089F10): 15 / 18 / 21 health (0x060BF758). States: 0 comes, 2 decides, 3 throws, 4 jumps and throws pairs, 5 and 13 whirlwind, 8 hurt, 14 jumps over a shuriken, 16 leaps away and throws seven, 6 and 7 dies. Random numbers of his own at 0x060F83DC. Flying weapons 38 (blade) and 39 (smoke)

## Objects of stage 7-1

Frame bank 0x060AC138, animations 0x060D2B1C. The textures have 256 colours: palette number 0 is the nearest layer's palette, 32 the furthest layer's.

| Kind | Object |
|---|---|
| 0x1016 | Cloud, half see-through, drifts to the left |
| 0x1017 | Stone lantern: the sword cuts the top off, it slides, falls, rolls and goes out |
| 0x1018 | Hill with the burning sign, a quarter of the camera's speed |
| 0x1019 | Gate, solid, also for the player's shurikens. He can jump off it like off a wall |
| 0x101A | Bamboo, way 1 lower half, way 2 upper half. Only an air slash reaches it |

Script 0x0606E4C4: the furthest layer's palette is 0x060DBBF8 on three of four ticks and 0x060DB9F8 on the fourth. The layer has bands of lines: 56 with 1/32 of the camera's speed, 48 that drift (0x1000 a tick, plus 1/16), 192 with 1/4. The player runs by himself from x 10050; the stage ends in (10133, 0)-(10213, 512). With starting point 1 or 2 the camera stays right of 1984 or 6352 once he has passed x 2304 or 6656. The first time he comes in from y 224 with a somersault (variable 0x06025300).

## Objects of stage 1-1

Handlers: table 0x060AC908 from kind 0x1000. Frame bank 0x060A94E8, animations 0x060D1C88. Palette numbers index the stage's 768 colours.

| Kind | Object | Palette |
|---|---|---|
| 0x1000 | Sign, way 0-2; the sword cuts it in two | 30, 31 |
| 0x1001 | Van: seven list entries in a row, breaks bit by bit | 45 |
| 0x1002 | Crate: four tiles 0x3F8-0x3FE in the map while it lies still; falls when nothing is below | 12 |
| 0x1003 | Door: opens once when the player is near, a staff fighter comes out | 13 + (way & 3) |
| 0x1004 | Boat. Way bit 0 = with a roof, bit 4 = a ninja (way 12) is on it | 46, 47 |
| 0x1005, 0x1006 | Glittering water, splash | 29 |

Moving things push the player with 0x0606022C and enemies with 0x0604BE6C.

Items (0x06062858): 0 one shuriken, 1 five, 2 some health (4 / 3 / 2 by difficulty), 3 all health, 4 one of ten for an extra life, 5 the player's own magic (another item instead if he has one: 0, 0, 1 or 4), 6 BISYAMON, 7 shield, 8 bomb. They stay 10 seconds. An enemy's or object's item is the last byte of its list entry; a squad leader's number picks a row at 0x060C09B8.

Starting points: 0x060A8E7C, four per stage; the areas that turn on the 2nd to 4th: 0x060A8F9C. In 1-1 the camera no longer goes left of 8384 once past it (0x0606C6FE, which also moves the clouds).

## Objects of stage 1-2

One room, x 16 to 480, y 224 to 511. He begins in (175, 480). No goal area: it ends with the boss. Layer 0 is the floor and the pillars (priority 4, behind the sprites), layer 1 the wall (2; 76/256 of the camera's way sideways, all of it up and down), layer 2 is empty.

Script 0x0606C7E8: the light. It fills a table of colour offsets, one for each line of the screen (0x0601ABFC, 16 bytes each, three values). Line n gets (camera's top - 224) / 2 + n / 8 - 60, for everything on the screen: the higher up, the darker. On the PS1 (HallDark) that is one rectangle from dark to less dark which is taken away, behind the status display.

Frame bank 0x060A9946, animations 0x060D1E14 (9), in layer 0's colours.

| Kind | Object |
|---|---|
| 0x1007 | Candle with its smoke on the wall, 0x0604CCD4, 2 of them. Moves with layer 1. On every second tick its light over it |
| 0x1008 | Lamp on the floor, 0x0604CEBC, 4 of them. One slash (not kinds 4 and 5) and the flame is gone, the top flies off for 48 ticks, turning |

- Kind 6, Koryu (0x0606A2A4, start 0x0606B2F2, loader 0x0606A190). Frame bank 0x060AF36C, animations 0x060DA9A0 (17), 256 colours from 0x060DA2C4 and 16 for the fire from 0x060DA4C4. Health 30, 35 or 40 (0x060B0FFC). The loader already takes the player's control away; he gets it back when the stone is broken (state 8)
- KORYU1.PBC is loaded near the end of state 8, KORYU2.PBC when he dies. The stone (pictures 161 to 173) belongs to the first set. On the PS1 all three are in video memory together
- What he does next is +0x48, how often it still comes +0x4A. Within 96 pixels the five attacks come one after another (+0x54): 3 charges, 7 or 16 fire, 5 chain, 7 or 16 fire, 4 leaps. 0x060F4E50 changes every time: 16 is the quicker fire. Up to 192 pixels away he walks (2) or steps (1), further away he leaps. When the hero is more than 80 pixels higher and within 100 he kicks (6)
- After a hit (state 9, he slides back): from 1 and 4 he breathes fire, from fire he charges, after the kick nothing, else he kicks
- The fire is flying weapon 2 (0x06069CEC): 2 damage, neither guard nor sword stops it, and it goes out when he is hit. It is shown in four sizes, one tick each. Before it he gets redder, by 2 of 31 a tick (0x06005C8C)
- Flying weapon 3 (0x06069FF0) is the broken stone. He waits until it is gone
- His end: state 10, he breathes fire upwards and burns; or 14, with blood (animation 13, the fire's colours made red), if the last hit was one of the slashes 0 to 3. Then the screen fades for 128 ticks

## Objects of stage 8-1

10240 x 3072 pixels, but only the first column is that high: a shaft from y 3040 up to about 500, then to the right with 512 lines. Starting points (114, 3040), (373, 480), (3429, 360), (7364, 352). From x 10096 he runs by himself, the end is x 10192 to 10496 (0x060460E8). He can jump out of the top. Layer 0 is the rock (priority 4), layer 2 the hills behind it (2; 160/256 both ways), layer 1 the sky (1; 64/256 up and down). The sky is 512 pixels wide and goes around. It has four bands: 32, 112 and 32 lines that drift by 0x8000, 0x4000 and 0x2000 a tick and move with 64/256 of the camera's way, then the mountains, 32/256.

Script 0x0606E650 (setup 0x060481D4). It also goes on while he uses his magic.

- Out of the shaft (y < 481, x 208 to 304) he runs by himself until x 384. The lower end of the picture (0x060EA774) goes from 592 up to 512, 4 pixels a tick
- From x 368 the left limit is 245, from x 7360 it is 7204. There 0x060EA6AC and 0x060EA6B0, where he may be on the screen up and down, change from 110 and 170 to 192 and 208
- The light uses the table with one offset for each line, as in 1-2. In the shaft: minus (camera's top / 64) minus (line / 32). Outside: haze, plus 2 for every line of the stage below 0x060F4E8A, which goes from 512 to 432 and then up and down a little (1 every 8 ticks, 8 times each way)

Frame bank 0x060AC4F2, animations 0x060D2BCC (5), layer 0's colours.

| Kind | Object |
|---|---|
| 0x1045 | The cave at the end, 0x0605D1F0. Way 1 is the half in front of him |
| 0x1046 | Ledge, 0x0605D36C, solid, 208 or so pixels high. Way & 1 = the other picture. Way & 2: it falls when he stands on it, 0x1330 faster every tick up to 0x4CC00, and he goes along. Shurikens and grenades stop there |
| 0x1047 | Stone, 0x0605D62C: any slash, or his magic, and the item is there. Shurikens fly past |
| 0x1048 | Falling rock, 0x0605D8EC: waits 0 to 28 ticks, 1 damage. Breaks on the ground, on him, or by a slash (not kinds 4 and 5). The picture shakes while there is one |
| 0x1049 | Four bits of rock, 0x0605DCBC. They bounce once |

- Kind 11, hawk (0x060A2B6E, start 0x060A2A00). Frame bank 0x060C7018, animations 0x060E9DB0 (14), colours 0x060E9AC8 and 0x060E9AE8. Health 1, 300 points. What it does is +0x4E: 0 thinks, 1 dives, 2 circles, 3 sits in the air or turns, 4 is hit, 5 dies, 6 flies past far behind, 7 is gone, 8 gets slower. Speed +0x4A (256 = 1 pixel), angle +0x54, where to +0x4C and +0x50
- In 6 its x is one of layer 2 (0x060EA738, from the tick before), it flies 3 pixels a tick from one side to the other, and nothing can hit it. It dives if he is 80 to 399 pixels below it and 16 to 399 away. After its death it comes back when its place is more than 512 pixels from the middle of the screen, without an item
- Flying weapon 9 (0x060A3D48) are three feathers, 8 ways to fall
- Kind 10, man with a ball on a chain (0x060A1DB0, start 0x060A1CD8). Frame bank 0x060C6370, animations 0x060E9728 (13), six palettes from 0x060E9508: his own, blood, and four that get redder. Health 5, 800 points, 2 damage, never moves. +0x4E: 1 hits the ground, 2 swings the ball, 3 is hit, 4 dies, 5 is angry (state 10 four times)
- Within 96 pixels he swings, up to 320 he hits the ground: two or three rocks at x - 64, - 128 and - 192 from him, whichever way he looks, 64 lines above the stage
- An error in the original: when he swings, the bits of rock get his x plus the stack pointer, so they are 1536 pixels to the right and nobody sees them. Kept
- Kind 36, the ninja with grenades of 5-1, is here without carts

## Stage 8-2 and the robot

One room, 400 x 336 pixels, with nothing but the robot. The script (0x0606E944) is empty. Layer 0 is the rock at the roof and the floor (priority 6, in front of him), layer 1 the wall of the cave (2; 109/102 of 256), layer 2 the steel frame and the floor (4). He stands on layer 2 (0x060EA79A = 2). Frame bank 0x060AC634, animations 0x060D2C64 (6): three sizes of rock, three bits. Layer 0's colours.

Kind 23, routine 0x06076242, start 0x06076DF4. Frame bank 0x060B5E80, animations 0x060DF3F4 (40). Health 35, 40, 45 (0x060B7A40). Starts at (296, 304). Only the head has an area for hits, a guard helps the rest from both sides, and bit 0x8000 of +18 makes shurikens bounce and his touch hurt (1).

Colours: ten sets of 16 from 0x060DEF68, from dark to the usual one (8), and 9 with a white eye. The set fades to the one in +0x48, 4 of 256 a tick, or 1 while he comes and goes. The eye blinks every 4 ticks between 8 and 9. After a hit all colours are white, and back, by turns of 2 ticks, for 12 ticks. The ball uses the same colours minus (56, 32, 32) when he looks left. Others: beam 0x060DF0C8, dust 0x060DF0E8, current 0x060DF0A8, smoke 0x060DF108, sparks 0x060DF128.

He is put together from parts, 16 bytes each: x, y, angle, animation, depth. Now 0x060F6A88, a tick before 0x060F69E8, where they go 0x060F6B28. Which part it hangs from: 0x060F6BC8, how far away: 0x060F6BDC and 0x060F6C04, how many: 0x060F6C2C, ticks left: 0x060F69E4. In a pose a part turns the shorter way around, the rest of the angle / the ticks left. 0x060784C2 sets a pose, 0x06079D18 hangs one part on another, 0x06079DCC has the places for the states where the legs move.

| State | What he does |
|---|---|
| 0 | Stands. 25 ticks, then the next plan (0x060783F0). With mode 4 he aims (20 ticks), waits 4, fires, waits until the beam is gone, lowers the gun, 1 to 5 times. Plan 0x1001: at the player, 0x1003: at the roof above him |
| 1, 2 | Turns left, right |
| 9, 10, 11 | Goes down, walks 3.75 pixels a tick to the other side of the screen, gets up. Leaves eight images behind, one every 4 ticks |
| 15, 16 | Lifts the ball, and the bar grows from 1 to 10 (0x2660 a tick) |
| 17 | Current in the bar (weapon 23). Runs after the player with 1.8 until he is nearer than 80 |
| 36, 37 | The ball swings down on that side, faster by a quarter each tick, until angle 157 or -29: nine bits of rock, the picture shakes, 50 ticks back up. Then 17 again, 1 to 5 times |
| 18, 19 | The bar gets shorter, he stands up |
| 38 | Broken: an explosion every 10 ticks, dark and bright every 30, for 240 ticks |
| 25 | Seven parts, 25 poses (0x060B7A46), 17 sparks (0x060B7BD8), in the end 36 explosions (0x060B7C80) |
| 39 | Gone, 60 ticks, stage clear |

On the left he only walks or uses the ball, on the right he walks or fires. Not the same twice, except walking.

- Weapon 22, beam (0x06076F80): 8 pixels long for 25 ticks, then 14 more every tick. 2 damage along the whole line, no guard. At the roof 5 to 7 rocks fall, at the floor there are seven bits of rock. With +16 = 1 it is only the flash
- Weapon 21, the ball (0x0607768C): 1 damage, a guard helps. An error in the original: +0x4E is the place in the list of the last beam or of the ball, so after his first shot the ball gets no weapon and can not hurt. What gets that place later is moved to the ball, the player's shuriken too. The first is kept, the second is not
- Weapon 23, the current (0x060777A4): a line of 94 pixels, 2 damage
- Weapon 8, falling rock (0x0605E0A4): waits 0 to 6 ticks, then 0x6F00 faster every tick up to 12 pixels. 1 damage. It breaks on him, on his sword, and on the ground below line 256
- If a beam goes straight up, the original looks at its height only and not at its x, so it hits him anywhere. Kept
- Object 0x103C, bit of rock (0x0605E3CE)

## Objects of stage 9-1

12288 x 1024 pixels. Layer 0 is the ground (priority 4), layer 1 the wall of the tunnel (2; 96/256 of the camera's way sideways, all of it up and down, 512 x 512 pixels, goes around both ways). Layer 2 has priority 0 and is never seen, it holds a copy of the capsule. Starting points (82, 768) and (5216, 768), the second one in (5120, 0)-(5248, 1024). It ends in (12224, 0)-(12288, 192), and from x 12176, above y 164, he runs by himself.

Script 0x0606E95C, also while he uses his magic: colour 190 is red with 31, 24, 16, 8 of 31 by turns, a tick each. Below y 776 he can not look down. He is held at 200 to 208 pixels from the top below y 704, at 100 to 108 above it, 3 pixels a tick.

Frame bank 0x060AC7D4, animations 0x060D2C90 (3), layer 0's colours.

| Kind | Object |
|---|---|
| 0x1035 | Post, 0x0605E7E0, solid. A dive slash, or landing within 48 pixels, sends it down 32 pixels, 1 a tick, 64 at most. After 133 ticks it comes up 32, and so on |
| 0x1036 | Can, 0x0605EB50: any slash, and the item is there. Shurikens fly past, and his magic does nothing to it |
| 0x1050 | The word Jump, 0x0605ECD0 |

Enemy 25, routine 0x0609F4B8, start in it, loader 0x0609F468. Frame bank 0x060C5424, animations 0x060E85BC (2), 256 colours from 0x060E7198. The way says what it is:

| Way | What |
|---|---|
| 0 | A capsule, 3.75 pixels a tick to the left. Solid, he can ride on it. If its weapon area, the front, touches him it becomes way 12 |
| 12 | It fades for 16 ticks, the picture shakes. Eleven explosions (flying weapon 35, 0x0609FF7A) begin after 1, 8 or 16 ticks, each with 10 damage; he loses 10 of 30, as he is safe for a while after the first |
| 1, 2 | A place where they start. He must come from the left (within 32 pixels) and pass it (within 16): then one comes every 256 ticks, 416 pixels to the right of the place, or 704 for way 2, as long as he is between 64 pixels left and 128 right of it |
| 4, 5 | The same, every 128 ticks, from 256 pixels left on. For way 5 there is no limit to the right |
| 3 | The same every 128 ticks. He must come within 208 to 192 pixels, and then be within 128, above y 585 |
| 13 | One of them, for the colours. On every second tick those of the capsules go by one step of 32 from 0x060E7198 to 0x060E7398, and back. While a capsule is still to the right of the screen (0x060F8478) the first 128 of layer 1 are one of 16 sets at 0x060E7598, a new one every 2 ticks: the red lights that run |

- In this stage one tick between two solid things kills him (0x06042A2C), elsewhere it takes two
- Ninjas do not jump here, not over a shuriken either (0x060931C0, 0x060937C8)

## Stage 9-2: Kazuma

One room, 400 x 225 pixels. Sho starts at (64, 192), Kazuma at (288, 192). No goal: when he is dead the screen gets white, 2 of 256 a tick. Layer 0 is the room (priority 4), layer 1 the far wall (2, fixed), layer 2 the bird (2, 4 while it is there): three pictures at x -40, 472, -40 and y 320, 326, 834, for 10, 12, 14 and 8 ticks in the order 0, 1, 2, 1, half see-through. Its lines wave, 2 pixels, 32 lines.

Script 0x0606EA6A:

- Layer 0's colours go to 0x060DBDF8 and back, one step of 32 on every second tick
- Colours 235-237, 238-239, 240-244, 245-249, 250-251 and 252-255 of layer 1 change places every 16 ticks
- In the first 20 of every 200 - 30 x spirits ticks there are explosions (0x104D) somewhere on the screen, and it shakes
- The music is number 3 of KAZUMA.SND

Enemy 31, routine 0x0607E8E8, start 0x06080704, his plans 0x06080CA0. Frame bank 0x060BA6B8, animations 0x060E1B40 (36). 768 health. A hit frees a spirit (0x104C) of the next colour, for 150 ticks. A new colour comes when Sho has taken the last one and 4, 6 or 8 health more are gone (by the difficulty; only 1 for the third and the fifth). Spirits: 0x060F7C24 how many, 0x060F2414 which. In this stage there is no health bar, the spirits stand at (56 + 16 n, 32).

| Plan | What |
|---|---|
| 0-35 | The animation with this number |
| 1000 | He waits 50 ticks at the beginning |
| 1001-1004 | Three slashes, a leap up |
| 1005 | Dash |
| 1006, 1007 | Leaps over 143 or 263 pixels |
| 1008 | Leap with eight blades (flying weapon 24, 0x06080908) |
| 1009, 1010 | He beats shurikens away, he pounces |
| 1011-1014 | He runs, until 60, 60, 80 or 120 pixels |
| 1015 | Power 1: he rushes through the room three times |
| 1016 | Power 2, the bird: four big feathers (weapon 27, 0x06082BA8) that swing on a line of 320 pixels |
| 1017 | Power 3, the dragon (weapon 28, 0x06083470): a head that remembers its last 140 places and 32 pieces, each 4 ticks behind the one before. Three times through the room |

He uses a power when he may (random, or once after each new colour), and nothing hurts him meanwhile. Which one: 0x4E in his record, under 3 the first, 3 and 4 the second, 5 to 7 the third.

- An odd thing in the original: the small feathers should swing between two angles, but the test compares without a sign and misses the lower one, so they go around. The port does the same
- 0x104E and 0x104F are bits that fall off the bird and the dragon

NYORAI, magic 6, steps 0x06064260 and 0x060659DE, 23 of them, 2308 ticks in all: the spirits fly to Sho, the sky comes, the statue grows, its ring with 14 beads, then green, yellow, red, purple, blue and white light while the beads turn faster. At its end Kazuma has no health left, whatever he had.

## Objects of stage 7-2

Frame bank 0x060AC338, animations 0x060D2B74, 4-bit textures.

| Kind | Object | Palette |
|---|---|---|
| 0x1031 | Bamboo pipe, tips over every 900 ticks and knocks | 32 |
| 0x1032 | Stone lantern: the sword cuts the top off | 35, light 36, dark 37 |
| 0x1033 | Cloud, does not move with the camera | 33 |
| 0x1034 | Way 0 lets four leaves go every 32-63 ticks, way 1 is a leaf | 34 |

Script 0x0606E620: 32 lines of the middle layer, from line 80, drift by 0x2000 a tick.

## Objects of stage 2-1

Frame bank 0x060A9B9A, animations 0x060D1F9C, 256 colours: the nearest layer's palette. 1024 x 4608 pixels, climbed from the bottom.

| Kind | Object |
|---|---|
| 0x1009 | Leaves on a branch, way & 7 = one of 7, + 8 = mirrored. They sway when the player walks through, and the sword cuts single leaves off |
| 0x100A, 0x100B | Grass |
| 0x100C | Gate. Way 1 closes at the 2nd starting point, way 2 at the 3rd: 64 pixels, 8 a tick. The camera's lower end (0x060EA774) goes to 2628 or 580 and up with it. Crushes kind 35 |
| 0x100D | Dead branch: thin, can be hung from. Breaks 64 ticks after he stands on it |
| 0x800A-0x800C | GO with an arrow, 3 kinds. Kinds from 0x8000 are effects (kind - 0x8000), not objects |

Script 0x0606C836: leaves on the wind while the view is below y 767; other music (number 5, the third section's) from y < 544 and x > 299, and from then on he can jump out of the top of the screen; SAKYOU.PBC is loaded at y < 480 and x > 176; Sakyou comes when the view is above y 300 and right of x 521. Then the camera can not go left, right or up (0x060EA788 bits 2, 1, 8). The stage ends in (914, 463)-(962, 487). Movies before it: DEMO_1, STGSTRT2 (table 0x060436CE in DIRECTOR.PPB, one row for each two sections).

## Objects of stage 2-2

Frame bank 0x060A9F22, animations 0x060D2050 (14), 256 colours: the middle layer's palette, for the leaves the furthest layer's. No script. The player stands on layer 1, not layer 0: the number in 0x060EA79A picks the layer for the ground. He can jump out of the top of the screen.

| Kind | Object |
|---|---|
| 0x100E | Birds. Way 0 sends a flock (way 1) after 60 ticks, then every 2500; way 2 fly up from below after a beam |
| 0x100F | Leaves. Way 0 lets some fall (way 1) after 60 ticks, then every 200 |
| 0x1010, 0x1011 | The stone heads: 12 health, hurt by sword, magic and shurikens, flash 10 ticks after a hit. First beam after 100 and 133 ticks, then lists at 0x060AA20C and 0x060AA21A. The last one to break lets Ukyou come 50 ticks later (0x060F69DC, 0x060F69DE). 1000 points each |
| 0x1012 | Beam: aimed at the player, angle 150 to 234, grows 0x7320 / 65536 x 16 pixels a tick, after 10 ticks the other end follows with 9.5 pixels a tick. 1 damage, again after 15 ticks. Way 1: where it touched the floor, 40 x 30 pixels burn for 25 ticks |

Ukyou, kind 21, routine 0x06071EB4: 15 / 20 / 25 health. Attack by distance (24, 48, 80, 120, 144 pixels) and random number: 0x060733EC. Gets out of the way: 0x06073CD6. New state: 0x060736C4. The arcs of his swords are flying weapon 15 (0x06073074): which picture goes with which step of his animation is at 0x060B49A8. The smoke at his death is weapon 14. The images behind him: 0x06049C18, one every fourth tick, eight at most. The stage ends with a fade of 128 ticks.

## Objects of stage 3-1

Frame bank 0x060AA226, animations 0x060D24F0 (19), 8-bit pictures with the layers' colours: pistons bank 0 (layer 0), dinosaur's head bank 16 (the last 64 of layer 1's), tubes and glass bank 32 (layer 2's). Sprite priorities: usual 2, tubes 3, head and pistons 6, against layers 2, 2, 4 and front tiles 3.

| Kind | Object |
|---|---|
| 0x1021 | Glass tube. Low 3 bits of the way: 0 glass, 1 stands (adds the glass 32 and the top 96 pixels higher), 2 top, 3 hangs (adds 97 and 96 pixels lower), 4 its lower end, 5 and 6 only the holder. +8 = a creature inside, +16 = it breaks out when the player is within 160 pixels. Breaking: 17 bits of 0x1024 (places at 0x060AA520), the end flies off |
| 0x1022 | The dinosaur's head: 6 health, bites with picture 14-17, roars 28 ticks after a hit. Only the script (state 0x060F4E9A = 1, 2, 3, 6, 8) lets him fight |
| 0x1023 | Piston, 120 x 32 pixels: 76 pixels in and out at 2.1 a tick, waits 25 ticks out and 50 in. Ways 0, 4, 2, 6 from the bottom up; odd = the fixed end |

He can jump out of the top of the screen, as in 7-1 and 2-2 (0x060EA778 = 0x7FFF, otherwise 24).

Script 0x0606CAF8. The neck is layer 2 (rate 0), moved with 0x060EA748 / 0x060EA74C. He comes at (1407, 735) and (4543, 737): places at 0x060B1274, where he starts at 0x060B1284. States: 1-3 sway, 4 falls, 5 and 7 draw back after a hit, 6 and 8 lunge across the screen with 40 ticks between. The camera is locked meanwhile. Lights: layer 1 has three white flashes and a dark time (0x060B1250, colours 0x060DB178 and 0x060DB378), layer 2 with the tubes glows (0x060B1262, colours 0x060DB778 and 0x060DB578). The neck does not glow with the tubes: the stage's start (0x06005EAC, see Colours of the layers) gives layer 2 the colours of layer 1, whose last 64 are the head's. So neck and head always have the same colours, and both flash after a hit (0x060D2208, about 16 + 3 x each part).

Winged creature, kind 5, routine 0x06098234: 3 health, 200 points. What next: by distance (32, 80, 160, 320 pixels) at 0x06098FB0. Dodges: 0x06098E90. New state: 0x06099090.

Soldier, kind 22, routine 0x06073F74: 4 health, 300 points. Way 0 comes back after 500 ticks. Distance classes (24, 56, 72, 160 pixels) at 0x06075E60, what next at 0x06075E94. Missile = flying weapon 19 (0x06074F38), with [16] = 1 the fire behind the bazooka. It bursts into five of weapon 20 (0x060755D4): only those with [20] = 1 hurt, their hit area grows, and they break glass.

## Objects of stage 3-2

One room, 480 pixels wide, y 64 to 504. All three layers move together: 1 is the room and the ground (priority 4), 0 only the bar at y 242 and 2 only the glass, both in front of the sprites (priority 6). Script 0x0606D87A: the glass is half see-through (ratio 15 of 31) for 63 ticks, then layer 2 goes behind the others for good. Bit 0x200 of 0x060EA788 = he can not look up, while he hangs.

Frame bank 0x060AA5A8, animations 0x060D263C (9), 8-bit pictures with layer 0's colours.

| Kind | Object |
|---|---|
| 0x1013 | Plant, 14 of them in a row in front of the player, two kinds. It sways when the player or the mutant is within 16 pixels: for the mutant the animation is entered at step 10, a faster second part behind its end. A slash cuts 2 bits off, the mutant 5 when he runs unseen |
| 0x104B | Such a bit. 62 ticks |
| 0x1014 | A line that runs down a screen, and on every second tick a glow over it |
| 0x1015 | Bit of glass, 64 of them. In the list of places y is its direction, (y - 386) of 256, and the way its kind (low 2 bits) and speed. Waits 64 ticks, starts 8 to 18 steps out, gets bigger, falls |

The mutant, kind 26, routine 0x0607B068: 20 / 25 / 30 health (0x060BA610), body 3 x 6. Pictures 0x060B7E78, animations 0x060E07E4, four palettes of 16 from 0x060E02C0 (himself, spit and splash, smoke, unused).

- He begins at (243, 416) in the glass. The player can not move until he has landed
- Standing, he picks one of 12 moves with a random number 0-9, waits 16 ticks, does it. Tables: 0x060BA616, and 0x060BA666 if the player is more than 80 pixels higher or lower; ten bytes for each distance (32, 72, 160, 200, 240, 280, 320, 800 pixels)
- Moves (byte 0x4E): 1 runs unseen, then 18; 2 spits; 3 charges; 4 two leaps; 5 claws 2-3 times; 6 = 18 jumps to the bar and drops (13); 7 leaps, 1 to 3 pixels a tick by distance; 8-11 walks and strikes until the player has got past; 12 backs off
- With the player's sword out within 160 x 32 pixels he does 7 at once
- After a hit (17): 25 ticks safe, then either 3 or 19: he runs to a wall unseen, then 18
- Flag 0x8000 at 0x12: shurikens clank off him
- He dies with his head off after slash kinds 0-3 (pictures 153 and 154), otherwise he falls (animation 17). Smoke every 8 ticks, 4 bits of him every 16 (8 without his head)

Flying weapons: 42 bits of him (0x0607DC56), 43 smoke (0x0607D6E0), 44 his gas (0x0607D8A8): speeds at 0x060E085C and 0x060E087C, its direction turns from -36 to 56 of 256 in 94 ticks and it grows. Hits by a flying weapon turn the player after the shield has paid for them: if that was the last of it he turns although nothing else happens.

## Objects of stage 4-1

5120 x 1024 pixels, all three layers move together: 0 the black walls with the ground (priority 6), 1 the wooden background (4), 2 the pillars (6). So walls and pillars are in front of the sprites. Script 0x0606D94C. The view shows more of what is above the player: he is held at 160 to 208 pixels from the top, not 110 to 170. Bit 0x100 of 0x060EA788 = he can not look down, in three areas. Past (5024, 767) he runs to the end by himself.

Frame bank 0x060AA7B4, animations 0x060D2744 (19).

| Kind | Object |
|---|---|
| 0x1029 | Lantern. Slashed, the upper half flies off and the fire burns for 336 ticks |
| 0x102A | Lift. Its place is the end of the rope with the same way. Pushes the player and enemies; who can not get out is dead. When the rope is cut it falls |
| 0x102B | Rope or pole with its lift. Low 5 bits of the way: length and whether it moves. 10-15 are poles, which move faster and can not be cut. Goes down, swings, goes up, waits 40 ticks. Stops when the player is dead |
| 0x102C | Piece of the floor that fades away 104 ticks after he steps on it, and comes back when he is 192 pixels below |
| 0x102D | Wall of bars. Way + 8: comes down behind the player, and goes up again after the floor has come back. Otherwise it goes up when the enemy of kind 7 with the same way is dead, the player runs through, and it shuts behind him |
| 0x102E | Four spears. Way: 1 to the left, 2 far apart, 4 later, 8 stay away longer, 16 from above |
| 0x102F | Pair of sliding panels, two kinds. Opens within 240 x 16 pixels for 20 + 32 + 20 ticks. Way + 8 = a swordsman steps out, otherwise a staff fighter (+ 4 = the one who thrusts). 320 ticks after he is dead it can open again |
| 0x1030 | Folding screen. Way + 1 = somebody behind it, within 160 pixels |
| 0x1037 | Bit of a rope |

Everybody who steps out here begins in a state of his own, 17 for the swordsman and 19 for the staff fighter: behind everything, only turning to the player.

Being crushed takes two ticks in a row without a way out. From (2656, 416) to (3456, 752), where the poles are, one tick is enough (0x06042A54).

Enemy 7, the man with the sickle (0x06099328): 12 health, 800 points, never leaves his place. States: 0 stands 20 to 80 ticks, 1 whirls 2 to 6 times, 2 throws, 4 hurt, 5 and 6 dies, 9 whirls once, against a shuriken. After a hit, if the tick is odd, he gets angry: safe until he has whirled, and his blue is up to 18 of 31 steps higher. What he throws is flying weapon 6 (0x06099CB8).

A burning shuriken of the player that is hit back goes out: an ordinary one flies back.

## Objects of stage 4-2

One screen of 320 x 224, and no ground (0x060EA79A = -1). Only layer 1 has a picture, 320 x 224 from line 288 of its map. He can jump out of the top. Script 0x0606DA26: once the dancer has begun, every line of the picture is moved sideways by 5 pixels x sin(8 x (tick + line)) of 256, a wave of 32 lines. It takes 64 ticks to grow, and goes away over 256 ticks, 80 ticks after her death. Items that lie there sink too, by 0x2000, 0x6000 or 0x4000 a tick (x 32-96, 128-192, elsewhere).

Frame bank 0x060AAA44, animations 0x060D2858 (11), 4-bit pictures. Colours: 0x060DB978 platforms and chains (twice: number 1 is for burning ones, and goes to 0x060D2790 and back by one step of 32 a tick), 0x060DB998 flames, 0x060DB9B8 lanterns, 0x060DB9D8 their fire.

| Kind | Object |
|---|---|
| 0x1025 | Platform. Low 2 bits of the way = the column, how fast it sinks: 0x2660, 0x7320, 0x4CC0. Goes back up by 1024 pixels. He can jump through it from below and drop through, but not hang from it. Way + 4: here the dancer appears first. +72 sinks, +74 on the screen, +76 below y 200, +78 the player is on it, +80 burns (1 gets dark, 2 is dark, 3 gets its colours back) |
| 0x1026 | Chain, way & 3 = length, way >> 2 = the column's speed. Goes back up by 512 |
| 0x1027 | Flames on a platform that gets dark, drawn on every second tick |
| 0x1028 | Lantern, way & 3 = the column, way & 28 = 4 its upper half falls, 8 its fire. Goes back up by 5120 pixels and is whole again. Sword kinds 4 to 6 do not cut it |

The dancer, kind 32, routine 0x06084640: 36 / 44 / 52 health (0x060BD1A0). To touch her hurts. Her guard area covers nearly all of her and works on both sides, and bit 0x8000 of +18 makes shurikens bounce off the rest. States: 0 comes, 1 thinks, 2 leaves, 4 appears, 5 sends her soul, 6 rests, 11 hurt, 12 and 13 set fire, 14 waits, 16 and 17 become two, 18 dies, 20 falls; 19 is what is left of her, with way 2.

- What next: a random number of 0-100: up to 30 leaves, up to 60 fire, otherwise the soul, but not leaving or fire twice in a row, and no fire while a platform burns (0x06086E60). How often: 0x060BD104, 0x060BD0EE, 0x060BD124. The next platform: 0x06085B86 with the list at 0x060BD138, never the player's
- She leaves when her platform is below y 200, and then does what she wanted to do. Above y 70 she sets fire instead
- At 16 health or less she becomes two with 8 each (the first has mode 0, the second 1, in +18). The second one does what the first one does. If the first one dies the second takes its place
- Shadow: animation 3, 1.5 times as wide, in front of her on every second tick. After a hit its colours go to 0x060E2200

Flying weapon 32 (0x06085DB8), her soul: grows at her hand, flies on for 14 ticks and longer while the player is within 76 pixels, turns by 4 of 256 a tick until it points at him, then goes there and gets faster (0x3990 a tick, 4.5 + 4.5 pixels at most). The sword sends it back at 9 pixels a tick, for 4 damage; a guard stops it. Flying weapon 33 (0x06086B38), the fire: starts 34 ticks after the platform begins to get dark, burns 25 + 24 ticks.

Going down through a thin floor or platform clears touch bit 0x2000 at once (0x06041A46).

## Objects of stage 5-1

30720 x 1024 pixels. Layer 0 has the ground and the rails (priority 4, nearly all of its tiles in front of the sprites), layer 1 the rocks (2, all tiles with the front bit: that makes 3, still behind the sprites' 4), layer 2 the far wall (2). The view is y 512 to 1024, but its upper end is 0 from x 11264 to 19456. The hero is held at 160 to 168 pixels from the top and 110 to 192 from the left. He can not look down.

Script 0x0606DCF0, state 0x060F4E88: the hero waits 64 ticks at y 1104, goes up 10 ticks with 9.6 pixels a tick, and after 184 ticks the player has him. Once the first cart rolls the camera can not go left, and the stage ends 320 pixels behind the cart. From x 30512 he runs by himself; it ends in (30624, 0)-(30720, 1024).

Frame bank 0x060AACEA, animations 0x060D2934 (6). The rails are tiles without an attribute; the carts look at the tile number (0x06057E14): 1 and 0x156 level, 0x75, 0xD3, 0xF3, 0x132, 0x133, 0x152, 0x153 sloping, up to the right if mirrored.

| Kind | Object |
|---|---|
| 0x103D | Cart. Low 2 bits of the way: 0 the hero's (five in the list, one of them with way 1, which never rolls), 2 an enemy cart, 3 falls. Rolls when he lands on it. +72 speed, +76 how far it leans, +78 how many pixels its body is higher because of that, +80 the rail |
| 0x103E | Rock, three of them. A cart that comes within 80 pixels explodes with it: 5 explosions, each with 2 damage |
| 0x103F | Warning sign, 128 ticks from x 6512, 11520, 23936, 29568 (0x060AB196). It also puts 35 items into the stage (0x060AB1A0), moves the camera, and lets the hero and the enemies' shurikens go along with the cart |
| 0x1040, 0x1041 | Water at y 1016, splash |
| 0x1042 | Lamp, moves with layer 2. Way 1 makes colours 240-255 of that layer brighter and darker (0x060D2884, 0x060D28A4) |

- Speed: 3.5 pixels a tick on level rails, reached in steps of 0x11EB. Uphill -0x2FC, downhill +0x8F5 a tick. Without rails it falls. In the gap from x 11776 to 12288 it turns over
- Enemy carts start 256 pixels behind him when he passes x 2432 (ninjas, ways 0, 6, 0), 13376 (6, 6) and 22912 (four of kind 36). 5.25 pixels a tick for 60 ticks, then 3.5, and after 500 (200 in some places) they fall back. Meanwhile the hero is up to 190 pixels from the left, so that you see them
- Who else comes, and where: 0x060AAE84, 16 bytes each: x of the cart, kind, place, way, item, speed up, splash. Ninjas with way 12 out of the water or from the roof, staff fighters with way 2 from the roof. For both only carts are solid, and they do not come back
- Items never vanish here. A dash with the sword and the second slash do not work on a cart

Staff fighter, way 2 (0x06069256): drops down, and thrusts when the hero is within 105 pixels. 2 health.

Kind 36, routine 0x06093C62: like a ninja, 1 health, 200 points, but throws grenades (flying weapon 41, 0x06094FB0). A grenade is in his hand first: places at 0x060C1300, 0x060C1318 and 0x060C1330. It goes off when it touches the hero, his sword or guard, the ground or a cart. Then an area of 63 x 56 pixels hurts for 30 ticks.

Falling out of the stage takes 480 pixels below the top of the view in 4-2 and 5-2, elsewhere 736 (0x06045EEC).

## Objects of stage 5-2

641 x 11168 pixels. Layer 0 has the walls and the braces (priority 4, the walls in front of the sprites), layer 1 the far wall of the shaft (2), layer 2 the rock at the start (4). Two starting points: (32, 192), and (480, 11128) once he has been in (448, 11008)-(512, 11264). It ends in (610, 176)-(1616, 196).

Script 0x0606DE44, state 0x060F4E94, timer +2:

| State | What happens |
|---|---|
| 0, 1 | 6 ticks each |
| 2 | He runs by himself until x 480 |
| 3 | The picture shakes 110 ticks. Then the camera's limits become x 320 and y 11168, and the lift falls |
| 4 | It falls: 0x6F00 faster each tick, up to 16 pixels a tick |
| 5 | It is at y 11136, shakes 60 ticks |
| 6 | It rises 0xE640 (0.9 pixels) a tick. So do items between x 334 and 624 and all flying weapons but grenades. The player has the hero |
| 7 | It is at y 192. He runs out by himself |

Before state 6 nothing can hurt him. The second starting point begins in state 6.

Frame bank 0x060AB274, animations 0x060D2984 (3): lift, lamp, cables. The colours are those of layer 0.

| Kind | Object |
|---|---|
| 0x1043 | The lift, routine 0x0605875C. +72: 0 stands, 1 falls, 2 rises. Once it has been down the camera's upper limit follows 192 pixels above it, 1 pixel a tick and never more than 10 away, and the lower one is 224 further down |
| 0x1044 | Lamp, routine 0x06058D20, 17 of them. One slash and it is gone; six have an item |

- Who comes: 0x060AB400, 103 entries of 24 bytes: from which height of the lift on, until where, x, y (16.16), kind, way, item. Six places (0x060F2400). If all are taken the next entry is dropped as long as the lift is below "until", and waits when it is above. An enemy 88 pixels below the view is taken away
- From state 3 on layer 1 is nine columns, 32, 48, 16, 24, 80, 24, 16, 48 and 32 pixels wide, that move with 0, 0.75, 0.5, 0.3125, 0.156, 0.3125, 0.5, 0.75 and 0 of the camera's height (0x0606FEC8 fills the table at 0x060F657C, which goes to the chip's vertical cell scroll)
- Ninjas do not come back here. Way 2 appears at once, way 4 starts above the view, and both jumps throw on tick 10 instead of 13 (0x06093932)
- Ninja, ways 3 and 11 (0x0609059C): run 80 pixels in from the right or the left, slip to a stop, then act as way 0. Meanwhile nothing hurts them. Outside of 5-2 they hide first and jump back again; that is not done yet
- A grenade also goes off between x 352 and 608 below 184 pixels from the top of the view (0x06095112): that is the lift

At the start of a stage the hero stands (state 0). Only in 7-1, 7-2 and 5-1 he comes in with a jump.

## Colours of the layers

Every layer has its own 256 colours (0x0C00, 0x0E00 and 0x1000 in the .MAP file), unless the stage's start calls 0x06005EAC (palette of layer 0, 1, 2 and the front layer, -1 = as it is; it sets the video chip's CRAOFA). Two stages do: 3-1 (-1, -1, 1, -1) and 6-1 (0, 1, 1, -1). In both, layer 2 (the neck, the tree tops) uses the colours of layer 1. `stage_layers.py` reads this as `palette`.

## Objects of stage 6-1

9216 x 2048 pixels, the lowest 512 are not used. Layer 0 is the sky (priority 2; does not move sideways, 36/256 of the camera's height, starts at line 96), layer 1 the ground and the trees (4, its front tiles hide the sprites; he stands on this one), layer 2 the leaves (6, in front of everything). Three starting points: (64, 352), (3912, 1360), (6592, 1344). It ends in (9144, 1088)-(9216, 1392); from x 9096 on he runs by himself. He can not jump out of the top.

Layer 2 has 1504 map cells with tile numbers past the end of the .CHR. They are below y 1024 and left of x 2048, where the camera never gets: leftovers, not used.

Script 0x0606E384: the camera wants him 192 to 208 pixels below the top of the view, or 144 to 160 while he is in the air. The view's lowest line is 512 as long as he is left of x 2880, then 1536. Once the view is below y 1024 it does not go above that again.

Frame bank 0x060ABDD8, animations 0x060D29E8 (8): gun, white gun, shot, pod, clouds, leaves, vine, mist and hills. Most only stand for a list of pictures.

| Kind | Object |
|---|---|
| 0x101B | Gun, routine 0x06058F64, 5 of them, way 1 points left. Begins within 240 pixels: aims 50 to 177 ticks (from -20 to 136 of 256, 1/32 faster each tick, at most 1 a tick), then 26 ticks with a red eye, and shoots 8 ticks before the end; half the time again after 34 ticks, three shots at most. Hurts whoever touches it meanwhile. It is solid and stops the sword, but nothing breaks it: the part that would count its hits is never reached. The shurikens fly past it, because after drawing only the eye's hit area is left |
| 0x101C | Pod, 0x06059806: one slash or magic, smoke, and an item |
| 0x101D | Cloud, 0x06059C70: moves by itself, comes in again on the right |
| 0x101E | Leaves, 0x06059F0E. Way 0 looks whether the sword is in a solid part of layer 2, then eight leaves (way 1) fly, at most every 32 ticks. The snakes make them too (0x0605A130) |
| 0x101F | Vine, 0x06059998, 3 of them, 96 pixels long, swings 43 of 256 to both sides. Within 32 pixels of its end he can take hold of it (player variable +4, bit 0x100). It carries him, at most 6 pixels a tick, and he turns after it by 1 of 256 a tick. The program can only jump off or let go then |
| 0x1020 | Way 0: clouds at the horizon (1/8 of the camera's speed). Ways 1 and 2: hills in front of the edge of the sky picture (5/16) |

- The gun's shot is flying weapon 36 (0x060596C4): 4.8 pixels a tick, becomes an explosion (weapon 5) at the ground, the hero, his guard or his sword
- Kind 12, snake (0x060A488C): 4 health, 800 points, hangs 100 pixels above the end of the leaves. First time: waits until he is within 56 pixels, then comes out 160 pixels further right. Unless the way has bit 2, a second snake comes 80 pixels left of the first place. Later: within 200 pixels, after 64 or 128 ticks. It comes down 110 pixels, turns after him, and after 32 ticks bites forward, lower or down (2 health), depending on the angle, or only looks. Too far away it goes up again. Cut by the first three slashes it falls in two halves (states 10 and 9)
- A GO sign of kind 0x800D and one of 0x800A: the arrow down, and the usual one
- Ninjas have the ways 0, 2 and 6 here

## Objects of stage 6-2

One room, 394 x 512 pixels, the camera's top at 202. He begins in (175, 480). It has no goal area: it ends with the boss. Layer 0 is the ground and the trees (priority 6, in front of everything), layer 1 the sky and the hills (4; does not move sideways, 36/256 of the camera's height, starts at line 256, goes around after 512 lines), layer 2 is empty. From the sky's top: 16 lines drift 1/2 pixel a tick, 32 lines 1, 32 lines 1/2, 28 lines 1/4, the rest is still.

Setup 0x06047EAC, script 0x0606E430, places 0x060D089C. Frame bank 0x060AC04A, animations 0x060D2A48 (3), in layer 0's colours.

| Kind | Object |
|---|---|
| 0x1038 | Leaves, routine 0x0605ACB4, 5 places. Way 0 waits for the sword (not the slashes to the side and not the dive), then eight leaves (way 1) fly, and again after 96 ticks. The dragon does not touch them: an object whose way has bit 0x4000 is left out by its lightning |
| 0x1039 | Rock, 0x0605A1E8, 3 of them (x 112, 232, 352). Only the big ball and the boss's end break it |
| 0x103A | What is torn out of the ground, 0x0605A6D8 |
| 0x103B | Pieces of rock, 0x0605AB06 |

- Kind 9, the master (0x0609B51C, start 0x0609B40C, loader 0x0609AC7C). The name is ours. Frame bank 0x060C37B0, animations 0x060E6C38 (43), textures 0x060E624C, six palettes from 0x060E673C. Health 25, 30 or 35 (0x060C4D7C). He comes at x 248 from above the view
- What he does is byte 0x4E: 1 throws, 2-4 kicks one to three times, 5 jump kick, 6 runs, 7 runs fast with images behind him, 8 leaps out of the top and comes down on the hero, 10-13 walks, 14 flips back, 15 blocks, 17 charges after a hit (every second one on average, 2 health), 18 is hurt, 19 dies, 20 flips, 21 a high leap when the hero is more than 80 pixels higher or lower. The next one is picked by the distance (40, 80, 120, 160, 240, 280, 800 pixels) from the table 0x060C4D36. After a hit he is safe for 25 ticks
- He blocks when a shuriken is near, or when the sword is out within 120 x 80 pixels
- His ball is flying weapon 10 (0x0609AE48), 6 pixels a tick. The small one takes 1 and a guard stops it. The big one takes 2, goes through a guard, stays after it has hit, changes the ground's tiles under it to 0x1E7 + column (map row 29), and breaks rocks within 32 pixels
- His end: state 23, or 25 (the upper half slides off) if the last hit was one of the slashes 0 to 3. A ball of light (animation 35) grows, breaks the rocks, and the screen fades for 128 ticks. Its fourth quarter lies one line too high in the original's data, which shows as a light line when it is half see-through; make_ps1_data.py moves it (nudge)

## Pause screen

Routine 0x0606698C, state 0x060F4E1E: 5 pictures, table 0x060D8690, LZSS 0x060D86BC, 32 colours 0x060D929C, digits of 12 x 16 at 0x060D92DC. They turn around a lying axis at y 144, from angle 64 to 0, 5 a tick, and on to -64 when the game goes on. Not possible while the player runs by himself or a stage ends.

Stage select: if the first buttons after the pause are A, B, A, B, C (list 0x060AE798, compared in 0x06067234), left and right change the stage by one, and START goes there.

## Magic

- State: 0x060252DE. Low 4 bits = what is cast (0 shield, 2 his own, 4 BISYAMON, 6 NYORAI in a later stage), bits 4-7 = which power is on (0 shield, 4 sword), 0x2000 cast as soon as possible, 0x4000 a power is on, 0x8000 the spectacle runs. 0x060252E0 = 6, less the damage taken. 0x060252E2 = he has his own magic: 0 at the start of a stage, 1 from item 5
- Button: Saturn X. Pose: states 21, 44, 62 and 74 (standing, crouching, in the air, hanging). 0x8000 in 0x060252C2 makes nearly everything else stand still; the gates of 2-1 go on closing
- Spectacle: 0x06063468 starts it, 0x06063518 each tick. Steps: tables 0x060AE570 (dragon), 0x060AE6BC (BISYAMON), 0x060AE75C (shield), with 254, 342 and about 200 ticks
- ZIRYU.PBC: textures 0x060D81DC, colours 0x060D8218, frames 0x060AE3D4. BISYAMON.PBC: 0x060D84AC, 0x060D84E0, 0x060AE512. NYORAI.PBC: 0x060D8318, 0x060D836C, 0x060AE47E. All 128 colours
- Result (0x06045D26): his own takes 8 from everything within 192 x 160 pixels of the middle of the screen (0x06049770). The van is spared
- Sword: slash 4 instead of 2 (0x06045BAE, only while the low 4 bits are 4), shuriken 2 (flying weapon 4), state 80 = leap while running, costs 2 of the 6. The hero's colours change to 0x060CC368 on two of four ticks. Pictures that set flag 2 leave a ghost: two at most, 160 ticks, hurts from tick 16 to 144 (0x06046860, 0x060465F2; LZSS 0x060CC668, textures 0x060CE712, colours 0x060CC568, frames 0x060A8B78). Only the first active ghost is tested against an enemy (0x06049684)
- Shield: a hit costs strength, not health, and gives 80 ticks of safety. Effect 7 leaves player texture 171 behind
- Brightness: 0x06006F6C sets a VDP2 colour offset, 9 bits signed: 0x1D0 = 48 darker, 0xFF = white. Mask 72 leaves the sprites alone, 8 does not

On the PS1 (MAGIC.C) the pictures are LZSS packed in MAGIC.SPR (51 KB, stays in main memory) and unpacked when needed: the big ones into the free one of the hero's two slots, the others into the half page at (896, 256). Darker and brighter = a grey rectangle, subtracted or added; tiles in front of the sprites are drawn a second time in one grey.

## Status display

A background layer of 8 x 8 tiles. Tiles: 4 bits, at 0x58000 of every stage's .CHR. Map: LZSS at 0x060CE728, 64 cells wide. Four palettes of 16 at 0x060CEBB4, 34 bytes apart. Routine 0x060619D4, boss 0x06061B1C.

- Bar: 12 cells from column 6, row 1 (boss row 3). Length = (health * 256 / full * 95 + 128) / 256, colour 3 - length / 23: blue, green, yellow, red. Tiles at 0x060D3064
- Digits 0x060ACBD8: shurikens column 25, spirits 32, lives 37. Ten spirits are worth a life
- Lives by difficulty 6 / 4 / 2 (0x0601444E), continues 3. Health is not refilled before the second part of a stage

## Title program

DIRECTOR.PPB loads over SHINOBI.PPB at 0x06040000: logo, movies, title, options, sound test, stage clear, continue.

- Logo: LZSS 0x06084776, 320 x 224, 15 bits. Left out the first time (0x06014428 = 0), shown each time the intro comes again. The port shows it the first time too (build flag LOGO). Font: LZSS 0x060440A8, 39 characters 8 x 16 (0-9 A-Z . : -)
- TITLE.PBC: table 0x0608733C: title, options background, cursor and texts. NOW LOADING: LZSS 0x060DA9F4 in SHINOBI.PPB, 200 x 19
- Demos: after 7500 ticks on the title (0x0604133C) stage 0, 2, 4, 6 or 8 begins, another one each time: 0x0601442C, low byte = the stage, 0x8000 = it is a demo, 0x4000 = START was pressed. Random numbers begin with 0, control type 1, no entrance in 7-1. Instead of the controller the hero gets recorded buttons (0x06046AA0): pairs of `u16` buttons and `u16` ticks, lists at 0x060CA800, 0x060CA9D8, 0x060CAC60, 0x060CAE40 and 0x060CB004. The ticks do not count while he runs by himself. Over after 1800 ticks (0x0606BC12), START, or when he is dead: then the intro, after START only the title. On the PS1: DEMOS.DAT, DEMO.C
- Sound test: 0x060439C8. Control types: 0x0600F2B4 in A.BIN
- State of the program: 0x060252F0 picks a routine from the table at 0x06043670: 1 title, 2 stage start (movie STGSTRT), 4 story movie (DEMO), 5 continue, 7 ending, 8 stage clear. 0x06087EB8 is the step within it
- Order of movies: OPENING, TITLE, TOUJYOU before the first stage, DEMO_n before the stage with number 2n (table 0x060436CE: DEMO_1 to 6 before 2-1, 3-1, 4-1, 5-1, 6-1, 1-1, then DEMO_8 before 8-1, DEMO_9 before 9-1, DEMO_10 before 9-2, no DEMO_7), STGSTRTn (n = order of play, none for 9-2), ENDING, GAMEOVER, CONTINUE, CNTCOUNT
- Staff roll, 0x06043374: STAFFROL.PBC, table 0x06087CBC (63 lines, 320 x 24, one 320 x 56), colours 0x06087C9C. How far each line is below the last one: 0x06043EA4. It goes up 0.75 pixels a tick, with CD track 3. Then the last line stays for 1000 ticks, after 120 START ends it. Then the logo and the intro come again

## Score, stage clear, continue

- Score 0x060252EC, high score 0x06000214 (starts at 0), routine 0x06062AFC, at most 99999990. A life at every multiple of 30000 / 60000 / 90000 (0x0601443C, by difficulty)
- Points: ninja 100, ninja way 6, both swordsmen, fighter, staff fighter, green ninja 200, flying head 300, Sakyou 1500, the Hannya none. Items (0x06062BC0): kinds 0 and 2 100, 1, 3 and 4 200, 5 to 7 500
- The end of a section is a fade of 16 ticks. Only an odd stage number (the second section) goes on to stage clear
- At the end: 5000 points, then three bonuses: health * 1000 (0x060252F4), no knives 5000 (0x060252F8, set at the stage start, 0 after a throw or a death), no damage 10000 (0x060252FC, 0 after a death or when the health is not full at the end)
- Stage clear (0x060428F0): STGCLEAR.PBC, textures 0x06087460 (nine numbers, the words, a 15-bit picture), palettes 0x06087420. The bonuses begin to go over after 160 ticks, 100 of each a tick. Over after 480 ticks, or a button once they are all 0
- Continue (0x06042DC8): CNTCOUNT.CPK, START counts from tick 50 to 520, then CONTINUE.CPK. Goes on at the first section of the stage with new lives and shurikens; score stays. Without START the same movie ends in GAME OVER. With no continues left GAMEOVER.CPK plays instead. After that the scores for 600 ticks over the last picture. The CREDIT sign: LZSS 0x06087538, textures 0x060874DC, palette 0x060874BC

## How it was checked

The original code and the C code got the same random buttons and random seed in stage 1-1, and the player, all enemies, all shurikens, the camera and the random number were compared every tick. Some runs changed the kinds of ground, to test hanging and walls. The last runs had all objects and items in both: 241,000 ticks without a difference. Stage 7-1 was checked the same way: 362,000 ticks without a difference, stage 7-2: 346,000 ticks, and stage 2-1: 396,000 ticks. The score and the lives were compared too, in later runs of all four. With all three kinds of magic: 393,000 ticks over all four stages. Three differences were left, each a detail of one tick: twice the hidden first picture of a ninja, once a flag while dropping from a branch. Left out: sound and drawing.

Stage 2-2: 232,000 ticks in 320 runs with the final program, and 541,000 before that while the last mistakes were found. Two of the 320 runs differ, both by a falling leaf that is one tick ahead.

Stage 3-1, final program: 279,000 ticks in 480 runs. The 220 runs at the dinosaur (152,000 ticks) have no difference. Of the 260 runs all over the stage 19 end early with one: 16 by bits of glass that begin one tick later (which place in the list is free is not the same), and 3 single ones: the way he faces after an explosion, a creature on a tube, the height of a magic cloud.

Stage 3-2, final program: 419,000 ticks in 600 runs without a difference, with the mutant, his gas, the plants and all bits. 423,000 ticks before that had four differences, all when a flying weapon took the last of the shield (see Objects of stage 3-2). That was wrong in all stages, and is right now.

Stage 4-1, final program: 315,000 ticks in 600 runs. Seven of the runs end early with a difference: three by bits of a rope that begin one tick later (which place in the list is free is not the same), and four by a lift or an enemy that comes into view while magic holds everything still. The lifts, the crushing, both walls, the trap and the man with the sickle agree.

Stage 4-2, final program: 391,000 ticks in 140 runs, long enough for both dancers to die. Two runs end with a difference that nobody can see: a number that is reset before and not after the magic begins, and flames that begin one tick earlier (their place in the list). When the player fell he was put back at the top in both programs, so that the runs went on. In some runs she began with less health.

Stage 5-1, final program: 227,000 ticks in 120 runs. Six of them end early with something that does not matter: twice a flash of the dragon's lightning comes on another tick, three times a new enemy cart begins one tick later (its place in the list), and once an enemy had fallen more than 32768 pixels. More than 900,000 ticks before that found the last mistakes. The beginning, out of the water, was compared separately, 12 times 700 ticks. When the hero fell he was put back above the cart in both programs, and in most runs the ride began somewhere on the way.

Stage 5-2, final program: 420,000 ticks in 532 runs, most of them with the lift put somewhere in the shaft, 12 from the very beginning. 19 runs end early with something small: mostly the angle of a shuriken thrown at the hero while he dies, a few times an enemy who comes or changes in the very tick in which the magic strikes, and once or twice the end of the stage one tick apart.

Stage 6-1, final program: 349,000 ticks in 610 runs, 230 of them at the vines, with snakes, guns, shots, vines and leaves compared too. Seven end early: a leaf that begins one tick later (its place in the list), a shuriken at the eye of a gun, and how dark the screen is in the tick in which he uses his magic. This also showed that the angle an enemy aims with was one step off at a few exact distances, in all stages; that is right now. The other stages were run again after that, with no new difference.

Stage 6-2, final program: 849,000 ticks in 520 runs, with the boss, his ball, rocks, leaves and pieces compared too. No difference. Before that the check found one mistake: the dragon had made the leaves deaf to the sword. The other stages were run again after that, with no new difference.

Stage 1-2, final program: 1,000,000 ticks in 600 runs, with Koryu, his fire, the stone and the lamps compared too. No difference.

Stage 8-1, final program: 540,000 ticks in 1120 runs, with the hawks, their feathers, the men with the ball, the ledges, the stones, the rocks, their bits and the haze compared too. No difference but the known ones: what is new in the very tick his magic begins, and which place in the list the bits of rock get, which changes the random numbers after that.

Stage 8-2, final program: 880,000 ticks in 520 runs, with all parts, the colours, the images, the beams, the rocks and their bits compared too. No difference but the known ones: what is new in the very tick his magic begins, and the smoke while everything stands still.

Stage 9-1, final program: 789,000 ticks in 660 runs, with the capsules, their explosions and colours, the posts, the cans and the camera's limits compared too. No difference but the known one: an enemy who begins in the very tick in which the magic does.

Stage 9-2, final program: 941,000 ticks in 392 runs, with Kazuma's plans, the spirits, feathers, dragon, blades, explosions, all colours, the camera's shaking and every step of NYORAI compared too, in some of the runs up to his death. No difference.

Demos: the original's code and the C code played all five from the real start of the stage, 1800 ticks each. Four are the same to the last random number. In 5-1 an enemy cart begins one tick later (its place in the list), and the hero does the same to the end.

## PS1 video memory

| Area (16-bit units) | Use |
|---|---|
| x 0-319 | Two 320 x 240 pictures at y 0 and 256; colour tables at y 240 |
| x 320-959 | Ten 8-bit pages: tiles first, then sprites as 4-bit pages |
| x 960-1023, top | Two 128 x 128 slots for the hero's current frame |
| x 960-1023, bottom | One more 4-bit page |
| x 896-959, bottom | Pictures that come from main memory: magic, Sakyou |

Rows of colours: 240-242 layers, 243 hero, 244-249 sprites, 250 hero with the burning sword, 251 one grey, 252 magic, 254-255 bosses.

Stage 1-1 fits at original quality: 1160 different tiles in 5 pages, and its sprites (349 KB, 278 KB cut up like those of 7-1) in the 348 KB left over. Tiles are stored once; flipped ones are drawn as polygons.

Stage 7-1 has 1355 tiles in 6 pages. Its sprites are 345 KB, and 300 KB are left. So the packer cuts each picture into up to 4 pieces where that leaves out empty space (`pieces` in `make_ps1_data.py`): 270 KB, nothing lost. It only does that when a stage does not fit whole. 8-bit textures are packed as 8-bit. The other stages have not been packed.

Stage 2-1 has 1259 tiles in 5 pages and 660 KB of sprites, 316 KB of them Sakyou's. His pictures stay in main memory, and what a frame needs is copied to the half page at (896, 256), 128 bytes x 256 lines (`Picture` in SPRITE.C). The rest is 294 KB in 324 KB of space. The original loads his pictures over those of the other enemies instead.

Sound memory: 7-1 has 573 KB of samples, mostly FM instruments. The 12 of 62 that lose the least are kept at half the rate, which gives 477 KB.

Stage 2-2 has 622 tiles in 3 pages. All three of Ukyou's texture sets are in video memory together (the original loads one after another): 439 KB of sprites in 484 KB.

Stage 3-1 has 1136 tiles in 5 pages, and its sprites are 339 KB, cut up 301 KB, in 356 KB. Six rows of 256 colours for its lights stay in main memory.

Stage 3-2 has 465 tiles in 2 pages and 306 KB of sprites, whole, in 520 KB. While he spits the mutant is drawn with eight greener copies of his colours, made at the start in row 255.

Stage 4-1 has 725 tiles in 3 pages and 305 KB of sprites, whole, in 456 KB. The blue of the man with the sickle is ten copies of his colours in row 255.

Stage 4-2 has no tiles on the PS1: the converter puts its one picture into the first two pages, and the program draws it line by line (`ShaftDraw`), 480 sprites of one line. The 8 lines more at the top and the bottom of the PS1's screen show its edges again, mirrored. Sprites 238 KB, whole, in 556 KB.

Stage 5-1 has 1274 tiles in 5 pages. Its sprites are 352 KB, cut up 274 KB, in 320 KB. The kind of rail is kept where the kind of ground is (`TileRail`).

Stage 5-2 has 783 tiles in 4 pages and 323 KB of sprites, whole, in 444 KB. The nine columns are drawn tile by tile, those on an edge half (`TowerDraw`).

Stage 6-1 has 1276 tiles in 5 pages and 236 KB of sprites in 320 KB. The PS1 shows 8 lines more at the bottom than there are, so the camera stops earlier there.

Stage 6-2 has 683 tiles in 3 pages and 368 KB of sprites in 468 KB.

Stage 1-2 has 446 tiles in 2 pages. Its sprites are 509 KB, cut up 392 KB, in 528 KB.

Stage 8-1 has 1315 tiles in 6 pages. Its sprites are 349 KB, cut up 274 KB, in 308 KB.

Stage 8-2 has 768 tiles in 3 pages, and its sprites are 241 KB in 448 KB.

Stage 9-1 has 568 tiles in 3 pages, and its sprites are 196 KB in 496 KB.

Stage 9-2 has 709 tiles in 3 pages. Its sprites are 473 KB, cut up 374 KB, in 460 KB. The pictures of the NYORAI magic have a file of their own, ST92N.STG: the sky, 448 x 224, and the statue with its rings. While the screen is black it is loaded over the three pages of tiles, and at the end, when all is white, the tiles come back.

Main memory: after the program and its data 30 KB are left for the stack, 13 KB with the memory card (it uses less than 8, measured in an emulator). The 64 KB for loading are the drawing memory of the two frames (`StageWork`). The movies unpack with `DecDCTvlc2` and a table that `DecDCTvlcBuild` makes in the stage's memory. `DecDCTvlc` would keep its own 68 KB table in the program all the time.

The hero's frames stay LZSS packed in main memory (647 KB) and are unpacked one at a time.

## Open points

- Enemy names in `convert_sprites.py` are descriptions, except for bosses whose names appear in the file names.
- Stage objects share the background palettes. One palette per stage was picked by eye; the shared items still need the right one.

## Port decisions

- Project folder: `C:\PS\projects\SHINOBIX`
- Must run on PAL at least, like the original. NTSC is optional
- CD-audio tracks stay as CDDA; movies become STR: first to uncompressed AVI at the right size and aspect ratio, then the PSY-Q movie converter. All 26 are 320 x 176 or 320 x 224, already multiples of 16
- Sound extraction: music to MIDI and samples to WAV, then on to SEQ and VB/VH
- "Control type" in the options: six ways to use square, X and circle. Triangle is the magic
- The water of 1-1 and 5-1: build flag CLEAR_WATER, 1 = half see-through, 0 = flickers on every second tick like the original
- Cheats are build flags too, at the top of BUILD_PAL.BAT. So are DEMOS, MOVIE7 and QUIT (SELECT in the pause goes to the title, off: the original can not do that)
- Saving on the memory card, which the original does not have, is a build flag that is off: SAVE=1 gives -DMEMORY_CARD=1. Asked after every STAGE CLEAR; LOAD GAME in the title. One block, file BESXPT-00001SHINOBIX (not a real product code), written with libmcrd: 128 bytes title and colours, three icons, 128 bytes of data (SAVE in GAME.H) with a sum. The icon is new, drawn for this port
- On the disc every stage has a folder of its own: CdSearchFile only finds about 40 files in a folder
- The .STR header's dummy2 holds the number of pictures of the movie
- Order of work: 7-1, title and options, 7-2, intro, 2-1, 2-2, 3-1, 3-2, 4-1, 4-2, 5-1, 5-2, 6-1, 6-2, 1-2, 8-1, 8-2, 9-1, 9-2, ending: all done (1-1 was the first one made)
- `ABS.TXT`, `BIB.TXT` and `CPY.TXT` are Saturn disc files and are not carried over
