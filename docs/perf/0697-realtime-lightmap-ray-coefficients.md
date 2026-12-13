# CPU realtime lightmap ray coefficients

An ordinary Linux Release build on #528 measured one CPU lightmap gather and the enclosing headless Editor frame on two distinct cores with 8 GiB and zero swap. Stock and candidate ran in both orders. The direct clock includes table preparation and the 16,384-texel gather. Each comparison uses the median for its matched order and the largest observed stock-only median drift. [Approved task](../tasks/0697-realtime-lightmap-ray-coefficients.md) · [Batch trials](D:/Blendity-agent-scratch/0697-atlas-coefficients/ordinary/receipt-direct-a/summary.json) · [Editor trials](D:/Blendity-agent-scratch/0697-atlas-coefficients/ordinary-editor-r2/receipt-editor-r2-a/summary.json)

| Workload | Stock median, ms | Candidate median, ms | Paired savings, ms | Max stock drift, ms |
| --- | ---: | ---: | ---: | ---: |
| 16 rays, full batch | 19.61–19.70 | 17.36–17.41 | 2.25–2.28 | 1.49 |
| 24 rays, full batch | 29.08–29.15 | 25.71 | 3.37–3.44 | 1.75 |
| 32 rays, full batch | 38.76–38.95 | 34.16–34.27 | 4.60–4.68 | 2.75 |
| Full-slice Editor frame, first order | 187.98 | 182.84 | 5.147 | 0.741 |
| Full-slice Editor frame, second order | 185.85 | 184.44 | 1.417 | 0.741 |

The frame savings use the unrounded paired medians. Every full slice exceeded 6.944 ms. All held frames met the budget, with a 50–62 µs increase in the held median. At 31 texels the change stayed within noise. At 32 texels the median gain was about 6–14 µs. The first Editor parser rejected a resumed 3,041-texel publication. The accepted repeat used the same binaries and verified that remainder followed by four two-slice updates. [Rejected child log](D:/Blendity-agent-scratch/hub/point-atlas-quiet-a.log) · [Accepted child log](D:/Blendity-agent-scratch/hub/atlas-r2-point-timing-a.log)

## Joined correctness

On #531 the direct and dense raw comparisons, lighting/render/editor groups and quick VGI, editor rendering and filters passed on Linux and dependency-free Windows. The #531 optional historical replay differed by one instruction byte despite 395 matching library searches. Its failed artifacts remain separate from the #534 clean controls. [Linux groups and stress](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-linux-531/receipt-verify-r2-a-suites/summary.json) · [Windows groups and stress](D:/Blendity-agent-scratch/n97b/a/summary.json) · [Optional replay evidence](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/HANDOFF.md)

On #534 both clean Windows Release builds used MSVC 14.51.36231. Each stock editor replay passed its timestamp-only PE comparator. The stock and candidate fixtures within each flavor used identical ordered libraries, with voxel_gi.h the only included header whose bytes differed. The ordinary release packages and additional fixture executables have separate receipts. [Optional build](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/optional-a/build.json) · [Dependency-free build](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/dep-a/build.json) · [Optional fixtures](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-exact/serial-x1/opt-pair.json) · [Dependency-free fixtures](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-exact/serial-x1/dep-pair.json)

## Exact Windows CPU runs on #534

All 12 isolated fixture processes exited successfully. In each arm, 913,920 arithmetic comparisons and 1,480 linked gathers passed. Within each flavor eight serialized direct atlas cases and nine dense outputs matched byte for byte. The dense positive update completed 19,125 texels with 180 chart entries on one page. It had 20,976 positive RGB pixels and 47,850 partial-sky pixels. [Optional raw proof](D:/Blendity-agent-scratch/n97x/r1/opt/proof/summary.json) · [Dependency-free raw proof](D:/Blendity-agent-scratch/n97x/r1/dep/proof/summary.json) · [Invocation and raw hashes](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-exact/runtime-r1/verified.json)

