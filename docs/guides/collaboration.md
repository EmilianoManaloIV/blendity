# Shared projects

Open **File → Collaboration** on a local project copy. Give the shared project a name and choose **Create Shared Project** to publish the current scene. Blendity keeps the shared revision history in `.blendity-collaboration` under this project folder. To return to it later, choose **Open Local Shared Copy**.

On the same network, choose a participant limit from two to eight and select **Host Session**. Choose **Create Private Join Link**, then **Copy Private Join Link**. Send the link privately. Your guest pastes it into **Join Session** and waits for the scene to open. If the network blocks broadcast traffic, enter the host's LAN IPv4 address alongside the link. A private link is valid for one admission and expires after 24 hours or when the session ends.

Use **Apply Participant Limit** while hosting to change available seats. Connected guests keep their seats. **Revoke Pending Invitations** cancels unused links. To admit a returning guest, create a fresh link.

To connect directly, the host creates a peer invite and copies its offer and digest. Confirm the digest through a separate trusted channel. The guest pastes the offer and confirmed digest and selects **Join Shared Project**, then returns the answer and its confirmed digest. The host pastes those values and selects **Approve Peer Answer**. On a LAN, **Advertise on LAN** and **Find Local Host** can exchange the offers and answers for you. You still confirm each sender's digest separately. You can enter a specific local IPv4 address when broadcast discovery is unavailable. The host can repeat this for up to three guests. Hosts and guests on different networks can configure STUN or TURN. An optional relay carries encrypted traffic and stores no project copy. [WebRTC data channels](https://www.rfc-editor.org/rfc/rfc8831.html)

Use **Shared Scenes** to switch between published scenes or add your current scene as a separate scene. Completed edits are shared with connected participants. The host coordinates write access to the affected resources when an edit is published. If the host leaves, continue from your local copy with **Work Offline**. An authorized participant with an open copy can create a fresh invite. Keep the replica folder when backing up a project. A project can hold up to 65,536 shared records and just under 64 MiB per revision, including files and protocol metadata.

Network catch-up can fetch up to 10,000 revisions the joining copy has yet to see. For longer gaps, start from a copy of the replica folder provided by a participant you trust, then reconnect.

**Save As** exports a separate local scene file while keeping the shared scene open. If you close Blendity with unconfirmed scene changes, it saves a local scene copy under `.blendity-collaboration/recovery`. Open that file directly to recover the draft. When the shared copy rejects an edit, the Collaboration panel keeps your scene open so you can save a copy or retry.

Share a texture or other portable project resource by entering its path relative to `Assets` in **Shared Assets**. Scene references to files must start with `Assets/`. The receiving copy can use **Install Missing Assets** to add those exact files without overwriting existing ones. Each file can be up to 8 MiB. A peer scene that depends on missing or unapproved files remains in the revision history until Blendity can verify its references.

For an existing textured scene, create the shared project first, share its image files, and use **Publish Current Scene as New**. Shared scenes currently support basic objects, meshes, embedded materials, lights, cameras, and verified image references. Keep rigged scenes and graphs that depend on standalone material or procedural files as local scenes.

In **Shared Notes and Labels**, load a project or scene note before editing it. If a peer saves a change to the same note while you are typing, Blendity leaves your text in the field and asks you to copy it before reloading. You can label the selected object or add a pinned comment. A pin without a selected object uses the Scene view's pivot. Object pins retain their target identity after rename. A pin whose target is gone displays as unresolved. Attachments are shared only when you select a local file, and saving one always uses a destination you specify.

When branch edits cannot be combined, the host opens **Resolve Conflicts** and chooses between the common base and the local and incoming versions. Notes also allow a manually merged text value. The resolved edit is saved as a new revision.

Builds without the collaboration networking library can still open local shared copies and record local revisions. See the [transport build and connection guide](collaboration-transport.md) for the platform SDKs and relay setup.
