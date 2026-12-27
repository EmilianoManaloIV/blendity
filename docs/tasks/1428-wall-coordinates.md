# 1428 Blender wall displacement evidence

Status in progress. The d3d9 capture recorded integer -5000 followed by float -5250.0. Compare these millimetre coordinates numerically, requiring exact 250 mm displacement and no movement on reconnect or cold reopen. Reject nonfinite numbers, booleans, strings and precision loss. Preserve strict serialized comparisons for every other field. Verify with isolated controls and a read-only replay of the released capture.
