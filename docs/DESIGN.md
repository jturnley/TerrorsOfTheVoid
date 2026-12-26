# Terrors of the Void: creature design

Status: draft 3, 2026-12-25. The first version is built: plugin, DLL, sounds, textures and placement. It passes its offline checks, but nothing has been
seen or heard in game. All numbers are starting values to tune in play. Not in this version: Heart of the Void and Umbral Oil.

## Ground rules

- Three creatures of our own: own races, NPCs, skins, spells, sounds and loot in `TerrorsOfTheVoid.esp` (ESL-flagged). **Vanilla draugr, wispmothers
  and wisps are never touched**; the plugin's present reskinning and renaming of them is removed. The DLL knows our creatures by race.
- No new animations. What the bases can do:

| | Can do | Cannot do |
|---|---|---|
| Husk (draugr) | All draugr weapon attacks with heavy chops, bows, shields, shouts, climb out of the ground | Spells with a two-handed weapon, bow or shield |
| Maiden (wispmother) | Two swipes, a push, right-hand spells (bolt, stream, self), ambush | Shouts, left-hand spells |
| Mote (wisp) | One dive attack, stagger | Any spell or death animation |

- Dark Light draws 8 bodies of darkness a frame for everything together, 12 capsules each. It ignores lights on projectiles, explosions and spells, so
  our DLL draws every attack as a body.
- **Damage never depends on the drawing.** It always comes from a spell with the creature as caster: magic damage, resisted by magic resistance.
- **The DLL owns the special attacks.** Spells have no cooldown in the game's records, so it offers a spell when its timer is ready and takes it away
  after the cast. It also moves Grasping Dark and Fallen Sun, which no projectile record can do.
- No Papyrus scripts.
- **Vanilla models throughout**: the game's own draugr, wispmother, wisp and weapon meshes, made black with texture sets in our records (no shine, no
  reflection map). Nothing is modelled or copied from other mods. A black texture works in VR and without Shader Bridge too; Dark Light's
  pure black goes on top where it can.

### State

- Lasting (feedings, Fallen Sun used, ambush awake, an ember still owed): spare actor values on the creature, cleared when its cell resets. To be proven over save and load;
  if they do not survive, an SKSE co-save.
- Everything else (a sun or serpent in flight, timers, drawings) is dropped on load, when the player enters another place, when the caster
  unloads or when it dies.

## Gloom: what they share

Their attacks leave **Gloom** on the target for 6 seconds: darkness clings to it.

- Drains 3 Magicka and 3 Stamina a second.
- Our creatures do 25% more damage to the target.
- **Light switches both off**: a torch, or Candlelight. So light always helps, and a Maiden's first job is to put it out.

It refreshes and never stacks: the DLL ends the old one before it casts the new one, since the game would keep one from every caster. The perk has one
entry for blows and one for our damage spells only. It strengthens all of a spell, so slows and staggers are in spells of their own.
An effect icon shows it, because its drawing is the first to go when places run out.

**Limits for the whole group:** slows do not add up; one Grasping Dark per target every 8 s; no stagger within 4 s of the last.

## Void Husk

**Role:** ambusher and brawler, in groups. **Look:** nothing but a mass of dark light. No body, core or smoke: the light is missing where one would be, out to
170 units from its skin, and two sharp eyes hang in it, above a pure black weapon that reflects nothing. No helmet or armour.

**Night falls.** While Husks fight the player or his friends, day turns into night: light is taken from the whole picture, the sky included, within 2.5 s, and
comes back 5 s after the fight. Deepest with a Spectre or King, and with every further Husk. A torch or Candlelight holds it off within 700 units; the rings see
through four fifths of it. Settings for outside and inside.

| Tier | Levels | Health | Carries what this draugr carries | Attacks | Share |
|---|---|---|---|---|---|
| Void Husk | 8-25 | 200-370 | Ancient Nord sword, war axe, greatsword, battle axe or bow; some iron shields | Rise | 65% |
| Void Shadow | 13-35 | 370-590 | the same, more of them honed | + Grasping Dark | 28% |
| Void Spectre | 20-45 | 690-940 | honed Ancient Nord or ebony; Orcish, elven or ebony bow; some ebony shields | + Last Breath | 7%, the ordinary Husks of the top tier |
| **Void King**, boss, does not respawn | 40-60 | 1400-1700 | ebony greatsword or battle axe, always cold or poison | + Black Passage | 5 in the world |

