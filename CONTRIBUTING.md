# Contributing to LunaLux for OBS

Issues and pull requests are welcome.
For a bug, attach the panel's **Save report…** file and OBS's log (Help → Log Files).

## Build and test

See [Building](README.md#building). Before a pull request:

```sh
scripts/build.sh            # unit tests
scripts/acceptance.sh       # the picture in
scripts/output-acceptance.sh
scripts/license-check.sh
```

Every script that starts OBS backs up and restores the OBS settings it touches.
There is no hosted CI. Say in the pull request which scripts you ran, and against which OBS version.

## Rules

- **One branch per change**, one subject per pull request.
- **Stage by path.** `git add <file> …`, never `git add -A`.
- **Commits carry the author's name only.** No generated-by lines and no co-author trailers for tools, of any kind.
- **GPL-2.0-or-later** for everything here.
- **The engine is used under MIT only.** A new dependency must offer an MIT or other GPLv2-compatible licence. Keep [NOTICE](NOTICE) true; `scripts/license-check.sh` checks it.
- **The engine's C ABI is the only door into LunaLux.** A change that needs more from the engine starts in [lunalux-engine](https://github.com/lunalux-2110/lunalux-engine).
- **Panel text is for operators**: short sentences, one idea each. What answers "sending? what? where? pending?" goes on top; everything else under Details.

Design choices are recorded by the maintainers; the engine's
[docs/architecture.md](https://github.com/lunalux-2110/lunalux-engine/blob/main/docs/architecture.md)
summarises them.
