# geom_native

An editor-only GDExtension (class `GeomNative`) with native geometry tools for bake pipelines.
`proxy_bake` and `mesh_reduce` use it automatically when it's loaded, and fall back to their
GDScript paths when it isn't.

| Method | What it does |
|---|---|
| `voxelize_parts(parts, size, pad, close)` | Solid occupancy from triangle/box overlap. Closes gaps by `close` voxels, flood-fills the exterior, erodes. |
| `surface_nets(grid, dims, origin, size, smooth)` | Shell mesh from the occupancy grid. |
| `remesh_parts(parts, resolution, options)` | meshoptimizer's experimental voxel remesher (`meshopt_RemeshSolve`). Welded, Godot winding. |
| `simplify` / `simplify_with_attributes` / `simplify_with_update` | meshoptimizer with exact target index counts. Returns `{indices, error, scale}` (absolute error = error × scale). |
| `unwrap(verts, normals, indices, texels_per_unit, resolution, padding)` | xatlas unwrap + pack. Returns `{xref, uvs, indices, width, height, charts}`. |
| `project(mesh, cap, atlas, depth_tol)` | Captured views to atlas (proxy_bake). |
| `collect_triangles(parts)`, `vertex_normals(verts, indices)` | Helpers. |

`parts` = `[{mesh: Mesh, xform: Transform3D}, ...]`. Simplify option flags are bound as constants
(`GeomNative.meshopt_SimplifyPermissive`, ...).

## Editor-only

`geom_native.gdextension` maps only the `editor` feature tag (macOS universal, Linux x86_64,
Windows x86_64) to the `template_debug` builds, so the extension loads in the editor and is never
exported with a game. CI also builds `template_release` (shared workflow); those binaries ship in
the zip but are never loaded.

## Build

```sh
git submodule update --init --recursive
pip3 install --user scons                    # if needed
scons platform=macos target=template_debug   # -> bin/libgeom_native.macos.template_debug.universal.dylib
```

It builds against the godot-cpp 4.5 API and loads in 4.5+. Vendored: meshoptimizer v1.3 and
xatlas (`thirdparty/`, MIT).

## Regression tests

Build the extension, then run the headless tests with Godot 4.5 or newer and the compiled
library for your platform. For example, on macOS:

```sh
python3 tests/run_tests.py --godot /path/to/Godot --library bin/libgeom_native.macos.template_debug.universal.dylib
```

The runner stages a temporary Godot project and returns a nonzero exit code if any check fails.
It does not change the addon installation or project state.

## Release

CI (`.github/workflows/build.yml`) builds macOS, Linux and Windows on every PR. Pushing a `v*`
tag also packages the addon with `package.sh` and publishes a GitHub release with the zip.
`package.sh` and the workflow are stamped from the `sh-templates` submodule; run
`./render-gdext.sh --check` before tagging.

## Install

This plugin is a compiled GDExtension. Download the latest package from releases.

You can also use [gdaddon](https://github.com/brohd11/gdaddon) to manage the addon:
```sh
gdaddon install brohd11/godot-geom-native/release
```
