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

## Build (macOS arm64; the SConstruct is the standard godot-cpp one for other platforms)
```
cd native && ./setup.sh                      # clones godot-cpp godot-4.5-stable (not committed)
pip3 install --user scons                    # if needed
scons platform=macos arch=arm64 target=editor
```
This writes `bin/libgeom_native.macos.editor.arm64.dylib`. It builds against the godot-cpp 4.5 API
and loads in 4.5+. Vendored: meshoptimizer v1.3 and xatlas (`native/thirdparty`, MIT).

Editor-only: `geom_native.gdextension` lists only `macos.editor.arm64`. Exclude
`addons/_lib/geom_native/*` from export presets.

## Test
`godot --headless --path . --script res://addons/_lib/geom_native/_export_ignore/test/smoke_test.gd`
