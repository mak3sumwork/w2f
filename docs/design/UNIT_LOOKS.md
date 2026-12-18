# W2F unit looks: lore, abilities and splash notes for every champion

**Lore and locked looks per unit now live in `LORE.md`; it wins where the two disagree.**

Made 2026-12-14 from: `docs/design/ROSTER_V2.md` (abilities, copied word for word), the old `../w2f/W2F_GameDesignDocument.md` (lore, titles),
the old model notes for your own splash arts (`../w2f/server/docs/models/README.md`), the old splash-studio skies (`make_studio_skies.py`) and
the trait colours in `src/Client/Look.luau`.

**Who writes what:** fields marked **YOU** are yours: lore, look and style are your design (CLAUDE.md: never invent lore). Lines marked
*idea* are Claude's suggestions; keep, change or delete them. When a champion's look is final, copy it into `docs/units/<name>.md`.

**Status: very little lore exists.** The GDD has only The Seed and Omnilium, plus a tagline per origin. Every champion's lore line is empty.

## The world (what exists today)

* **The Seed**: the main source of all existence. The whole universe grew from this one seed; it is the source of life and of every later universe.
* **Omnilium (First Matter)**: the very first matter The Seed created; it formed the First Universe. Items (Omnilium Helmet, Vest, Heart, Seed, Orb),
  the Nature plants ("Omnilium-born") and Les come from it.
* **Work to Fight**: the game's identity (WORK_MECHANICS.md). Decided 2026-12-14: units stay normal; the work theme lives in the systems and the
  world (hiring, contracts, Workers, the Train, Coal / Ruby / Diamond), not in the champions' costumes.
* **YOU:** the conflict (why the origins fight), who the player is, how the islands and the railway fit in.

## Origins: mood and colours

Game colour = the trait colour the client already uses (`Look.TRAIT_COLOR`), so splash, VFX and HUD match. The mood palettes come from the old splash-studio skies
(made by Claude in demo 1.6): a starting point, not a decision.

| Origin | Tagline | Game colour | Mood / background palette | Members |
|---|---|---|---|---|
| Helios | The Sun's Wrath | `#FFBE3C` | dusk to blazing sunset: deep violet top, orange-red, gold, a blazing sun with rays | Syra, Solis, Sunna, Alesk, Aureon |
| Selini | The Moon's Path / The Moon's Shadow | `#AABEFF` | night sea: near-black navy, deep blue, teal water glow, a big pale moon | Nyx, Lunis, Baira, Myna, Sola |
| Phaisa | The Void's Hunger | `#9646D2` | void: black-purple, magenta and pink nebula, a jagged rift of light, dark spires | Null, Xul, Ravik, Kryx, Nihila |
| Coregons | The Lost Life | `#96C878` | haunted: black-green, cold ghost-teal light, mist, dead trees | Bone, Rot, Grave, Soul, Lich |
| Hexagon | The Perfect Equation | `#3CDCE6` | tech: dark navy, cyan hex grid, light beams, tall spires | Bit, Cyla, Faire, Vector, Hexa |
| Najmi | The Cosmic Link | `#FF82C8` | deep space: black, violet star band, gold dust, comets | Mira, Orion, Myna, Vega |
| Nature | The Living Forest / The First Forest | `#50BE50` | forest: deep green, warm yellow light, sun rays through trees | Moss, Thorn, Fern, Gorse, Oakheart, Sylva |
| Omnilium | First Matter | `#F5F0D7` | teal-to-cream sky, pale gold: the first matter, older than everything | Les, Lum (returning) |

Unique traits: **Blade Brothers** (Lunis + Sola, `#C8D2F0`), **Hexa** (the mech, `#FF783C`).

## Style lock (fill in before the first splash)

* **Style words (the same in every prompt), YOU:** _e.g. painterly digital fantasy illustration, vibrant saturated colours, dynamic action pose, dramatic rim lighting_
* **Anchor splash (style reference for all others), YOU:** _not chosen yet (planned: Alesk)_
* **Format:** wide 16:9 splash; the character must also read as a square crop (shop card / portrait). Full body, clear silhouette.
* **Never in a prompt:** another game's name or a real champion's name.
* **What you said about splashes before (FEEDBACK V11):** drawn illustrations, not rendered 3D models.

