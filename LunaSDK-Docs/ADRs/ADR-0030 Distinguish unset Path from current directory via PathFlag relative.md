## Status
Approved.

## Last updated
2026/12/24

## Background
`Luna::Path` currently defines only `PathFlag::none` and `PathFlag::absolute`. Because `normalize()` removes all `"."` nodes and `encode()` emits `"."` whenever `PathFlag::absolute` is not set and `m_nodes` is empty, an unset/default-constructed `Path()` or `Path("")` produces the same string representation (`"."`) and the same in-memory state as `Path(".")` (current directory).

This prevents string-based persistence (including reflection serialization in `BuiltInTypeInfo.cpp`) from distinguishing between a path that was never set and a path that explicitly refers to the current directory.

Additionally, `BuiltInTypeInfo.cpp` registers `Path` with `desc.ctor = nullptr`, meaning the reflection system default-constructs `Path` via `memzero`. Therefore, the all-zero state (`PathFlag::none`) must remain the unset/empty state.

## Decision
Add `PathFlag::relative` to `Luna::Path` to distinguish unset, absolute, and relative paths, and replace `Path::empty()` with `Path::valid()`:

### Three-state `PathFlag`
```cpp
enum class PathFlag : u32
{
    none = 0x00,
    absolute = 0x01,
    relative = 0x02,
};
```
- `PathFlag::none` represents an unset (invalid/empty) path. It matches the `memzero` default-constructed state required by reflection.
- `PathFlag::absolute` represents an absolute path.
- `PathFlag::relative` represents a relative path. `PathFlag::absolute` and `PathFlag::relative` are mutually exclusive.

### Invariants and API behavior
- When neither `PathFlag::absolute` nor `PathFlag::relative` is set (`!valid()`), `m_nodes` must be empty. `push_back()` and `append()` promote an unset path to `PathFlag::relative` when inserting at least one node.
- Replace `Path::empty()` with `Path::valid()`, returning `test_flags(m_flags, PathFlag::absolute) || test_flags(m_flags, PathFlag::relative)`. Callers that check node count use `size() == 0` / `size() > 0`.
- Keep `Path::clear()` clearing only `m_nodes` (preserving `m_root` and `m_flags`). Use `Path::reset()` to clear `m_nodes`, `m_root`, and `m_flags`, returning the path to the unset state.
- `encode()` returns `""` when `!valid()`, `"."` (after optional root) when `PathFlag::relative` is set and `m_nodes` is empty, and the separator (after optional root) when `PathFlag::absolute` is set.
- `assign(nullptr)` and `assign("", 0)` call `reset()`. Any non-empty input string sets either `PathFlag::absolute` or `PathFlag::relative`.
- `assign_relative(base, target)` requires both `base` and `target` to be valid and share the same `absolute`/`relative` flag, and sets the result flag to `PathFlag::relative`.
- `hash_code()` hashes the full `m_flags` value so `Path()`, `Path(".")`, and `Path("/")` receive distinct seeds.
- `serialize_path` and `deserialize_path` in `BuiltInTypeInfo.cpp` continue delegating to `encode()` and `assign()`, which now round-trip `Path()` <-> `""` and `Path(".")` <-> `"."` losslessly.
- `VFS` and `Asset` reject unset `Path()` for filesystem/database paths and use `Path(".")` for relative roots. Unset `Path()` remains reserved for optional/absent paths such as dynamic assets without paths and empty `previous_path` arguments.

## Impact
This is a breaking API and behavior change:
- `Path::empty()` is removed and replaced by `Path::valid()`.
- `PathFlag::relative` is added.
- Callers treating `Path()` as the relative root (including `VFS::IFileSystem`, `VFS::mount`, `Asset::open_file_database`, `SidecarDatabase`, and `EditorExplorer`) must pass `Path(".")`.
- Callers checking whether a `Path` has zero nodes (for example, before `back()`/`pop_back()` or detecting `"/"` / `"."`) must use `size() == 0` / `size() > 0` instead of `!valid()` / `valid()`.
- Callers that used `Path::clear()` intending to reset a path back to unset must use `Path::reset()`.

Affected modules and programs: `Runtime`, `VFS`, `Asset`, `MakeSystem`, `Window`, `GameGUIEditor`, and `Studio`, along with their corresponding tests and documentation.

## Alternatives considered
### Add `PathFlag::current_dir`
Using a separate `current_dir` flag would make `Path(".")` have a different `flags()` value from `Path("a/b")`, breaking `flags() == flags()` comparisons in `VFS::route_path` and `Asset::database_contains`, and creating fragile coupling between `m_flags` and `m_nodes` across `push_back`, `append`, `pop_back`, and `normalize`.

### Add `PathFlag::valid`
A standalone `valid` bit is redundant with `PathFlag::absolute` and can easily become out of sync when `flags()` is modified directly.

### Add `PathFlag::null` / `PathFlag::unset`
Representing the unset state with a non-zero flag breaks `memzero` default construction registered via `desc.ctor = nullptr` in `BuiltInTypeInfo.cpp` and would require adding a custom constructor callback.

### Keep `"."` nodes in `m_nodes`
Retaining `"."` inside `m_nodes` would break normalized prefix matching in `is_subpath_of` and leave stray `"."` nodes after `append`.

### Make `Path::clear()` also clear `m_flags`
`Path::reset()` already clears `m_nodes`, `m_root`, and `m_flags`. Keeping `clear()` node-only preserves the existing separation between clearing nodes and resetting the entire path, while callers wanting a full reset switch to `reset()`.

## Version history
* **2026/12/24** Proposed and approved. Implemented `PathFlag::relative`, replaced `Path::empty()` with `Path::valid()`, converted all reset-intended `Path::clear()` calls to `Path::reset()`, updated VFS/Asset/MakeSystem/Window/GameGUIEditor/Studio callers and docs, and added unit tests. Verified on Windows x64 Debug (`shared`): `RuntimeTest`, `VFSPakTest`, `AssetTest`, `AssetDatabaseTest`, `MakeSystemTest`, `WindowAppDirTest`, and `GameGUIEditorServiceTest` built and passed; `GameGUIEditorTest`, `GameGUIEditor`, `Studio`, and `LunaDoc` built cleanly. macOS/Cocoa `Dialogs.mm` updates were written by inspection and have not yet been compiled on macOS.
