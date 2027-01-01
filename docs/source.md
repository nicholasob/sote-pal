# Source map

Which file in `src/` holds which part of the game. File names, function names and variable names are our own reconstructions. The four letters in quotes, such as `'Humn'`, are the game's own. They name the kinds of actors and the messages.

## How the game runs

1. The cartridge starts in `os/asm/entry.s`. `loadMain` in `boot_main.c` unpacks the main program and starts it.
2. `mainStart` in `main_init.c` starts the system and the threads. `mainRun` is the loop of the game.
3. `levelLoad` in `resource_load.c` brings a level into memory. `actorInstallLists` in `actor_init.c` takes over its lists of actors and enters the functions of each kind.
4. In each frame the loop reads the controller and hands the picture that the last frame prepared to the graphics processor, see `render_frame.c`. The first frame of a level has none yet. Then it calls the update, the late update and the drawing of the actors for the next picture, see `actor_update.c`. `scheduler.c` fits the sound in between.

**Actors** are everything that lives in a level, from the player to a door. All of them begin with the same three fields, and those with a place in the level with the whole `Actor` of `actor.h`. Each kind has up to four functions, for example `humanUpdate`, `humanUpdateLate`, `humanDraw` and `humanReceive`. `actor_kinds.h` lists the kinds. Actors talk with messages: `message_kinds.h` lists them, `actor_message.h` has their contents.

**Areas** are the parts of a level that are shown and tested together. Each holds a list of items, see `area.h`. A **prop** places a pickup, a start of the player or another actor in an area.

Most source files have a header with the same name. The others share one: `actor_update.h`, for example, also declares the function of `actor_init.c`, and `render.h` those of `render_frame.c`.

## The player

| File | What it holds |
|---|---|
| `human.c` | Dash Rendar on foot. `human_camera.h` and `human_display.h` declare his views and his display |
| `weapon.h`, `missile.c` | his weapons, and the missiles of everybody |
| `speeder.c` | the snowspeeder in the Battle of Hoth, its tow cable and the stages of the battle |
| `rail_player.c`, `rail_hud.c` | Dash on the train through the junkyard, and his display |
| `bike.c`, `bike_gang.c`, `bike_state.c` | the swoop race: the player's bike, the gang, and the values of the race |
| `ship.c`, `ship_turret.c` | the Outrider: flying over the Skyhook, and its gun turret in the levels where it follows a path |
| `camera.c`, `dolly.c`, `chaser.c` | the cameras of a level, the one that follows the player, and actors that follow a target |

## Enemies and other actors

| File | What it holds |
|---|---|
| `boss.c`, `boss_routines.h` | the six bosses: AT-ST, IG-88, Boba Fett, Slave One, loader droid and gladiator droid |
| `trooper.c` | troopers and other enemies on foot: wampas, dianogas and droids |
| `train.c`, `train_trooper.c`, `train_gun.c`, `target.c` | the cars of the train, their troopers and guns, and targets that hurt the player |
| `atat.c`, `atst.c`, `probe_actor.c`, `gun_actor.c` | Hoth: AT-ATs, AT-STs, probe droids and the rebels' guns. Large probe droids are also turrets of the Skyhook |
| `tie_flight.c`, `tie_muzzle.c` | TIE fighters and the other small ships |
| `asteroid.c`, `asteroid_field.c` | asteroids nearby and in the distance |
| `turret.c`, `patrol.c` | guns on foot levels that stand still or move between points |
| `shield.c` | parts of an actor that can be hit on their own |
| `aim.c`, `path.c` | aiming, the tasks and waypoints of the bosses, and following a path |

## Things in a level

| File | What it holds |
|---|---|
| `prop.c` | pickups, starts of the player and places of other actors |
| `mover.c`, `door_droid.c`, `platform.c` | lifts, doors, platforms and switches. Nearly all of them are movers |
| `box.c`, `block.c` | crates and panels, and blocks that push the player |
| `shot.c`, `shot_update.c`, `shot_draw.c` | shots: making them, their way through the level, drawing |
| `particles.c` | explosions, smoke and sparks, the damage of a blast, and what a line meets first |
| `clip_actor.c`, `texture_anim.c`, `texture_scroll.c` | models that only play a clip, and moving textures |
| `sequence.c` | the scenes between the levels, with the subtitles and the credits |