## Champions (35 + Lum returning)

Order: cost, then the roster's order. Range 1 = melee, 2-4 = ranged (a ranged unit's splash usually shows the shot, a melee one the impact).

### Bit (1-cost) | Hexagon / Duelist | Fighter, melee

* **Title, YOU:** _none yet_
* **Breakthrough:** Dashes through his target to the hex behind it, dealing 200/300/450 physical damage, then fights whoever stands there. His next 3 attacks gain 50% Attack Speed. If that hex is taken, he stops on the nearest free hex.
* **Why unique:** Frontliner that relocates into the enemy backline mid-fight on every cast.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): sword, cyan glow
* *Idea, splash moment:* mid-dash straight through an enemy, afterimage trail behind him
* **Splash status:** not started

### Bone (1-cost) | Coregons / Bruiser | Tank, melee

* **Title, YOU:** _none yet_
* **Skull Bash:** Bashes his target for 170/255/385 physical damage and stuns it for 1.5 s.
* **Passive:** Rattle Back: the first time Bone dies in a fight, he falls apart and reassembles 2 s later on the same hex with 30/40/60% of his max Health.
* **Why unique:** The only unit that comes back by itself. A 1-cost frontliner that has to be killed twice.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): club, bone-white
* *Idea, splash moment:* skull-bash impact; loose bones floating as he reassembles (his revive)
* **Splash status:** not started

### Mira (1-cost) | Najmi / Mystic | Support, range 3

* **Title, YOU:** _none yet_
* **Starbound Tether:** Tethers herself for 5 s to the ally that dealt the most damage in the last 5 s: 30% of the damage that ally takes is redirected to Mira, and the ally gains 30/40/60% Attack Speed. Mira gains a 150/225/340 shield for the duration.
* **Why unique:** A 1-cost bodyguard that finds your carry by itself.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): (as Mira) halo + staff
* *Idea, splash moment:* a glowing star-thread from her to an ally she guards; shield shimmer around her
* **Splash status:** not started

### Moss (1-cost) | Nature / Bastion | Tank, melee

* **Title (old GDD):** The Mossback
* **Barkskin:** Gains a 260/390/585 shield for 4 s and roots every adjacent enemy for 1 s.
* **Passive:** Moss Bed: +6 Armor and Magic Resist for each adjacent ally (up to 4 allies, +24).
* **Why unique:** Only unit whose stats depend on where your OTHER units stand: positioning puzzle.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): two pauldrons + round shield, green glow
* *Idea, splash moment:* rooted stance, bark shield closing over him, roots grabbing at enemies' feet
* **Splash status:** not started

### Nyx (1-cost) | Selini / Bastion | Tank, melee

* **Title, YOU:** _none yet_
* **Nightfall:** Gains a 250/375/565 shield for 3 s and blinds every adjacent enemy for 1.5/2/2.5 s (their basic attacks miss).
* **Why unique:** The only Blind in the game: the cheap answer to attack-damage carries.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): (old Phaisa Nyx) axe
* *Idea, splash moment:* darkness spilling from her shield, enemies' eyes covered by shadow (the blind)
* **Splash status:** not started

### Syra (1-cost) | Helios / Marksman | Marksman, range 4

* **Title, YOU:** _none yet_
* **Sunpierce Arrow:** Fires a sun arrow through her target and every enemy in a straight line behind it. The first enemy takes 180/270/405 physical damage; each enemy after it takes 25% more than the one before.
* **Why unique:** Only spell that gets STRONGER the more enemies it passes through: punishes boards that stand in lines.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (look):** broad-shouldered archer in a wide lunge; leather and bronze armour, pteruge skirt, cape, a braid; great recurved bow of living flame with a nocked arrow
* *Idea, splash moment:* a sun arrow tearing through a line of enemies, growing brighter with each one
* **Splash status:** not started

### Rot (1-cost) | Coregons / Sorcerer | Caster, range 4

* **Title, YOU:** _none yet_
* **Plague:** Poisons his target for 260/390/585 magic damage over 4 s and Wounds it (-33% healing). If the target dies while poisoned, the plague jumps to the nearest enemy with a fresh duration.
* **Why unique:** Contagion: the only damage that spreads by itself when its target dies.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (DROPPED by you 2026-12-14, see LORE.md):** hulking hunched treant of black bark and moss; horns; glowing green eyes; tendril maw; clawed arms; dripping slime
* *Idea, splash moment:* green plague cloud leaping from a falling body to the next victim
* **Splash status:** not started

