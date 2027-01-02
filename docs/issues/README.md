# Feature specifications

A new feature or a change in behaviour is described here before it is built ([CONTRIBUTING.md](../../CONTRIBUTING.md)). Bugs that are known
and not solved are a different thing: [ISSUES.md](../ISSUES.md).

## File name

`ISSUE-<number>-<short-name>.md`, with the number of the GitHub issue and the name in lower case with hyphens, for example
`ISSUE-19-playlists-in-systems.md`. One file per issue. Open the issue first, it gives the number.

## Status

The first line below the title says where it stands:

| Status | Meaning |
|---|---|
| draft | being written and discussed |
| agreed | the maintainer agreed; it can be built |
| in progress | being built |
| done | built; the behaviour is described in the documents under `docs/` |
| dropped | not going to be built, with the reason |

## Template

```markdown
# <Feature> (Issue #<number>)

**Status:** draft

## Need
Who wants to do what, and why it does not work today.

## Behaviour
What the user sees and does, step by step. Empty, error and success states.

## Display modes and controls
Full HD, CRT 480p, CRT 240p. Controller and button hints. What is left to the API and the companion app.

## Technical notes
Data, API, UI components, SD card reads and writes.

## Out of scope

## Open questions

## Tests
How one can tell that it works.
```

## When it is built

Move what stays true into the document of the topic (for example [PLAYLISTS.md](../PLAYLISTS.md)) and set the status to done. The file stays
as the record of why it was built this way; the topic document describes how it works now.
