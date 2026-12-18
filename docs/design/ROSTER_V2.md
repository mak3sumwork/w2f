# W2F Roster v2 — champions, traits, stat rules

Source of truth for the Roblox roster (designed 2026-12-12). The live, editable version is the **W2F Roster v2** sheet; keep this file in sync when the sheet changes.
Claude Code: treat this as the design. Numbers are first-pass (one formula for everything) — the balance simulator decides the final ones. Don't invent abilities; ask the user.
Naming rule: no champion, ability or unit may share a name with a champion/hero or signature item from another game.

## Stat rules

Every champion's stats = role base × cost multiplier × star multiplier. Nothing is hand-tuned per champion except the listed overrides.

| Role | HP | Armor | MR | AD | AS | Range | Mana (start/max) |
|---|---|---|---|---|---|---|---|
| Tank | 650 | 40 | 40 | 50 | 0.60 | 1 | 40/100 |
| Fighter | 600 | 35 | 35 | 60 | 0.75 | 1 | 20/70 |
| Assassin | 550 | 30 | 30 | 60 | 0.85 | 1 | 0/50 |
| Marksman | 500 | 20 | 20 | 55 | 0.75 | 4 | 0/60 |
| Caster | 500 | 20 | 20 | 40 | 0.70 | 4 | 20/80 |
| Support | 550 | 25 | 25 | 35 | 0.65 | 3 | 30/80 |

| Cost | HP × | AD × | +Armor/MR | +AS | +Max Mana | Ability × (1/2/3★) | Spell budget 1★ | Pool copies |
|---|---|---|---|---|---|---|---|---|
| 1 | 1.0 | 1.0 | +0 | +0.0 | +0 | 1 / 1.5 / 2.25 | 220 | 29 |
| 2 | 1.15 | 1.1 | +5 | +0.0 | +0 | 1 / 1.5 / 2.25 | 280 | 22 |
| 3 | 1.3 | 1.2 | +10 | +0.0 | +0 | 1 / 1.5 / 2.25 | 360 | 18 |
| 4 | 1.5 | 1.35 | +15 | +0.05 | +0 | 1 / 1.5 / 3.0 | 460 | 12 |
| 5 | 1.75 | 1.5 | +20 | +0.05 | +20 | 1 / 1.5 / 6.0 | 600 | 10 |

* Stars: HP ×1 / ×1.8 / ×3.24, AD ×1 / ×1.5 / ×2.25. Armor, MR, AS, range, mana don't change with stars.
* **Rounding (halves always round UP):** Health → nearest 10 (2106 → 2110, 2105 → 2110). AD → nearest whole number (52.5 → 53). Ability numbers: 100 or more → nearest 5, below 100 → nearest whole number. Spreadsheet `ROUND` does exactly this for positive numbers.
* Ability numbers below are already written per star (1★/2★/3★) using the cost's ability multipliers. Durations and percentages are per star by hand.
* **The per-star numbers as written here are the game data.** The converter stores all three values exactly as written (like the C++ per-star arrays); the formula is a design tool, the game never recomputes it.
* Spell budget: one-target spell ≈ budget; 2–3 targets ×0.6; every enemy ×0.45; damage over time ×1.2; a 1.5 s stun ≈ ¼ of the budget.
* Magic ability damage scales with AP (everyone starts at 100). Physical ability damage scales with bonus AD.
* Mana: +10 per attack, +1 per 10 pre-mitigation damage taken. Overrides: Null max 120 (strong CC), Cyla has no mana. Range overrides: Faire 2, Hexa 2, Myna 4, Nihila 3.

## Champions (36: 8 / 8 / 7 / 8 / 5)

### 1-cost

**Bit** — Hexagon / Duelist — Fighter — _Kept + buff_  
HP 600/1080/1940 · AD 60/90/135 · Armor/MR 35 · AS 0.75 · Range 1 · Mana 20/70  
**Breakthrough:** Dashes through his target to the hex behind it, dealing 200/300/450 physical damage, then fights whoever stands there. His next 3 attacks gain 50% Attack Speed. If that hex is taken, he stops on the nearest free hex.  
Why unique: Frontliner that relocates into the enemy backline mid-fight on every cast.  
Was: Bit (Breakthrough)  

**Bone** — Coregons / Bruiser — Tank — _Reworked_  
HP 650/1170/2110 · AD 50/75/113 · Armor/MR 40 · AS 0.60 · Range 1 · Mana 40/100  
**Skull Bash:** Bashes his target for 170/255/385 physical damage and stuns it for 1.5 s.  
**Passive:** Rattle Back: the first time Bone dies in a fight, he falls apart and reassembles 2 s later on the same hex with 30/40/60% of his max Health.  
Why unique: The only unit that comes back by itself. A 1-cost frontliner that has to be killed twice.  
Was: Bone (Skull Bash)  
Engine: needs new primitive — Self-revive (OnDeath -> respawn after delay).  

**Mira** — Najmi / Mystic — Support — _Renamed + shield_  
HP 550/990/1780 · AD 35/53/79 · Armor/MR 25 · AS 0.65 · Range 3 · Mana 30/80  
**Starbound Tether:** Tethers herself for 5 s to the ally that dealt the most damage in the last 5 s: 30% of the damage that ally takes is redirected to Mira, and the ally gains 30/40/60% Attack Speed. Mira gains a 150/225/340 shield for the duration.  
Why unique: A 1-cost bodyguard that finds your carry by itself.  