The dense Automatic fixture baked the scene, selected LeftHandIK and dragged its X gizmo 80 pixels. Seven movement frames produced eight fresh Scene draws. World X moved from −0.598315 to −0.157877 with Y and Z fixed. The release recorded an Undo step. The fixture captured pose, release, idle and positive-control outputs. Actual Undo and Redo use separate ordinary [Editor regression cases](../../tests/test_editor.cpp#L11740), including a [gizmo drag that checks every restored bone](../../tests/test_editor.cpp#L12336). The dense fixture ends without issuing Undo, so its byte comparisons cover the posed scene. [Dense invocation](D:/Blendity-agent-scratch/n97x/r1/dep/proof/stock/dense/run.log)

The dependency-free build exercised fallback after GPU initialization failed with no backend. The optional build supplied an uninitialized device and followed the CPU path. Successful ready-device dispatch and fallback after a ready device rejects a gather remain outside this CPU-only verification. The implementation changes the CPU gather reached after fallback. [Dependency-free direct log](D:/Blendity-agent-scratch/n97x/r1/dep/proof/stock/atlas/run.log) · [Optional direct log](D:/Blendity-agent-scratch/n97x/r1/opt/proof/stock/atlas/run.log)

The separate #534 Linux lane also recorded accepted direct and dense proofs on this product tree. Its dense positive update published 19,425 texels with 180 charts on one page. [Linux direct proof](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/linux-fixtures-b/run-a-direct/summary.json) · [Linux dense proof](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/linux-fixtures-b/run-a-dense/summary.json)

The SHA-256 digests of the Windows raw proof summaries are 418a6d7dc4550fa471ed692a3b7422b5d8cf98b502b0c30eea162c1a866f425e (optional) and abd17171a8b5fce708cde916d5b38d93ebf7e73460055ccb7cba2a0a0cedcfcf (dependency-free). Linux direct SHA-256 is 398e66342fc9779dbe49661a610d9ea0d3eae5a416a2824699075ccdaa7b2ad2 and dense SHA-256 is abdb401ca5354784468e754510045b4266022079bfc6c0736766f1e8353903b6.

## Ordinary joined groups and stress on #534

| Release CPU pair | Lighting | Render | Editor | Checks per arm |
| --- | ---: | ---: | ---: | ---: |
| Linux dependency-free | 9,951 | 40,721 | 4,440 | 55,112 |
| Windows dependency-free | 9,949 | 40,706 | 4,440 | 55,095 |
| Windows optional | 9,949 | 40,718 | 4,451 | 55,118 |

All 24 Windows child processes exited zero. Stock and candidate matched on ordered named cases, skips and check counts. Quick VGI published 26,340 texels on one page with 40 clean odd cases per arm. Editor Rendering used zero GPU views. The three Filters correctness sweeps completed 60, 40 and 60 cases respectively with zero problems in all four arms. The ordinary Editor tests executed the IK gizmo Undo and Redo checks separately from the dense byte-comparison fixture. [Dependency-free Editor log](D:/Blendity-agent-scratch/n97j/dep/dep-a/candidate/2/output.log) · [Optional Editor log](D:/Blendity-agent-scratch/n97j/opt/opt-a/candidate/2/output.log)

Both original aggregate runners exited 1 at the final Filters comparison. The last five per-effect cells carry the label “problems”. The stress producer computes each cell solely by comparing the effect's elapsed milliseconds against the Edge Outline reference, with a different multiplier for Line Art. The stock vectors were [1,1,1,0,0] (dependency-free) and [1,1,0,0,0] (optional). Both candidate vectors were all zeros. The runs overlapped by design for CPU correctness. The functional assessment preserves these divergent vectors and the failed aggregate gates. This run supplies no camera-filter performance result. [Source of budget flags](../../stress/stress_main.cpp#L993) · [Dependency-free exit](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary/dep-a-exit.json) · [Optional exit](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary/opt-a-exit.json)

The separately managed Linux ordinary pair also passed the three named groups and all three quick stress comparisons. [Linux suite receipt](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/linux-cpu-suites-a/summary.json) · SHA-256 01690e0d1a049da3a34360771e6dfb9eb1bd3173b673fef4876bab726ca8d1d2.

The retained Windows functional audits verify the original commands, executable identities, exits, logs and stress reports. Their SHA-256 digests are 0edd1bb542e38b87c0cc961a1fe8b12e081891d7163af22e22e64d9f8b22d991 (dependency-free) and 8e55a8969a4762b7c33c9bcae334e64f82a121ef4e842ad46141787216b269ee (optional). [Dependency-free audit](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary/audit-dep-a.json) · [Optional audit](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary/audit-opt-a.json)

## Offline CPU functional adjudication

The corrected verifier re-parsed the 24 original invocations from their pinned inputs, command lines, exits, logs and reports. It reproduced both original strict rejections. Under the explicit `cpu-functional-0697` scope it compared the ordered unit cases and skips, stress rows, VGI counts, Editor view and shadow counts, GPU fallback witnesses, and Filters image and fuzz outcomes. Each effect's elapsed time, ratio to Edge Outline and reported budget flag had to agree with the producer's calculation at the printed precision. The five flags are retained per arm. Their equality across two concurrently running processes is the sole comparison omitted by this scope. [Offline verifier](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary-offline/aggregate.py)

| Scope | Windows flavor | Verdict | SHA-256 of original-receipt re-adjudication |
| --- | --- | --- | --- |
| CPU functional | [Dependency-free](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary-offline/dep-functional.json) | Passed | `cd77efb6ababfecf2971136d612300e3cd1f4e43508f4955a21d29d3bf10677e` |
| CPU functional | [Optional](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary-offline/opt-functional.json) | Passed | `a471b1f2baec55cf7610d1269aa01edc4ef438f973e63abff7df3208fb69d8a2` |

All 28 synthetic controls gave the expected verdict. A consistent change to the Paper timing flag passed only in the explicit CPU functional scope. Altered functional counts, a reported image or fuzz problem, missing or reordered data, a changed RSM object count, missing CPU route evidence and inconsistent timing payloads were rejected. The source and output hashes of all 82 original evidence files were unchanged when rechecked against the inventory. [Synthetic controls](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary-controls/final.json) · [Original evidence inventory](D:/Blendity-agent-scratch/0697-atlas-coefficients/joined-534/functional-ordinary/re-adjudication-originals.json)
