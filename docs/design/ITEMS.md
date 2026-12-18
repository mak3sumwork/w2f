# W2F Items v2

Source of truth for items (designed 2026-12-12). The editable version is the Items tabs of the **W2F Roster v2** sheet; keep both in sync.
Claude Code: treat this as the design. Don't invent items or effects; ask the user. Same naming rule as the roster: no names from other games.

## Rules

* Every pair of components makes exactly one item (36 items). Order doesn't matter; the same component twice is allowed.
* A completed item's stats = the stats of its two components added together. Its identity is its effect, never extra stats.
* Max 3 items per unit. A completed item never combines again. Plants and summons can't hold items.
* Omnilium Seed + a component = an origin emblem; Omnilium Orb + a component = a class emblem. Seed and Orb never combine with each other.
* An emblem gives its trait and no stats. A unit can't hold an emblem of a trait it already has. Unique traits (Omnilium, Blade Brothers, Hexa) have no emblem.
* Crit rule used by items: units start with 0% crit chance; a critical strike deals +40% damage (the C++ engine used +21%; balance decides).
* Drops (kept from W2F demo 2.1): creeps drop gold, champions or components; bosses drop components, and finished items from stage 4; Seed and Orb are rare drops.

## Components (8) + Seed + Orb

| Component | Stat | Was |
|---|---|---|
| Omnilium Helmet | +20 Magic Resist | Omnilium's Helmet (+8 Armor, +15 MR) |
| Selini's Water | +2 Mana per second | Selini's Water (+1 Mana per second) |
| Coregons Sword | +15 Attack Damage | Coregons Sword (same) |
| Omnilium Vest | +20 Armor | Omnilium Vest (+25 Armor) |
| Phaisa's Bow | +12% Attack Speed | Phaisa's Bow (same) |
| Phaisa Stick | +12 Ability Power | Phaisa Stick (same) |
| Selini's Gloves | +15% Crit Chance | Selinis Gloves (same, typo fixed) |
| Omnilium Heart | +180 Health | Omnilium Heart (same) |
| Omnilium Seed | none | + a component = origin emblem |
| Omnilium Orb | none | + a component = class emblem |

## Recipe grid

| | Helmet | Water | Sword | Vest | Bow | Stick | Gloves | Heart |
|---|---|---|---|---|---|---|---|---|
| **Helmet** | Big Helmet | Sayona's Casket | Soldiers' Soul | Guardians Armor | Gylachster | Mage Shield | Head Shot | Mother's Hands |
| **Water** | Sayona's Casket | Tear Of Mother | Unalive Sword | Fishtank | Water Gun | Divine Magic | Fishscale | Blue Whale |
| **Sword** | Soldiers' Soul | Unalive Sword | Soul's Sword | Deadbeat | Gunfire | Electroblade | Full Kit | HeartBroke |
| **Vest** | Guardians Armor | Fishtank | Deadbeat | Ironroot Plate | Riposte Guard | Sanctuary Stone | Shatterguard | Final Rampart |
| **Bow** | Gylachster | Water Gun | Gunfire | Riposte Guard | Twin Snipers | Phaisa's Magic | Guardian Destroyer | Betrayed Heart |
| **Stick** | Mage Shield | Divine Magic | Electroblade | Sanctuary Stone | Phaisa's Magic | Overcharger | Resist Puncher | Omnilium's Book |
| **Gloves** | Head Shot | Fishscale | Full Kit | Shatterguard | Guardian Destroyer | Resist Puncher | Hunter's Grip | Fickle Heart |
| **Heart** | Mother's Hands | Blue Whale | HeartBroke | Final Rampart | Betrayed Heart | Omnilium's Book | Fickle Heart | Pulsing Heart |

## Items (36)

### Big Helmet
Omnilium Helmet + Omnilium Helmet · +40 Magic Resist  
Takes 30% less damage from enemy abilities. Every enemy ability that hits the wearer gives it 10 Mana.  
Good for: Tanks facing casters  
Was: Big Helmet (took less crit damage)  
Engine: New hook: OnHitByAbility  

