"""Driver helper. Feed ordered observations from the same monotonic clock."""
from time import monotonic_ns


class Capture:
    """One application and one edit. Serialize callbacks on the driver thread."""

    def __init__(self, profile, streams=()):
        self.data = dict(profile=profile, frames_ms=[], pages=[], bake_ms=0, captures=0,
                         streams=dict.fromkeys(("geometry", "image", "lightmap", *streams), 0))

    def mark(self, event, ns=None):
        """Mark authoring input and first presentation of that edit."""
        key = event + "_ns"
        if event not in ("input", "visible") or key in self.data:
            raise ValueError(event)
        self.data[key] = monotonic_ns() if ns is None else ns

    def peak(self, cpu_bytes, gpu_bytes, queue_depth, queue_bytes=None):
        if queue_bytes is not None:
            if type(queue_bytes) is not int or queue_bytes < 0:
                raise ValueError("queue_bytes")
            self.data["queue_bytes"] = max(self.data.get("queue_bytes", 0), queue_bytes)
        for key, value in zip(("cpu_bytes", "gpu_bytes", "queue_depth"),
                              (cpu_bytes, gpu_bytes, queue_depth)):
            if type(value) is not int or value < 0:
                raise ValueError(key)
            self.data[key] = max(self.data.get(key, 0), value)

    def sent(self, stream, count):
        """Count each chunk. Append to data['pages'] once per page transfer."""
        if type(count) is not int or count < 0:
            raise ValueError(stream)
        self.data["streams"][stream] += count

    def finish(self, process_cpu_ns, elapsed_ns):
        """Use process CPU time and wall time deltas over the same interval."""
        if elapsed_ns <= 0 or process_cpu_ns < 0:
            raise ValueError("invalid observation interval")
        self.data["cpu_pct"] = 100 * process_cpu_ns / elapsed_ns
        return self.data
