# Item icon prompts (Midjourney)

Made 2026-12-14 from `ITEMS.md`. One icon template for everything, so all icons match. **Remove "Image 16:9" before running** (`--ar 1:1`).
Style reference: the W2F moodboard. Run the components FIRST: once they look right, every item reuses their look (each finished item is ONE iconic object from its name and effect, never a mashup of its components (user)).

Two templates so components and finished items never look alike (user): components = plain worn ingredients, no glow; finished items = legendary, ornate, unique silhouette, one glowing accent. In the HUD, also give finished items a gold frame and components a plain one.

Component template:
```
Game item icon, a plain simple worn component, {object}, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

Finished-item template:
```
Game item icon, a legendary finished item, {object}, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

Rules: one object, no hands or people, dark plain background, check it at slot size (very small). Emblems are NOT generated: one emblem medallion + each trait's symbol and colour stamped on it in the HUD.

## Components (8) + Seed + Orb

**Omnilium Helmet**
```
Game item icon, a plain simple worn component, a pale cream stone helmet with soft gold trim and a faint teal glow in its seams, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Selini's Water**
```
Game item icon, a plain simple worn component, a slim crystal vial of silvery moonlit water glowing pale silver-blue, a grey silver stopper, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Coregons Sword**
```
Game item icon, a plain simple worn component, an old notched short sword with a faint ghostly teal glow along its rusty blade, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Omnilium Vest**
```
Game item icon, a plain simple worn component, a pale cream stone chest plate with soft gold trim, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Phaisa's Bow**
```
Game item icon, a plain simple worn component, a dark purple-black recurved bow with jagged void-cracked limbs, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Phaisa Stick**
```
Game item icon, a plain simple worn component, a straight dark purple-black metal rod with ornate void-cracked bands along it and a dark violet crystal set in its head, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Selini's Gloves**
```
Game item icon, a plain simple worn component, a single heavy pale gold armored gauntlet, a few thin cracks of soft blue Core light glowing in the knuckles, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Omnilium Heart**
```
Game item icon, a plain simple worn component, a pale cream stone heart crystal with a warm soft gold glow inside, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Omnilium Seed**
```
Game item icon, a plain simple worn component, a single glowing seed of pale cream stone with tiny gold veins and a soft warm light, the seed of all life, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

**Omnilium Orb**
```
Game item icon, a plain simple worn component, an intricate orb holding a miniature swirling Core of bright blue-white light inside, wrapped in an ornate cage of pale cream stone and gold bands with finely engraved rings, thin cracks of soft blue Core light in the stone, the light contained inside, no sparkles flying out, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

## Items (36)

Najmi style (user, 2026-12-14): every item is ONE small simple object in a short plain sentence (max ~15 words), like the Najmi prototypes. Colour comes from ONE origin palette per item (lore), not from the components. No two items share an object type. Check the whole list before changing an item.

| Item | Recipe | Origin |
|---|---|---|
| Big Helmet | Helmet+Helmet | Helios |
| Sayona's Casket | Helmet+Water | Selini |
| Soldiers' Soul | Helmet+Sword | Coregons |
| Guardians Armor | Helmet+Vest | Omnilium |
| Gylachster | Helmet+Bow | Phaisa |
| Mage Shield | Helmet+Stick | Helios |
| Head Shot | Helmet+Gloves | Hexagon |
| Mother's Hands | Helmet+Heart | Nature |
| Tear Of Mother | Water+Water | Nature |
| Unalive Sword | Water+Sword | Coregons |
| Fishtank | Water+Vest | Selini |
| Water Gun | Water+Bow | Hexagon |
| Divine Magic | Water+Stick | Phaisa |
| Fishscale | Water+Gloves | Selini |
| Blue Whale | Water+Heart | Selini |
| Soul's Sword | Sword+Sword | Coregons |
| Deadbeat | Sword+Vest | Coregons |
| Gunfire | Sword+Bow | Hexagon |
| Electroblade | Sword+Stick | Hexagon |
| Full Kit | Sword+Gloves | Phaisa |
| HeartBroke | Sword+Heart | Omnilium |
| Ironroot Plate | Vest+Vest | Nature |
| Riposte Guard | Vest+Bow | Selini |
| Sanctuary Stone | Vest+Stick | Omnilium |
| Shatterguard | Vest+Gloves | Selini |
| Final Rampart | Vest+Heart | Helios |
| Twin Snipers | Bow+Bow | Hexagon |
| Phaisa's Magic | Bow+Stick | Phaisa |
| Guardian Destroyer | Bow+Gloves | Phaisa |
| Betrayed Heart | Bow+Heart | Coregons |
| Overcharger | Stick+Stick | Hexagon |
| Resist Puncher | Stick+Gloves | its components' colours |
| Omnilium's Book | Stick+Heart | Omnilium |
| Hunter's Grip | Gloves+Gloves | Nature |
| Fickle Heart | Gloves+Heart | its components' colours |
| Pulsing Heart | Heart+Heart | its components' colours |