### Thorn (1-cost) | Nature / Marksman | Marksman, range 4

* **Title (old GDD):** The Bramble Archer
* **Bramble Traps:** Throws bramble traps under her target and the 2 enemies nearest it. 0.75 s later, any enemy standing on a trap is rooted for 1.5/1.75/2 s and takes 140/210/315 physical damage. A trap nobody stood on stays on its hex for 5 s and catches the next enemy that steps there.
* **Why unique:** Only champion that places traps on the board: rewards hitting units that are about to move.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): bow + leaf crown, green glow
* *Idea, splash moment:* throwing bramble traps; thorny snares bursting up from the ground
* **Splash status:** not started

### Fern (2-cost) | Nature / Mystic | Support, range 3

* **Title (old GDD):** The Greenmender
* **Verdant Bloom:** Heals the 3 allies with the lowest Health for 170/255/385. Healing beyond max Health becomes a shield for 4 s.
* **Why unique:** The healer whose heal is never wasted: overheal turns into shields.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff + leaf crown
* *Idea, splash moment:* flowers blooming over allies, overflow turning into leafy shields
* **Splash status:** not started

### Gorse (2-cost) | Nature / Bruiser | Tank, melee

* **Title (old GDD):** The Thornblade (title of old Gorse)
* **Thornwhirl:** Spins, dealing 150/225/340 physical damage to adjacent enemies and making them bleed for 90/135/205 over 3 s. For 4 s after, he reflects 30/35/45% of the basic-attack damage he takes back to the attacker as magic damage.
* **Why unique:** Reflect: the attack carry's nightmare. Only unit that punishes being hit.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): (as Gorse) sword + dagger + pauldron, red glow
* *Idea, splash moment:* spinning in a whirl of thorns, blood-red sparks
* **Splash status:** not started

### Grave (2-cost) | Coregons / Mystic | Support, range 3

* **Title, YOU:** _none yet_
* **Raise the Dead:** Raises Skeletons on the nearest empty hexes: 1 on his first cast, 2 on his second, 3 on every cast after that. Skeletons have 350/525/790 Health and 30/45/68 Attack Damage and last until they die.
* **Why unique:** An army that grows every cast: the longer the fight, the bigger it gets.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff
* *Idea, splash moment:* skeletons clawing out of the ground around him, more rising behind
* **Splash status:** not started

### Lunis (2-cost) | Selini / Assassin, Blade Brothers | Assassin, melee

* **Title (old GDD):** The Crescent Shadow
* **Crescent Slash:** Slashes in a cone 2 hexes long for 170/255/385 physical damage. On a kill, every enemy loses track of him for 1.5 s.
* **Passive:** Shadow Dive: at the start of combat, jumps behind the farthest enemy and is untargetable for 1.5 s.
* **Why unique:** Half of the Blade Brothers. Opens every fight in the enemy backline.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): sword
* *Idea, splash moment:* a crescent cone slash, half vanished into shadow (opens behind the enemy)
* **Splash status:** not started

### Null (2-cost) | Phaisa / Bastion | Tank, melee

* **Title, YOU:** _none yet_
* **Inversion:** Swaps places with the enemy farthest from him (usually their backline carry). Both are stunned for 1/1.25/1.5 s, and Null gains a 300/450/675 shield for 4 s. The pulled enemy now stands in front of your frontline.
* **Why unique:** Position swap: drags the enemy carry into your team. Nothing else moves an enemy that far.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): orb over left palm, violet glow
* *Idea, splash moment:* two figures swapping places through a void rift
* **Splash status:** not started

### Orion (2-cost) | Najmi / Marksman | Marksman, range 4

* **Title, YOU:** _none yet_
* **Star Link:** Fires a star bolt at his target for 230/345/520 physical damage and links it to the 2 enemies nearest it for 4 s: 30/35/40% of all damage a linked enemy takes is also dealt to the other linked enemies.
* **Why unique:** Damage sharing between ENEMIES: turns your carry's single-target damage into splash.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): bow
* *Idea, splash moment:* a star bolt linking three enemies with a constellation line
* **Splash status:** not started

