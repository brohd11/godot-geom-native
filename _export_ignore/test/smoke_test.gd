extends SceneTree
## godot --headless --path . --script res://addons/_lib/geom_native/_export_ignore/test/smoke_test.gd
## Calls every GeomNative method on two spheres and prints the results.
func _initialize() -> void:
	print("class_exists ", ClassDB.class_exists("GeomNative"))
	if not ClassDB.class_exists("GeomNative"):
		quit(1); return
	var G = ClassDB.instantiate("GeomNative")
	print(G.version())
	var sphere := SphereMesh.new()
	sphere.radial_segments = 64; sphere.rings = 32
	var am := ArrayMesh.new()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, sphere.get_mesh_arrays())
	var parts := [{"mesh": am, "xform": Transform3D.IDENTITY}, {"mesh": am, "xform": Transform3D(Basis.IDENTITY, Vector3(3, 0, 0))}]
	var tri: Dictionary = G.collect_triangles(parts)
	print("collect: verts %d idx %d" % [tri.vertices.size(), tri.indices.size()])
	var vox: Dictionary = G.voxelize_parts(parts, 0.1, 3, 2)
	print("voxelize: dims %s solid %d surface %d" % [vox.dims, (vox.grid as PackedByteArray).count(1), vox.surface_cells])
	var sn: Dictionary = G.surface_nets(vox.grid, vox.dims, vox.origin, vox.size, 1)
	print("surface_nets: verts %d tris %d" % [sn.vertices.size(), sn.indices.size() / 3])
	var simp: Dictionary = G.simplify_with_update(sn.vertices, sn.indices, 600, 1.0, 0)
	print("simplify_with_update: tris %d verts %d err %.4f" % [simp.indices.size() / 3, simp.vertices.size(), simp.error])
	var s2: Dictionary = G.simplify(tri.vertices, tri.indices, 900, 1.0, 0)
	print("simplify: tris %d err %.4f" % [s2.indices.size() / 3, s2.error])
	var rm: Dictionary = G.remesh_parts(parts, 64, G.meshopt_RemeshSolve)
	print("remesh: verts %d tris %d" % [rm.vertices.size(), rm.indices.size() / 3])
	var n: PackedVector3Array = G.vertex_normals(simp.vertices, simp.indices)
	var uw: Dictionary = G.unwrap(simp.vertices, n, simp.indices, 0.0, 256, 2)
	print("unwrap: verts %d tris %d atlas %dx%d charts %d atlases %d" % [uw.xref.size(), uw.indices.size() / 3, uw.width, uw.height, uw.charts, uw.atlas_count])
	quit()
