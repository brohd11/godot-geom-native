#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>

#include <cstdint>
#include <vector>

namespace godot {

// Editor-time geometry tools for proxy_bake / mesh_reduce. All methods are static and take/return
// packed arrays and Dictionaries; the GDScript packages call them when the class exists.
class GeomNative : public RefCounted {
	GDCLASS(GeomNative, RefCounted)

protected:
	static void _bind_methods();

public:
	static String version();

	// parts: Array of {mesh: Mesh, xform: Transform3D}. Merged world-space triangle soup.
	static Dictionary collect_triangles(const Array &parts);

	// Solid occupancy (1 = solid) with triangle/box overlap, dilate, exterior flood fill, erode.
	static Dictionary voxelize_parts(const Array &parts, float size, int pad, int close);
	static Dictionary surface_nets(const PackedByteArray &grid, const Vector3i &dims, const Vector3 &origin, float size, int smooth_passes);

	// Porous-volume occlusion for impostors: triangle area is splatted into a dims grid (origin,
	// voxel size) as optical depth (0.5 * area / size^2 * extinction: randomly oriented two-sided
	// leaves), then each voxel's openness = mean transmittance over `dirs` (unit vectors) out to the
	// grid edge. Returns PackedFloat32Array, x fastest.
	static PackedFloat32Array occlusion_field(const Array &parts, const Vector3 &origin, float size, const Vector3i &dims, const PackedVector3Array &dirs, float extinction);

	// meshoptimizer voxel remesher (experimental in meshopt v1.3), welded output.
	static Dictionary remesh_parts(const Array &parts, int resolution, int options);

	// meshoptimizer simplification. options: meshopt_Simplify* bit flags.
	static Dictionary simplify(const PackedVector3Array &verts, const PackedInt32Array &indices, int target_index_count, float target_error, int options);
	static Dictionary simplify_with_attributes(const PackedVector3Array &verts, const PackedInt32Array &indices, const PackedFloat32Array &attributes, int attribute_count, const PackedFloat32Array &weights, int target_index_count, float target_error, int options);
	static Dictionary simplify_with_update(const PackedVector3Array &verts, const PackedInt32Array &indices, int target_index_count, float target_error, int options);

	// xatlas unwrap + pack.
	static Dictionary unwrap(const PackedVector3Array &verts, const PackedVector3Array &normals, const PackedInt32Array &indices, float texels_per_unit, int resolution, int padding);

	// Projects captured views onto an atlas (port of proxy_bake/src/project.gd).
	static Dictionary project(const Dictionary &mesh, const Dictionary &cap, int atlas, float depth_tol);

	static PackedVector3Array vertex_normals(const PackedVector3Array &verts, const PackedInt32Array &indices);
};

namespace geom {
struct Soup {
	std::vector<float> pos; // xyz per vertex
	std::vector<uint32_t> idx;
	Vector3 min, max;
};
Soup collect(const Array &parts);
} // namespace geom

} // namespace godot