**Big Helmet** (Helmet+Helmet, Helios)
```
Game item icon, a legendary finished item, a tall horned great-helm with a narrow glowing visor, made of sun-forged white and weathered antique gold with glowing ember seams, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Sayona's Casket** (Helmet+Water, Selini)
```
Game item icon, a legendary finished item, a small casket with soft light glowing out of its half-open lid, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Soldiers' Soul** (Helmet+Sword, Coregons)
```
Game item icon, a legendary finished item, a torn war banner on a broken spear, made of old rusted iron with a cold ghostly teal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Guardians Armor** (Helmet+Vest, Omnilium)
```
Game item icon, a legendary finished item, a wide breastplate with big shoulder guards, made of pale cream stone and soft gold with thin cracks of blue Core light, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Gylachster** (Helmet+Bow, Phaisa)
```
Game item icon, a legendary finished item, a heavy shackle with its chain snapped in two, made of dark purple-black void metal with a deep violet glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Mage Shield** (Helmet+Stick, Helios)
```
Game item icon, a legendary finished item, a round sun shield with a spell swirling into its center, made of sun-forged white and weathered antique gold with glowing ember seams, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Head Shot** (Helmet+Gloves, Hexagon)
```
Game item icon, a legendary finished item, a long slim sniper rifle with a glowing scope, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Mother's Hands** (Helmet+Heart, Nature)
```
Game item icon, a legendary finished item, two cupped wooden hands holding a small warm light, made of living wood, bark and leaves with a soft green glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Tear Of Mother** (Water+Water, Nature)
```
Game item icon, a legendary finished item, a single teardrop crystal hanging from a thin vine, made of living wood, bark and leaves with a soft green glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Unalive Sword** (Water+Sword, Coregons)
```
Game item icon, a legendary finished item, a thin reaper's scythe with a misty blade, made of old rusted iron with a cold ghostly teal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Fishtank** (Water+Vest, Selini)
```
Game item icon, a legendary finished item, an armored vest with a round glass water tank in its chest, a small fish swimming inside, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Water Gun** (Water+Bow, Hexagon)
```
Game item icon, a legendary finished item, a chunky pump water cannon with a glass water tank on top, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Divine Magic** (Water+Stick, Phaisa)
```
Game item icon, a legendary finished item, a small ornate bell with rings of sound echoing out of it, made of dark purple-black void metal with a deep violet glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Fishscale** (Water+Gloves, Selini)
```
Game item icon, a legendary finished item, a flowing cloak made of shimmering fish scales, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Blue Whale** (Water+Heart, Selini)
```
Game item icon, a legendary finished item, a small whale made of glowing water, diving, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Soul's Sword** (Sword+Sword, Coregons)
```
Game item icon, a legendary finished item, a black greatsword with small souls swirling inside the blade, made of old rusted iron with a cold ghostly teal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Deadbeat** (Sword+Vest, Coregons)
```
Game item icon, a legendary finished item, a ribcage with a cracked heart still beating inside, made of old rusted iron with a cold ghostly teal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Gunfire** (Sword+Bow, Hexagon)
```
Game item icon, a legendary finished item, a crossbow with a short blade fixed under its front, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Electroblade** (Sword+Stick, Hexagon)
```
Game item icon, a legendary finished item, a chain whip with lightning jumping between its links, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Full Kit** (Sword+Gloves, Phaisa)
```
Game item icon, a legendary finished item, a wide curved executioner's axe, made of dark purple-black void metal with a deep violet glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**HeartBroke** (Sword+Heart, Omnilium)
```
Game item icon, a legendary finished item, a heart-shaped locket split open into two halves, made of pale cream stone and soft gold with thin cracks of blue Core light, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Ironroot Plate** (Vest+Vest, Nature)
```
Game item icon, a legendary finished item, a heavy square stone slab with thick roots gripping the ground, made of living wood, bark and leaves with a soft green glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Riposte Guard** (Vest+Bow, Selini)
```
Game item icon, a legendary finished item, a parrying dagger with a wide curved guard, an arrow bouncing off its blade, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Sanctuary Stone** (Vest+Stick, Omnilium)
```
Game item icon, a legendary finished item, a floating hexagonal stone tile with a calm column of light rising from it, made of pale cream stone and soft gold with thin cracks of blue Core light, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Shatterguard** (Vest+Gloves, Selini)
```
Game item icon, a legendary finished item, a shoulder pauldron covered in jagged crystal spikes, made of moon-grey steel and pale silver with a cold silver-blue glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Final Rampart** (Vest+Heart, Helios)
```
Game item icon, a legendary finished item, a lone watchtower on a small floating rock, one flame burning on top, made of sun-forged white and weathered antique gold with glowing ember seams, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Twin Snipers** (Bow+Bow, Hexagon)
```
Game item icon, a legendary finished item, two identical long bullets standing side by side, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Phaisa's Magic** (Bow+Stick, Phaisa)
```
Game item icon, a legendary finished item, a five-pointed void star, each point glowing, about to burst, made of dark purple-black void metal with a deep violet glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Guardian Destroyer** (Bow+Gloves, Phaisa)
```
Game item icon, a legendary finished item, a big drill bit drilling through a cracked shield, made of dark purple-black void metal with a deep violet glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Betrayed Heart** (Bow+Heart, Coregons)
```
Game item icon, a legendary finished item, a withered heart locked in a cage of old bones, made of old rusted iron with a cold ghostly teal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Overcharger** (Stick+Stick, Hexagon)
```
Game item icon, a legendary finished item, a battery capsule overflowing with crackling lightning, made of polished brass and copper with a cyan crystal glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Resist Puncher** (Stick+Gloves, components)
```
Game item icon, a legendary finished item, a big red leather boxing glove with brass spikes, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Omnilium's Book** (Stick+Heart, Omnilium)
```
Game item icon, a legendary finished item, a big open book with a small glowing tree growing out of its pages, made of pale cream stone and soft gold with thin cracks of blue Core light, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Hunter's Grip** (Gloves+Gloves, Nature)
```
Game item icon, a legendary finished item, a carved wooden hunter's mask with a target mark painted on its forehead, made of living wood, bark and leaves with a soft green glow, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Fickle Heart** (Gloves+Heart, components)
```
Game item icon, a legendary finished item, a six-sided die made of rainbow crystal, each face a different colour, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Pulsing Heart** (Heart+Heart, components)
```
Game item icon, a legendary finished item, a big living red heart wrapped in roots, a soft pulse ring around it, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