### Solis (2-cost) | Helios / Duelist | Fighter, melee

* **Title, YOU:** _none yet_
* **Solar Duel:** Strikes his target for 220/330/495 physical damage and challenges it to a duel for 5 s: they deal 30% more damage to each other and 50% less to everyone else. If the target dies during the duel, Solis heals 25% of his max Health and gains 10/15/23 Attack Damage for the rest of the fight.
* **Why unique:** Duel: locks one enemy into a 1v1. Great into a single enemy carry or tank.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): gold glow
* *Idea, splash moment:* a one-on-one duel, a ring of sunlight closing the two of them in
* **Splash status:** not started

### Xul (2-cost) | Phaisa / Sorcerer | Caster, range 4

* **Title, YOU:** _none yet_
* **Void Siphon:** Deals 260/390/585 magic damage to his target and steals 30/40/60 Mana from it, giving that Mana to the ally closest to casting.
* **Why unique:** Mana thief: delays the enemy's spell AND speeds up yours. The anti-caster.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): violet glow
* *Idea, splash moment:* drawing a blue mana stream out of an enemy into his hand
* **Splash status:** not started

### Baira (3-cost) | Selini / Sorcerer | Caster, range 4

* **Title (old GDD):** Tidecaller of the Deep
* **Crashing Tide:** Summons 3 tidal waves, 0.4 s apart, each crashing on the largest group of enemies for 120/180/270 magic damage within 1 hex. A wave deals 25% more to enemies the previous wave hit (up to +50% on the third).
* **Why unique:** Stacking waves: rewards enemies that clump. The designer's own champion, kept as designed.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (look):** blue-skinned sea sorceress in a swimming pose; coiling scaled tail with a dorsal ridge, hip fins, trailing fantail; shell armour; flowing hair; coral trident staff with a glowing orb; a wave orb in her other hand
* *Idea, splash moment:* three tidal waves crashing down on a cluster of enemies
* **Splash status:** not started

### Cyla (3-cost) | Hexagon / Marksman | Marksman, range 4

* **Title (old GDD):** Eye of Hexa
* **Two Guns (passive, no Mana):** SPIN-UP: each attack grants +5% Attack Speed (up to 10 stacks). After 18/18/16 attacks she switches to ROCKETBOX for the rest of the fight: every attack fires 3 rockets at random enemies for 70/105/160 physical damage each (they can crit).
* **Why unique:** Changes form mid-fight: starts as a spinning gun, ends as a rocket launcher.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): rifle + shoulder rocket, cyan glow
* *Idea, splash moment:* both forms at once: spinning gun barrel, rocketbox opening behind her
* **Splash status:** not started

### Faire (3-cost) | Hexagon / Duelist | Fighter, range 2

* **Title (old GDD):** Arm of the Future
* **Temporal Stun:** Deals 260/390/585 magic damage to her target and stuns it for 1 s, plus 1 s for every 400 damage she dealt to it in the last 5 s (up to 3 s). Adjacent enemies are stunned for 60% as long.
* **Passive:** Arm of the Future: also casts Temporal Stun the moment she dies.
* **Why unique:** Stun that scales with HER damage, and a last cast from the grave.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): gauntlet on right arm
* *Idea, splash moment:* time frozen around her target: clock-like glyphs, a stun that stops the world
* **Splash status:** not started

### Oakheart (3-cost) | Nature / Bruiser | Tank, melee

* **Title (old GDD):** The Rooted
* **Uproot & Hurl:** Picks up the nearest plant or frontline ally (Bastion or Bruiser) and hurls it onto the largest group of enemies: enemies within 1 hex take 200/300/450 magic damage and are knocked up for 1/1.25/1.5 s, and the thrown unit lands there. With nobody to throw, he leaps there himself. Heals 15% of his max Health.
* **Why unique:** Throws your own units into the enemy. Plays with Nature's plants and every tank.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): antlers + club + pauldron
* *Idea, splash moment:* mid-throw, hurling an ally (or a tree) onto the enemy
* **Splash status:** not started

### Ravik (3-cost) | Phaisa / Assassin | Assassin, melee

