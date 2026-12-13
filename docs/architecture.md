<!-- SPDX-License-Identifier: MIT -->
# merlin-ec Architecture

## Firmware dependencies

### Kestrel RTOS: CMake FetchContent with a pinned version

**Decision.** Kestrel RTOS is pulled into the firmware (`firmware/`) via CMake
`FetchContent`, with the version pinned in `firmware/CMakeLists.txt`. We do not
use a git submodule.

```cmake
include(FetchContent)

FetchContent_Declare(
  kestrel
  GIT_REPOSITORY <kestrel-repo-url>
  GIT_TAG        <full-commit-sha>   # vX.Y.Z
  GIT_SHALLOW    FALSE
)
FetchContent_MakeAvailable(kestrel)
```

`GIT_TAG` holds the full SHA of the commit the release tag points to, with the
tag itself noted in a comment next to it. A git tag can be moved but a SHA
cannot, so the build stays reproducible even if upstream re-releases the tag.
Updating Kestrel means changing one line in a dedicated commit
`firmware: bump Kestrel to vX.Y.Z`.

### Why not a submodule

1. **Only the firmware needs Kestrel.** merlin-ec is a monorepo: firmware, a
   Linux driver, a Buildroot external tree and host utilities. A submodule ties
   the RTOS version to the whole repository. People working on the driver or
   Buildroot would have to remember `--recursive` and `git submodule update`
   even though they don't need Kestrel. With FetchContent the RTOS is
   downloaded only when `firmware/` is configured.
2. **`git clone` and `cmake` are enough.** No more "empty `kestrel/` directory"
   errors after a plain clone, or after a `git pull` that changed the submodule
   pointer without anyone running `submodule update`.
3. **The version lives in one place and shows up in diffs.** The RTOS version
   sits in `CMakeLists.txt` alongside the rest of the build configuration. A
   bump shows up in review as a readable line with the tag, not an opaque
   gitlink change (`Subproject commit …`).
4. **Source archives.** `git archive` and the automatic GitHub/GitLab release
   archives do not include submodule contents. With FetchContent, a merlin-ec
   release archive builds the same way a clone does.
5. **We don't patch Kestrel.** We use the RTOS as an external library. The main
   advantage of a submodule, conveniently editing dependency code in-tree, is
   something we don't need. For local debugging of Kestrel itself there is a
   standard mechanism (see below).

### Drawbacks and how we handle them

| FetchContent drawback | What we do |
|---|---|
| The first configure needs network access | After that, the cache in `build/_deps/` is used. In CI we cache `_deps` or set `FETCHCONTENT_BASE_DIR` |
| Offline builds and Buildroot (builds without network) | Pre-fetch the sources and pass `-DFETCHCONTENT_SOURCE_DIR_KESTREL=/path/to/kestrel` or `-DFETCHCONTENT_FULLY_DISCONNECTED=ON` |
| Debugging Kestrel itself is inconvenient | Work in a local Kestrel clone and point to it with `-DFETCHCONTENT_SOURCE_DIR_KESTREL=...`. Nothing is committed to the repository |
| Upstream may move a tag | Pin the full SHA, not the tag name |

### When to revisit this decision

Switch to a submodule or to vendoring in `firmware/third_party/` if:

- we have to maintain our own Kestrel patches that upstream won't accept;
- the build must work with no network at all and no pre-populated cache, for
  example in a certified environment.