**Moss** — Nature / Bastion — Tank — _Reworked_  
HP 650/1170/2110 · AD 50/75/113 · Armor/MR 40 · AS 0.60 · Range 1 · Mana 40/100  
**Barkskin:** Gains a 260/390/585 shield for 4 s and roots every adjacent enemy for 1 s.  
**Passive:** Moss Bed: +6 Armor and Magic Resist for each adjacent ally (up to 4 allies, +24).  
Why unique: Only unit whose stats depend on where your OTHER units stand: positioning puzzle.  
Was: Moss (Barkskin)  
Engine: needs new primitive — Stat per adjacent ally.  

**Nyx** — Selini / Bastion — Tank — _New (Blind from Umbra)_  
HP 650/1170/2110 · AD 50/75/113 · Armor/MR 40 · AS 0.60 · Range 1 · Mana 40/100  
**Nightfall:** Gains a 250/375/565 shield for 3 s and blinds every adjacent enemy for 1.5/2/2.5 s (their basic attacks miss).  
Why unique: The only Blind in the game: the cheap answer to attack-damage carries.  
Was: Umbra's Eclipse blind, moved to a 1-cost; Tide/Ignis cut  

**Syra** — Helios / Marksman — Marksman — _Reworked_   _(renamed from Pyra, user 2026-12-14)_
HP 500/900/1620 · AD 55/83/124 · Armor/MR 20 · AS 0.75 · Range 4 · Mana 0/60  
**Sunpierce Arrow:** Fires a sun arrow through her target and every enemy in a straight line behind it. The first enemy takes 180/270/405 physical damage; each enemy after it takes 25% more than the one before.  
Why unique: Only spell that gets STRONGER the more enemies it passes through: punishes boards that stand in lines.  
Was: Pyra (Piercing Arrow, 1 enemy behind)  

**Rot** — Coregons / Sorcerer — Caster — _Reworked_  
HP 500/900/1620 · AD 40/60/90 · Armor/MR 20 · AS 0.70 · Range 4 · Mana 20/80  
**Plague:** Poisons his target for 260/390/585 magic damage over 4 s and Wounds it (-33% healing). If the target dies while poisoned, the plague jumps to the nearest enemy with a fresh duration.  
Why unique: Contagion: the only damage that spreads by itself when its target dies.  
Was: Rot (Blight)  
Engine: needs new primitive — DoT jumps on the holder's death.  

**Thorn** — Nature / Marksman — Marksman — _Reworked_  
HP 500/900/1620 · AD 55/83/124 · Armor/MR 20 · AS 0.75 · Range 4 · Mana 0/60  
**Bramble Traps:** Throws bramble traps under her target and the 2 enemies nearest it. 0.75 s later, any enemy standing on a trap is rooted for 1.5/1.75/2 s and takes 140/210/315 physical damage. A trap nobody stood on stays on its hex for 5 s and catches the next enemy that steps there.  
Why unique: Only champion that places traps on the board: rewards hitting units that are about to move.  
Was: Thorn (Bramble Shot)  
Engine: needs new primitive — Trap (hex zone that triggers on an enemy).  

### 2-cost

**Fern** — Nature / Mystic — Support — _Merged_  
HP 630/1130/2040 · AD 39/59/88 · Armor/MR 30 · AS 0.65 · Range 3 · Mana 30/80  
**Verdant Bloom:** Heals the 3 allies with the lowest Health for 170/255/385. Healing beyond max Health becomes a shield for 4 s.  
Why unique: The healer whose heal is never wasted: overheal turns into shields.  
Was: Fern + Sunna's heal + Byte (all heal/shield lowest ally)  
Engine: needs new primitive — Overheal -> shield.  

**Gorse** — Nature / Bruiser — Tank — _Reworked + renamed_  
HP 750/1350/2430 · AD 55/83/124 · Armor/MR 45 · AS 0.60 · Range 1 · Mana 40/100  
**Thornwhirl:** Spins, dealing 150/225/340 physical damage to adjacent enemies and making them bleed for 90/135/205 over 3 s. For 4 s after, he reflects 30/35/45% of the basic-attack damage he takes back to the attacker as magic damage.  
Why unique: Reflect: the attack carry's nightmare. Only unit that punishes being hit.  
Engine: needs new primitive — Reflect basic-attack damage.  

**Grave** — Coregons / Mystic — Support — _Reworked_  
HP 630/1130/2040 · AD 39/59/88 · Armor/MR 30 · AS 0.65 · Range 3 · Mana 30/80  
**Raise the Dead:** Raises Skeletons on the nearest empty hexes: 1 on his first cast, 2 on his second, 3 on every cast after that. Skeletons have 350/525/790 Health and 30/45/68 Attack Damage and last until they die.  
Why unique: An army that grows every cast: the longer the fight, the bigger it gets.  
Was: Grave (1 skeleton)  
Engine: needs new primitive — Summon count grows per cast.  

**Lunis** — Selini / Assassin, Blade Brothers — Assassin — _Kept_  
HP 630/1130/2040 · AD 66/99/149 · Armor/MR 35 · AS 0.85 · Range 1 · Mana 0/50  
**Crescent Slash:** Slashes in a cone 2 hexes long for 170/255/385 physical damage. On a kill, every enemy loses track of him for 1.5 s.  
**Passive:** Shadow Dive: at the start of combat, jumps behind the farthest enemy and is untargetable for 1.5 s.  
Why unique: Half of the Blade Brothers. Opens every fight in the enemy backline.  
Was: Lunis  

**Null** — Phaisa / Bastion — Tank — _Merged_  
HP 750/1350/2430 · AD 55/83/124 · Armor/MR 45 · AS 0.60 · Range 1 · Mana 40/120  
**Inversion:** Swaps places with the enemy farthest from him (usually their backline carry). Both are stunned for 1/1.25/1.5 s, and Null gains a 300/450/675 shield for 4 s. The pulled enemy now stands in front of your frontline.  
Why unique: Position swap: drags the enemy carry into your team. Nothing else moves an enemy that far.  
Was: Null + Orion + Pulsar (all pull/knock-back)  
Engine: needs new primitive — Swap positions.  

