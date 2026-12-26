# Terrors of the Void

Three creatures of living darkness for Skyrim, placed by hand in ruins, crypts and foggy passes. Vanilla draugr, wispmothers and wisps are not touched.

- **Void Husk**, **Void Shadow**, **Void Spectre** and the **Void King**: bodies of pure darkness with only the eyes visible, holding pure black
  weapons. While they fight you, day turns into night around you. They rise from pools in the floor, send serpents of darkness along it and breathe out the dark.
- **Void Maiden** and **Void Queen**: solid black. They put out your light, throw Black Lances and Fallen Suns, and devour Void Motes to heal.
- **Void Mote** and **Elder Mote**: orbs of darkness around an ember. Every bite lets them grow, and they collapse when they die.

Their attacks leave **Gloom** on you, which drains Magicka and Stamina and makes them hurt you more. A torch or Candlelight stops it. Sun spells and sun weapons such as Auriel's Bow
and Dawnbreaker burn them, open the night they bring and break the spells of a Maiden. There are also ingredients, poisons, spells, a staff, a hood, a lantern that sheds darkness, and two rings that refuse to be worn together.

`docs/DESIGN.md` describes everything in detail, `docs/BUILD.md` the names the plugin and the DLL share.

**State:** the attacks, the night, the ring drops and most of the sunlight rules were tested in game on one Skyrim AE setup. Not tested yet: Skyrim SE and VR,
saving and loading during a fight, and how the sounds come across.

## Requirements

- SKSE64 and Address Library for SKSE Plugins. In VR also Skyrim VR ESL Support, since `TerrorsOfTheVoid.esp` is a light plugin
- [Dark Light](https://www.nexusmods.com/skyrimspecialedition/mods/205332) 1.2.0 or newer ([source](https://github.com/jturnley/DarkLight)), which draws the darkness, and what it needs (Community Shaders or a fork). Without it the creatures, their
  attacks and their damage all work, but they are plain black models with a little smoke, and most attacks cannot be seen coming
- [Shader Bridge](https://www.nexusmods.com/skyrimspecialedition/mods/204692) 0.3.0 or newer, which takes the last reflections off the black models. Not needed in VR, where it does nothing
- SKSE Menu Framework (optional), for the settings in game. They are saved in `Data/SKSE/Plugins/TerrorsOfTheVoid.json`

One DLL is made for Skyrim SE, AE and VR. Texts are in English and Russian; other languages of the game get English.

## How it works

| Part | Where |
|---|---|
| Plugin: races, NPCs, weapons, spells, items, placed references | `tools/esp/*.cs` writes `data/TerrorsOfTheVoid.esp`, `data/Strings`, `data/Seq` and `src/FormIDs.h` |
| Placement | `tools/esp/find_placements.py` chooses the spots from the game's navmesh and checks them, `placements.json` holds them |
| Attacks, timers, creature state | `src/Gameplay.cpp`, `src/Attacks.*`; the numbers in `src/Attacks.Rules.h` |
| Rings, loot, poisons, lantern, veil | `src/Items.cpp` |
| Sounds named in the animations | `src/Sounds.cpp` swaps them for our races only |
| Drawing | `src/Creatures.cpp`, `src/Drawing.cpp`, `src/Shapes.cpp` hand bodies of darkness to Dark Light (`extern/DarkLight/DarkLightAPI.h`, a copy of its `api/DarkLightAPI.h`) |

Damage never depends on the drawing: it always comes from a spell with the creature as caster. The plugin has no Papyrus scripts of its own and changes no
vanilla record except the cells that hold its references.

## Building

- `build.cmd` builds the DLL and runs the offline tests. It needs Visual Studio 2022, vcpkg (`VCPKG_ROOT` has to point to it) and
  [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) 19.0.0, cloned with its submodules into `extern/CommonLibSSE-NG`.
- `bash tools/esp/build.sh` builds the plugin; run it before `build.cmd` when records change, since it writes `src/FormIDs.h`. Set `SKYRIM_DATA` to the game's Data folder first. `tools/esp/formids.txt` keeps
  the FormIDs the same from build to build, so it has to be committed.
- `python tools/esp/find_placements.py check <work folder> data/TerrorsOfTheVoid.esp` tests the placed references. `MO2_ROOT`, `MO2_PROFILE` and
  `SKYRIM_ROOT` tell it where Mod Organizer 2 and the game are.
- `python tools/make_sounds.py` and `python tools/make_textures.py` make the sounds and textures from the game's own files. The 49 sounds and
  three of the textures contain Bethesda's work, so they are not in this repository; the comments at the top of the scripts say which files to extract.
- `python tools/package.py` puts the mod into `dist/Terrors of the Void` and a zip beside it.

## License

[GPL-3.0](COPYING.txt) WITH [Modding Exception AND GPL-3.0 Linking Exception (with Corresponding Source)](EXCEPTIONS.md), like Dark Light. Adapted from
code written for Open Shaders. The Modded Code is Skyrim. The Modding Libraries are SKSE and CommonLib and its variants.

`extern/SKSEMenuFramework/SKSEMenuFramework.h` is from [SKSE Menu Framework](https://github.com/QTR-Modding/SKSE-Menu-Framework-3), GPL-3.0.
`extern/DarkLight/DarkLightAPI.h` is a copy from Dark Light.
