# 1005 Per-object Auto and Live Link retirement

The owner wants automatic primitive vs static mesh selection with manual overrides and no disabled collision on any linked receiver. R-01, ADR 0196, 0204.

Use a deterministic estimate of simple part and triangle costs, respect fit safety, preserve manual decisions, protect openings and disallow static mesh fallback on moving bodies. Expose the reason and cost inputs. Check save, Undo and the Northlight scene. Validate already-sent, partially disabled, disabled and reconnect states. Distinguish captured traffic, runtime checks and simultaneous editor tests.

Hub owns editor/world_kit.cpp, editor.h, tests/ac123/test_editor.cpp, guides, builds and integration. Sender worker owns livelink.cpp and native transport tests. Unity and Godot worker owns their bridges and receiver fixtures. Unreal and Blender worker owns their bridges and receiver fixtures. No shared builds without Hub coordination.