## Engine

| File | What it holds |
|---|---|
| `boot.c`, `boot_main.c`, `main_init.c` | the loader, the threads and the loop of the game |
| `resource_load.c`, `level_state.c`, `level.h` | loading a level, its settings, and the numbers of the levels |
| `actor_init.c`, `actor_list.c`, `actor_update.c` | the lists of actors, finding them, sending messages, the steps of a frame, and leaving a level: the bonus lives and which level comes next |
| `area.c`, `area_floor.c`, `area_collision.c`, `terrain.c` | the areas, their floors and walls, and the open ground of levels such as Hoth |
| `intersection.c`, `collision.h`, `trace.h` | where rays and spheres meet triangles, meshes and nodes |
| `geometry.c`, `vector.h`, `matrix.h`, `transform.h`, `object.h`, `angles.h` | vectors, matrices, angles and nodes |
| `frame_time.c`, `random.h`, `distance.h`, `scene.h` | the clock, random numbers, distances and what the camera sees |
| `motion.c` | clips and actions, the animation of the models |
| `render_frame.c`, `render_nodes.h`, `gfx.h`, `materials.h` | the picture of a frame and the commands for the graphics processor |
| `screen_size.c`, `stars.c`, `shadow.c`, `sprite.c`, `glyph.c` | the size of the picture, stars, shadows, flat pictures and text |
| `overlay.c`, `overlay_state.c`, `status_draw.c` | display and messages over the picture, the pause menu, the bonus screen |
| `scheduler.c`, `yield_buffers.c` | sharing the graphics processor between picture and sound |

## Menus, saved games and sound

| File | What it holds |
|---|---|
| `menu.c`, `menu_state.c`, `menu_tables.c`, `menu_picture.c` | the menu before the game |
| `save_and_input.c`, `savegame.h`, `pause.h`, `pause_state.c` | saved games, the controller, the pause menu and the cheats |
| `control_layouts.c`, `input_flags.c`, `options.h` | the buttons of the four control layouts and the settings |
| `pak_screen.c`, `bitmap_text.c` | looking for a Controller Pak, and a list of its files that nothing draws in this version |
| `sound_play.c`, `music.c`, `sound_driver.c`, `sound_task.c` | asking for sounds and music, and playing them. `sound_ids.h` names the sounds |

## Folders

| Folder | What it holds |
|---|---|
| `os/` | the system software of the console: threads, messages, timers, controllers, EEPROM, Controller Pak, video and sound output. `os/asm/` holds the assembly |
| `audio/` | the sound library: voices, envelopes, filters and the mixer |
| `libc/` | formatting numbers and text, strings and long division |
| `math/` | sine, cosine, square root, perspective and matrices with fixed point |

The names in `os/`, `audio/`, `libc/` and `math/` describe what the functions do.

What a hardware bit means cannot be seen in the code. The names of registers, status bits, interrupts, blender modes and controller commands were compared with public descriptions on 1 January 2027 and agree with them: the [signal processor](https://n64brew.dev/wiki/Reality_Signal_Processor/Interface), the [display processor](https://n64brew.dev/wiki/Reality_Display_Processor/Commands), [interrupts](https://n64brew.dev/wiki/MIPS_Interface), [video](https://n64brew.dev/wiki/Video_Interface), [audio](https://n64brew.dev/wiki/Audio_Interface), [cartridge](https://n64brew.dev/wiki/Peripheral_Interface) and [serial](https://n64brew.dev/wiki/Serial_Interface) registers, the [controller protocol](https://n64brew.dev/wiki/Joybus_Protocol) and the [boot chip](https://n64brew.dev/wiki/PIF-NUS). These pages say nothing about the interrupts of the debugger and the counter.