* **Title, YOU:** _none yet_
* **Cull:** Blinks next to the enemy with the lowest Health and strikes for 300/450/675 physical damage. If it kills, Ravik casts Cull again at once (up to 2 extra times per cast).
* **Why unique:** Kill-chain resets: one cast can wipe a damaged backline.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (look):** (your splash of old Ravik) hooded shadow assassin; purple eyes; grey wraps, ragged cloth; two curved purple daggers with dark-energy swirls
* *Idea, splash moment:* blinking from kill to kill, three afterimages on three victims
* **Splash status:** not started

### Soul (3-cost) | Coregons / Bruiser | Tank, melee

* **Title (old GDD):** The Lost Vessel
* **Soul Rend:** Deals 250/375/565 physical damage to his target and permanently steals 15/20/30% of its Attack Damage and Armor for the rest of the fight.
* **Passive:** Undying Shell: starts combat with a shield worth 40% of his max Health that never expires. Each of his attacks restores 3% of his max Health as shield. Soul cannot be healed.
* **Why unique:** Steals stats from enemies, and lives on a shield instead of Health.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (look):** rust-black spiked knight; chains; green runes; colossal notched greatsword
* *Idea, splash moment:* ripping a ghostly piece of power out of an enemy; his body wrapped in a green spectral shell
* **Splash status:** not started

### Sunna (3-cost) | Helios / Mystic | Support, range 3

* **Title (old GDD):** Dawnkeeper
* **Dawn Mark:** Heals the 2 allies with the lowest Health for 150/225/340 and marks them for 4 s. A marked ally that would die instead stays at 1 Health, becomes untargetable for 1 s and heals 25/30/40% of its max Health.
* **Why unique:** Cheats death: the only champion that prevents a kill.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff + halo
* *Idea, splash moment:* dawn light around an ally who should be dead, refusing to fall
* **Splash status:** not started

### Alesk (4-cost) | Helios / Bastion | Tank, melee

* **Title (old GDD):** Protector of Helios
* **AESA - Solar Aegis:** Gains a shield worth 30/35/50% of his max Health for 4 s and taunts every enemy within 2 hexes for 2 s (they must attack him). When the shield breaks or ends, it bursts: enemies within 2 hexes take 150/225/450 magic damage plus 100% of the damage the shield absorbed.
* **Passive:** Helios Plating: every Helios Rally recasts Solar Aegis at 50% strength.
* **Why unique:** Stores damage and gives it back: the harder you hit him, the harder the burst. The designer's own champion, rebuilt as a real 4-cost.
* **Lore, YOU:** _2-3 lines_
* **Your old splash (DROPPED by you 2026-12-14: now gold-and-white sun-forged armor, see LORE.md):** dark-iron golem; ribbed domed pauldrons with rune discs; helm with glowing teal eyes; teal gem in the breastplate; cracked tower shield; huge gauntlets
* *Idea, splash moment:* taunting with the shield raised, the shield cracking and about to burst with stored light
* **Splash status:** not started

### Kryx (4-cost) | Phaisa / Duelist | Fighter, melee

* **Title, YOU:** _none yet_
* **Devour:** Bites his target for 380/570/1140 physical damage. If the bite leaves it below 20/25/30% Health, Kryx devours it (instant kill) and gains +20 max Health PERMANENTLY, for the rest of the match. The counter shows on the unit.
* **Why unique:** The only unit that grows across the whole match. Every round he eats, he keeps.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): axe, purple tint
* *Idea, splash moment:* jaws open, devouring; a trophy counter (marks, scars, teeth) on his body
* **Splash status:** not started

### Lich (4-cost) | Coregons / Sorcerer | Caster, range 4

* **Title, YOU:** _none yet_
* **Soul Harvest:** Drains his target for 480/720/1440 magic damage over 2 s, healing himself for 100% of it. If the target dies during the drain, it rises on YOUR side as a Thrall with 40/50/70% of its max Health for the rest of the fight (basic attacks only, no ability).
* **Why unique:** Turns enemies into allies. Coregons' necromancer.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff, green glow
* *Idea, splash moment:* draining a soul; the dead rising behind him as his thralls
* **Splash status:** not started

### Myna (4-cost) | Najmi, Selini / Mystic | Support, range 4

