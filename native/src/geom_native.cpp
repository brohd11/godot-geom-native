#include "geom_native.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "meshoptimizer.h"
#include "xatlas.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace godot;

void GeomNative::_bind_methods() {
	ClassDB::bind_static_method("GeomNative", D_METHOD("version"), &GeomNative::version);
	ClassDB::bind_static_method("GeomNative", D_METHOD("collect_triangles", "parts"), &GeomNative::collect_triangles);
	ClassDB::bind_static_method("GeomNative", D_METHOD("voxelize_parts", "parts", "size", "pad", "close"), &GeomNative::voxelize_parts);
	ClassDB::bind_static_method("GeomNative", D_METHOD("occlusion_field", "parts", "origin", "size", "dims", "dirs", "extinction"), &GeomNative::occlusion_field);
	ClassDB::bind_static_method("GeomNative", D_METHOD("surface_nets", "grid", "dims", "origin", "size", "smooth_passes"), &GeomNative::surface_nets);
	ClassDB::bind_static_method("GeomNative", D_METHOD("remesh_parts", "parts", "resolution", "options"), &GeomNative::remesh_parts);
	ClassDB::bind_static_method("GeomNative", D_METHOD("simplify", "verts", "indices", "target_index_count", "target_error", "options"), &GeomNative::simplify);
	ClassDB::bind_static_method("GeomNative", D_METHOD("simplify_with_attributes", "verts", "indices", "attributes", "attribute_count", "weights", "target_index_count", "target_error", "options"), &GeomNative::simplify_with_attributes);
	ClassDB::bind_static_method("GeomNative", D_METHOD("simplify_with_update", "verts", "indices", "target_index_count", "target_error", "options"), &GeomNative::simplify_with_update);
	ClassDB::bind_static_method("GeomNative", D_METHOD("unwrap", "verts", "normals", "indices", "texels_per_unit", "resolution", "padding"), &GeomNative::unwrap);
	ClassDB::bind_static_method("GeomNative", D_METHOD("project", "mesh", "cap", "atlas", "depth_tol"), &GeomNative::project);
	ClassDB::bind_static_method("GeomNative", D_METHOD("vertex_normals", "verts", "indices"), &GeomNative::vertex_normals);

	BIND_CONSTANT(meshopt_SimplifyLockBorder);
	BIND_CONSTANT(meshopt_SimplifyErrorAbsolute);
	BIND_CONSTANT(meshopt_SimplifyPrune);
	BIND_CONSTANT(meshopt_SimplifyRegularize);
	BIND_CONSTANT(meshopt_SimplifyPermissive);
	BIND_CONSTANT(meshopt_RemeshShell);
	BIND_CONSTANT(meshopt_RemeshSolve);
}

String GeomNative::version() {
	return String("geom_native 0.1.0 (meshoptimizer ") + String::num_int64(MESHOPTIMIZER_VERSION) + ", xatlas)";
}

// ---------------------------------------------------------------------------------------------
// Triangle collection

