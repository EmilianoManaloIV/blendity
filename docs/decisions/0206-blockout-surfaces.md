# 0206 Blockout surface assignments

Accepted for implementation in task 0987.

## Decision

Keep material paths on the editable piece. Use the source side number in the piece's local frame, including the shell offset on rooms. A wall split by a window still denotes one wall. For source meshes the polygon number is the side. A generated join, internal partition, or modifier-produced class label has no independently addressable source face. Changing topology on a referenced mesh can change which polygon a number identifies.

Material and projected scale resolve independently. An empty path inherits the class material, then the Blockout material. Zero scale inherits the class scale, then the piece scale, then the Blockout scale. Positive scales measure metres per tile. A face can inherit the piece transition width or request an explicit hard edge at zero. No setting moves the surface. The kernel keeps separate source labels at coplanar boundaries when a piece requests independent surfaces. Unassigned pieces retain existing polygon merging and cache behaviour.

## Consequences

Reflection records a bounded list with material asset fields. Outline insertion copies both wall sides to the two descendant segments. Rebuilding changes slots and UVs without mutating source geometry. Painted boundaries may need extra polygon edges, so authored assignments use stable source labels rather than output polygon indices. Keep transition data separate from the geometric blend radius. Bake retains editable pieces through the existing disabled hierarchy.