* **Title:** The Echo (user 2026-12-14; old GDD had "The Tidecaller", which stays Baira's)
* **Lunar Echo:** Listens for 5 s: the next ability cast by an enemy within 4 hexes is copied, and Myna casts it at 80% power from her own position, for her team. If no enemy casts, she heals the 2 allies with the lowest Health for 250/375/750 when the 5 s end.
* **Why unique:** Steals the enemy's best spell and uses it against them.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff, blue tint
* *Idea, splash moment:* listening pose, an enemy's spell copied and mirrored in her hands
* **Splash status:** not started

### Sola (4-cost) | Selini / Assassin, Duelist, Blade Brothers | Assassin, melee

* **Title (old GDD):** The Waning Blade
* **Waning Moon Waltz:** Dashes to the enemy with the lowest Health and slashes 4 times over 1 s for 110/165/330 physical damage each (can crit). Blade Brothers: if Lunis is fighting, he blinks in on every slash and strikes the same enemy for 120% of his Attack Damage.
* **Why unique:** The other half of the Blade Brothers: a real two-champion combo.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): sword + dagger, pale blue glow
* *Idea, splash moment:* a four-slash moon waltz, Lunis blinking in beside Sola (Blade Brothers)
* **Splash status:** not started

### Sylva (4-cost) | Nature / Marksman | Marksman, range 4

* **Title (old GDD):** The Starseed Ranger
* **Turn of Seasons:** Each cast is the next season, in order, then it loops. SPRING: heals every ally for 12/15/20% of their max Health. SUMMER: 5 arrows at random enemies for 120/180/360 physical damage each (can crit). AUTUMN: every enemy loses 30% Armor and Magic Resist for 5 s. WINTER: freezes (stuns) the 3 nearest enemies for 1.5/1.75/2.5 s and deals 150/225/450 magic damage to them.
* **Why unique:** Four spells in one, always in the same order: you can plan around which season comes next.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): bow + halo + leaf crown
* *Idea, splash moment:* the four seasons split across the image: spring, summer, autumn, winter
* **Splash status:** not started

### Vector (4-cost) | Hexagon / Marksman | Marksman, range 4

* **Title, YOU:** _none yet_
* **Calculated Barrage:** Fires 12 shots over 1.5 s. Each shot picks the enemy with the lowest Health AT THAT MOMENT and deals 45/68/135 physical damage, ignoring 40% Armor.
* **Passive:** Every 3rd attack also hits the enemy nearest his target for 60% of his Attack Damage.
* **Why unique:** A finisher that spreads kills: every shot re-aims at whoever is weakest.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): rifle + mech pack + pauldron, cyan glow
* *Idea, splash moment:* a barrage of 12 shots, each with its own aim line
* **Splash status:** not started

### Aureon (5-cost) | Helios / Sorcerer | Caster, range 4

* **Title:** The Sun Empress (user 2026-12-14; old GDD: The Sun Emperor)
* **Solar Judgment:** Raises a sun above the largest group of enemies; 1.5 s later it falls: 380/570/2280 magic damage to enemies within 2 hexes, a burn of 3% of their max Health per second for 5 s, and a 280/420/1680 shield for 4 s on every ally standing inside.
* **Passive:** Each Helios Rally gives Aureon 30 Mana.
* **Why unique:** A delayed strike that also shields your units in the blast zone.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff + crown + halo, gold glow
* *Idea, splash moment:* a sun falling from the sky onto the enemy, allies shielded in its glow
* **Splash status:** not started

### Hexa (5-cost) | Hexagon / Bastion, Hexa | Tank, range 2

* **Title (old GDD):** The Walking Equation
* **Overdrive:** Gains a 400/600/2400 shield (+10% of his max Health) for 4 s and channels for 4 s: every second a laser hits his target for 250/375/1500 physical damage and the enemies up to 3 hexes behind it for 30% of that, while 4 missiles a second hit random enemies for 15/23/90 each.
* **Passive:** Pilot: see the Hexa trait. The ally directly behind him climbs in at the start of combat.
* **Why unique:** A mech piloted by one of your own units. Your best idea in the whole roster.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): two gauntlets + mech pack + shoulder rocket, cyan glow
* *Idea, splash moment:* a mech with a pilot inside the cockpit, laser + missiles firing
* **Splash status:** not started

### Les (5-cost) | Omnilium / Bastion | Tank, melee

