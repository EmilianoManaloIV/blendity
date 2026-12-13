## 2026-12-03 (round 664): Release aged Vulkan mesh buffers on a worker

**Asked:** Avoid freeing a batch of mesh and skin allocations on the editor thread during a sustained rig gesture.

**Changed (task 0664, ADR 0161)**

- Retire ordinary meshes and skin stand buffers from their existing age sweeps. Keep pending upload cancellation, descriptor and RT bookkeeping, and numeric slot reuse with the renderer. Pace the physical releases, bypass the pause for a drain, and join the bounded worker before device destruction.

**Checked:** The joined native Windows Vulkan build passed 65 focused retirement checks for pending writes, mesh identity, skin buffers, count and byte limits, allocation retry, and teardown ordering. GPU, editor and animation groups passed on Windows with Blender libraries and on dependency-free Windows and Ubuntu WSL.

<!-- docs/ARCHITECTURE.md -->
after: | `gpu::Raster::add_skin` / `set_skin_palette` / `take_skin_writes`
| `retire_unused_mesh`, `MeshRetirement` (`render/gpu_raster.h`, `render/gpu_raster.cpp`) | Round 664: the renderer settles the scene, cancels writes and recycles the mesh ID. A bounded worker releases the detached buffers and allocations. Pressure and device teardown drain pending work. | ADR 0161 |

<!-- docs/PERFORMANCE.md -->
append:
## Round 664 — retire aged Vulkan mesh allocations off the editor thread

An age sweep invalidates its card mesh IDs together. The worker spaces physical mesh-batch frees across frames, so the driver can make progress on graphics work between them. Count and byte limits cover pending and actively freeing allocations. Memory pressure drains the queue without the pacing pause. The production replay met all eight retirement intervals and all release and following-frame deadlines. Two of the 4,800 movements exceeded 16.67 ms before retirement began. Q-07 remains open.