### Sayona's Casket — MVP
Omnilium Helmet + Selini's Water · +20 Magic Resist, +2 Mana per second  
At the start of combat, every ally in the wearer's ROW (the wearer too) gains +2 Mana per second and +20 Magic Resist for the whole fight.  
Good for: A backline row of casters  
Was: Sayona's Casket (Magic Resist shred aura)  
Engine: Port: row target (C++ AlliesInStartLine)  

### Soldiers' Soul
Omnilium Helmet + Coregons Sword · +20 Magic Resist, +15 Attack Damage  
Each time an ADJACENT ally dies, the wearer gains +20% Attack Damage and +20 Armor and Magic Resist for the rest of the fight (stacks).  
Good for: Frontline fighters  
Was: Soldiers' Soul (stacking resists every 3rd attack)  
Engine: New filter: adjacent ally on OnAllyDeath  

### Guardians Armor
Omnilium Helmet + Omnilium Vest · +20 Magic Resist, +20 Armor  
While the wearer is alive, the ally on the hex directly BEHIND it takes 25% less damage.  
Good for: The tank standing in front of your carry  
Was: Guardians Armor (stacking resists when hit)  
Engine: New target: AllyBehind  

### Gylachster
Omnilium Helmet + Phaisa's Bow · +20 Magic Resist, +12% Attack Speed  
The first time the wearer is crowd-controlled (stun, root, knock-up, pull, swap or knock-back), it becomes immune to crowd control for the rest of the fight and gains +25% Attack Speed.  
Good for: Carries that get locked down  
Was: Gylachster (crowd-control immune after 25 attacks)  
Engine: New hook: OnCrowdControlled  

### Mage Shield
Omnilium Helmet + Phaisa Stick · +20 Magic Resist, +12 Ability Power  
Every time an enemy ability hits the wearer, it gains a shield worth 50% of that hit's damage for 4 s and +8 Ability Power for the rest of the fight (stacks).  
Good for: Ability Power frontliners, anti-caster  
Was: Mage Shield (shield after 4 spells, detonates)  
Engine: New hook: OnHitByAbility  

### Head Shot
Omnilium Helmet + Selini's Gloves · +20 Magic Resist, +15% Crit Chance  
The wearer's critical strikes INTERRUPT: a crit on an enemy that is casting or channelling cancels that cast (the enemy keeps half its Mana).  
Good for: The answer to channels (Vega, Hexa)  
Was: Head Shot (crit + damage amp)  
Engine: New hook: OnCrit; new effect: Interrupt (Vega needs it too)  

### Mother's Hands
Omnilium Helmet + Omnilium Heart · +20 Magic Resist, +180 Health  
Once per ally per fight: when an ally within 3 hexes drops below 25% Health, the wearer pulls it onto a free hex next to itself and shields it for 20% of the wearer's max Health for 4 s.  
Good for: Tanks that protect a carry  
Was: Mother's Hands (+10% max Health)  
Engine: New hook: OnAllyHealthBelow; Displace on an ally  

### Tear Of Mother
Selini's Water + Selini's Water · +4 Mana per second  
Every time the wearer casts, it and the adjacent ally closest to casting each gain 15 Mana.  
Good for: Casters standing next to casters  
Was: Tear Of Mother (shield on 2nd cast)  

### Unalive Sword
Selini's Water + Coregons Sword · +2 Mana per second, +15 Attack Damage  
When the wearer kills an enemy, it gains 40 Mana and its next ability deals 25% more damage.  
Good for: Assassins, fighters that get kills  
Was: Unalive Sword (+4 Mana per attack)  
Engine: Port: OnEnemyDeath with killer filter  

### Fishtank — MVP
Selini's Water + Omnilium Vest · +2 Mana per second, +20 Armor  
Shields on the wearer are 40% stronger, from any source. Each time a shield on it breaks, it gains 20 Mana.  
Good for: Shield tanks (Nyx, Moss, Alesk, Null)  
Was: Fishtank (+7 Armor per cast)  
Engine: Port: OnShieldBreak, shield amp  

