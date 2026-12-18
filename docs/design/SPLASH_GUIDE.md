# Splash art guide (Midjourney)

Lessons learned while making Alesk (2026-12-14). Check every new prompt against the rules below before sending it.
Looks and roles per unit: `LORE.md`. Full ability texts: `UNIT_LOOKS.md`.

## Settings (once)
* Version 9, Speed Fast, Raw = Standard, Weird 0%, Preview on (but don't trust it).
* Chaos 10% for an origin's first unit (exploring), 0% for the rest of that origin.
* Personalization OFF (keeps every hero consistent).
* **Styles: the `W2F style` moodboard (Alesk-style Helios splashes + Lunis) for every unit from Nyx on: it keeps Alesk's look in other colours.
  Use in prompt, and remove the single Alesk style reference (don't stack both). Add every accepted splash to it.**
* Before the moodboard: Alesk image #3 for EVERY origin (user: Alesk's style is the game's style).** Only the colours change per origin, in the prompt.
  If a non-Helios origin pulls toward gold: lower the style weight to about half and put the origin's colours early in the prompt.
* Remove the "Image 16:9" button if a prompt needs another ratio (it overrides `--ar`).

## Prompt template
[pose + the ability moment] + [the signature detail: shield / weapon / spell] + [face or mask] + [armor + origin colours]
+ [background of the origin] + style block + `--ar 16:9 --no ...`

Style block (same every time):
`painterly digital illustration, high-detail fantasy splash art, cinematic composition, dramatic rim lighting, vibrant but controlled colours, soft painted background with depth, sharp focus on the character`

## One world per origin (user rule)
The place can change (on the walls, in a forge, on a battlefield outside, in the sky above), but the **architecture words stay the same** in every
prompt of that origin, so the city always looks familiar. Not every splash has to be inside or next to buildings: then show them in the distance.
| Origin | City words (copy as written) |
|---|---|
| Helios | city: white stone gothic spires and towers with gold trim and gold domes, glowing gold forges, a huge close sun. Wildlands (civilians, user): sun-scorched red rock cliffs, a dry golden valley, a huge close sun |
| Selini | palette: cold desaturated slate grey and muted violet **with one strong accent**: cold silver-blue moonlight rim light, high contrast, glowing pale violet accents, readable silhouette. NOT "near monochrome / moody and dark / low saturation" alone (Lunis try 1: flat grey mush, not the same game as Helios). Dark charcoal / dark steel or worn dark leather. Places: grey stone moon-temple ruins, misty grey cliffs, dead grey trees. `--no warm colors, gold, sun` |
| Phaisa | palette (user, LOCKED): **all dark void purple, NO gold anywhere**: pitch dark purple void, deep black and violet emptiness, faint purple mist, floating broken stone fragments. Contrast from a **cold purple rim light** outlining the figure. No neon / pink / glowing veins. `--no gold, yellow, warm light, sun, tree, neon, pink, glowing veins, lightning, glowing outlines, grey, silver`. Style reference: OFF until a dark-void Phaisa splash is accepted (Nihila #1 has a gold background) |
| Coregons | **vibe, not one place (user): a different location per unit, chosen from its lore**, always with cold ghost-teal light, black-green shadows, mist, dead and empty, regret. Lich: crumbling throne hall of the dead. Soul: old battlefield of rusted swords. Grave: endless war cemetery he dug himself. Bone: collapsed army barracks / bone pit. Rot: his ruined apothecary workshop by a plague marsh. `--no purple, violet, gold, warm light` |
| Hexagon | vibe (user: real technology, NOT cyberpunk; an elegant inventors' city): polished brass and copper machinery, clockwork gears, white stone and glass, an academy city of inventors, bright daylight, cyan hex-crystal energy as their glow. Location per unit from lore (workshop, clock tower, test range, airship dock, mech hangar). `--no cyberpunk, neon, holograms, dark rainy city, purple, gold sun` |
| Najmi | vibe: cosmic, ancient, calm and powerful; deep indigo and night blue with soft pink-gold starlight, nebula clouds, stars. Not neon. Locations per unit from lore (high above the world among the stars, a starlit mountain peak, a nebula, a quiet observatory of the cosmos). `--no neon, cyberpunk, purple void, gold armor` |
| Nature | **Plants (Stonebark, Blossom, Protector): cute simple creature faces, NOT human (user)**: big round eyes, tiny mouth, a mood each (stubborn / happy / brave); `--no human face, realistic face, nose, teeth`. vibe (user: "it's just nature"): **pure untouched nature, nothing built**: lush green forest, clear rivers, waterfalls, mossy rocks, ferns, lily pads, wildflowers, warm golden sunlight through leaves. Put the nature at the START of the prompt. Calm, alive, no rage. Creatures and forest folk mixed. Location per unit (ancient glade, river, flower meadow, bramble thicket, seasons forest). `--no buildings, ruins, city, stone structures, walls, purple, neon, dark, gloomy, gold armor` |
| Others | written when the origin starts (from its first accepted splash) |

## Best splash so far (user: "best one yet"): Thorn
Upside down from a branch, cheeky grin, chipped tooth, freckles, warm sunlit canopy, painterly. Why it works: a strong personality in the face,
an unusual playful camera, an original (not pretty-AI) face, a short prompt with the place first. Add it to the moodboard.

## Anti AI-slop (user priority, 2026-12-14)
1. Shorter prompts (about half the old length): long prompts cram everything in and look busy.
2. No "high-detail" or "cinematic": they push the generic AI polish. Use "simplified details, painterly brushwork, matte texture".
3. Settings -> Raw instead of Standard (less Midjourney gloss).
4. Nothing glows except the eyes and the one ability effect. No neon, no glowing veins / outlines.
5. Big simple shapes over many small details; max 3 key details.

## Rules: what to do when
* **Solo splashes (user):** no second person. Show the ability with light and effects instead (Sunna: a second knight was dropped by the prompt,
  and adding him with the Editor looked like AI slop). Add `second person` to `--no`. Exceptions: the planned Les + Lum duo splash, and Hexa (the pilot climbing into the kneeling mech is the splash, user).
* **Every unit needs one feature that separates it from the others in its origin** (Sunna's priestess hood vs Aureon's sun crown). Same-origin
  women in white and gold look alike on a shop card.
* **Each unit gets its own location from its lore (user, Coregons):** the origin's vibe stays, the place changes.
* **Don't repeat the same shot (user, Solis):** vary pose (side view, lunge, kneeling, from behind), outfit (not everyone in plate + cape: use
  the unit's role), place inside the origin's world (arena, forge, walls, sky) and time of day. The origin's colours + city words keep it familiar.
* **Elite or civilian, decided per unit by its ability and lore (user):** every origin mixes polished elites with rough, worn, everyday people
  (Helios: Syra the huntress). Same origin colours, humbler clothes. Planned: Selini Lunis and Nyx rough; Sola elite.
* **Vary hair colour, skin, build and age within an origin.** Write the hair colour in every prompt (Midjourney defaults Helios women to
  blonde / white). Helios so far: Aureon light / white, Sunna copper-red.
* **The ability moment goes first in the prompt.** Midjourney listens most to the first words.
* **A signature object must face the viewer:** write "front view", "facing the viewer", and add `side view, back view` to `--no`.
  (Alesk: the shield came out side-on and back-on until we did this.)
* **Name the exact shape and ban the wrong one:** "tall rectangular tower shield, flat top edge" + `--no round shield`.
* **Decide face or mask every time:** "regal face" / "calm cold face" OR "full-face helmet mask, only glowing eyes visible, no visible face" + `--no visible mouth`.
* **Helios is not dark and not orange:** "sun-bleached white and weathered antique gold, matte warm gold". If it comes out too orange, edit with
  "less orange fire, more sun-bleached white and antique gold, keep the pose and composition".
* **Non-Helios units:** the style reference is gold, so add `gold armor, sun, warm orange light` to `--no`.
* **Eye colours:** Helios golden; Selini silver-blue (never gold); Phaisa purple; Coregons ghost-teal; Hexagon cyan.
* **The preview is not the result.** Send the prompt and judge the 4 real images.
* **One change per retry or edit**, never several at once.
* **Editor, whole-image change:** no Select; end with "keep the pose and composition".
* **Editor, local change: paint ONLY the part that must change.** Never paint over an emblem or a signature detail: the Editor redraws
  everything painted. (Alesk: painting the whole shield to add light deleted the sun emblem.)
* **If an edit makes it worse, go back** to the earlier version. The original is never lost.
* **Stop at "great", not "perfect".** About 3 prompts per hero is the budget.
* **No upscaling for the game** (Roblox shrinks images to 1024 px). Upscale only for store / trailer art.
* **Always end with** `--no text, watermark, logo, signature, card frame`. Midjourney can still paint a fake brand logo in a corner (Aureon got a
  card-game logo bottom right): **check every corner** before accepting; remove it with Select on the corner only ("clean painted background,
  nothing in the corner") or crop it off. Never ship an image with someone else's logo.
* **No moon symbols on Selini characters (user):** never write "crescent" or "moon" for the character, weapon, slashes or armor (any of them
  makes Midjourney stamp moon signs everywhere). The moon lives only in the sky and the light. Add `moon symbol, crescent symbol, chest emblem` to `--no`.
* **Against the glossy "AI" look:** add "matte painterly texture, visible brush strokes, traditional oil painting feel, soft edges", use
  "soft rim light", and `--no glossy, shiny, plastic, 3d render, cgi`. Still glossy: Settings -> Raw.
* **Effects support the character, never cover it (user, Nihila):** one clear ability effect, face visible. Write "medium close shot, face
  clearly visible, clean composition, minimal effects" and `--no swirling effects around body, smoke covering the body`.
* **One "hot" champion per origin (user); everyone else gets an ORIGINAL face:** distinctive, not generically pretty (crooked nose, gap teeth,
  heavy brows, older face, burn scar, big ears, freckles, asymmetry). Write the face features + age in every prompt, and add `young, pretty, flawless skin, anime` to `--no` for every non-hot champion (user: no generic pretty AI faces). Hexagon's hot champion: Cyla.
* **Attractive, bold heroes where it fits (user):** "striking", "beautiful", confident outfits (fitted armor, bare shoulders, high slit) for
  the right characters. Keep the words classy: blunt words get filtered and look cheap.
* **Style reference per origin once it has a great splash (user):** Phaisa: off for now (Nihila #1's gold background kept pulling gold in); (not the moodboard: Lunis/Nyx glow made purple
  units go electric). Same idea for later origins: their first great splash becomes their reference.
* **"Glowing" / "cracked" on skin or armor = glowing veins and lightning everywhere (Kryx try 2).** Only eyes and the one ability effect may
  glow; write "dark matte ... skin" and `--no glowing veins, lightning, electric effects, glowing cracks`.
* **Max 3 key details per character (Kryx).** More (chains + banner + necklace + tally marks + ...) and Midjourney mashes them into a mess
  (tally marks became ugly stitch-scars, the split face was lost). Pick the 3 that tell the ability and the lore; drop the rest.
* **Half-human designs: make the human part dominant and close up** ("close-up portrait", "rugged human face", `--no full beast, animal face,
  snout`). Otherwise the beast takes over (Kryx try 1: pig-faced monster in all 4).
* **Neon = AI slop (user, Nihila).** Never "hot", "neon", "electric" colours or glow on every edge. Get contrast from big simple shapes:
  a dark figure against one light source in an opposite colour (gold light behind purple), plus visible brush strokes. `--no neon, glowing outlines`.
* **Every splash needs contrast and one glowing accent**, whatever the origin. Without it the splash is flat and does not match the others.
  Use "medium close shot" when the character comes out small.
* **Keep the Alesk style reference on for every origin** (user decision after Lunis try 2: the reference-free look was too different from Alesk).
* **Never upload another company's art as a reference**: describe its colours and mood in words instead.
* **Never in a prompt:** another game's name or a real champion's name.

## Check before accepting
1. Shop card test: zoom out to card size. Do you still see who it is?
2. Ability test: can you guess what the unit does?
3. Origin test: gold Helios, grey Selini, purple Phaisa, teal Coregons, cyan Hexagon, cosmic Najmi, green Nature, pale Omnilium?
4. No broken hands, weapons, text or logos. **Check all four corners** for fake logos or signatures.

## Done
| Unit | Status | Notes |
|---|---|---|
| Aureon | DONE | Picked #4; edits: remove the floating sun -> glowing palm (Select hand + sun only), then a fuller feminine breastplate (Select chest only) |
| Sunna | DONE | Restarted solo: hood + copper-red hair, centered, dawn orb between her hands (#3) |
| Lunis | DONE (may redo) | Accepted try 2 (no style ref, violet smoke, hood). User prefers Alesk's style: one retry with the Alesk reference later to compare |
| Najmi | SKIPPED for now (user) | Vega try 1: cosmic scene = sparkle/nebula slop. Come back with GROUNDED scenes (a dragon resting on a quiet mountain peak at night, starlight only in small touches) |
| Les, Lum solos | SKIPPED (user: the duo covers them) | |
| Nature plants | IN PROGRESS | Cute creature faces |
| Les + Lum duo (redo) | IN PROGRESS | Lum must read as a brawler: heavy gauntlets, clenched fist, armored shoulders; Les pale stone, little moss |
| Vyolith | DONE (user, 2026-12-14): horns, glowing purple eyes, ruffled two-piece top, bare tummy, long torn skirt, claws. **Use it as the Phaisa style reference** | Alien void matriarch (user): extreme low angle, cute stylish two-piece dress, bare tummy, slits, dominant smirk |
| Phaisa Queen | MISSING (user, 2026-12-14) | Void beast mother; prompt in "Prompts left" |
| Les + Lum duo | DONE | Composition like the user's reference (rivals on opposite sides, light vs dark), described in words only. Les male stone giant (cold teal), Lum woman warrior (warm gold) |
| Thorn | DONE (best yet) | #1 (user confirmed 2026-12-14) |
| Moss | DONE |
| Fern | DONE |
| Gorse | DONE |
| Sylva | DONE |
| Oakheart | DONE | Nature anchor: giant walking oak hurling a mossy stump, sunlit glade, chaos 10 |
| Hexa | DONE | Humanoid mech (not animal, not statue: user), kneeling, chest cockpit open, pilot climbing in from behind |
| Bit | DONE |
| Vector | DONE | Over-the-shoulder, observatory dome, weathered older face |
| Cyla | DONE | Hexagon's hot champion: rooftop weapons test range, low dutch angle |
| Faire | DONE | Hexagon anchor: clock tower workshop, mechanical time arm, chaos 10 |
| Rot | DONE |
| Bone | DONE |
| Grave | DONE | Gravedigger in the land of the dead, skeleton hands clawing up |
| Soul | DONE | Coregons: empty armor on an old battlefield of swords |
| Lich | IN PROGRESS | Coregons anchor: front view, throne hall of the dead, chaos 10 |
| Null | DONE (user: "LOVE IT") | Short prompt, moodboard #1, wide shot from above, laborer + sledgehammer on a floating broken village street. **This is the Phaisa template: short prompt + its own camera + a ruined place** |
| Xul | DONE (user moved on) | prompt given |
| Ravik | DONE (user moved on) | Dark void only, afterimages + two daggers + hooded army cloak |
| Kryx | DONE (user moved on) | Redo in Null's style: side view, floating ruined fortress wall, split face + bursting armor + broken chains | Try 1: pig-faced beast. Try 2: glowing veins everywhere, split face lost. Try 3: Nihila #1 as style, matte skin, only the eye glows |
| Nihila | DONE | Try 2 image #1: restrained purple/black, dark figure against the golden tree light. The other 3 went neon |
| Nyx | DONE (male, kept) | Moodboard #1: dark lantern pouring violet darkness. Came out male; lore said female: user decides |
| Sola | DONE | Redo as the Selini anchor: Alesk style ref ON + cold palette early, no moon words |
| Sola (old) | - | Try 1 lake: too saturated. Try 2 dark palette: liked, but moon emblem too basic + glossy. Try 3: more moon signs (no). Next try: no moon words on him at all |
| Syra | DONE | Civilian huntress on a red rock cliff, no buildings, chaos 20 |
| Solis | DONE | Try 1 (sword at the viewer) rejected: same shot as everyone. Try 2: side-view lunge, duelist coat + crimson sash, sand arena, afternoon, chaos 20 |
| Alesk | DONE | Image #2 + edit "less orange fire..." (sun emblem version). #1 and #3 kept; #3 = style reference |

## Prompts left (saved 2026-12-14, Midjourney usage nearly used up)
Priority (user, 2026-12-14): Phaisa Queen, Vega first. Then Orion -> Mira (shop units), then the summon icons (optional). Thrall needs no art (the dead enemy's model with a ghost tint).
Najmi rule: grounded quiet night scenes, a few stars, `--no nebula, galaxy, sparkles, glitter, swirling cosmic effects, space`.

**Phaisa Queen** (Phaisa template: short prompt, own camera, ruined place, no gold; she takes 2 slots, so make her HUGE)
`Extreme low angle looking up, a colossal insect-like void beast mother rising over a floating ruined fortress, a crown of jagged horns, dark violet acid dripping from her open jaws, long dark chitin legs, pitch dark purple void, faint purple mist, floating broken stone fragments, cold purple rim light, painterly brushwork, simplified details, matte texture, big simple shapes, splash art --ar 16:9 --chaos 10 --no gold, yellow, warm light, sun, tree, neon, pink, glowing veins, lightning, glowing outlines, grey, silver, second person, glossy, shiny, 3d render, cgi, text, watermark, logo, signature, card frame`

**Vega**
`Medium-wide side view, an ancient colossal star dragon resting coiled on a quiet rocky mountain peak at night, calm and still, watching the sleeping world far below, one small bright star slowly forming between her open jaws, deep indigo and night blue scales with small touches of pale pink-gold starlight along their edges, long elegant horns, calm ancient eyes, folded wings, a deep indigo night sky with only a few quiet stars, thin clouds around the peak, cold moonlit mountain rocks, painterly brushwork, simplified details, matte texture, big simple shapes, splash art --ar 16:9 --chaos 10 --no second person, nebula, galaxy, sparkles, glitter, swirling cosmic effects, space, neon, purple void, gold armor, glowing veins, lightning, glossy, shiny, 3d render, cgi, text, watermark, logo, signature, card frame`

**Orion**
`Medium side shot, a lean dragon-blooded hunter kneeling on a quiet moonlit cliff edge at night, drawing a longbow upward, thin lines of pale starlight connecting three distant points in the dark sky like a small constellation, fine dark indigo scales on his cheekbones and forearms, short swept-back horns, calm focused face, a weathered older face with a short beard, a dark hooded hunter's cloak, a deep indigo night sky with only a few quiet stars, painterly brushwork, simplified details, matte texture, big simple shapes, splash art --ar 16:9 --no second person, young, pretty, nebula, galaxy, sparkles, glitter, swirling cosmic effects, space, neon, purple void, gold armor, glowing veins, glossy, shiny, 3d render, cgi, text, watermark, logo, signature, card frame`

**Mira**
`A small young star dragon curled protectively on a mossy rock beside a quiet mountain lake at night, a thin glowing thread of pale starlight running from her chest off-screen toward an unseen ally, a faint soft shield shimmer around her, cute big round eyes, small stubby horns, soft dark indigo scales with tiny pale pink-gold speckles, little folded wings, the still lake reflecting a few quiet stars, a deep indigo night sky, painterly brushwork, simplified details, matte texture, big simple shapes, splash art --ar 16:9 --no second person, nebula, galaxy, sparkles, glitter, swirling cosmic effects, space, neon, purple void, glowing veins, glossy, shiny, 3d render, cgi, text, watermark, logo, signature, card frame`

**Icons (remove "Image 16:9" first)**
* Skeleton: `Game icon, a skeleton soldier's skull in an old dented war helmet, faint teal ghost light in the eye sockets, simple bold shape, dark background, painterly, centered --ar 1:1 --no text, watermark, logo, signature`
* Lost Soul: `Game icon, a translucent sad ghost spirit made of soft teal mist, simple hollow eyes, simple bold shape, dark background, painterly, centered --ar 1:1 --no text, watermark, logo, signature`
* Invention: `Game icon, an elegant brass and copper machine with module slots and a glowing cyan crystal core, clockwork gears, simple bold shape, dark background, painterly, centered --ar 1:1 --no cyberpunk, neon, text, watermark, logo, signature`
