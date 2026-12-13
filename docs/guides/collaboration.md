# Shared projects

Open **File → Collaboration** on a local project copy. Give the shared project a name and choose **Create Shared Project** to publish the current scene. Blendity keeps the shared revision history in `.blendity-collaboration` under this project folder. To return to it later, choose **Open Local Shared Copy**.

To connect directly, the host creates a peer invite and copies its offer and digest. Confirm the digest through a separate trusted channel. The guest pastes the offer and confirmed digest and selects **Join Shared Project**, then returns the answer and its confirmed digest. The host pastes those values and selects **Approve Peer Answer**. On a LAN, **Advertise on LAN** and **Find Local Host** can exchange the offers and answers for you. You still confirm each sender's digest separately. You can enter a specific local IPv4 address when broadcast discovery is unavailable. The host can repeat this for up to three guests. Hosts and guests on different networks can configure STUN or TURN. An optional relay carries encrypted traffic and stores no project copy. [WebRTC data channels](https://www.rfc-editor.org/rfc/rfc8831.html)

Use **Shared Scenes** to switch between published scenes or add your current scene as a separate scene. Committed edits are shared with connected participants. The host coordinates access to edited resources. If the host leaves, continue from your local copy with **Work Offline**. To resume connected editing, an authorized participant with an open copy can create a fresh invite. Keep the replica folder when backing up a project.

Share a texture or other portable project resource by entering its path relative to `Assets` in **Shared Assets**. The receiving copy can use **Install Missing Assets** to add those exact files without overwriting existing ones. Each file can be up to 8 MiB. A peer scene that depends on missing or unapproved files remains in the revision history until Blendity can verify its references.

In **Shared Notes and Labels**, save a project note or a scene note, label the selected object, or add a pinned comment. A pin without a selected object uses the Scene view's pivot. Object pins retain their target identity after rename. A pin whose target is gone displays as unresolved. Attachments are shared only when you select a local file, and saving one always uses a destination you specify.

When branch edits cannot be combined, the host opens **Resolve Conflicts** and chooses between the common base and the local and incoming versions. Notes also allow a manually merged text value. The resolved edit is saved as a new revision.

Builds without the collaboration networking library can still open local shared copies and record local revisions. Existing Live Link bridge settings remain in the Live Link window.