- **Weapons.** Own copies of the vanilla weapons, same mesh, damage and speed, in black. Damage perks as on a draugr of the same rank. Shields and arrows are
  black as well.
- **They never drop them**: weapon, shield and arrows are marked "can't drop" and hidden from the body, and vanish with it.
- **Enchantments: only cold or poison.** About one in ten Husks, one in four Shadows, every Spectre; half cold, half poison.
  - *Cold*: as strong as the vanilla draugr weapon of that rank (of Cold, of Frost, of Ice), which are nearly all cold already. Slows as usual.
  - *Poison*: ours, since draugr have none. The same damage in total, spread over 4 seconds, stopped by poison resistance.
- **How they look.** Instead of blue frost or green vapour, black smoke runs along the blade. *Cold* grows short black shards when it hits, and the eyes are
  pale blue. *Poison* drips black from the edge, and the eyes are sickly green. So you can see which is coming.
- **Gloom** comes with every blow or arrow that is not blocked.
- **Rise.** For about a third. A pool of darkness spreads, then it climbs out (6 s, vanilla animation). Each needs its own variant, a linked
  ground-ambush marker, and the DLL to wake it when the player comes near or something hits it.
- **Grasping Dark.** A heavy chop drives the weapon into the floor and sends a serpent of darkness along it at 600 units a second, over steps, stopped by
  walls. 12 / 20 damage and a 40% slow for 2 s. Sidestep it: it hits up to 40 units from its middle, about as wide as it looks. An archer's arrow leaves a small pool of darkness where it lands instead.
- **Last Breath** (shout, every 20 s). Light drains towards the Spectre for half a second, then a cone of black smoke rolls out to 600 units:
  30 damage, stagger, Gloom.
- **Black Passage** (King only, at two thirds and one third of his health). He sinks into a pool of darkness that slides across the floor to behind his target,
  takes 2 s, and rises swinging. He cannot be hurt inside it; the pool shows where he will come up. Walls stop it, so he comes up in front of them.
- **Death.** It collapses into a pool that gives Gloom for 5 s, and leaves a black ash pile to loot.

One Spectre to a site at most, in the last room; in the five largest barrows a King stands there instead. Neither is placed where low-level characters are sent early, such as Bleak Falls Barrow.

## Void Maiden

**Role:** rare boss, one to a site. She takes your light, then uses the dark. **Look:** solid black, reflecting nothing, trailing smoke.

| | Levels | Health | Black Lance | Fallen Sun |
|---|---|---|---|---|
| Void Maiden | 15-30 | 476-611 | 45 | 80 |
| **Void Queen**, does not respawn | 40-60 | 1001-1181 | 75 | 140 |

- **Black Lance** (1.3 s wind-up). A long spear of darkness with an ember at the tip. Adds Gloom. Always available to her.
- **Cast Out** (push, close range). Little damage, large stagger, a ring of darkness.
- **Eclipse** (every 30 s). Light drains towards her for 1.3 s, then everything within 900 units goes dark for 4 s. Takes the torch out of your hand, ends
  Candlelight, then applies Gloom. No damage. You can light up again at once.
- **Fallen Sun** (once, at half health). A black sphere with a glowing rim drifts after her target at 130 units a second, slower than walking backwards.
  After 6 s, or when it meets a wall, it falls in on itself within 350 units, a quarter as strong at the edge. If she dies first it fades harmlessly.
- **Devour** (below 60% health). She draws in a Mote within 600 units, 1.3 s, with a visible tether: heals 15% plus 3% per feeding. Twice a fight at most,
  12 s apart. Killing the Mote or staggering her stops it. **Kill her Motes first**: the reverse of the vanilla wispmother.
- **Death.** She folds into a point and leaves a black ash pile.

Eclipse and Fallen Sun never come within 6 s of each other.

## Void Mote

**Role:** swarm, worse the longer it is left. **Look:** an orb of darkness around an ember, with short tendrils.

| | Levels | Health | Dive | Collapse |
|---|---|---|---|---|
| Void Mote | 5-15 | 60-160 | 6 | 8 + 5 per feeding |
| Elder Mote, only with a Void Queen | 30-45 | about 300-430 | 12 | 20 + 10 per feeding |

- **Ember Drain** (dive). Damage and Gloom.
- **Feeding.** Each dive that lands feeds it, up to 3 times: the orb grows, the ember brightens, damage rises 25% a step. If the target carries light it
  **eats the light**: two steps at once, and the light goes out.
