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
  combinations. This applies to every editor, including future scripting.
- Use pragmatic architecture. Avoid excessive abstractions and premature optimization;
  keep CPU and RAM use low and the application maintainable.
- Use focused automated tests and appropriate regression testing. Reserve extensive
  independent audits for high-risk changes.
- Treat hardware safety as mandatory. Follow [docs/HARDWARE_SAFETY.md](docs/HARDWARE_SAFETY.md),
  verify official documentation and obtain authorization before physical hardware access.
- Never infer device identity from an I2C address alone. Do not blindly scan or probe
  unknown devices or perform arbitrary register writes.
- Never claim physical hardware verification from simulations or automated tests.
  Distinguish Planned, Experimental and Hardware Verified; record community reports separately.
- Use GitHub as the sole primary development platform and single source of truth.
  Any future Forgejo use is limited to a separately authorized private, one-way backup mirror.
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
