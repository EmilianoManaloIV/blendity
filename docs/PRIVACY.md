# Privacy and network access

Blendity stores ordinary scene edits on your computer and does not collect usage telemetry. The features below can open connections. Remote services can see your network address and request times.

## Projects and recovery
Blendity Hub stores project folder paths, pins and last-opened times in local preferences. **Forget** removes the bookmark. It leaves the project and its backups on disk. Avoid sharing screenshots of the Hub if paths contain private names.

The project's hidden `.blendity-recovery` directory can contain up to 24 recent scene snapshots, including unsaved changes. Copying the entire folder or syncing it through another service can transfer these files too. Repository Setup proposes an ignore rule for new repositories. Check existing ignore files before sharing.

## Online materials

In **Window > Materials > Online**, opening the panel makes no request. Search sends your terms and page to ambientCG or Openverse when you choose one of those providers. Poly Haven supplies a catalog that Blendity filters locally. Previews, file inspection and downloads can contact the selected provider, its media hosts and Wikimedia Commons. These services can see your network address and requested files. Search terms can appear in the local curl command line. Leave private information out of searches. The editor keeps scene contents and project paths local. Downloads save maps or images and a source record in the project. See the [online materials guide](guides/online-materials.md).

The [Motion Library](guides/motion-library.md) previews built-in motions and local packs offline. **Open Mixamo** opens an external website in your browser. Review its terms and privacy notice before signing in or downloading a motion.

## Updates and downloads
The Hub's **Check for Updates** asks GitHub for release information. **Changelog** may request release notes if they are not loaded yet.

Preferences > Updates controls daily version checks. Even with those off, missing libraries and MoonRay can trigger separate GitHub availability checks before download. Choose Never ask in each offer to stop its reminders. Downloading an installer, optional libraries or AI Inbetweening files contacts the download host. AI Inbetweening runs locally after download. See [AI disclosure](AI_DISCLOSURE.md).

## Shared projects
Nearby discovery can advertise the session name on the LAN. Internet connections exchange connection descriptions through the configured signaling service. Peers can learn network addresses. STUN helps discover addresses and TURN can relay encrypted traffic. Treat invite links and passcodes as credentials.

A connected participant can receive permitted scene data, notes and files. A trusted backup voter receives full project history and administration data. Review permissions before inviting anyone. Disconnecting or revoking access cannot erase copies already received. Local history lives in the project under `.blendity-collaboration`. The private device key stays in local preferences. See [Shared projects](guides/collaboration.md) and [Transport](guides/collaboration-transport.md).

## Git and GitHub
A local commit records the author name and email. Cloning, fetching and pushing communicate with the configured remote. Push can transfer earlier file versions and commit metadata. Check the remote, repository visibility and history first. GitHub account checks and pull request operations use the signed-in GitHub CLI account. Titles, descriptions and branch names sent to GitHub are visible according to repository permissions. See [Version control](guides/version-control.md).

## Reporting a problem
Review screenshots, logs and example projects for personal data and credentials before sharing them with maintainers.