- **Collapse.** 0.8 s after death it implodes within 150 units. The warning: the ember flares, and a ring of darkness as wide as that closes in on it. A target takes at most one a second.
- A devoured Mote neither collapses nor leaves loot. Any other leaves a Dead Ember on the ground, since wisps have no body to search.

## Sunlight: what hurts them

Sun magic and sun weapons are the counter to all three kinds of darkness. What happens on a hit:

* Extra damage: half of the sun damage of the hit, at least 5, once every 0.5 s at most.
* A Husk loses its darkness for 4 s. The night of the fight opens for 4 s.
* A Husk killed by sunlight leaves no Gloom pool.
* A buried Void King comes up when a sun aura is within 250 units of him.
* A Maiden loses her Eclipse and any spell she is preparing, and turns on whoever hit her.
* A sun spell, a sun arrow or any arrow from Auriel's Bow destroys a Fallen Sun in flight.
* A sun aura (Stendarr's Aura) counts as light that nobody can put out, and keeps Gloom off its owner.

What counts as sunlight (`src/Sunlight.cpp`):

* The sun effects of Dawnguard, and any damage effect with the same name in the game's language.
* Any damage effect with a keyword that contains `DamageSun` or `SunDamage`, such as `MAG_MagicDamageSun`.
* Any hostile Restoration effect that damages health.
* Every weapon with the Meridia's Retribution effect (Dawnbreaker and versions of it from other mods), as 20 damage.
* Weapon enchantments, including ones the player made. Sunhallowed arrows burn them only when shot from Auriel's Bow, as in the game itself.

The Dawnguard Rune Axe only counts after 10 undead kills, because it has no sun damage before that. The Dawnguard Rune Hammer does not count: its enchantment
has no damage effect. Bursting Motes are planned, not built.

## Stats they share

- Resistances: Husk frost 50, poison and disease 100; Maiden frost 50, poison 100, magic 15; Mote poison 100.
- **Weak to fire:** Husk and Maiden 25, Mote 50. All count as undead; Maiden and Mote cannot be raised.
- Husk very aggressive, helps its allies; Maiden and Mote aggressive, attacking whoever comes within 768 and 1000 units. The Maiden gets enough Magicka never to run dry.
- Factions: our own, plus Draugr, Skeleton, Necromancer, Warlock, Vampire, Spider and Skeever so residents leave them alone; Wisp for Maiden and Mote.

## Sounds

Made: 49 files in `data/Sound/FX/TerrorsOfTheVoid`, by `tools/make_sounds.py`. Each is the base creature's own sound from the unmodded game, played
backwards, then given a huge reverb whose bass rings longest and loudest. Idle loops still repeat without a gap. The Maiden's and Mote's idle hums have
no bass of their own, so low octaves of themselves are mixed into their reverb.

- The voice, idle and hit sounds are set in our own records.
- **Sounds inside the animations need the DLL.** The attack clips name the vanilla sound, and a new race plays the same clips. The DLL has to swap
  the sound for our races only; editing the vanilla sound would change every draugr.
- A reversed sound is loudest late, so the quiet run-up of attacks, hits, cries of pain and steps is cut short to land with the movement. Everything
  else keeps its full swell.

## Drawing plan

| | Capsules | Solid | Reach / strength / air | Smoke reach / density |
|---|---|---|---|---|
| Husk, by tier | 11 | pure darkness (2) | 600 / 1.5, 1.75, 2 / 1 | 170 / 4 along a look through the middle |
| Maiden | 12 | 1 | 600 / 2 / 1 | 40 / 0.12 |
| Mote | 1 + tendrils; before a Collapse 1 + a ring of 11 | 0 | 300 / 2 / 1 | 40 / 0.12 |
| Black Passage | a pool that moves, the King's own place | 0 | 200 / 3 / 0.5 | 25 / 0.15 |
| Pools | flat on the floor, radius 10-12, 20 apart, axis 3-5 above it | 0 | 200 / 3 / 0.5 | 25 / 0.15 |
| Grasping Dark | 10, radius 12 to 7, 250 long, waving sideways | 0 | 150 / 2 / 0.5 | 20 / 0.2 |
| Last Breath | 300-unit fan travelling to 600 in 1 s, as fast as the damage, then 0.25 s to thin out, radius 10 to 40 | 1 | 250 / 3 / 0.5 | 60 / 0.2 |
| Black Lance | 1, radius 7, 80 long, one ember | 0 | 200 / 3 / 0.5 | 25 / 0.2 |
| Cast Out | 12 in a ring, thickness 10-15, 40 to 140 in 0.4 s, below the knee | 1 | 250 / 3 / 0.5 | 40 / 0.2 |
| Eclipse | none: the Maiden's own body changes | 1 | 1500 / 6 / 1 | her own |
| Fallen Sun | 1, radius 20 to 70 | 0 | 400 / 4 / 0.5 | 60 / 0.2 |
| Enchanted weapon | 1 along the blade, radius 3, plus shards or drips | 1 | 80 / 1 / 0 | 15 / 0.25 |
| Either ring | the wearer, 11 | 1 | 300 / 1 / 0.3 | 25 / 0.1 |
| Gloom | 1 thin | 1 | 400 / 2 / 0.5 | 0 / 0 |

- **8 places:** at most 3 for attacks, Fallen Sun included. Enchanted weapons only use places left over, then Gloom. Without one, a weapon still shows a plain
  black smoke effect from our records. Pure black weapons take no place. Creatures in sight come before those behind walls, then by distance. Pools, Rise,
  Collapse and Eclipse use the creature's own place.
- Strength no longer grows with level without limit: at high levels it hid Eclipse completely.
- **Bodies never black out the screen.** One "Darkness intensity" setting (0 to 100%) for everything, at least 15% brightness kept from bodies (the night of a fight comes on top), and attack bodies thin out near
  the camera. Fallen Sun is drawn no closer than 200 units to the player.
- Solid 0 shapes end by scaling everything to zero, solid 1 shapes by density and strength. Air fades behind walls.
- The vanilla models are black by texture and keep the vanilla draugr eye glow, or a small ember, so creatures without a place, and players without Dark Light,
  still see a void creature.

The DLL tells her spells and her push apart by reading the current spell and attack, since her animation events are the same for all of them. Event
handlers only fill a queue; drawing happens in `collect`, game changes in tasks on the main thread.

## Placement, the way Mihail does it

Every creature is placed by hand in an existing place. No leveled lists, quests or runtime distribution. Levels follow the player within each range.

| | How many | Where |
|---|---|---|
| Husks | 90-110, and 5 Void Kings | 25-30 Nordic ruins and crypts, 2-5 each, at least 700 units apart or in close pairs; 3-4 groups outside barrows. Not Ustengrav |
| Maidens | 15-25, 5 of them Void Queens | Ruins, foggy passes, haunted interiors |
| Motes | 45-65 | 2-4 around each Maiden, 300-800 units out; some alone in crypts |

- At least 600 units from every living monster Mihail's mods have placed (positions already collected).
- Only about 7 suitable crypts have no Mihail monsters, so most Husks share a crypt with his and are spaced position by position.
- Nine of the crypts looked at are marked "never resets" in the game, among them Snow Veil Sanctum and Valthume: Husks there most likely stay dead. Those
  that do reset include Shroud Hearth Barrow, Forelhost, Volskygge and High Gate Ruins, so the larger groups go there.
- Cell records copy the official game files, like Mihail's, so the mod does not depend on this load order. A patch covers what that reverts here.
- Other mods crowd some wispmother sites. Skyborn Altar and the clearing at -37, 8 are the cleanest for Maidens.

## Loot: ideas to choose from

Every body also has the gold and gems of a draugr or wispmother of its rank, and never a weapon. The models are vanilla ones in black.

| | From | Chance | What it does |
|---|---|---|---|
| **Void Ash** | Husks | 60% | Ingredient: Damage Magicka, Resist Frost, Invisibility, Fortify Sneak |
| **Dead Ember** | Motes | always | Ingredient: Damage Stamina, Damage Magicka, Resist Fire, Fortify Conjuration |
| **Living Ember** | Motes that fed 3 times | always | The reward for letting one grow. Counts as a filled common soul gem and is needed for the crafting below |
| **Black Rime**, **Black Venom** | Husks with a cold or poison weapon | 25% | Weapon poisons: three hits with that Husk's effect, black smoke on your blade included |
| **Umbral Oil** | Shadows | 10% | At a grindstone: turns one Ancient Nord weapon pure black for good. You get the look by crafting, not from their hands |
| **Snuffed Lantern** | Spectres | 15% | Held like a torch, but sheds darkness: enemies see you 25% less well. It does not stop Gloom |
| **Spell tomes** | Spectres, Maidens | 10% | Grasping Dark (Apprentice), Black Lance (Adept), Eclipse (Expert) |
| **Maiden's Veil** | Maidens | always, until one has been taken | Hood. Below 30% health it casts Eclipse for you, once every 2 minutes |
| **Heart of the Void** | Maidens | 20% | Calls a Mote to fight for you for a minute. It feeds and grows; call it back to heal by how much it ate |
| **Fallen Sun** | Void Queens | always | Staff. Throws one black sun, 5 charges |
| **Resentful Chastity Ring** | Void Queens | 15%, certain from the last | Unique, defence. See below |
| **Rebuffed Wedding Band** | Void Kings | 15%, certain from the last | Unique, offence. See below |

Suggested for the first version: the two ingredients, Living Ember, Black Rime and Venom, Snuffed Lantern, the tomes, Maiden's Veil, Fallen Sun and the
two rings. The Heart and Umbral Oil need the most extra work and could follow.

### The two rings: how they drop

One Resentful Chastity Ring from the Queens and one Rebuffed Wedding Band from the Kings in a game, each counted separately.

- Each King or Queen killed has a 15% chance to carry the ring, until it has dropped once.
- **The last one always has it** if it has not dropped yet. The first four together give 48%, so in about half of all games the ring waits with the last.
- "Last" means that no other placed King (or Queen) is still alive, whoever killed them, or that other mods have removed them. The ten are persistent
  references, so the DLL can check them from anywhere; whether a ring has dropped is kept in a global of our plugin, which the save stores.
- The ash pile holding a ring is not cleaned up.
- **They refuse to be worn together.** Putting one on takes the other off, with a message: "The rings will not suffer each other." Skyrim allows one ring
  anyway; this covers mods that allow more.

### Both rings

Vanilla rings in black.

- **Wrapped in darkness.** The same Dark Light shroud as our creatures, on your own body: smoke streams from you and the light around you dims. You stay visible
  inside it (solid 1). In first person the smoke is thinned near the camera. It holds one of the 8 places for as long as you wear it. Without Dark Light a
  plain black smoke effect takes over.
- **Sight in the dark.** Night vision made for this ring, without the blue tint of the Khajiit power. Brightening alone cannot do it: Dark Light removes up
  to 98% of the light, and there is nothing left to brighten. So for the wearer the DLL also turns the dimming our creatures, attacks and your own shroud
  cast on their surroundings down to a fifth, Eclipse included. The creatures stay dark figures. Darkness from other mods is only brightened.

### Resentful Chastity Ring (Void Queen)

- **Protection at the game's own limits.** Physical damage: armor +700, which reaches the cap (80%) without wearing anything else. Magic: resistance to magic
  +100, which reaches the cap: 85% in the vanilla game, 99% with Paths of Empyrean. Both go through the game's normal rules, so they never exceed its caps and follow mods that change them.

### Rebuffed Wedding Band (Void King)

- **Double weapon damage**, melee and bows.
- **Every hit leaves Gloom**, and the wearer gets the creatures' 25% bonus against targets that have it: two and a half times in total. Light on the target
  switches the Gloom part off, as always.
- **Heavy attacks send Grasping Dark** along the floor, every 4 s at most: 40 damage and the 40% slow.
- It gives no protection at all. That is the other ring.

## To prove in game first

1. Whether Creature Motion makes our Maiden and Mote fly, as it does the vanilla ones. It decides their height, and a Maiden hovering at 280 units would
   hardly ever land Cast Out. She is built as a caster, so she works either way; a skeleton folder of her own would keep her on the ground.
2. The ground ambush with a new race and the DLL waking it.
3. Swapping the sounds named in the animations.
4. Whether the serpent starts at the moment the chop lands, with every melee weapon.
5. Whether "can't drop" keeps weapons and shields from falling out of a dying Husk's hands.
6. Whether an effect in our records can be made to darken instead of glow, for weapon smoke without Dark Light.
7. Whether spare actor values survive a save, and whether a disabled Mote respawns.
8. Whether the ring's shroud is pleasant to play in first person.
9. The graphics cost of 8 bodies. Dark Light has never been measured in game.

A native speaker should check the Russian creature names (`tools/esp/creature_names.txt`); the loot still needs Russian ones.