**Orion** — Najmi / Marksman — Marksman — _Reworked_  
HP 580/1040/1880 · AD 61/92/137 · Armor/MR 25 · AS 0.75 · Range 4 · Mana 0/60  
**Star Link:** Fires a star bolt at his target for 230/345/520 physical damage and links it to the 2 enemies nearest it for 4 s: 30/35/40% of all damage a linked enemy takes is also dealt to the other linked enemies.  
Why unique: Damage sharing between ENEMIES: turns your carry's single-target damage into splash.  
Was: Orion (Concussive Shot, knock-back moved to Null)  
Engine: needs new primitive — Damage link between enemies.  

**Solis** — Helios / Duelist — Fighter — _Reworked_  
HP 690/1240/2240 · AD 66/99/149 · Armor/MR 40 · AS 0.75 · Range 1 · Mana 20/70  
**Solar Duel:** Strikes his target for 220/330/495 physical damage and challenges it to a duel for 5 s: they deal 30% more damage to each other and 50% less to everyone else. If the target dies during the duel, Solis heals 25% of his max Health and gains 10/15/23 Attack Damage for the rest of the fight.  
Why unique: Duel: locks one enemy into a 1v1. Great into a single enemy carry or tank.  
Was: Solis + Mortis (both 'empowered attack')  
Engine: needs new primitive — Duel (damage modifiers between two units).  

**Xul** — Phaisa / Sorcerer — Caster — _Reworked_  
HP 580/1040/1880 · AD 44/66/99 · Armor/MR 25 · AS 0.70 · Range 4 · Mana 20/80  
**Void Siphon:** Deals 260/390/585 magic damage to his target and steals 30/40/60 Mana from it, giving that Mana to the ally closest to casting.  
Why unique: Mana thief: delays the enemy's spell AND speeds up yours. The anti-caster.  
Was: Xul (Void Bolt bounce)  
Engine: needs new primitive — Mana steal + give to ally.  

### 3-cost

**Baira** — Selini / Sorcerer — Caster — _Kept_  
HP 650/1170/2110 · AD 48/72/108 · Armor/MR 30 · AS 0.70 · Range 4 · Mana 20/80  
**Crashing Tide:** Summons 3 tidal waves, 0.4 s apart, each crashing on the largest group of enemies for 120/180/270 magic damage within 1 hex. A wave deals 25% more to enemies the previous wave hit (up to +50% on the third).  
Why unique: Stacking waves: rewards enemies that clump. The designer's own champion, kept as designed.  
Was: Baira  

**Cyla** — Hexagon / Marksman — Marksman — _Kept (guns renamed)_  
HP 650/1170/2110 · AD 66/99/149 · Armor/MR 30 · AS 0.75 · Range 4 · Mana none  
**Two Guns (passive, no Mana):** SPIN-UP: each attack grants +5% Attack Speed (up to 10 stacks). After 18/18/16 attacks she switches to ROCKETBOX for the rest of the fight: every attack fires 3 rockets at random enemies for 70/105/160 physical damage each (they can crit).  
Why unique: Changes form mid-fight: starts as a spinning gun, ends as a rocket launcher.  

**Faire** — Hexagon / Duelist — Fighter — _Kept (now a short-range Duelist, range 2)_  
HP 780/1400/2530 · AD 72/108/162 · Armor/MR 45 · AS 0.75 · Range 2 · Mana 20/70  
**Temporal Stun:** Deals 260/390/585 magic damage to her target and stuns it for 1 s, plus 1 s for every 400 damage she dealt to it in the last 5 s (up to 3 s). Adjacent enemies are stunned for 60% as long.  
**Passive:** Arm of the Future: also casts Temporal Stun the moment she dies.  
Why unique: Stun that scales with HER damage, and a last cast from the grave.  
Was: Faire  

