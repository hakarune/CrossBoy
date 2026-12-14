# reference/ -- other people's code, for reading only

The only tracked file in this directory is this one. Everything beside it is
ignored (`.gitignore`: `/reference/*`), and that is deliberate.

## What belongs here

Read-only clones of OTHER projects that CrossRetro was written against but does
not build from. They live inside the tree so they travel with it between
machines, and they are ignored so they never reach a commit.

**Nothing here is a build input.** No file under `src/`, `lib/`,
`freeink-sdk/` or `host-tests/` reads a byte of this directory. Deleting the
whole thing changes nothing that compiles, and every gate still passes. If you
ever find an include or a script reaching in here, that is a bug: copy what is
needed into the tree with its licence and provenance recorded in
[THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md), or fetch it properly as a
dependency.

**Nothing here is a merge source.** These are different projects, not
upstreams of this one. Do not `git merge`, `git cherry-pick` or `git subtree`
from them. Port by reading and rewriting, and record what was taken.

## What is here now

| Directory | Project | Pinned at | Why it is kept |
| --- | --- | --- | --- |
| `inkboy/` | [hellominecraft913-dev/Ink-boy](https://github.com/hellominecraft913-dev/Ink-boy) | `1589e000` (2026-11-27) | The Game Boy app was ported from it. Two things are still unported and need it. |

### Why Ink-boy is still worth 276 MB

Two pieces of PLAN.md's work were deliberately left undone, and both name
Ink-boy as the reference:

1. **`_diffWindow`**, its changed-rectangle fast refresh. CrossRetro already has
   `displayWindow()` doing the same job, so this is a merge of two
   implementations at panel-register level and needs the hardware to judge.
2. **Two-finger touch.** Ink-boy reads two contacts so B and A can be held
   together; this fork's `MappedInputManager` exposes no multi-touch accessor.

See [docs/crossretro/upstreams.md](../docs/crossretro/upstreams.md) for both, and
[docs/crossretro/changes.md](../docs/crossretro/changes.md) for what was already
taken from it.

## Getting it, or getting rid of it

It does not have to be copied between machines. To recreate it at the pinned
commit:

```bash
tools_local/crossretro/fetch-reference.sh
```

To reclaim the space, delete `reference/inkboy` and run that script again when
you next need it. A shallow clone is a tenth of the size and is enough for
reading files; the script takes `--full` when you want the history as well.
