# 1347: Include NUnit support in Unity volume staging

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved Blendity 1.2.5 #555 after physical786
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** vol1347 implementer on 20cd75fa6
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Prevent missing NUnit references when Unity compiles the staged bridge tests.
The physical786 run reported CS0246 in VolumeGroupTests.cs before observations.

## Scope
Change only the disposable volume project generator and its offline coverage.
Leave product packages, archived captures and other generators unchanged.

## Likely files
tools/ll125/volumes/sandbox.py and test_manifest.py.

## Acceptance criteria
1. Fresh Unity 2022.3.22f1 staging includes com.unity.test-framework 1.1.33
   alongside all 16 original built-in modules at 1.0.0, matching live/projects.py.
2. Exercise generated JSON without native editors or private fixtures.
3. Compare the successful 1130 staging and report any similar ll125 omissions to Hub.

## Tests and checks to run
Run focused Python unittest discovery, independent testing and review, fragment
validation and git diff checks. Hub owns fresh physical qualification and joined checks.

## Risks and edge cases
Archived stages retain their original hashes. Manifest parity alone cannot prove
package resolution, Unity compilation or physical observations.

## Documentation to update
changelog.d/1347-volume-manifest.md.

## Outcome
The focused test failed on the original generator (missing dependency) and
passed after the fix. Run py -3 -B -m unittest discover -s tools/ll125/volumes
-p test_manifest.py. The existing test_check.py synthetic capture test also
passed with the original three scene inputs. A disposable CLI stage matched
1130 q786 peer and ten r4p project manifests and the 1135 q786 retry. All
236 staged file hashes verified. The only other Unity project manifest writer
found under tools/ll125 was live/projects.py, already pinned to 1.1.33.
All five test_sandbox.py checks passed with the documented e5edc13d-b archive.
Run these two older scripts with their documented CLI inputs. Unfiltered
discovery skips their argument setup and raises missing-global errors.
Independent testing reproduced the failure on 20cd75fa6 and confirmed parity
with a freshly generated live project and 1130 q786.
The Hub retains joined CI, native compilation and physical qualification.
Independent code review approved the four-file change with no findings.
