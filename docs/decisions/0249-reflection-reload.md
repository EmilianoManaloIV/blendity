# 0249. Restore verified reflection captures after reload

Accepted for local round 1615 under the approved world and lighting repair.

A native reflection texture can outlive the scene that produced it. The original ReflectionProbes.bin stores pixels and some camera parameters. It cannot establish that the current lighting, placement and texture still match. Sending an old cube after an edit would hide stale lighting in Unity.

Save an optional provenance record beside a certified native bake. Bind the saved record to the input scene, original placement and the corresponding cube. On reload, validate the record before reconstructing the transferable capture. Keep the existing runtime validity checks and the original binary format. Invalid, missing or legacy records keep the placement-only behavior. Unity keeps ownership of its local edits. A fresh bake creates new proof.