**Oakheart** — Nature / Bruiser — Tank — _Reworked_  
HP 850/1530/2750 · AD 60/90/135 · Armor/MR 50 · AS 0.60 · Range 1 · Mana 40/100  
**Uproot & Hurl:** Picks up the nearest plant or frontline ally (Bastion or Bruiser) and hurls it onto the largest group of enemies: enemies within 1 hex take 200/300/450 magic damage and are knocked up for 1/1.25/1.5 s, and the thrown unit lands there. With nobody to throw, he leaps there himself. Heals 15% of his max Health.  
Why unique: Throws your own units into the enemy. Plays with Nature's plants and every tank.  
Was: Oakheart (Uproot) + Lum (Guardian's Punch) cut  
Engine: needs new primitive — Throw ally to area.  

**Ravik** — Phaisa / Assassin — Assassin — _Merged + renamed_  
HP 720/1300/2330 · AD 72/108/162 · Armor/MR 40 · AS 0.85 · Range 1 · Mana 0/50  
**Cull:** Blinks next to the enemy with the lowest Health and strikes for 300/450/675 physical damage. If it kills, Ravik casts Cull again at once (up to 2 extra times per cast).  
Why unique: Kill-chain resets: one cast can wipe a damaged backline.  
Was: Ravik + Raa + unit 9053 (all 'jump and hit')  
Engine: needs new primitive — Recast on kill.  

**Soul** — Coregons / Bruiser — Tank — _Kept (stats fixed)_  
HP 850/1530/2750 · AD 60/90/135 · Armor/MR 50 · AS 0.60 · Range 1 · Mana 40/100  
**Soul Rend:** Deals 250/375/565 physical damage to his target and permanently steals 15/20/30% of its Attack Damage and Armor for the rest of the fight.  
**Passive:** Undying Shell: starts combat with a shield worth 40% of his max Health that never expires. Each of his attacks restores 3% of his max Health as shield. Soul cannot be healed.  
Why unique: Steals stats from enemies, and lives on a shield instead of Health.  
Was: Soul (had 121 HP)  

**Sunna** — Helios / Mystic — Support — _Reworked_  
HP 720/1300/2330 · AD 42/63/95 · Armor/MR 35 · AS 0.65 · Range 3 · Mana 30/80  
**Dawn Mark:** Heals the 2 allies with the lowest Health for 150/225/340 and marks them for 4 s. A marked ally that would die instead stays at 1 Health, becomes untargetable for 1 s and heals 25/30/40% of its max Health.  
Why unique: Cheats death: the only champion that prevents a kill.  
Was: Sunna (Morning Light)  
Engine: needs new primitive — Death prevention status.  

### 4-cost

**Alesk** — Helios / Bastion — Tank — _Reworked_  
HP 980/1760/3180 · AD 68/102/153 · Armor/MR 55 · AS 0.65 · Range 1 · Mana 40/100  
**AESA - Solar Aegis:** Gains a shield worth 30/35/50% of his max Health for 4 s and taunts every enemy within 2 hexes for 2 s (they must attack him). When the shield breaks or ends, it bursts: enemies within 2 hexes take 150/225/450 magic damage plus 100% of the damage the shield absorbed.  
**Passive:** Helios Plating: every Helios Rally recasts Solar Aegis at 50% strength.  
Why unique: Stores damage and gives it back: the harder you hit him, the harder the burst. The designer's own champion, rebuilt as a real 4-cost.  
Was: Alesk (self-shield only)  
Engine: needs new primitive — Taunt; shield burst = absorbed damage.  

**Kryx** — Phaisa / Duelist — Fighter — _Reworked_  
HP 900/1620/2920 · AD 81/122/182 · Armor/MR 50 · AS 0.80 · Range 1 · Mana 20/70  
**Devour:** Bites his target for 380/570/1140 physical damage. If the bite leaves it below 20/25/30% Health, Kryx devours it (instant kill) and gains +20 max Health PERMANENTLY, for the rest of the match. The counter shows on the unit.  
Why unique: The only unit that grows across the whole match. Every round he eats, he keeps.  
Was: Kryx (Frenzy)  
Engine: needs new primitive — Execute + permanent per-unit match stat.  

**Lich** — Coregons / Sorcerer — Caster — _Reworked_  
HP 750/1350/2430 · AD 54/81/122 · Armor/MR 35 · AS 0.75 · Range 4 · Mana 20/80  
**Soul Harvest:** Drains his target for 480/720/1440 magic damage over 2 s, healing himself for 100% of it. If the target dies during the drain, it rises on YOUR side as a Thrall with 40/50/70% of its max Health for the rest of the fight (basic attacks only, no ability).  
Why unique: Turns enemies into allies. Coregons' necromancer.  
Was: Lich (Soul Drain, a copy of Rot)  
Engine: needs new primitive — Convert dead enemy to ally (Thrall).  

**Myna** — Najmi, Selini / Mystic — Support — _Reworked_  
HP 830/1490/2690 · AD 47/71/106 · Armor/MR 40 · AS 0.70 · Range 4 · Mana 30/80  
**Lunar Echo:** Listens for 5 s: the next ability cast by an enemy within 4 hexes is copied, and Myna casts it at 80% power from her own position, for her team. If no enemy casts, she heals the 2 allies with the lowest Health for 250/375/750 when the 5 s end.  
Why unique: Steals the enemy's best spell and uses it against them.  
Was: Myna (Lunar Blessing)  
Engine: needs new primitive — Copy an enemy cast.  

**Sola** — Selini / Assassin, Duelist, Blade Brothers — Assassin — _Kept_  
HP 830/1490/2690 · AD 81/122/182 · Armor/MR 45 · AS 0.90 · Range 1 · Mana 0/50  
**Waning Moon Waltz:** Dashes to the enemy with the lowest Health and slashes 4 times over 1 s for 110/165/330 physical damage each (can crit). Blade Brothers: if Lunis is fighting, he blinks in on every slash and strikes the same enemy for 120% of his Attack Damage.  
Why unique: The other half of the Blade Brothers: a real two-champion combo.  
Was: Sola  

**Sylva** — Nature / Marksman — Marksman — _Reworked_  
HP 750/1350/2430 · AD 74/111/167 · Armor/MR 35 · AS 0.80 · Range 4 · Mana 0/60  
**Turn of Seasons:** Each cast is the next season, in order, then it loops. SPRING: heals every ally for 12/15/20% of their max Health. SUMMER: 5 arrows at random enemies for 120/180/360 physical damage each (can crit). AUTUMN: every enemy loses 30% Armor and Magic Resist for 5 s. WINTER: freezes (stuns) the 3 nearest enemies for 1.5/1.75/2.5 s and deals 150/225/450 magic damage to them.  
Why unique: Four spells in one, always in the same order: you can plan around which season comes next.  
Was: Sylva (Starseed Volley)  
Engine: needs new primitive — Ability cycle (next effect list each cast).  

**Vector** — Hexagon / Marksman — Marksman — _Kept (moved to 4-cost)_  
HP 750/1350/2430 · AD 74/111/167 · Armor/MR 35 · AS 0.80 · Range 4 · Mana 0/60  
**Calculated Barrage:** Fires 12 shots over 1.5 s. Each shot picks the enemy with the lowest Health AT THAT MOMENT and deals 45/68/135 physical damage, ignoring 40% Armor.  
**Passive:** Every 3rd attack also hits the enemy nearest his target for 60% of his Attack Damage.  
Why unique: A finisher that spreads kills: every shot re-aims at whoever is weakest.  
Was: Vector (5-cost)  

**Lum** — Omnilium / Bruiser — Tank — _Returned (4-cost, Les's duo partner; user 2026-12-14)_  
HP 980/1760/3180 · AD 68/102/153 · Armor/MR 55 · AS 0.65 · Range 1 · Mana 40/100  
**Guardian's Punch:** Charges the enemy that has dealt the most damage this fight and punches it for 330/495/990 physical damage, knocking it back 2 hexes and stunning it for 1.5/1.75/2 s. Lum gains a 200/300/600 shield for 4 s.  
Why unique: The bodyguard who hunts whoever hurts his team. Half of the Omnilium duo.  
Was: Lum (cut in roster v2, returned)  
Engine: new target TopDamageEnemy (most damage dealt this fight) + new effect Knockback (n hexes straight away); stun, shield.  

### 5-cost

**Aureon** — Helios / Sorcerer — Caster — _Kept_  
HP 880/1580/2850 · AD 60/90/135 · Armor/MR 40 · AS 0.75 · Range 4 · Mana 20/100  
**Solar Judgment:** Raises a sun above the largest group of enemies; 1.5 s later it falls: 380/570/2280 magic damage to enemies within 2 hexes, a burn of 3% of their max Health per second for 5 s, and a 280/420/1680 shield for 4 s on every ally standing inside.  
**Passive:** Each Helios Rally gives Aureon 30 Mana.  
Why unique: A delayed strike that also shields your units in the blast zone.  
Was: Aureon  

**Hexa** — Hexagon / Bastion, Hexa — Tank — _Kept_  
HP 1140/2050/3690 · AD 75/113/169 · Armor/MR 60 · AS 0.65 · Range 2 · Mana 40/120  
**Overdrive:** Gains a 400/600/2400 shield (+10% of his max Health) for 4 s and channels for 4 s: every second a laser hits his target for 250/375/1500 physical damage and the enemies up to 3 hexes behind it for 30% of that, while 4 missiles a second hit random enemies for 15/23/90 each.  
**Passive:** Pilot: see the Hexa trait. The ally directly behind him climbs in at the start of combat.  
Why unique: A mech piloted by one of your own units. Your best idea in the whole roster.  
Was: Hexa  

**Les** — Omnilium / Bastion — Tank — _Kept_  
HP 1140/2050/3690 · AD 75/113/169 · Armor/MR 60 · AS 0.65 · Range 1 · Mana 40/120  
**Wall of Omnilium:** Roots the 3 closest enemies for 1/1.5/3 s, then enters Wall Mode for 4/5/15 s: roots himself, gains 40/50/100% max Health, Armor and Magic Resist, and heals for 15% of the damage he takes. Allies in his row are immune to crowd control while the wall stands.  
Why unique: Turns a whole row of your board into a CC-immune zone: real positioning decisions.  
Was: Les  

**Nihila** — Phaisa / Assassin — Caster — _Reworked_  
HP 880/1580/2850 · AD 60/90/135 · Armor/MR 40 · AS 0.75 · Range 3 · Mana 20/100  
**Devour Reality:** Banishes the 2 strongest enemies (highest cost x star) for 3/4/8 s: they leave the fight completely (cannot act, cannot be hit). When they come back they take 450/675/2700 magic damage, and any left below 20/25/100% Health is executed.  
Why unique: Removes the enemy's best two units from the fight. Nobody else can do that.  
Was: Nihila (board-wide hit, too close to Vega)  
Engine: needs new primitive — Banish (temporarily remove from fight).  

**Vega** — Najmi / Sorcerer — Caster — _Kept + interrupt rule_  
HP 880/1580/2850 · AD 60/90/135 · Armor/MR 40 · AS 0.75 · Range 4 · Mana 20/100  
**Starfall Channel:** Channels for 4 s: every 0.5 s a star hits a random enemy for 120/180/720 magic damage (8 stars). If the channel finishes, a supernova hits EVERY enemy for 400/600/2400 magic damage. A stun, knock-up, root-pull or displacement on Vega breaks the channel (no supernova).  
Why unique: Risk and reward: protect her for 4 s and she ends the fight.  
Was: Vega  
Engine: needs new primitive — Interruptible channel.  

## Traits

### Helios — Origin — (2 / 3 / 5) — 5 members
Members: Syra (1), Solis (2), Sunna (3), Alesk (4), Aureon (5)  
The Sun's Wrath. Helios units gain Armor and Magic Resist. Each time your team loses 25% of its starting total Health (up to 3 times per fight), every Helios unit RALLIES: heals a % of its max Health and gains 20 Mana.  
(2) +15 Armor & MR. Rally heals 8%.  
(3) +30 Armor & MR. Rally heals 12%.  
(5) +55 Armor & MR. Rally heals 18%, and each Rally smites every enemy for 6% of its max Health (true damage).  

### Selini — Origin — (2 / 3 / 5) — 5 members
Members: Nyx (1), Lunis (2), Baira (3), Myna (4), Sola (4)  
The Moon's Path. When a match starts, the moon picks ONE path for every player (from the match seed).  
ENLIGHTENMENT (levelling): Selini units gain AD and AP, more per player level, and you gain XP after every player combat.  
  (2) +8% AD/AP, +1% per level, +1 XP. (3) +12%, +2% per level, +1 XP. (5) +20%, +3% per level, +2 XP.  
PROSPERITY (economy): every few Selini takedowns pay 1 gold, and Selini units gain AD/AP for every gold the trait has made this match.  
  (2) 1 gold per 4 takedowns, +1% per gold. (3) per 3 takedowns, +1.5% per gold. (5) per 2 takedowns, +2% per gold.  

### Phaisa — Origin — (2 / 4 / 5) — 5 members
Members: Null (2), Xul (2), Ravik (3), Kryx (4), Nihila (5)  
The Void's Hunger. Phaisa units gain Attack Speed and a MUTATION by role: Tank: Chitinous Shell (+200 Health, +20 Armor & MR). Fighter: Voidborn Siphon (12% Omnivamp). Assassin: Hyper-Adrenal (+15% crit chance, 10% of damage dealt as true damage). Caster: Caustic Spores (+20 AP; spells shred 15% Magic Resist for 3 s).  
(2) +10% Attack Speed, mutations.  
(4) +20% Attack Speed, mutations x1.5. VYOLITH joins your bench after 2 player combats (special unit; stays while you hold Phaisa 4).  
(5) +35% Attack Speed, mutations x2. At level 9+ the PHAISA QUEEN appears in your shop (7 gold, takes 2 board slots).  

### Coregons — Origin — (3 / 5) — 5 members
Members: Bone (1), Rot (1), Grave (2), Soul (3), Lich (4)  
The Lost Life. Coregons units heal for a % of the damage they deal. Untargetable LOST SOULS haunt the fight: each echoes a % of all damage your team deals, as magic damage to the same target.  
(3) 15% healing. 2 Lost Souls, echo 5% each.  
(5) 25% healing. 3 Lost Souls, echo 8% each. THE SOUL ZONE: enemies need +15 Mana to cast, allies gain +2 Mana per second, enemies below 8% Health are executed.  

### Hexagon — Origin — (2 / 4 / 5) — 5 members
Members: Bit (1), Cyla (3), Faire (3), Vector (4), Hexa (5)  
The Perfect Equation. Your INVENTION stands on your back-right hex (untargetable). 8 s into combat it fires every Module you installed. Each time you reach a new breakpoint you pick 1 of 3 Modules (kept for the match):  
Overload: every enemy takes 8% of its max Health as true damage. Blast Shield: allies get a shield of 20% max Health for 5 s. Nets: stun the 3 enemies who dealt the most damage for 2 s. E.M.P.: every enemy loses 40 Mana. Overclock: team +35% Attack Speed for 6 s. Oscillator: team +25% healing and shielding for the rest of the fight.  
(2) 1 Module. (4) 2 Modules. (5) the Invention fires again at 16 s.  

### Najmi — Origin — (2 / 4) — 4 members
Members: Mira (1), Orion (2), Myna (4), Vega (5)  
The Cosmic Link — a WIN / LOSE loop (user 2026-12-17; numbers decided by Claude on the user's order, 2026-12-18).
* Every Planning phase you choose a SIDE: **Win side** or **Lose side**. You may switch every round (a switch resets the streak, not the dust).
* **Star dust** after each player combat whose result matches your side: 4, +1 for each earlier result of the current streak (max +4):
  4 / 5 / 6 / 7 / 8 for the 1st / 2nd / 3rd / 4th / 5th+ in a row. **Lose side: +2 more per result** (losing costs Health).
  Every Najmi takedown: +2 dust either way (max +6 per combat). (4) multiplies all dust by 1.5 (rounded down). Draws and creep rounds pay nothing and keep the streak.
* **Cash-out window**: open during Planning after **2+ results in a row on your side**, and it stays open while the streak lasts. A result against
  your side ends the streak and closes the window; the dust stays. Never a pop-up: a button on the Najmi panel.
* **Cash out** = spend ALL your dust for the highest tier it reaches, then dust = 0 and the streak starts again:

| Tier | Dust | Reward |
|---|---|---|
| 1 | 0-14 | 3 gold |
| 2 | 15+ | a random component + 3 gold |
| 3 | 30+ | 1 Prototype of your side (pick from the ones you don't hold) + 2 gold |
| 4 | 50+ | 1 Prototype + a random component + 5 gold |
| 5 | 75+ | 1 Prototype + a random 4-cost champion (from the pool; gold = its cost if no room) + 8 gold |
| 6 | 110+ | 1 Prototype + a random 5-cost champion + a random component + 12 gold |

* Prototypes: Win side = Pulsar Core, Nebula Veil, Star Map; Lose side = Supernova Shard, Cosmic Loom, Gravity Lens. One version each (ITEMS.md). Max 3 per
  game; with none left to give (3 held this game, or your side's 3 all taken) the Prototype part pays +8 gold instead. Random rewards use the match stream "najmi<seat>".
* Pace: Win side 2 wins = 9 dust (tier 1), 3 = 15, 5 = 30 (a Prototype); Lose side 4 losses = 30. Takedowns and (4) make it faster.
(2) as above.  
(4) +50% star dust, and Najmi units deal 15% more damage.  

### Nature — Origin — (2 / 4 / 6) — 6 members
Members: Moss (1), Thorn (1), Fern (2), Gorse (2), Oakheart (3), Sylva (4)  
The Living Forest. PLANTS grow on free hexes of your board: they take no board slot and can't be sold or benched.  
(2) STONEBARK: a stump that taunts adjacent enemies; when it dies it stuns the 2 nearest enemies for 1.5 s.  
(4) + BLOSSOM: never attacks; after 4 s, Nature allies gain 8% AD and AP, and 2% more every 4 s while it lives.  
(6) + PROTECTOR: a plant that fights; when a Nature ally dies it heals and gains 80% Attack Speed for 3 s. All plants get +100% Health, and Nature allies heal 2% of their max Health per second.  

### Omnilium — Unique origin — (1 / 2) — 2 members
Members: Lum (4), Les (5)  
The Protectors of the Core. Omnilium is the Core of the universe; its power could corrupt either Protector, so Les and Lum guard the Core and guard against each other.  
(1) TEMPTED: a lone Protector takes the Core's power for himself: +15% max Health and 6% damage amp for him only. No team bonus.  
(2) THE OATH: Les + Lum keep each other in check and the power protects everyone: team 6% damage amp and 8% Armor and Magic Resist; Les and Lum 6% more. When Les enters Wall Mode, Lum gains a shield of 15% of his max Health for 4 s and 30 Mana.  

### Blade Brothers — Unique pair — (2) — 2 members
Members: Lunis (2), Sola (4)  
Lunis + Sola. Sola's Waning Moon Waltz calls Lunis in on every slash (he strikes for 120% of his Attack Damage). Every Lunis takedown gives Sola 20 Mana.  

### Hexa — Unique — (1) — 1 members
Members: Hexa (5)  
The Walking Equation (Hexa only). At the start of combat the ally on the hex directly behind Hexa climbs in as his PILOT: Hexa gains 80% of the pilot's max Health and a bonus by the pilot's class. Bastion/Bruiser: 20/30/40% Omnivamp. Duelist: +20/30/40% Attack Damage. Assassin: +40/70/100% crit chance. Marksman: 12/20/30% damage amp. Sorcerer/Mystic: +2/4/5 Mana per second. When Hexa falls the pilot ejects, and the wreck knocks back and stuns adjacent enemies for 1.5 s.  

### Bastion — Class — (2 / 4 / 6) — 6 members
Members: Moss (1), Nyx (1), Null (2), Alesk (4), Hexa (5), Les (5)  
Bastions gain Armor and Magic Resist, doubled for the first 10 s of combat.  
(2) +20. (4) +45. (6) +80, and every other ally gains +25.  

### Bruiser — Class — (2 / 4) — 5 members
Members: Bone (1), Gorse (2), Oakheart (3), Soul (3), Lum (4)  
Your team gains max Health, Bruisers gain more.  
(2) team +100, Bruisers +20% max Health. (4) team +200, Bruisers +40% max Health.  

### Duelist — Class — (2 / 4) — 5 members
Members: Bit (1), Solis (2), Faire (3), Kryx (4), Sola (4)  
Every Duelist attack grants Attack Speed, stacking up to 12 times.  
(2) +4% per attack. (4) +8% per attack, and 15% damage reduction at full stacks.  

### Assassin — Class — (2 / 4) — 4 members
Members: Lunis (2), Ravik (3), Sola (4), Nihila (5)  
Assassins' abilities can crit. Takedowns restore Mana.  
(2) +15% crit chance, +15% crit damage, 15 Mana per takedown. (4) +35%, +35%, 30 Mana.  

### Marksman — Class — (2 / 4 / 6) — 6 members
Members: Syra (1), Thorn (1), Orion (2), Cyla (3), Sylva (4), Vector (4)  
Marksmen gain Attack Damage. Each attack in a row on the same target deals 5% more (up to 6 stacks; resets when they switch target).  
(2) +12% AD. (4) +28% AD. (6) +50% AD.  

### Sorcerer — Class — (2 / 4 / 6) — 6 members
Members: Rot (1), Xul (2), Baira (3), Lich (4), Aureon (5), Vega (5)  
Your team gains 10 Ability Power; Sorcerers gain more.  
(2) +20 AP. (4) +45 AP. (6) +80 AP.  

### Mystic — Class — (2 / 4) — 5 members
Members: Mira (1), Fern (2), Grave (2), Sunna (3), Myna (4)  
Your team gains Magic Resist.  
(2) +20 MR. (4) +50 MR, and all healing and shielding on your units is 20% stronger.  

## Special units (not in the shop pool)

* **Vyolith** (Phaisa (4) reward): No class (special unit). Stats: Tank role (the Bruiser stat line), 4-cost template, +15% max Health per player level. No Mana: every 8 s charges down the longest enemy line, 250 magic damage and a 1.25 s knock-up.
* **Phaisa Queen** (Phaisa (5), level 9+, 7 gold): Takes 2 board slots. Stats: 2,200 Health, 140 AD, 80 Armor & MR, 0.85 AS. Immune to crowd control. Attacks splash 30% to adjacent enemies. Every 3rd attack spits acid at the 3 largest enemy groups: 480 magic damage, 40% Armor shred for 4 s, 1 s knock-up.
* **Skeleton** (Grave): Summon. Health and AD from Grave's ability. Basic attacks only. Exists only for the fight.
* **Thrall** (Lich): A dead enemy raised for your side: 40/50/70% of its max Health, its own basic attack, no ability.
* **Lost Soul** (Coregons (3/5)): Untargetable. Echoes a % of all ally damage as magic damage. Exists only for the fight.
* **Invention** (Hexagon): Untargetable machine on your back-right hex. Fires your Modules at 8 s (and 16 s at Hexagon 5).
* **Stonebark** (Nature (2)): Plant. Tank stats of a 2-cost. Taunts adjacent enemies; on death stuns the 2 nearest enemies 1.5 s.
* **Blossom** (Nature (4)): Plant. 500 Health, never attacks. Buffs Nature allies over time.
* **Protector** (Nature (6)): Plant that fights. Fighter 3-cost stats. Shield on cast; reacts to Nature deaths.

## Cut, merged and renamed from the old roster

| Old | Where it went | Why |
|---|---|---|
| Raa | Merged into Ravik | Third 'jump to an enemy and hit it' assassin. |
| unit 9053 | Merged into Ravik | Fourth 'jump and hit' assassin. |
| Pulsar | Merged into Null | Pull spell; Null's swap covers gravity. |
| Morrah | Cut (Null covers gravity) | Pull-inward AoE, overlapped with Null and Baira. |
| Byte | Merged into Fern | Shield on the lowest ally: same job as Fern. |
| Ignis | Cut (Nyx + Alesk rework) | Plain 'shield myself' tank. |
| Tide | Cut (Nyx + Alesk rework) | Plain 'shield myself' tank. |
| Rampart | Cut (Nyx + Alesk rework) | Plain 'shield myself' tank. |
| Mortis | Cut (Solis covers) | Same 'empowered attacks' spell as Solis. |
| Flare | Cut | Plain damage in a circle. |
| Kael | Cut | Damage in a circle + knock-up. |
| Willow | Cut | Damage in a circle + root. |
| Rivet | Cut | Damage in a circle + shred. |
| Skarn | Cut | Plain line damage (Syra's growing pierce replaces it). |
| unit 9035 | Cut | Plain line damage. |
| Maren | Cut | Generic cone stun. |
| Lum | Returned 2026-12-14 as a 4-cost (Omnilium / Bruiser, Guardian's Punch) | Was a generic line knock-up; now Les's duo partner. |
| Yggra | Cut | Generic big root + heal. |
| Umbra | Blind moved to the new 1-cost Nyx | A 5-cost with a 1-cost idea; Blind is better as a cheap answer. |
| Nyx (old Phaisa cleave) | Name reused for the new Selini Nyx | Plain cleave. |

## Engine work this roster needs

Everything below is a GENERAL primitive (data + tests), never `if champion == X`. Build each one only when a champion or trait that needs it enters the game.

### A. Brand-new primitives (not in the C++ engine) — 26

* Self-revive (OnDeath -> respawn after delay) — Bone
* Stat per adjacent ally — Moss
* DoT jumps on the holder's death — Rot
* Hex zone (a zone on hexes that triggers on or affects units standing in it) — Thorn's traps; the Sanctuary Stone item (ITEMS.md)
* Overheal -> shield — Fern
* Reflect basic-attack damage — Gorse
* Summon count grows per cast — Grave
* Swap positions — Null
* Damage link between enemies — Orion
* Duel (damage modifiers between two units) — Solis
* Mana steal + give to ally — Xul
* Throw ally to area — Oakheart
* Recast on kill — Ravik
* Death prevention status — Sunna
* Taunt; shield burst = absorbed damage — Alesk
* Execute + permanent per-unit match stat — Kryx
* Convert dead enemy to ally (Thrall) — Lich
* Copy an enemy cast — Myna
* Ability cycle (next effect list each cast) — Sylva
* Banish (temporarily remove from fight) — Nihila
* Interruptible channel — Vega
* Interrupt (an effect that cancels an enemy's cast or channel) — Head Shot item (ITEMS.md); Vega's channel breaks the same way
* OnCrit hook (fires when the wearer lands a critical strike) — Head Shot, Shatterguard and Hunter's Grip items (ITEMS.md)
* line damage that grows +25% per enemy already hit — Syra (small)
* buff that ends after N attacks (+50% AS for 3 attacks) — Bit (small)
* attack-speed stack gained on every attack (Spin-Up) — Cyla (small)

### B. Port from the C++ engine (exists in `../w2f`, must be rebuilt in Luau) — 16

* Mira: damage-redirect tether to the top-damage ally (C++ status `Tether`)
* Lunis: start-of-combat leap + `Untargetable` status; enemies drop him as a target after a kill
* Faire: cast on death (`OnDeath` hook); stun length from damage she dealt the target in the last 5 s
* Soul: shield that never expires + refills on attack; 'cannot be healed' flag
* Vector: repeated effect that re-picks `LowestHpEnemy` on every shot; `EveryNthAttack` hook
* Baira: repeated waves on `AreaAroundDensestEnemy`, bonus vs units the previous wave hit
* Cyla: form switch after N attacks (`afterAttacks` hook)
* Sola: `AllyStrike` (Lunis strikes with her: Blade Brothers)
* Hexa: pilot: an ally merges into Hexa at combat start, ejects on death
* Aureon: delayed impact; shield on allies inside the area; `OnTeamHpLoss` hook (Helios Rally)
* Les: self-root + crowd-control immunity for allies in his row
* Nyx: `Blind` status (basic attacks miss)
* Rot: `Wound` (healing reduction)
* Bit: dash to the hex behind the target (`BehindCurrentTarget`)
* Lich: drain damage-over-time that heals the caster (`healPercent`)
* Kryx: execute below a % of Health (`ExecuteBelow`)

### C. Trait systems (match level: many need protocol messages and UI, not only engine code)

* **Helios**: combat hook only: team loses 25% of starting Health → Rally (port of C++ `OnTeamHpLoss`). **Lightest origin.**
* **Selini**: match level: path picked from the match seed; XP after combat; takedown tracker → gold; AD/AP from gold earned. Needs protocol + UI.
* **Phaisa**: combat: mutation by role. Match level: Vyolith granted to the bench after 2 combats; Phaisa Queen offered in a special shop slot, takes 2 board slots. Needs protocol + UI.
* **Coregons**: combat: untargetable Lost Soul summons that echo team damage; Soul Zone (mana cost, mana regen, execute).
* **Hexagon**: match level: module offers + pick (choice UI + protocol); combat: untargetable Invention firing modules at 8 s / 16 s.
* **Najmi**: match level: star dust economy, prototype item offers, save to upgrade (choice UI + protocol + new items).
* **Nature**: match level: plants synced to the board (units on hexes with no board slot, never benched or sold); 3 plant behaviours.
* **Omnilium / Blade Brothers / Hexa**: small: team stat aura / Sola-Lunis link / pilot (see Hexa above).
* **Classes (all 7)**: simple: stat bonuses + one hook each (Bastion first-10 s doubling, Duelist stacking AS, Marksman same-target stacks, Assassin spell crits + Mana on takedown, Mystic heal/shield amp).

**MVP traits (decided): the 7 classes + Helios only.** Every other origin waits until its system is built (ROADMAP R7).
