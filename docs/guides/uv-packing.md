# Packing UV islands

Choose **Pack**, **Quick Pack** or **Compact Pack** in the UV Editor toolbar. On a narrow panel, open **More**.
To compare results on the same starting UVs, use **F9** after packing and change **Method** in Adjust Last.
Changing the method or margin reruns the operation from the original UVs in the same undo step.

| Method | When to use it |
| --- | --- |
| Standard (Pack) | Start here for the usual rotated layout. Unwrap and Smart UV still use this packer. |
| Quick | Keep lettering upright, preserve a grain direction or move large curved islands quickly. It skips all rotation and may leave more space unused. |
| Compact | Try to recover unused space. It compares nine row widths, including Standard, and keeps the largest uniform scale. Ties keep the first result. |

**Margin** sets approximate spacing in UV units. Check the actual gaps before baking, especially with many islands.
**Rotate** controls fitting a rotated bounding box in Standard and Compact. Both may still turn tall boxes sideways.
Use Quick for unchanged orientation.

Packing fits rectangular island bounds into the 0-1 tile. It keeps the relative sizes of the islands.
To equalize texture density first, use **Avg Scale**. To pack a subset, select faces in Edit Mode or filter
material slots. Other faces stay put and do not reserve space, so check for overlap with them.

The console equivalents are `uv pack`, `uv pack_quick` and `uv pack_compact`.
