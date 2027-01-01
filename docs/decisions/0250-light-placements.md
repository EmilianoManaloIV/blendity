# 0250. Carry render poses with the authored light

Local decision for 1621, extending ADR 0205.

One authored source still owns the stack, Undo and selection. Attach the ordered evaluated poses to its normal Live Link light packet. Each row contains three world-space vectors in Blendity coordinates, position, forward and right. Render visibility controls inclusion. An empty stack uses the ordinary light. Source enabled state distinguishes current light packets from supplemental legacy updates. The receiver owns any extra engine lights under the linked source. They carry no authored object identity, gameplay behavior or reverse-edit ownership. The existing source is still the target of baked-light bookkeeping. Older clients can ignore the extra data.
