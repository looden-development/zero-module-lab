# Development rules

- Work in **FAST MODE**: deliver small, functional vertical slices with minimal overhead.
- Keep one UI across ZML. Module screens reuse the shared renderer, bitmap typography,
  themes, icons, header and footer conventions, spacing, focus and semantic colors.
  Support all three skins in Dark and Light modes and follow the F/X/Z/C, Enter and Esc
  conventions. Extend shared primitives only as needed for the screen.
- When numeric shortcuts represent ordered menu entries, their numbering must
  follow the visual order of those entries.
- Text-entry controls must respect the platform's native keyboard layout and
  modifier behavior. Application-specific navigation bindings are permitted
  outside text entry, but must never redefine native character-entry
  combinations. This applies to every editor.
- Use pragmatic architecture. Avoid excessive abstractions and premature optimization;
  keep CPU and RAM use low and the application maintainable.
- Treat hardware safety as mandatory. Follow [docs/HARDWARE_SAFETY.md](docs/HARDWARE_SAFETY.md),
  verify official documentation and obtain authorization before physical hardware access.
- Never infer device identity from an I2C address alone. Do not blindly scan or probe
  unknown devices or perform arbitrary register writes.
- Never claim physical hardware verification from simulations or automated tests.
  Distinguish Planned, Experimental and Hardware Verified; record community reports separately.
- Use GitHub as the sole primary development platform and single source of truth.
- Keep internal plans private. Obtain explicit owner approval before publishing
  details of unreleased features in files, commit messages, issues, pull requests,
  comments or other public channels.
- Write repository documentation in English; communicate with the project owner in Czech.
- Protect credentials and personal information. Use the owner-verified GitHub noreply
  identity for commits; never substitute a personal email or publish local infrastructure details.
- Make Git configuration changes only within this repository; never change global Git configuration.
- Commit signing is not required. Keep repository-local `commit.gpgsign` set to `false`
  unless the owner explicitly authorizes a change.
- After the initial bootstrap, use feature branches and pull requests. Never force push to main.
  Do not merge, tag or release without explicit authorization.
- Review and verify changes before committing, including the staged file list, whitespace,
  secrets, effective author/committer identity and applicable focused checks.
- Keep the architecture provisional until decisions are validated. Respect the current
  milestone and task authorization; do not expand implementation scope without agreement.

## Risk-based validation

- Keep automated regression coverage cumulative. Run applicable automated
  tests and required CI for implementation changes.
- Use change-impact analysis to identify affected areas. Keep owner-operated QA
  incremental and focused on new, modified or affected functionality. Reuse
  previously accepted evidence for unchanged behavior when the change scope
  justifies it.
- Do not repeat full manual regression checklists at every milestone. Prefer
  short, representative smoke checks for indirect regression risks. For typical
  small milestones, aim for approximately 5–10 owner checks, or fewer where
  sufficient. This is a guideline, not a minimum or maximum.
- Repeat full manual verification of all six appearances only when relevant
  shared rendering or appearance behavior changes. Repeat physical performance
  measurements when changes could materially affect resource usage.
- Use comprehensive integration QA at meaningful release milestones or when
  justified by risk. Avoid additional review phases and manual acceptance gates
  for low-risk changes unless a concrete finding warrants them.
- Retain stricter validation for hardware safety, electrical compatibility,
  power control, data integrity and other high-risk changes. Never waive safety
  requirements for development speed.
- Keep automated, desktop and physical verification claims distinct.
