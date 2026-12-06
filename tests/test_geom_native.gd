extends SceneTree
## Regression tests for GeomNative. Run via tests/run_tests.py, which stages a
## temporary project with the compiled library.
## Calls every GeomNative method on two spheres and checks the results are sane.

var failures := 0
var checks := 0


func _initialize() -> void:
	_check("GeomNative class exists", ClassDB.class_exists("GeomNative"))
	if failures > 0:
		_finish()
		return
	var G = ClassDB.instantiate("GeomNative")
	print(G.version())

	var sphere := SphereMesh.new()
	sphere.radial_segments = 64
	sphere.rings = 32
	var am := ArrayMesh.new()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, sphere.get_mesh_arrays())
	var parts := [
		{"mesh": am, "xform": Transform3D.IDENTITY},
		{"mesh": am, "xform": Transform3D(Basis.IDENTITY, Vector3(3, 0, 0))},
	]

	var tri: Dictionary = G.collect_triangles(parts)
	print("collect: verts %d idx %d" % [tri.vertices.size(), tri.indices.size()])
	_check("collect_triangles returns vertices", tri.vertices.size() > 0)
	_check("collect_triangles index count is a multiple of 3", tri.indices.size() > 0 and tri.indices.size() % 3 == 0)

	var vox: Dictionary = G.voxelize_parts(parts, 0.1, 3, 2)
	var solid: int = (vox.grid as PackedByteArray).count(1)
	print("voxelize: dims %s solid %d surface %d" % [vox.dims, solid, vox.surface_cells])
	var d: Vector3i = vox.dims
	_check("voxelize grid matches dims", (vox.grid as PackedByteArray).size() == d.x * d.y * d.z)
	_check("voxelize has solid cells", solid > 0)
	_check("voxelize has surface cells", vox.surface_cells > 0)

	var sn: Dictionary = G.surface_nets(vox.grid, vox.dims, vox.origin, vox.size, 1)
	print("surface_nets: verts %d tris %d" % [sn.vertices.size(), sn.indices.size() / 3])
	_check("surface_nets produces a mesh", sn.vertices.size() > 0 and sn.indices.size() >= 3)

	var simp: Dictionary = G.simplify_with_update(sn.vertices, sn.indices, 600, 1.0, 0)
	print("simplify_with_update: tris %d verts %d err %.4f" % [simp.indices.size() / 3, simp.vertices.size(), simp.error])
	_check("simplify_with_update reduces triangles", simp.indices.size() > 0 and simp.indices.size() < sn.indices.size())
	_check("simplify_with_update stays near target", simp.indices.size() <= 600)

	var s2: Dictionary = G.simplify(tri.vertices, tri.indices, 900, 1.0, 0)
	print("simplify: tris %d err %.4f" % [s2.indices.size() / 3, s2.error])
	_check("simplify reduces triangles", s2.indices.size() > 0 and s2.indices.size() < tri.indices.size())
	_check("simplify error is finite and non-negative", is_finite(s2.error) and s2.error >= 0.0)

	var rm: Dictionary = G.remesh_parts(parts, 64, G.meshopt_RemeshSolve)
	print("remesh: verts %d tris %d" % [rm.vertices.size(), rm.indices.size() / 3])
	_check("remesh_parts produces a mesh", rm.vertices.size() > 0 and rm.indices.size() >= 3)

	var n: PackedVector3Array = G.vertex_normals(simp.vertices, simp.indices)
	_check("vertex_normals has one normal per vertex", n.size() == simp.vertices.size())

	var uw: Dictionary = G.unwrap(simp.vertices, n, simp.indices, 0.0, 256, 2)
	print("unwrap: verts %d tris %d atlas %dx%d charts %d atlases %d" % [uw.xref.size(), uw.indices.size() / 3, uw.width, uw.height, uw.charts, uw.atlas_count])
	_check("unwrap keeps triangle count", uw.indices.size() == simp.indices.size())
	_check("unwrap has one uv per output vertex", uw.uvs.size() == uw.xref.size() and uw.xref.size() > 0)
	_check("unwrap atlas has size", uw.width > 0 and uw.height > 0)
	_check("unwrap produced charts", uw.charts > 0)

	_finish()


func _check(label: String, ok: bool) -> void:
	checks += 1
	if not ok:
		failures += 1
		printerr("FAIL: " + label)


func _finish() -> void:
	if failures == 0:
		print("All %d checks passed." % checks)
	else:
		printerr("%d of %d checks failed." % [failures, checks])
	quit(1 if failures > 0 else 0)
