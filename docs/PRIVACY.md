# Privacy and network access

Blendity stores ordinary scene edits on your computer and does not collect usage telemetry. The features below can open connections. Remote services can see your network address and request times.

## Updates and downloads
Preferences > Updates controls daily version checks. Even with those off, missing libraries and MoonRay can trigger separate GitHub availability checks before download. Choose Never ask in each offer to stop its reminders. Downloading an installer, optional libraries or AI Inbetweening files contacts the download host. AI Inbetweening runs locally after download. See [AI disclosure](AI_DISCLOSURE.md).

## Shared projects
Nearby discovery can advertise the session name on the LAN. Internet connections exchange connection descriptions through the configured signaling service. Peers can learn network addresses. STUN helps discover addresses and TURN can relay encrypted traffic. Treat invite links and passcodes as credentials.

A connected participant can receive permitted scene data, notes and files. A trusted backup voter receives full project history and administration data. Review permissions before inviting anyone. Disconnecting or revoking access cannot erase copies already received. Local history lives in the project under `.blendity-collaboration`. The private device key stays in local preferences. See [Shared projects](guides/collaboration.md) and [Transport](guides/collaboration-transport.md).

## Git and GitHub
A local commit records the author name and email. Cloning, fetching and pushing communicate with the configured remote. Push can transfer earlier file versions and commit metadata. Check the remote, repository visibility and history first. GitHub account checks and pull request operations use the signed-in GitHub CLI account. Titles, descriptions and branch names sent to GitHub are visible according to repository permissions. See [Version control](guides/version-control.md).

## Reporting a problem
Review screenshots, logs and example projects for personal data and credentials before sharing them with maintainers.