namespace godot {
namespace geom {

struct CachedSurface {
	PackedVector3Array verts;
	PackedInt32Array idx;
};

Soup collect(const Array &parts) {
	Soup s;
	s.min = Vector3(1e30f, 1e30f, 1e30f);
	s.max = Vector3(-1e30f, -1e30f, -1e30f);
	std::unordered_map<int64_t, std::vector<CachedSurface>> cache;
	for (int64_t p = 0; p < parts.size(); p++) {
		Dictionary d = parts[p];
		Ref<Mesh> mesh = d.get("mesh", Variant());
		if (mesh.is_null()) {
			continue;
		}
		Transform3D xf = d.get("xform", Transform3D());
		int64_t id = mesh->get_instance_id();
		auto it = cache.find(id);
		if (it == cache.end()) {
			std::vector<CachedSurface> surfs;
			Ref<ArrayMesh> am = mesh;
			for (int32_t si = 0; si < mesh->get_surface_count(); si++) {
				if (am.is_valid()) {
					if (am->surface_get_primitive_type(si) != Mesh::PRIMITIVE_TRIANGLES) {
						continue;
					}
					if (am->surface_get_format(si) & Mesh::ARRAY_FORMAT_BONES) {
						continue;
					}
				}
				Array a = mesh->surface_get_arrays(si);
				CachedSurface cs;
				cs.verts = a[Mesh::ARRAY_VERTEX];
				if (a[Mesh::ARRAY_INDEX].get_type() == Variant::PACKED_INT32_ARRAY) {
					cs.idx = a[Mesh::ARRAY_INDEX];
				}
				surfs.push_back(cs);
			}
			it = cache.emplace(id, std::move(surfs)).first;
		}
		for (const CachedSurface &cs : it->second) {
			uint32_t base = (uint32_t)(s.pos.size() / 3);
			const Vector3 *v = cs.verts.ptr();
			int64_t vc = cs.verts.size();
			for (int64_t i = 0; i < vc; i++) {
				Vector3 w = xf.xform(v[i]);
				s.pos.push_back(w.x);
				s.pos.push_back(w.y);
				s.pos.push_back(w.z);
				s.min = s.min.min(w);
				s.max = s.max.max(w);
			}
			if (cs.idx.size() > 0) {
				const int32_t *ix = cs.idx.ptr();
				for (int64_t i = 0; i < cs.idx.size(); i++) {
					s.idx.push_back(base + (uint32_t)ix[i]);
				}
			} else {
				for (int64_t i = 0; i + 2 < vc; i += 3) {
					s.idx.push_back(base + (uint32_t)i);
					s.idx.push_back(base + (uint32_t)i + 1);
					s.idx.push_back(base + (uint32_t)i + 2);
				}
			}
		}
	}
	return s;
}

} // namespace geom
} // namespace godot

Dictionary GeomNative::collect_triangles(const Array &parts) {
	geom::Soup s = geom::collect(parts);
	PackedVector3Array v;
	v.resize(s.pos.size() / 3);
	for (int64_t i = 0; i < v.size(); i++) {
		v.set(i, Vector3(s.pos[i * 3], s.pos[i * 3 + 1], s.pos[i * 3 + 2]));
	}
	PackedInt32Array ix;
	ix.resize(s.idx.size());
	memcpy(ix.ptrw(), s.idx.data(), s.idx.size() * sizeof(uint32_t));
	Dictionary out;
	out["vertices"] = v;
	out["indices"] = ix;
	return out;
}

// ---------------------------------------------------------------------------------------------
// helpers

