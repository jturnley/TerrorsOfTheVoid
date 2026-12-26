# Interfaces between the parts

`docs/DESIGN.md` says what the mod does; this file says who makes what and which names they share. Where the two disagree, DESIGN wins for behaviour and
this file for names.

## Rules for everyone

- Edit only the files you own. Need a change elsewhere: write it into your report. Add shared names to this file only under "Additions".
- Plugin `TerrorsOfTheVoid.esp`: ESL-flagged (light), not ESM, localized, header 1.70, masters are the five official ESMs only. All new records are `TOTV_*`.
- The generator writes `src/FormIDs.h`: `namespace Terrors::FormIDs { inline constexpr RE::FormID <EditorID without TOTV_> = 0x...; }` for every new record
  with an EditorID. IDs stay fixed through the committed `tools/esp/formids.txt`.
- No Papyrus scripts of our own. Vanilla scripts may be attached where the vanilla creature uses them safely.
- Never edit or override a vanilla record, except CELL and WRLD as containers for placed references.
- English and Russian for every text a player sees. Other languages get English.
- One DLL for SE, AE and VR: Address Library IDs or CommonLib calls only, runtime differences through CommonLib's accessors. Check every offset.
- Never launch the game, never touch MO2, its mods or its profile. Do not commit.
- C++ is checked per file with the compiler's syntax-only switch (/Zs) and the flags of the existing build tree. Only the integrator runs full builds.

## Ownership

| Part | Files |
|---|---|
| Creature records | `tools/esp/Program.cs`, `tools/esp/Creatures.cs`, `tools/esp/build.sh`, `tools/make_textures.py`, `data/textures/` |
| Item records | `tools/esp/Items.cs` |
| Placements | `tools/esp/Placements.cs`, `tools/esp/placements.json`, `tools/esp/find_placements.*` |
| Drawing | `src/Creatures.*`, `src/Visuals.cpp`, `src/Shapes.cpp`, `src/Settings.*`, `src/Menu.*`, `src/main.cpp`, `src/PCH.h`, translations, `tests/` |
| Attacks | `src/Gameplay.cpp`, `src/Forms.cpp`, `src/Attacks.*` |
| Items and sounds | `src/Items.cpp`, `src/Sounds.cpp` |

`Program.cs` holds `static partial class Builder` with the mod, the link cache of the five masters, `Text(en, ru)`, `Id(editorId)`, and calls
`BuildCreatures()`, `BuildItems()`, `BuildPlacements()` in this order.

## Shared EditorIDs (all with the prefix TOTV_)

**Keywords:** `KW_VoidCreature` on the three races. `KW_TierHusk`, `KW_TierShadow`, `KW_TierSpectre`, `KW_TierKing`, `KW_TierMaiden`, `KW_TierQueen`,
`KW_TierMote`, `KW_TierElderMote` on the NPCs. `KW_Gloom` on the Gloom effect. `KW_VoidDamage` on our damage effects, for the perk. `KW_Cold`, `KW_Poison`
on the enchanted weapons.

**Races:** `HuskRace`, `MaidenRace`, `MoteRace`, each with vanilla skeleton and behaviour, their own attack data; NPCs carry no vanilla ATKR.

**NPCs:** `Husk_<Weapon>[_Cold|_Poison][_Ambush]`, same for `Shadow_` and `Spectre_`, `King_<Weapon>_<Cold|Poison>`, with Weapon one of `Sword`, `Axe`, `SwordShield`,
`Greatsword`, `Battleaxe`, `Bow`. `Maiden`, `Queen`, `Mote`, `ElderMote`.

