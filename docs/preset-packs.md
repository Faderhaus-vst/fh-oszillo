# Preset packs

A pack is one file, `<id>.fhpack`: a ZIP with `pack.json` and any number of `.pbpreset` files. FH Oszillo 1.1.0 and newer reads packs from

`<Documents>/Faderhaus/Presets/FH Oszillo/Packs`

directly, without unpacking. The folder is checked when a preset list opens and every second while the preset browser is open, so a file placed there by a website download, by hand or by an app appears without a restart. Installing means copying the file to `Packs/<id>.fhpack`, removing means deleting it. A folder with a `pack.json` inside `Packs` works as well.

| Field | Meaning |
| --- | --- |
| `id` | `a-z`, `0-9`, `-`, up to 40 characters. Same id: the higher `version` wins |
| `product` | `fh-oszillo` |
| `name`, `author`, `description` | shown in the browser |
| `code` | 2 to 5 letters or digits, label in front of the preset numbers |
| `version` | version of the pack |
| `requires` | oldest FH Oszillo version that knows all controls used |

A preset's name is its file name. Category, tags and description are attributes of the preset file, written when saving in FH Oszillo.

Limits: 16 KB for `pack.json`, 512 KB per preset, 1000 presets per pack. Files that cannot be read are skipped.