static PackedVector3Array to_v3(const std::vector<float> &p, size_t count) {
	PackedVector3Array v;
	v.resize(count);
	Vector3 *w = v.ptrw();
	for (size_t i = 0; i < count; i++) {
		w[i] = Vector3(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
	}
	return v;
}

static std::vector<float> from_v3(const PackedVector3Array &v) {
	std::vector<float> p(v.size() * 3);
	const Vector3 *r = v.ptr();
	for (int64_t i = 0; i < v.size(); i++) {
		p[i * 3] = r[i].x;
		p[i * 3 + 1] = r[i].y;
		p[i * 3 + 2] = r[i].z;
	}
	return p;
}

static PackedInt32Array to_i32(const std::vector<uint32_t> &ix, size_t count) {
	PackedInt32Array out;
	out.resize(count);
	memcpy(out.ptrw(), ix.data(), count * sizeof(uint32_t));
	return out;
}

// Remove vertices no index references (and reorder for fetch locality).
static void compact(std::vector<float> &pos, std::vector<uint32_t> &idx, size_t &vcount) {
	std::vector<unsigned int> remap(vcount);
	size_t unique = meshopt_optimizeVertexFetchRemap(remap.data(), idx.data(), idx.size(), vcount);
	std::vector<float> np(unique * 3);
	meshopt_remapVertexBuffer(np.data(), pos.data(), vcount, sizeof(float) * 3, remap.data());
	meshopt_remapIndexBuffer(idx.data(), idx.data(), idx.size(), remap.data());
	pos.swap(np);
	vcount = unique;
}

// ---------------------------------------------------------------------------------------------
// meshoptimizer

Dictionary GeomNative::remesh_parts(const Array &parts, int resolution, int options) {
	geom::Soup s = geom::collect(parts);
	Dictionary out;
	size_t vcount = s.pos.size() / 3;
	if (s.idx.empty()) {
		out["vertices"] = PackedVector3Array();
		out["indices"] = PackedInt32Array();
		return out;
	}
	resolution = std::clamp(resolution, 4, 256);
	size_t bound = meshopt_remesh(nullptr, 0, s.idx.data(), s.idx.size(), s.pos.data(), vcount, sizeof(float) * 3, resolution, (unsigned)options);
	std::vector<float> soup(bound * 9);
	size_t tris = meshopt_remesh(soup.data(), bound, s.idx.data(), s.idx.size(), s.pos.data(), vcount, sizeof(float) * 3, resolution, (unsigned)options);
	size_t corners = tris * 3;
	std::vector<unsigned int> remap(corners);
	size_t unique = meshopt_generateVertexRemap(remap.data(), nullptr, corners, soup.data(), corners, sizeof(float) * 3);
	std::vector<float> pos(unique * 3);
	meshopt_remapVertexBuffer(pos.data(), soup.data(), corners, sizeof(float) * 3, remap.data());
	std::vector<uint32_t> idx(corners);
	meshopt_remapIndexBuffer(idx.data(), nullptr, corners, remap.data());
	// meshoptimizer emits counter-clockwise triangles; Godot's front faces wind clockwise.
	for (size_t t = 0; t + 2 < idx.size(); t += 3) {
		std::swap(idx[t + 1], idx[t + 2]);
	}
	out["vertices"] = to_v3(pos, unique);
	out["indices"] = to_i32(idx, idx.size());
	out["source_tris"] = (int64_t)(s.idx.size() / 3);
	return out;
}

Dictionary GeomNative::simplify(const PackedVector3Array &verts, const PackedInt32Array &indices, int target_index_count, float target_error, int options) {
	std::vector<float> pos = from_v3(verts);
	std::vector<uint32_t> dst(indices.size());
	float err = 0.0f;
	size_t n = meshopt_simplify(dst.data(), (const unsigned int *)indices.ptr(), indices.size(), pos.data(), verts.size(), sizeof(float) * 3,
			(size_t)std::max(target_index_count, 3), target_error, (unsigned)options, &err);
	Dictionary out;
	out["indices"] = to_i32(dst, n);
	out["error"] = err;
	out["scale"] = meshopt_simplifyScale(pos.data(), verts.size(), sizeof(float) * 3);
	return out;
}

Dictionary GeomNative::simplify_with_attributes(const PackedVector3Array &verts, const PackedInt32Array &indices, const PackedFloat32Array &attributes, int attribute_count,
		const PackedFloat32Array &weights, int target_index_count, float target_error, int options) {
	std::vector<float> pos = from_v3(verts);
	std::vector<uint32_t> dst(indices.size());
	float err = 0.0f;
	size_t n;
	if (attribute_count > 0 && attributes.size() == verts.size() * attribute_count && weights.size() == attribute_count) {
		n = meshopt_simplifyWithAttributes(dst.data(), (const unsigned int *)indices.ptr(), indices.size(), pos.data(), verts.size(), sizeof(float) * 3,
				attributes.ptr(), sizeof(float) * attribute_count, weights.ptr(), attribute_count, nullptr,
				(size_t)std::max(target_index_count, 3), target_error, (unsigned)options, &err);
	} else {
		n = meshopt_simplify(dst.data(), (const unsigned int *)indices.ptr(), indices.size(), pos.data(), verts.size(), sizeof(float) * 3,
				(size_t)std::max(target_index_count, 3), target_error, (unsigned)options, &err);
	}
	Dictionary out;
	out["indices"] = to_i32(dst, n);
	out["error"] = err;
	out["scale"] = meshopt_simplifyScale(pos.data(), verts.size(), sizeof(float) * 3);
	return out;
}

Dictionary GeomNative::simplify_with_update(const PackedVector3Array &verts, const PackedInt32Array &indices, int target_index_count, float target_error, int options) {
	std::vector<float> pos = from_v3(verts);
	std::vector<uint32_t> idx(indices.size());
	memcpy(idx.data(), indices.ptr(), indices.size() * sizeof(uint32_t));
	float err = 0.0f;
	size_t n = meshopt_simplifyWithUpdate(idx.data(), idx.size(), pos.data(), verts.size(), sizeof(float) * 3, nullptr, 0, nullptr, 0, nullptr,
			(size_t)std::max(target_index_count, 3), target_error, (unsigned)options, &err);
	idx.resize(n);
	size_t vcount = verts.size();
	compact(pos, idx, vcount);
	Dictionary out;
	out["vertices"] = to_v3(pos, vcount);
	out["indices"] = to_i32(idx, idx.size());
	out["error"] = err;
	out["scale"] = meshopt_simplifyScale(pos.data(), vcount, sizeof(float) * 3);
	return out;
}

// ---------------------------------------------------------------------------------------------
// xatlas

Dictionary GeomNative::unwrap(const PackedVector3Array &verts, const PackedVector3Array &normals, const PackedInt32Array &indices, float texels_per_unit, int resolution, int padding) {
	Dictionary out;
	std::vector<float> pos = from_v3(verts);
	std::vector<float> nrm;
	xatlas::Atlas *atlas = xatlas::Create();
	xatlas::MeshDecl decl;
	decl.vertexCount = (uint32_t)verts.size();
	decl.vertexPositionData = pos.data();
	decl.vertexPositionStride = sizeof(float) * 3;
	if (normals.size() == verts.size()) {
		nrm = from_v3(normals);
		decl.vertexNormalData = nrm.data();
		decl.vertexNormalStride = sizeof(float) * 3;
	}
	decl.indexCount = (uint32_t)indices.size();
	decl.indexData = indices.ptr();
	decl.indexFormat = xatlas::IndexFormat::UInt32;
	xatlas::AddMeshError err = xatlas::AddMesh(atlas, decl, 1);
	if (err != xatlas::AddMeshError::Success) {
		xatlas::Destroy(atlas);
		out["error"] = String(xatlas::StringForEnum(err));
		return out;
	}
	xatlas::ChartOptions co;
	xatlas::PackOptions po;
	po.resolution = (uint32_t)std::max(resolution, 0);
	po.texelsPerUnit = texels_per_unit;
	po.padding = (uint32_t)std::max(padding, 0);
	po.bilinear = true;
	po.blockAlign = false;
	xatlas::Generate(atlas, co, po);
	const xatlas::Mesh &m = atlas->meshes[0];
	PackedInt32Array xref;
	PackedVector2Array uvs;
	xref.resize(m.vertexCount);
	uvs.resize(m.vertexCount);
	float w = (float)std::max(atlas->width, 1u);
	float h = (float)std::max(atlas->height, 1u);
	for (uint32_t i = 0; i < m.vertexCount; i++) {
		xref.set(i, (int32_t)m.vertexArray[i].xref);
		uvs.set(i, Vector2(m.vertexArray[i].uv[0] / w, m.vertexArray[i].uv[1] / h));
	}
	PackedInt32Array ix;
	ix.resize(m.indexCount);
	memcpy(ix.ptrw(), m.indexArray, m.indexCount * sizeof(uint32_t));
	out["xref"] = xref;
	out["uvs"] = uvs;
	out["indices"] = ix;
	out["width"] = (int64_t)atlas->width;
	out["height"] = (int64_t)atlas->height;
	out["atlas_count"] = (int64_t)atlas->atlasCount;
	out["charts"] = (int64_t)atlas->chartCount;
	xatlas::Destroy(atlas);
	return out;
}

// ---------------------------------------------------------------------------------------------

PackedVector3Array GeomNative::vertex_normals(const PackedVector3Array &verts, const PackedInt32Array &indices) {
	PackedVector3Array n;
	n.resize(verts.size());
	Vector3 *w = n.ptrw();
	for (int64_t i = 0; i < n.size(); i++) {
		w[i] = Vector3();
	}
	const Vector3 *v = verts.ptr();
	const int32_t *ix = indices.ptr();
	for (int64_t i = 0; i + 2 < indices.size(); i += 3) {
		Vector3 a = v[ix[i]], b = v[ix[i + 1]], c = v[ix[i + 2]];
		Vector3 fn = (c - a).cross(b - a); // Godot front faces wind clockwise
		w[ix[i]] += fn;
		w[ix[i + 1]] += fn;
		w[ix[i + 2]] += fn;
	}
	for (int64_t i = 0; i < n.size(); i++) {
		w[i] = w[i].length_squared() > 0.0f ? w[i].normalized() : Vector3(0, 1, 0);
	}
	return n;
}