### Water Gun
Selini's Water + Phaisa's Bow · +2 Mana per second, +12% Attack Speed  
Every 3rd attack sprays a jet through the target and up to 2 hexes behind it: 80 magic damage, and every enemy hit loses 15 Mana.  
Good for: Attack carries against casters  
Was: Water Gun (Magic Resist shred)  
Engine: Port: EveryNthAttack + line area; Mana loss  

### Divine Magic
Selini's Water + Phaisa Stick · +2 Mana per second, +12 Ability Power  
The wearer's ability ECHOES: 1.5 s after each cast it casts again at 30% power (same targets if still alive, otherwise re-aimed).  
Good for: Any caster  
Was: Divine Magic (Mana regen + Ability Power per cast)  
Engine: Port: Echo (C++ Hexagon module repeat)  

### Fishscale
Selini's Water + Selini's Gloves · +2 Mana per second, +15% Crit Chance  
Slippery: the FIRST basic attack each enemy makes against the wearer misses. The wearer's abilities can crit.  
Good for: Squishy carries  
Was: Fishscale (Omnivamp + shield per cast)  
Engine: New: per-attacker dodge  

### Blue Whale
Selini's Water + Omnilium Heart · +2 Mana per second, +180 Health  
Once per fight, at 40% Health the wearer DIVES: untargetable for 1.5 s while it heals 25% of its max Health, then surfaces and knocks up adjacent enemies for 1 s.  
Good for: Tanks  
Was: Blue Whale (regen below 30% Health)  
Engine: New hook: OnHealthBelow (self)  

### Soul's Sword — MVP
Coregons Sword + Coregons Sword · +30 Attack Damage  
The wearer deals 6% more damage for every enemy that has died this fight (no cap).  
Good for: Any attack carry  
Was: Soul's Sword (+20% AD)  
Engine: Port: OnEnemyDeath + stacking status  

### Deadbeat
Coregons Sword + Omnilium Vest · +15 Attack Damage, +20 Armor  
The first time the wearer would die, its heart keeps beating: for 3 s it cannot drop below 1 Health and gains +50% Attack Speed. Heals and shields in that window count, so a healer can save it.  
Good for: Fighters, bruisers  
Was: Deadbeat (spell shield)  
Engine: Reuses Sunna's death-prevention status  

### Gunfire
Coregons Sword + Phaisa's Bow · +15 Attack Damage, +12% Attack Speed  
+1 attack range. Attacks against enemies 3 or more hexes away deal 20% more damage.  
Good for: Marksmen; lets a melee unit hit from 2 hexes  
Was: Gunfire (% max Health on attack)  
Engine: New: range bonus status  

### Electroblade
Coregons Sword + Phaisa Stick · +15 Attack Damage, +12 Ability Power  
After each cast, the wearer's next 3 attacks crackle: each also chains to 2 enemies near the target for 60 magic damage.  
Good for: Hybrid units (Faire, Bit, Solis)  
Was: Electroblade (heal on attack)  
Engine: New: chain on empowered attacks  

### Full Kit — MVP
Coregons Sword + Selini's Gloves · +15 Attack Damage, +15% Crit Chance  
The wearer's abilities can crit. Its attacks and abilities EXECUTE enemies left below 12% Health.  
Good for: Assassins, finishers (Ravik, Vector)  
Was: Full Kit (crit + crit damage)  
Engine: Port: ExecuteBelow, ability crits  

### HeartBroke
Coregons Sword + Omnilium Heart · +15 Attack Damage, +180 Health  
When the wearer first drops below 50% Health its heart breaks: +40% Attack Speed and 20% Omnivamp for the rest of the fight, but heals and shields from ALLIES no longer work on it.  
Good for: Solo fighters, duelists  
Was: HeartBroke (AD + shield below 30% Health)  
Engine: New hook: OnHealthBelow (self)  

