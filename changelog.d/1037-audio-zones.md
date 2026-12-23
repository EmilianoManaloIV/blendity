## 2026-12-23 (round 1037): Mix ambience by listener zone

**Asked:** Bind ambience, buses, reverb and transitions to a listener and audition a local mix.

**Added (task 1037)**
- Audio zones blend project-local stereo loops around the active listener, using group priority and fades to cross boundaries. Shared clips use one loop cursor. Local bus levels and optional reverb shape the zone mix.
- Missing and unsupported audio bindings report their status. The scene mixer and audition adapter use isolated output.

**Checked:** Nine focused mixer cases passed 238 checks on Windows with extracted listener filtering. Joined Play and device checks remain pending.

<!-- README -->
after: - **Rig and animate**
- **Audio zones** blend project-local ambience around the active listener, with bus levels, fades and optional reverb.

<!-- docs/ARCHITECTURE.md -->
after: | `decode_wav`, `encode_wav16`, `audio_asset`, `SoundSet`, `mix_sequence_audio`
| `vg124::mix_audio_zones`, `vg124::mix_listener_audio`, `vg124::audition_audio` (`scene/vg124/audio.*`, `scene/audio.cpp`) | Listener-scoped volume-group ambience, local assets and isolated audition playback | | task 1037 |
