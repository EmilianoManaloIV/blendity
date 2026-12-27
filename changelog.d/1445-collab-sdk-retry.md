## 2026-12-27 (round 1445): Retry temporary collaboration SDK outages

**Asked:** Keep a brief HTTP 503 outage from stopping Windows SDK staging.

**Changed:** When opening the pinned SDK archive or plog license returns HTTP 503,
the staging script retries that resource after two seconds and then four seconds.
Both downloads retain their SHA-256 checks. Other failures still stop staging immediately.

**Offline checks:** Mocked requests and a small ZIP fixture cover recovery, exhausted
retries, invalid downloads, local failures and scratch cleanup.
