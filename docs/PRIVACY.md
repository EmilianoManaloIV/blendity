# Privacy and network access

Blendity stores ordinary scene edits on your computer and does not collect usage telemetry. The features below can open connections. Remote services can see your network address and request times.

## Projects and recovery
Blendity Hub stores project folder paths, pins and last-opened times in local preferences. **Forget** removes the bookmark. It leaves the project and its backups on disk. Avoid sharing screenshots of the Hub if paths contain private names.

The project's hidden `.blendity-recovery` directory can contain up to 24 recent scene snapshots, including unsaved changes. Copying the entire folder or syncing it through another service can transfer these files too. Repository Setup proposes an ignore rule for new repositories. Check existing ignore files before sharing.

## Online materials

In Window > Materials > Online, Search and page changes send your search terms and page request to ambientCG. Preview images and selected downloads come from its image and download hosts. Leave private names out of searches. These requests disclose your network address. Scene contents and local project paths stay on your device. Download saves maps, a material and a source record to the project. Local imports remain usable offline. See the [online materials guide](guides/online-materials.md).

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