## Najmi Prototypes (6; one version each)

**Pulsar Core** (Najmi)
```
Game item icon, a legendary finished item, a small glowing star core in a dark indigo cage, releasing a soft ring pulse, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Nebula Veil** (Najmi)
```
Game item icon, a legendary finished item, a thin dark indigo veil of cloth with a few tiny stars woven into it, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Gravity Lens** (Najmi)
```
Game item icon, a legendary finished item, a round dark crystal lens bending the light around it, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Star Map** (Najmi)
```
Game item icon, a legendary finished item, an old rolled star map of dark indigo parchment with a few gold star points connected by lines, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Supernova Shard** (Najmi)
```
Game item icon, a legendary finished item, a sharp shard of crystal with a bright small star trapped inside, about to burst, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

**Cosmic Loom** (Najmi)
```
Game item icon, a legendary finished item, a small dark indigo weaving loom with threads of pale starlight, made of deep indigo with a few points of pale pink-gold starlight, centered, one single object, ornate and intricate, a unique bold silhouette, one strong glowing accent, matte painterly texture, dramatic rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, sparkles, glossy, plastic, 3d render, neon
```

## Item Remover (Hexagon tool)
```
Game item icon, a plain simple worn component, a small brass and copper hammer and chisel, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```

## Emblem medallion (one image, used for all 16 emblems)
```
Game item icon, a plain simple worn component, an empty round medallion of pale cream stone with a gold rim and a smooth blank center, ready for a symbol, centered, one single object, simple bold readable shape, clear silhouette, no decoration, no glow, matte painterly texture, soft rim light, plain dark background, --ar 1:1 --no text, letters, numbers, watermark, logo, signature, frame, border, hands, person, ornate, glowing, glossy, plastic, 3d render, neon
```