**Spells** (all resisted by magic resistance):
| EditorID | Kind | Cast by |
|---|---|---|
| `SP_Gloom` | contact, 6 s, own keyword, drains 3 Magicka and Stamina a second unless the target has light | DLL on hits, pools, Eclipse |
| `SP_Serpent_Shadow`, `SP_Serpent_King`, `SP_Serpent_Player`, `SP_Serpent_Ring` | contact: damage; DLL moves the serpent | DLL |
| `SP_SerpentSlow` | contact: 40% slow for 2 s, for every serpent | DLL, with the damage |
| `SP_Stagger` | contact: stagger of Last Breath | DLL, when the breath hits |
| `SH_LastBreath` with `SP_LastBreath1..3` | shout, cone, 30 damage, recovery 20 | the Husk's AI |
| `SP_BlackLance`, `SP_BlackLance_Queen`, `SP_BlackLance_Player`; projectile `PR_BlackLance` | aimed bolt | AI, player |
| `SP_EclipseCast`, `SP_FallenSunCast`, `SP_DevourCast` | self, no effect of their own: the DLL acts when the cast fires | AI, offered by the DLL |
| `SP_FallenSunBurst`, `SP_Collapse` | contact damage; the DLL gives the magnitude | DLL |
| `SP_CastOut` | contact: 10 damage; the attack itself staggers | race attack data |
| `SP_EmberDrain`, `SP_EmberDrain_Elder` | contact damage | DLL on a landed dive, by tier |
| `SP_EclipsePlayer` | self, player's version | player |
| `AB_Husk`, `AB_Maiden`, `AB_Mote` | abilities: resistances, weakness, ash pile on death where it fits, eye glow | race |
**Perk:** `PK_Void` on every creature: Gloom bonus (blows; effects with `KW_VoidDamage`), off when the target has light. `PK_Fed` ranks are done by the DLL through magnitudes.
**Furniture:** ambush Husks link to vanilla `DLC1GroundAmbush01` with a keywordless linked reference.
**Persistent references:** `REF_King1`..`REF_King5`, `REF_Queen1`..`REF_Queen5`.
**Globals:** `GL_ChastityDropped`, `GL_WeddingDropped` (short; the DLL's values: see Additions).
**Items:** `IN_VoidAsh`, `IN_DeadEmber`, `SG_LivingEmber`, `AL_BlackRime`, `AL_BlackVenom`, `LI_SnuffedLantern`, `ST_FallenSun`, `HD_MaidensVeil`, `RG_Chastity`,
`RG_Wedding`, `BK_GraspingDark`, `BK_BlackLance`, `BK_Eclipse`; `SP_NightSight` (ability with the ring's image space), `MS_RingsRefuse` (message).
Leveled lists `LL_Loot_<Tier>` for ordinary loot, as death items; the rings are only ever added by the DLL. The Heart of the Void and Umbral Oil are not in this version.
**Sounds:** `SD_<vanilla sound's EditorID>` for each vanilla sound of the three creatures that has files in `data/Sound/FX/TerrorsOfTheVoid`. The DLL swaps by that name.

## State kept on creatures

Actor values: `Variable01` ambush awake (vanilla package), `Variable05` a Mote's feedings, `Variable06` bits: 1 Fallen Sun used, 2 and 4 Black Passage used, 8 death handled,
16 inside the Black Passage, 32 devoured, 64 a dead Mote's ember is still to come. Devours: `Variable07`. A Mote's day of leaving: `Variable08`.

## Additions

**Record builder** (`tools/esp/Program.cs`, usable now; `Creatures.cs`, `Items.cs` and `Placements.cs` each hold `static partial class Builder` with
`static partial void BuildItems() { ... }` and so on; a missing file is simply left out):
- `mod`; `masters` and `vanilla` (link cache over the five masters, last official version wins); `sourceFolder` (tools/esp, for `placements.json`).
- `Text("English", "Russian")` for every text a player sees.
- `Id("KW_Cold")`: FormKey of any record of ours, also of one made later or in another file. The `TOTV_` prefix may be left out. A record that is never made
  is reported at the end as an error.
- `Vanilla<IKeywordGetter>("ActorTypeUndead")`: FormKey of an official record; `VanillaRecord<T>` the record itself.
- `Add(mod.Spells, "SP_X")`: new record; `Copy(mod.Weapons, vanillaRecord, "WE_X")`: copy of an official one. Placed references:
  `new PlacedNpc(ids.GetNextFormKey("TOTV_REF_X"), SkyrimRelease.SkyrimSE) { EditorID = "TOTV_REF_X" }`: every record needs an EditorID, for its fixed FormID.
- Try it without touching the repository: `bash tools/esp/build.sh <your scratch folder>`. Without a folder it writes `data/`, `src/FormIDs.h`, `formids.txt`.

**Item records** (`tools/esp/Items.cs`). It makes, besides the items named above:
- The player's spells `SP_Serpent_Player`, `SP_Serpent_Ring`, `SP_BlackLance_Player`, `SP_EclipsePlayer` with their own effects. `Creatures.cs` leaves these four to it.
- `SP_GraspingDark`: what the tome teaches and the player casts. It does nothing by itself: when the cast fires, the DLL calls StartSerpent with `SP_Serpent_Player`.
  `SP_EclipsePlayer` likewise only fires, and the DLL calls StartEclipse. `ST_FallenSun` carries `EN_FallenSun` (cast on self, no effect): the DLL calls StartSun.
- `EN_Chastity`, `EN_Wedding`, `EN_MaidensVeil`: armor, resistance, double weapon damage and the creatures' Gloom bonus (`PK_Void`) work without the DLL.
- `AB_RingSmoke`: black smoke on the wearer of a ring, added by the DLL only while Dark Light does not draw. `AB_Lantern`: seen 25% less well, added while the lantern is held.
- `GL_VeilDropped`: 0 or 1; while it is 0 the DLL gives every Maiden killed `HD_MaidensVeil`. It becomes 1 when somebody takes one from a body. `SG_LivingEmber` and the rings are only ever given by the DLL as well.
- Death items: `LL_Loot_<Tier>` for Husk, Shadow, Spectre, King, Maiden, Queen (Motes have none: the DLL leaves their embers on the ground), and `LL_Loot_<Husk|Shadow|Spectre|King>_<Cold|Poison>` for the NPCs with an
  enchanted weapon: the same plus 25% `AL_BlackRime` or `AL_BlackVenom`.
- `LI_SnuffedLantern` is the vanilla torch model, since only that one fits the hand: the DLL hides its node `TorchFire`, and `HasLight` must not count it as light.
- Items use from `Creatures.cs`: `KW_VoidDamage`, `PK_Void`, `PR_BlackLance`, and `TX_Black`, the texture set for ordinary black models (no shine, no reflection map).

**Drawing** (`src/Creatures.h`, `src/Drawing.h`). `Creatures::IsDrawing()`, safe on any thread: Dark Light draws our bodies now, so effects that stand
in for it can be off. `Drawing::kEmberColor`: the one colour of every ember.

**Items and sounds in the DLL** (`src/Items.cpp`, `src/Sounds.cpp`):
- `GL_ChastityDropped`, `GL_WeddingDropped`: 0 not dropped; 1 to 5 dropped, and the body of `REF_Queen<n>` / `REF_King<n>` still holds the ring; -1 dropped and
  out of that body. "Has dropped" is therefore "not 0". Both globals must not be constant.
- `Variable08` of a Mote: the game day its body was taken away (disabled), or 0. The DLL brings it back after the game's own respawn time.
- `SP_NightSight`, `AB_RingSmoke` and `AB_Lantern` are added and removed by the DLL only; no enchantment may carry them as well.
- Animations name the draugr's old sound markers (`NPCDraugrAttack`), whose descriptors end in `SD`: the DLL takes `SD_<marker>` or `SD_<marker>SD`. Names it looks
  for: NPCDraugrAttack, NPCDraugrAlcoveExitA, NPCDraugrAlcoveExitB, NPCDraugrCombatIdle1HMTauntA, -B, -C, NPCDraugrCombatIdle2GSTauntA,
  NPCDraugrCombatIdleShieldRally, NPCDraugrVoiceTaunt, NPCWispAmbush, NPCWispAmbush2D, NPCWitchlightAttack. The copies of the taunts must lose the vanilla
  conditions on the draugr's races, or they stay silent.

**Creature records** (`tools/esp/Creatures.cs`), besides the names above:
- `VT_`, `AT_`, `QU_Voice` + `Husk`, `Maiden`, `Mote`: voice type, idle sound, and the quest that makes them cry out when hit, dying or noticing somebody. The quests run
  from the start of the game, so the plugin has a `Seq/TerrorsOfTheVoid.seq`.
- `AB_Husk` and `AB_Maiden` hold the vanilla script `magicAttachAshPileOnDeath`: 1.25 s after death it attaches `AC_BlackAsh`, 1.65 s later the body is invisible. The DLL
  need not make ash. A Mote has none.
- `KW_Cold` and `KW_Poison` are also on the NPCs themselves. NPCs with poison have no vanilla eye glow (it is blue): the green one is Dark Light's to draw.
- Hits and smoke without Dark Light: `EF_VoidSmoke` (body), `EF_GloomSmoke`, `EF_ColdBlade`, `EF_PoisonBlade`, `EF_VoidHit`, `EF_VoidDeath`. They darken, they do not glow.
- **The Maiden's model has five pale glowing veils** that no texture set can reach (effect shaders): shapes `ArmMagic01`, `ArmMagic02`, `SideViewMagic`, `FrontVeiwMagic` (sic),
  `SkirtMagic`. `Gameplay.cpp` (`HideVeils`) hides them every frame, with or without Dark Light.
- Spells with `KW_VoidDamage` hold damage only, because `PK_Void` strengthens every effect of such a spell. Gloom, slows and the breath's stagger come from the DLL.
- `SP_EclipseCast`, `SP_FallenSunCast`, `SP_DevourCast`: right hand, 1.3 s, no Magicka, with an AI score that makes her cast them at once when she has them.
- Ambush NPCs start with aggression 0; waking them takes `Variable01` = 1 and aggression 2.
- Black texture sets: `TX_Black` (no shape of its own), `TX_BlackRags`, `TX_BlackCloth`, `TX_BlackArrow` (with the holes of the vanilla texture), `TX_Mote`.
- Weapons `WE_*`, shields `AR_*`, arrows `AM_*` with projectiles `PR_DraugrArrow`, `PR_EbonyArrow`; what an NPC carries is picked by `LL_Weapon_<Tier>_<Weapon>[_Cold|_Poison]`.
