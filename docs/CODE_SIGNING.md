# Code signing policy

**Status: preparing a SignPath Foundation application.** TableMod's existing
releases are not signed by SignPath Foundation. This document does not claim
that an application has been approved or that signing is currently available.

## Proposed signing process

- Repository: [Lrq1368299079/TableMod-OpenSource](https://github.com/Lrq1368299079/TableMod-OpenSource).
- Maintainer, committer, reviewer and proposed release-signing approver:
  [Lrq1368299079](https://github.com/Lrq1368299079). External contributions will
  be reviewed before merging; changes to build and signing configuration
  receive the same review as source changes.
- Only TableMod binaries built from the reviewed repository revision, using a
  trusted GitHub-hosted build, will be eligible for signing. Locally built or
  externally supplied executables will not be substituted into the signing job.
- A signing request requires manual approval by the appointed maintainer; a
  successful signature and matching release metadata must be verified before
  publishing the signed executable. Signing credentials will remain in protected
  service configuration, never in source or release assets.
- GitHub and SignPath access must use multi-factor authentication for all team
  members. Adding collaborators requires updating these responsibilities.

If accepted, free code signing will be provided by SignPath.io, with the
certificate provided by SignPath Foundation. The certificate will identify
SignPath Foundation as publisher; TableMod remains under its own MIT license.
This provisional statement will be replaced with the active provider credit only
after approval and successful setup.

See the [privacy policy](PRIVACY.md) and the
[SignPath Foundation conditions](https://signpath.org/terms) for details.
The [third-party component inventory](THIRD_PARTY_NOTICES.md) identifies build
tools and Microsoft system/runtime components. Future binary ZIPs must include
the MIT license and applicable notices as well as the versioned executable.
