# Shops, boards and your own photos

Every shop unit in the map has an identity and a drawn board. This page says how they are made, how to change one shop, and how to use your own photos.

## Make them

From `pipeline/`:

```
export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib    # Raqm, which joins Sinhala and Tamil letters
uv run python unreal/sign_fonts.py                     # once: 39 fonts, all under the OFL
uv run python unreal/storefronts.py                    # who is where, a few seconds
uv run python unreal/sign_pages.py --workers 2         # the pictures, some minutes; pages that did not change are kept
uv run python unreal/register.py                       # counts and sources
```

`storefronts.py` needs the map (`build_world.py --unreal`) and stops if its shops do not match the squares of the map. Look at boards with `uv run python unreal/sign_sheet.py out.jpg --type flex --n 24`.

## What is real

- **Real names (class B)** come from Overture Maps and OpenStreetMap. A listing that is only a person's name, or not a shop, is not shown.
- **All other names are invented (class D).** None is the name of a business in the data.
- **The look is always invented (class D)**, for real shops too. A real shop never gets a telephone number, and says what it sells only when its name or listing makes that plain. Chains have plain letters in their colours, never a logo.
- **Telephone numbers** start with 073 or 079, which no operator was ever given, or with 011 0, which no Colombo number does. **Number plates** use series that start with X, Y or Z. We know of no such series in use.

## Files

All in `data/work/unreal/signs/`. Metres; x east, y up, z south.

| File | What is in it |
|---|---|
| `storefronts.json` | `storefronts`: id to entry |
| `chunks.json` | square `cx_cz` to a list of ids, in the order of the `signs` array of that square. The nth sign of a square is the nth id |
| `signs.json` | pages, boards, pools, LED texts, boards beside the road |
| `pages/*_color` | 4096 x 4096. JPEG, or PNG with transparency on pages with `cut_out` |
| `pages/*_surface.png` | red roughness; green height (128 is the face, 4 steps a millimetre); blue light at night; alpha 255 minus wear. Linear, not sRGB |
| `pages/*_normal.jpg` | tangent normals, green points down the picture (DirectX, as Unreal wants) |

### An entry

The id is the seed of the building (from its Overture id) and the number of the unit: `76bf05c5-0`. It stays the same while Overture keeps the building.

| Field | Meaning |
|---|---|
| `at`, `facing`, `width` | middle of the unit at the wall, the way it looks, its width |
| `name` | `en`, `si`, `ta`, as far as known |
| `class`, `source` | how sure the name, place and look are; for real shops also data set, id, date and licence |
| `trade`, `room`, `room_layer` | kind of shop and the picture of the room behind the glass |
| `board` | `type` (flex, painted, lightbox, raised, wall_painting), `w`, `h`, `bottom` (height of the lower edge), `colours`, `lines`, `age` in years, `wear` 0 to 1, and more |
| `hours`, `closed`, `light` | when it is open, `closed` can hold `sunday` and `poya` (full moon days), light of the board and the room |
| `front` | open, glass, wall or shutter |
| `extras` | small boards: `kind`, `pool`, `pick`, `u` (along the front from its middle), `y`, `out` (from the wall), `turn` in degrees |
| `part_of` | this unit belongs to the shop in the unit named here |
| `vacant` | to let |

For an extra, take `pools[pool][pick % length]` in `signs.json`; that is the id of a board. Pools that start with `led/` are in `led`: text, colour, rows of dots and size, for the game to draw as running light.

### Boards and pages

`boards[id]` has `page`, `rect` (x, y, width, height in dots from the top left), `w` and `h` in metres, `type` and `light` (`inside`: the box glows; `lamps`: lit from outside; `letters` and `halo`: raised letters glow at the face or behind; `off`; `none`). Shops use their own id. Each rectangle has 8 dots of its own edge around it, so the first three smaller sizes of a page are clean.

Pages come in the order in which to load them: `tower` (to 260 m from the clock tower, 400 dots a metre), `common` (shared by all), `town` (to 900 m, 256 dots), `far` (112 dots). `centre` and `radius` say which part of the map a page serves.

`streets` lists road name, town and direction boards with a place, the way they face and the height of the lower edge. The places are worked out from the road graph (class C). A builder must move a board that would stand in a wall or a drain. Bus boards (`bus`), hoardings (`hoarding`) and plates (`plate/long`, `plate/square`; front and rear of one number follow each other) have no place.

## Change one shop by hand

1. Find the id: search `storefronts.json` for the name, or for the nearest `lonlat`.
2. Write `pipeline/unreal/storefronts.d/<id>.json` with only the fields that change:

```json
{
  "name": {"en": "Orbit Stores", "si": "ඕබිට් ස්ටෝර්ස්"},
  "board": {
    "type": "painted",
    "colours": {"back": "#0b5a2f", "letters": "#ffffff"},
    "lines": [{"lang": "si", "text": "ඕබිට් ස්ටෝර්ස්"}, {"lang": "en", "text": "Orbit Stores"}],
    "wear": 0.3
  },
  "hours": [8, 20],
  "note": "seen by the owner on 2026-12-20"
}
```

3. Run `storefronts.py` and `sign_pages.py` again. Only the pages with that shop are drawn again, unless its board changes size.

The board shows `board.lines`, so change those together with `name`. Lists are replaced whole. A wrong id, a wrong field or a missing picture stops the run and says which.

**Your own picture of a board:** crop it to the board, straighten it, and add `"board": {"picture": "data/work/unreal/photos/mine.jpg", "w": 4.2, "h": 1.0}`. The picture is used as it is, without added wear. It must come from a copy that `photos.py` made; a path in `data/photos/` is refused.

## Your own photos

There are no such photos yet. When there are:

1. Put JPEG, PNG, TIFF or WebP files in `data/photos/`. Git ignores this folder. Export HEIC pictures from an iPhone as JPEG with the location kept.
2. From `pipeline/`: `uv run --with onnxruntime python unreal/photos.py --fetch` once, then the same without `--fetch`.
3. **Look at every copy** in `data/work/unreal/photos/` before you use it. The detectors find most faces and plates, not all.

The script reads a picture into memory, blurs faces and number plates, and only then writes a copy without EXIF. It keeps the place, direction, day and angle of view in `photos.json`, and names the shop that the picture most likely shows. `sure` is true only when the picture has a direction and one shop fits clearly. Without both detectors it reads nothing. Everything happens on this computer.

The detectors are [YuNet](https://github.com/opencv/opencv_zoo/tree/main/models/face_detection_yunet) for faces and [open-image-models](https://github.com/ankandrew/open-image-models) for plates, both MIT. The second was not trained on Sri Lankan plates in particular.

Good photos stand square to the front, in cloudy light, with location and compass switched on. Take only what can be seen from the road. Do not photograph the airfield, camps or police posts.