### Ironroot Plate
Omnilium Vest + Omnilium Vest · +40 Armor  
The wearer can't be moved or knocked up by enemies (no pull, swap, knock-back, knock-up or throw). Each time an enemy effect tries, it gains +15 Armor and Magic Resist for the rest of the fight (stacks).  
Good for: Tanks against Null's swap and knock-ups  
Was: NEW (Vest + Vest made nothing before)  
Engine: New: displacement immunity  

### Riposte Guard
Omnilium Vest + Phaisa's Bow · +20 Armor, +12% Attack Speed  
Every 4th basic attack against the wearer is PARRIED: it deals no damage, and the wearer strikes the attacker back for 100% of its Attack Damage.  
Good for: Duelists, tanks against attack carries  
Was: NEW (Vest + Bow made nothing before)  
Engine: Port: count attacks taken (C++ Guardians Armor)  

### Sanctuary Stone
Omnilium Vest + Phaisa Stick · +20 Armor, +12 Ability Power  
The hex the wearer starts combat on becomes a SANCTUARY for 12 s: allies standing on it or next to it take 15% less damage and heal 1% of their max Health per second.  
Good for: Clumped boards, Ability Power tanks  
Was: NEW (Vest + Stick made nothing before)  
Engine: New: hex zone (shared with Thorn's traps)  

### Shatterguard
Omnilium Vest + Selini's Gloves · +20 Armor, +15% Crit Chance  
The wearer can't be critically struck. Its own critical strikes remove 5 Armor from the target for the rest of the fight (stacks).  
Good for: Tanks against crit carries; crit fighters  
Was: NEW (Vest + Gloves made nothing before)  
Engine: New hook: OnCrit  

### Final Rampart — MVP
Omnilium Vest + Omnilium Heart · +20 Armor, +180 Health  
While any other ally is alive, the wearer takes 20% less damage. When it is the last one standing, it heals 25% of its max Health once and gains +60% Attack Speed.  
Good for: Your main tank  
Was: NEW (Vest + Heart made nothing before)  
Engine: New condition: last ally alive  

### Twin Snipers — MVP
Phaisa's Bow + Phaisa's Bow · +24% Attack Speed  
Every 2nd attack fires a TWIN shot: a second bullet hits the same target for 60% damage (it applies on-attack effects). Both bullets Wound for 3 s (-33% healing).  
Good for: Attack carries; anti-heal (Coregons, Lich)  
Was: Twin Snipers (Wound + % Health burn)  
Engine: Port: EveryNthAttack, Wound  

### Phaisa's Magic
Phaisa's Bow + Phaisa Stick · +12% Attack Speed, +12 Ability Power  
Each attack puts a Void Mark on the target. At 5 marks they DETONATE: 150 magic damage and Wound for 5 s. Marks count per wearer.  
Good for: Attack-speed casters; Ability Power anti-heal  
Was: Phaisa's Magic (stacking Attack Speed)  
Engine: New: stack-and-detonate status  

### Guardian Destroyer
Phaisa's Bow + Selini's Gloves · +12% Attack Speed, +15% Crit Chance  
The wearer's attacks and abilities IGNORE SHIELDS: they hit Health directly.  
Good for: Carries against shield tanks (W2F has many)  
Was: Guardian Destroyer (Armor ignore)  
Engine: New: damage flag ignoresShields  

### Betrayed Heart
Phaisa's Bow + Omnilium Heart · +12% Attack Speed, +180 Health  
When the wearer dies, its heart turns on its killer: the unit that landed the killing blow takes TRUE damage equal to 25% of the wearer's max Health.  
Good for: Frontline that will die anyway  
Was: Betrayed Heart (5% damage repeated as true damage)  
Engine: Port: OnDeath; new target: Killer  

### Overcharger — MVP
Phaisa Stick + Phaisa Stick · +24 Ability Power  
+40% ability damage. The wearer's max Mana is 20 higher.  
Good for: Any main caster  
Was: Magic Stick (renamed: Magic Stick is a Dota 2 item)  

### Resist Puncher
Phaisa Stick + Selini's Gloves · +12 Ability Power, +15% Crit Chance  
Every ability hit removes 4 Magic Resist from the target for the rest of the fight (stacks up to 10 times). Hits on a target with 0 Magic Resist deal 15% more.  
Good for: Casters against tanky boards  
Was: Resist Puncher (ability crits)  
Engine: Port: stacking status  

### Omnilium's Book
Phaisa Stick + Omnilium Heart · +12 Ability Power, +180 Health  
Every 3rd cast of the wearer is written in the Book: it is cast at DOUBLE power.  
Good for: Casters that cast often (Rot, Xul, Baira)  
Was: Omnilium's Book (spells Wound)  
Engine: New: cast counter  

### Hunter's Grip
Selini's Gloves + Selini's Gloves · +30% Crit Chance  
The wearer's critical strikes MARK the target for 3 s: every other ally deals 10% more damage to marked enemies.  
Good for: Crit carries in team fights  
Was: NEW (Gloves + Gloves made nothing before)  
Engine: New hook: OnCrit  

### Fickle Heart
Selini's Gloves + Omnilium Heart · +15% Crit Chance, +180 Health  
At the start of each fight the wearer rolls ONE random bonus for that fight: +30% Attack Damage, +30 Ability Power, +30% Attack Speed, +25% max Health, 20% Omnivamp, or +40 Armor and Magic Resist (rolled from the match seed).  
Good for: Anyone; a gamble  
Was: NEW (Gloves + Heart made nothing before)  
Engine: Uses the seeded combat RNG  

### Pulsing Heart — MVP
Omnilium Heart + Omnilium Heart · +360 Health  
Every 4 s the wearer's heart pulses: it heals 3% of its max Health and deals 3% of its max Health as magic damage to every adjacent enemy.  
Good for: Tanks  
Was: NEW (Heart + Heart made nothing before)  
Engine: Port: EveryInterval hook  

## Emblems

| Emblem | Recipe | What it does | Was |
|---|---|---|---|
| Helios Emblem | Seed + Omnilium Helmet | Gains the Helios origin | Same recipe |
| Najmi Emblem | Seed + Selini's Water | Gains the Najmi origin | Same recipe |
| Coregons Emblem | Seed + Coregons Sword | Gains the Coregons origin | Same recipe |
| Selini Emblem | Seed + Omnilium Vest | Gains the Selini origin | Same recipe |
| Phaisa Emblem | Seed + Phaisa's Bow | Gains the Phaisa origin | Same recipe |
| Hexagon Emblem | Seed + Phaisa Stick | Gains the Hexagon origin | Same recipe |
| Nature Emblem | Seed + Omnilium Heart | Gains the Nature origin | Moved here from Seed + Seed (this recipe was the Protector Emblem; Protector is gone) |
| Crown of the Seed | Seed + Selini's Gloves | Must be on a unit on your board: you may field 1 more unit than your level. | NEW (Seed + Gloves was the Assassin Emblem) |
| Mystic Emblem | Orb + Selini's Water | Gains the Mystic class | Same recipe |
| Duelist Emblem | Orb + Coregons Sword | Gains the Duelist class | Same recipe |
| Bastion Emblem | Orb + Omnilium Vest | Gains the Bastion class | Same recipe |
| Marksman Emblem | Orb + Phaisa's Bow | Gains the Marksman class | Same recipe |
| Sorcerer Emblem | Orb + Phaisa Stick | Gains the Sorcerer class | Same recipe |
| Assassin Emblem | Orb + Selini's Gloves | Gains the Assassin class | Moved here from Seed + Gloves (Assassin is a class now; this recipe was the Gunslinger Emblem) |
| Bruiser Emblem | Orb + Omnilium Heart | Gains the Bruiser class | Same recipe |
| Orb of Echoes | Orb + Omnilium Helmet | The wearer counts TWICE for each class it has, from itself or from emblems (it still counts once for origins). | NEW (Orb + Helmet made nothing before) |

Removed: Gunslinger Emblem (Gunslinger is gone), Protector Emblem (Protector became Les's unique Omnilium trait).

## Najmi Prototypes (6)

Rewards of the Najmi cash-out loop (ROSTER_V2 "Najmi"; user 2026-12-17): Win side = Pulsar Core, Nebula Veil, Star Map; Lose side = Supernova Shard, Cosmic Loom, Gravity Lens.
One version each (user 2026-12-18: Claude picked the numbers = the old tier III). Max 3 per game. Not craftable; takes an item slot. Item ids 102/106/110/114/118/122.

* **Pulsar Core**: +35% Attack Speed. Every 5th attack releases a pulse: 180 magic damage to enemies within 2 hexes.
* **Nebula Veil**: Starts combat untargetable for 4 s. Its first attack after that is a critical strike that deals +100% more damage.
* **Gravity Lens**: +30 Ability Power. The holder's abilities also pull every enemy within 2 hexes of the impact 1 hex toward it.
* **Star Map**: The holder and every ally in its COLUMN deal 16% more damage.
* **Supernova Shard**: +400 Health. When the holder dies it explodes: 40% of its max Health as magic damage to enemies within 2 hexes.
* **Cosmic Loom**: +4 Mana per second. The holder starts combat with 70% of its Mana.

## Consumable

* **Item Remover** (kept as is): use on a champion to send all its items back to your bag. Used up. Can't be crafted.

## MVP items (R1–R3)

The 8 components + these 8 items, chosen because they need almost no new engine work and every component is used:
Sayona's Casket, Fishtank, Soul's Sword, Full Kit, Final Rampart, Twin Snipers, Overcharger, Pulsing Heart.
In the MVP build, combining two components that make a non-MVP item is refused (`NoRecipe`).

## New engine pieces for items

Each is a general primitive with tests, shared with champions where possible.
* New hook: OnHitByAbility — Big Helmet, Mage Shield
* Port: row target (C++ AlliesInStartLine) — Sayona's Casket
* New filter: adjacent ally on OnAllyDeath — Soldiers' Soul
* New target: AllyBehind — Guardians Armor
* New hook: OnCrowdControlled — Gylachster
* New hook: OnCrit; new effect: Interrupt (Vega needs it too) — Head Shot
* New hook: OnAllyHealthBelow; Displace on an ally — Mother's Hands
* Port: OnEnemyDeath with killer filter — Unalive Sword
* Port: OnShieldBreak, shield amp — Fishtank
* Port: EveryNthAttack + line area; Mana loss — Water Gun
* Port: Echo (C++ Hexagon module repeat) — Divine Magic
* New: per-attacker dodge — Fishscale
* New hook: OnHealthBelow (self) — Blue Whale, HeartBroke
* Port: OnEnemyDeath + stacking status — Soul's Sword
* Reuses Sunna's death-prevention status — Deadbeat
* New: range bonus status — Gunfire
* New: chain on empowered attacks — Electroblade
* Port: ExecuteBelow, ability crits — Full Kit
* New: displacement immunity — Ironroot Plate
* Port: count attacks taken (C++ Guardians Armor) — Riposte Guard
* New: hex zone (shared with Thorn's traps) — Sanctuary Stone
* New hook: OnCrit — Shatterguard, Hunter's Grip
* New condition: last ally alive — Final Rampart
* Port: EveryNthAttack, Wound — Twin Snipers
* New: stack-and-detonate status — Phaisa's Magic
* New: damage flag ignoresShields — Guardian Destroyer
* Port: OnDeath; new target: Killer — Betrayed Heart
* Port: stacking status — Resist Puncher
* New: cast counter — Omnilium's Book
* Uses the seeded combat RNG — Fickle Heart
* Port: EveryInterval hook — Pulsing Heart
