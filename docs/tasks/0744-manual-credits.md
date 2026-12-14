# 0744: Credit Codex in the Blendity manuals

- **Status:** in review
- **Authorization:** the owner requested credit for OpenAI Codex in the documentation.
- **Requirements:** [AI disclosure](../AI_DISCLOSURE.md) and the owner's attribution request.
- **Decisions:** none needed.
- **Implementation:** Hub documentation follow-up with independent review.
- **PR:** pending.

## Goal
The Architecture and User Guide identify OpenAI Codex's role in development through 1.1.0 alongside the existing credits.

## Scope
- In: source title pages, shared colophon, and verification of rebuilt manuals.
- Out: changes to the existing 1.1.0 tag or its packages.

## Likely files
- `docs/book/architecture.tex` and `docs/book/user-guide.tex`
- `docs/book/chapters/shared/colophon.tex`
- `changelog.d/0744-manual-credits.md`

## Acceptance criteria
Both title pages retain Emiliano Manalo and Claude and add OpenAI Codex. Both colophons describe the tools' distinct roles under the owner's direction. Both manuals compile and their citation inventory remains valid.

## Tests and checks to run
Run the changelog and citation checks, compile both manuals in scratch, and inspect the rebuilt title pages and colophon text.

## Risks and edge cases
Keep the author and copyright holder credit intact. The attribution must match the existing AI disclosure.

## Documentation to update
Update both books' LaTeX sources and add the changelog fragment.

## Outcome
Both manuals compiled with LuaLaTeX and Biber. The Architecture manual has 69 pages and the User Guide has 76. The rebuilt covers and colophons show the requested credit and retain Emiliano Manalo as the PDF author. All 182 references are cited. Changelog validation, the diff check and independent review passed.
