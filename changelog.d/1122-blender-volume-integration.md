## 2026-12-22 (round 1122): Inspect Blender Volume Groups offline

**Asked:** Preview a group without creating physics or firing gameplay actions.

**Changed (task 1122, ADRs 0203, 0208 and 0209)**
- Blender stores a completeness fingerprint beside each owner's VG1 metadata. Resync older files once to enable verified preview. Removed owners and changed trigger sources make the group unavailable.
- Inspect oriented bounds and try a locally approved exposure for a selected group. Other effects stay metadata only.

**Checked:** Eleven CPU preview cases and both VG1 and AC2 Python replays passed. Joined Blender, viewport and performance checks remain with the Hub.

<!-- README -->
after: Blender keeps compound collider data as metadata only
Blender Python can inspect saved Volume Group bounds and preview a locally bound camera exposure (round 1122).

<!-- tools/README.md -->
append:
## Blender Volume Group preview (round 1122)

In Blender Python, import `volume_preview` from the installed Live Link package. Use one scene and bindings approved locally for that project. After a fresh complete sync, inspect a group by its decimal ID. Never take the approval list from incoming data.

~~~python
effect = dict(id="42", label="Hall", purpose="post_processing", version=1,
              key="hall", fields={"exposure": {"type": "number", "value": 1.0}})
bindings = [("12", effect, True)]
with volume_preview.preview(scene, "12", bindings) as report:
    print(report.warnings, report.boundaries, scene.view_settings.exposure)
    # Make a synchronous camera preview here. Leave the scope before saving.
~~~

Use volume_preview.inspect_group(scene, "12", bindings) for a read-only report. Boundaries map member and part IDs to eight world-space corners. For a Blender POST_VIEW overlay, call report.draw() in the target viewport and refresh the report after edits. Curved shapes and hulls show oriented enclosing boxes. The preview samples a selected group at its configured weight, with no automatic camera tracking, fades or layer selection. Only exposure contributes. A separate calibrated capture sets its own exposure, so explicitly add report.exposure_ev to its requested base EV if desired.
