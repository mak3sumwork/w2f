# Sample fights

Real `combat` messages, exactly as `w2f_server` sends them (one JSON object per file), plus `catalog.json`, the `catalog` message that says what every id in them means (names, costs, presentation timings, the
vocabularies of the log). Use them to build and test an offline viewer before any WebSocket exists: parse `columns` / `events`, spawn actors from the `Spawn` rows, and play the timeline as described in
[`../UE5-Integration.md`](../UE5-Integration.md), section 7 and 8. In every file the home team (team 0, seat 0) fights the away team (team 1, seat 1) in round 5. `checksum` lets you verify your parsing.
Regenerate with `make sample-fights` (after a change to `data/*.json` or the combat rules); they are validated against `docs/schemas/server-message.schema.json` by the test suite.

| file | what it shows | result | events | notes |
|---|---|---|---|---|
| `01-melee-brawl.json` | Two front lines of melee tanks and bruisers meet in the middle: walking, melee blows, shields, small spells, deaths. | away wins with 3 left (28.7 s) | 1101 | 0 projectile attacks, 43 spell casts, 12 typed-DoT ticks |
| `02-ranged-projectiles-and-dots.json` | Archers and casters behind a wall: projectiles, poison, burns, drains and spell areas. | away wins with 6 left (10.0 s) | 540 | 69 projectile attacks, 15 spell casts, 5 typed-DoT ticks |
| `03-helios-vs-najmi.json` | Helios (Rally) against a Najmi caster line: synergies in play, big spell areas. | home wins with 5 left (14.4 s) | 617 | 65 projectile attacks, 23 spell casts, 3 typed-DoT ticks |
| `05-everyone-else.json` | The champions the other files leave out: Les, Lum, Sola with Lunis (Blade Brothers), Sylva, Faire, Nihila, Hexa and Vector. | home wins with 4 left (25.2 s) | 835 | 45 projectile attacks, 34 spell casts, 0 typed-DoT ticks |
| `07-nature-vs-hexagon.json` | Nature's plants (Stonebark, Blossom, Protector) against Hexagon: Hexa with a pilot, the Invention firing its modules. | home wins with 4 left (23.5 s) | 1067 | 86 projectile attacks, 26 spell casts, 0 typed-DoT ticks |
| `04-overtime.json` | A fight that is still undecided after 30 s: the Overtime row, then attacks, steps and mana regeneration at 4x speed until one team is wiped out. | home wins with 4 left (45.3 s) | 2412 | 128 projectile attacks, 92 spell casts, 3 typed-DoT ticks, **overtime from tick 900** |