* **Title (old GDD):** Wall of Omnilium
* **Wall of Omnilium:** Roots the 3 closest enemies for 1/1.5/3 s, then enters Wall Mode for 4/5/15 s: roots himself, gains 40/50/100% max Health, Armor and Magic Resist, and heals for 15% of the damage he takes. Allies in his row are immune to crowd control while the wall stands.
* **Why unique:** Turns a whole row of your board into a CC-immune zone: real positioning decisions.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): giant, stone grey, pale gold glow
* *Idea, splash moment:* a living wall of Omnilium, a row of allies standing safe behind him
* **Splash status:** not started

### Nihila (5-cost) | Phaisa / Assassin | Caster, range 3

* **Title (old GDD):** The Void Empress
* **Devour Reality:** Banishes the 2 strongest enemies (highest cost x star) for 3/4/8 s: they leave the fight completely (cannot act, cannot be hit). When they come back they take 450/675/2700 magic damage, and any left below 20/25/100% Health is executed.
* **Why unique:** Removes the enemy's best two units from the fight. Nobody else can do that.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): crown + orb over left palm, violet
* *Idea, splash moment:* two enemies being swallowed into the void, the board going dark
* **Splash status:** not started

### Vega (5-cost) | Najmi / Sorcerer | Caster, range 4

* **Title (old GDD):** The Supernova
* **Starfall Channel:** Channels for 4 s: every 0.5 s a star hits a random enemy for 120/180/720 magic damage (8 stars). If the channel finishes, a supernova hits EVERY enemy for 400/600/2400 magic damage. A stun, knock-up, root-pull or displacement on Vega breaks the channel (no supernova).
* **Why unique:** Risk and reward: protect her for 4 s and she ends the fight.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_
* Old UE5 stand-in props (Claude's, not your design): staff
* *Idea, splash moment:* a channel of falling stars ending in a supernova
* **Splash status:** not started

### Lum (4-cost) | Omnilium / Bruiser | Tank, melee | RETURNING (user, 2026-12-14; spec not built yet)

* **Title (old GDD):** Guardian of Omnilium
* **Guardian's Punch (planned):** Charges the enemy that has dealt the most damage this fight and punches it for 330/495/990 physical damage, knocking it back 2 hexes and stunning it for 1.5/1.75/2 s. Lum gains a 200/300/600 shield for 4 s.
* **Duo:** Les's partner. Omnilium (2) = Les + Lum.
* **Lore, YOU:** _2-3 lines_
* **Look, YOU:** _body, outfit, weapon, colours_ (user 2026-12-14: a strong, muscular, attractive woman warrior; long black hair, a scar, heavy pale gold gauntlets, barefoot; Les is the stone giant)
* Old UE5 stand-in props (Claude's, not your design): giant, crown, stone grey
* *Idea, splash moment:* a huge punch sending an enemy flying, Les's wall standing behind him
* **Splash status:** not started

## Special units (need art later, lower priority)

* **Vyolith:** Phaisa (4) reward. Charges down the longest enemy line, knocks up.
* **Phaisa Queen:** Phaisa (5) at level 9+. Huge (takes 2 board slots), CC immune, spits acid at 3 enemy groups. Old stand-in: crown + claws, violet.
* **Skeleton:** Grave's summon. Old stand-in: bone-white.
* **Thrall:** A dead enemy raised by Lich: probably the enemy's own model with a ghost tint, no art of its own.
* **Lost Soul:** Coregons (3/5). Untargetable ghost, echoes damage. Old stand-in: glowing blue.
* **Invention:** Hexagon's machine on the back-right hex. Fires the modules.
* **Stonebark:** Nature (2) plant, a stump that taunts.
* **Blossom:** Nature (4) plant, never attacks, buffs Nature allies. Old stand-in: pink glow.
* **Protector:** Nature (6) plant that fights.

## Open questions for you

* Alesk's old splash glows teal, but Helios is gold (`#FFBE3C`). Keep teal as his own accent, or go gold so he reads as Helios?
* Rot's old splash is a treant (bark, moss): he is Coregons now, not Nature. Keep that look or make him undead?
* Ravik keeps its old splash? (hooded void assassin look)
* Do the old titles stay, and who gets one (Bit, Bone, Mira, Nyx, Syra, Rot, Grave, Null, Orion, Solis, Xul, Ravik, Kryx, Lich, Vector have none)?
