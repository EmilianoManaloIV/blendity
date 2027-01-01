# 0248. Verify saved reference content on dirty Unity scene reopen

Accepted locally for 1605 under the save-only synchronization requirement.

An editor extension can mark an opened scene dirty before the Unity sceneOpened handler runs. In D:/Worlds1580/Hub/Follow/catch1605.txt the first Prepare for ProbeRoomB saw a dirty scene and therefore did not retain native references. ProbeRoomA captured all four groups when opened clean.

Use a session-local fingerprint of saved native references to permit recovery only for exact matches to the saved content of the same scene and pairing. Never promote unsaved changes to a saved snapshot. Fall back to the next eligible save when evidence is incomplete. Keep this independent of the authoritative mesh asset and its write protections. Do not persist mesh buffers or scene contents in preferences.
