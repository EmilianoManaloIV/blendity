# 0245. Keep edge paths as ordinary curves

Accepted for round 1559.

Create a Poly Curve so Array and Curve modifiers can consume it without a new evaluator. An optional reflected companion records the source object, ordered mesh indices, topology signature and last path shape. Keep independent curves as plain Curve objects. Track the editable cage at undo commits to avoid recursive modifier dependencies and per-frame work. The original curve remains usable when a link is broken. Require explicit review for topology changes and never infer a span across absent mesh edges. Do not serialize a pending approval.
