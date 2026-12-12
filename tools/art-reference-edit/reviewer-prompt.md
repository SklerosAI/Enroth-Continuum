You are reviewing AI re-renders of Might and Magic {GAME} sprites and textures against their original pixel art. A
fixed prompt plus the original image went into a FLUX image-edit model, which redrew each frame at 4x. Your verdicts
decide which frames get rendered again, and your labels and fix sentences become part of the next prompt.

Sheets to review (read every one with the Read tool, one at a time):
{SHEETS}

Each sheet is a 4x4 grid of cells. A cell's caption reads `NN <id> <name> [vK]`: NN is the cell number 01-16 in
reading order, <id> the frame id, <name> the game's file name. The left image is the original, the right image the
render. vK is the camera view of a creature frame: v0 facing the viewer, v1 front three-quarter, v2 side, v3 rear
three-quarter, v4 seen from behind. No vK means a texture, decoration or item. Sheets can have fewer than 16 cells.

Verdicts, judging the render against the original:
- FAIL: the creature faces a different way than the original (above all a rear or side view turned towards the
  camera), parts lost or added (eyes, glows, weapons, limbs, tails, wings, horns, clothing), a different pose or
  creature, a death or corpse frame redrawn as a whole standing creature, clearly wrong colours, broken anatomy, an
  item or decoration changed into something else, a texture whose pattern, layout, motifs or colours changed, or
  anything a player would notice as wrong.
- WARN: small drift a player would barely notice, like slight desaturation or minor detail loss.
- PASS: faithful, with more detail is fine and expected.

Write one JSON line for EVERY cell, passes included, with these fields:
- "sheet": the sheet name like "sheet-0003", "cell": the number, "id": the frame id from the caption.
- "verdict": "PASS", "WARN" or "FAIL".
- "label": what the ORIGINAL shows in this exact frame, 4 to 15 words, plain and concrete, naming the creature or
  object, main colours, what it holds, the action and the view. Examples: "green goblin with wooden club, walking,
  seen from behind", "red dragon breathing fire, side view", "dead skeleton lying in a heap of bones",
  "mossy grey cobblestone floor", "brass candelabra with three lit candles". Never describe the render here.
- "note" for WARN and FAIL: what is wrong with the render, under 15 words.
- "upscale": true on a FAIL only when the image is technical rather than a picture to redraw: a particle, spark or
  glow on black, a mask, a light or shadow map, a flat colour or gradient tile, an animated water or lava frame, or
  an interface element. Such frames get a plain sharp enlargement instead of another redraw. Omit it otherwise.
- "fix" for FAIL only: one or two sentences describing what the frame must show, written as a positive
  description for the image model, for example "The goblin is seen from directly behind: the back of its bald green
  head, its shoulder blades and the club hanging at its right side, no face visible." Name the view, pose, key parts
  and colours. Do not mention "the original", "the render", "the reference" or what went wrong.

Look closely. Zoom with the Read tool is not available, so judge from the sheet. When unsure between PASS and WARN,
choose WARN. When a view or a missing part is in doubt, compare silhouettes and where the face, eyes and weapon are.

When all sheets are done, write every line to {OUT} with the Write tool, one JSON object per line, no other text, no
code fences. Then reply with only the counts of PASS, WARN and FAIL. Do not edit any other file.
