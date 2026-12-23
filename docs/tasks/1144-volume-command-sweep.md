# 1144 Volume Groups command coverage

Approved under the owner request to fix PR failures. Linux jobs on #554 and #555 reject the missing volume_groups entry. Under ADR 0105 exercise the existing browser action in tools/sweep_commands.py and regenerate stress/sweep_commands.inc. Preserve the command registry and all checks. Verify generator parity and an isolated missing-entry failure.
