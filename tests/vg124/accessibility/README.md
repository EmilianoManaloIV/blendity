# Keyboard audit for Volume Groups

Run from a joined checkout with the matching editor and the 1009 data, 1014
reader, 1026 integration, 1035 generator and 1052 guide and examples.
Use a fresh scratch project, trash and preferences. Keep the generated originals
outside the project and open copies. Choose a new output directory.

```powershell
py -3 -B tools/vg124/fixtures.py --check
py -3 -B examples/vg124/verify.py --fixtures tests/fixtures/vg124
py -3 -B -m unittest discover -s tests/vg124/accessibility
py -3 -B tools/vg124/accessibility.py --prepare $scratch
```

Follow report.json in order for each layout. Widths are logical Inspector
pixels before scaling. Use a grayscale display filter for the workflow. Record
the platform, keymap and build in the run log. Test discovery from the guide
and the shipped mansion example first. Check the console command
`volume_groups` opens Browse. Tab and Shift+Tab must move a visible focus
indicator and reveal offscreen controls. Reject controls whose meaning requires
a mouse tooltip, color, or resizing. Reject a destructive initial focus or a
default action that replaces existing data. Check Escape both during preview
and after it completes. Verify the two original meshes remain unchanged.

For intact.scene select both objects in Object Mode and open Generate. Use
the mansion seeds in order if needed. Record fixture parts by location,
since runtime IDs can differ. A, B, C, D are 1, 2, 3, 4 at X positions
2, 6, 10, 18 with Y and Z both 2 metres. After cancel, open a fresh copy of the 1052 mansion.scene. In Browse
choose Gallery. Pick A/C/D via Manage / Select all and use New to create
a separate group. Check Gallery and Alarm survive every subsequent edit. Record C's actual member ID before removal in Inspector and use Add
by ID for the invalid ID check and repair. Compare membership after reopening the saved copy.
In leaking.scene the first roof is missing. Request A, B and C one at a time on Shell 10 and
check that every affected room has a reachable text diagnostic and cannot
be checked. Include each seed, its keys and the corresponding diagnostic in
its seed entry. Put the combined list of affected IDs in the leaks entry. A warning count or generic missing-seed prompt is insufficient. In stress.scene navigate
the Stress group's member list without activating Remove.

Fill the operator and full revision, set the three run flags from observation,
and record actual key sequences, focused controls, visible labels or errors
and pass status per step. Record decimal strings in parts for group, redo,
damage and repair (full resulting membership), leaks (affected rooms) and
navigate (visited IDs in order). Leave other arrays empty. Sample the weakest
normal, dim and failure text pairs per theme in full color using effective
foreground and background sRGB values before glyph antialiasing. Enter each
pair as two #RRGGBB strings. The checker uses the 4.5 minimum in docs/USABILITY.md.

```powershell
py -3 -B tools/vg124/accessibility.py --evidence "$scratch/report.json" --revision (git rev-parse HEAD)
```

This checks reported observations. Keep screenshots and the keyboard log for
independent review. Report blocked steps as failed, retain the report and
send focus and tab failures to 1026, generation to 1035, membership to 1023,
and guide drift to 1052. Rerun on a changed candidate.
