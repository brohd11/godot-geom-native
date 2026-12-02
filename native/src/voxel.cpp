// Voxelize + surface nets. Same semantics as proxy_bake/src/voxelize.gd and surface_nets.gd, with
// exact triangle/box overlap (Akenine-Moller SAT) instead of ray columns.

#include "geom_native.h"

#include <godot_cpp/variant/vector3i.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace godot;

namespace {

struct V3 {
	float x, y, z;
};
static inline V3 sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Triangle (already relative to the box centre) vs axis-aligned box with half size h.
static bool tri_box(V3 v0, V3 v1, V3 v2, float h) {
	V3 e0 = sub(v1, v0), e1 = sub(v2, v1), e2 = sub(v0, v2);
	// 9 edge cross-axis tests
	auto axis_test = [&](V3 a) {
		float p0 = dot(v0, a), p1 = dot(v1, a), p2 = dot(v2, a);
		float mn = std::min(p0, std::min(p1, p2)), mx = std::max(p0, std::max(p1, p2));
		float r = h * (std::fabs(a.x) + std::fabs(a.y) + std::fabs(a.z));
		return !(mn > r || mx < -r);
	};
	const V3 ax[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	const V3 es[3] = { e0, e1, e2 };
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			if (!axis_test(cross(ax[i], es[j]))) {
				return false;
			}
		}
	}
	// box face normals
	if (std::min(v0.x, std::min(v1.x, v2.x)) > h || std::max(v0.x, std::max(v1.x, v2.x)) < -h) return false;
	if (std::min(v0.y, std::min(v1.y, v2.y)) > h || std::max(v0.y, std::max(v1.y, v2.y)) < -h) return false;
	if (std::min(v0.z, std::min(v1.z, v2.z)) > h || std::max(v0.z, std::max(v1.z, v2.z)) < -h) return false;
	// triangle plane
	V3 n = cross(e0, e1);
	float d = dot(n, v0);
	float r = h * (std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z));
	return std::fabs(d) <= r;
}

} // namespace

Dictionary GeomNative::voxelize_parts(const Array &parts, float size, int pad, int close) {
	close = std::max(close, 1);
	pad = std::max(pad, close + 2);
	geom::Soup s = geom::collect(parts);
	Dictionary out;
	if (s.idx.empty() || size <= 0.0f) {
		return out;
	}
	Vector3 origin = s.min - Vector3(1, 1, 1) * size * pad;
	Vector3 ext = (s.max - s.min) / size;
	int nx = (int)std::ceil(ext.x) + pad * 2;
	int ny = (int)std::ceil(ext.y) + pad * 2;
	int nz = (int)std::ceil(ext.z) + pad * 2;
	size_t sy = nx, sz = (size_t)nx * ny, n = sz * nz;
	std::vector<uint8_t> surf(n, 0);
	const float h = size * 0.5f * 1.0001f;
	const float *p = s.pos.data();
	for (size_t t = 0; t + 2 < s.idx.size(); t += 3) {
		V3 a = { p[s.idx[t] * 3] - origin.x, p[s.idx[t] * 3 + 1] - origin.y, p[s.idx[t] * 3 + 2] - origin.z };
		V3 b = { p[s.idx[t + 1] * 3] - origin.x, p[s.idx[t + 1] * 3 + 1] - origin.y, p[s.idx[t + 1] * 3 + 2] - origin.z };
		V3 c = { p[s.idx[t + 2] * 3] - origin.x, p[s.idx[t + 2] * 3 + 1] - origin.y, p[s.idx[t + 2] * 3 + 2] - origin.z };
		int x0 = std::max(0, (int)std::floor(std::min(a.x, std::min(b.x, c.x)) / size));
		int y0 = std::max(0, (int)std::floor(std::min(a.y, std::min(b.y, c.y)) / size));
		int z0 = std::max(0, (int)std::floor(std::min(a.z, std::min(b.z, c.z)) / size));
		int x1 = std::min(nx - 1, (int)std::floor(std::max(a.x, std::max(b.x, c.x)) / size));
		int y1 = std::min(ny - 1, (int)std::floor(std::max(a.y, std::max(b.y, c.y)) / size));
		int z1 = std::min(nz - 1, (int)std::floor(std::max(a.z, std::max(b.z, c.z)) / size));
		bool single = (x0 == x1 && y0 == y1 && z0 == z1);
		for (int z = z0; z <= z1; z++) {
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					size_t i = x + y * sy + z * sz;
					if (surf[i]) {
						continue;
					}
					if (!single) {
						V3 cc = { (x + 0.5f) * size, (y + 0.5f) * size, (z + 0.5f) * size };
						if (!tri_box(sub(a, cc), sub(b, cc), sub(c, cc), h)) {
							continue;
						}
					}
					surf[i] = 1;
				}
			}
		}
	}
	int64_t surface_cells = std::count(surf.begin(), surf.end(), (uint8_t)1);

	// dilate `close` times (closes gaps up to about 2 * close voxels: doors, windows, plank gaps)
	std::vector<uint8_t> closed = surf;
	for (int pass = 0; pass < close; pass++) {
		std::vector<uint8_t> src = closed;
		for (int z = 1; z < nz - 1; z++)
			for (int y = 1; y < ny - 1; y++)
				for (int x = 1; x < nx - 1; x++) {
					size_t i = x + y * sy + z * sz;
					if (!src[i] && (src[i - 1] || src[i + 1] || src[i - sy] || src[i + sy] || src[i - sz] || src[i + sz])) {
						closed[i] = 1;
					}
				}
	}
	// exterior flood fill from the border
	std::vector<uint8_t> ext_(n, 0);
	std::vector<size_t> stack;
	auto push = [&](size_t i) {
		if (!closed[i] && !ext_[i]) {
			ext_[i] = 1;
			stack.push_back(i);
		}
	};
	for (int z = 0; z < nz; z++)
		for (int y = 0; y < ny; y++)
			for (int x = 0; x < nx; x++)
				if (x == 0 || y == 0 || z == 0 || x == nx - 1 || y == ny - 1 || z == nz - 1) {
					push(x + y * sy + z * sz);
				}
	while (!stack.empty()) {
		size_t i = stack.back();
		stack.pop_back();
		int x = (int)(i % sy), y = (int)((i / sy) % ny), z = (int)(i / sz);
		if (x > 0) push(i - 1);
		if (x < nx - 1) push(i + 1);
		if (y > 0) push(i - sy);
		if (y < ny - 1) push(i + sy);
		if (z > 0) push(i - sz);
		if (z < nz - 1) push(i + sz);
	}
	// solid = not exterior, eroded by one
	PackedByteArray grid;
	grid.resize(n);
	uint8_t *g = grid.ptrw();
	for (size_t i = 0; i < n; i++) {
		g[i] = ext_[i] ? 0 : 1;
	}
	// erode `close` times: peel solid cells touching the (growing) empty region
	for (int pass = 0; pass < close; pass++) {
		std::vector<uint8_t> src(g, g + n);
		for (int z = 1; z < nz - 1; z++)
			for (int y = 1; y < ny - 1; y++)
				for (int x = 1; x < nx - 1; x++) {
					size_t i = x + y * sy + z * sz;
					if (src[i] && (!src[i - 1] || !src[i + 1] || !src[i - sy] || !src[i + sy] || !src[i - sz] || !src[i + sz])) {
						g[i] = 0;
					}
				}
	}
	out["grid"] = grid;
	out["dims"] = Vector3i(nx, ny, nz);
	out["origin"] = origin;
	out["size"] = size;
	out["surface_cells"] = surface_cells;
	out["source_tris"] = (int64_t)(s.idx.size() / 3);
	return out;
}

Dictionary GeomNative::surface_nets(const PackedByteArray &grid, const Vector3i &dims, const Vector3 &origin, float size, int smooth_passes) {
	Dictionary out;
	const uint8_t *g = grid.ptr();
	const int nx = dims.x, ny = dims.y, nz = dims.z;
	const size_t sy = nx, sz = (size_t)nx * ny;
	const int cx = nx - 1, cy = ny - 1;
	const size_t csy = cx, csz = (size_t)cx * cy;
	std::unordered_map<size_t, int32_t> vmap;
	std::vector<Vector3> verts, centers;
	std::vector<int32_t> quads;
	for (int z = 1; z < nz - 1; z++)
		for (int y = 1; y < ny - 1; y++)
			for (int x = 1; x < nx - 1; x++) {
				size_t i = x + y * sy + z * sz;
				uint8_t a = g[i];
				for (int axis = 0; axis < 3; axis++) {
					size_t j = i + (axis == 0 ? 1 : (axis == 1 ? sy : sz));
					if (a == g[j]) {
						continue;
					}
					int u = (axis + 1) % 3, v = (axis + 2) % 3;
					int base[3] = { x, y, z };
					int cubes[4][3];
					for (int k = 0; k < 4; k++) {
						cubes[k][0] = base[0];
						cubes[k][1] = base[1];
						cubes[k][2] = base[2];
					}
					cubes[0][u] -= 1;
					cubes[0][v] -= 1; // base + du + dv
					cubes[1][v] -= 1; // base + dv
					cubes[3][u] -= 1; // base + du
					int32_t ids[4];
					for (int k = 0; k < 4; k++) {
						size_t ci = cubes[k][0] + cubes[k][1] * csy + cubes[k][2] * csz;
						auto it = vmap.find(ci);
						if (it == vmap.end()) {
							Vector3 pnt = origin + Vector3(cubes[k][0] + 1, cubes[k][1] + 1, cubes[k][2] + 1) * size;
							it = vmap.emplace(ci, (int32_t)verts.size()).first;
							verts.push_back(pnt);
							centers.push_back(pnt);
						}
						ids[k] = it->second;
					}
					float outward = a ? 1.0f : -1.0f;
					Vector3 nrm = (verts[ids[1]] - verts[ids[0]]).cross(verts[ids[2]] - verts[ids[0]]);
					if (nrm[axis] * outward > 0.0f) { // Godot front faces wind clockwise
						std::swap(ids[1], ids[3]);
					}
					quads.insert(quads.end(), ids, ids + 4);
				}
			}
	if (quads.empty()) {
		return out;
	}
	// clamped Laplacian smoothing over quad edges
	std::vector<std::vector<int32_t>> nb(verts.size());
	for (size_t q = 0; q < quads.size(); q += 4) {
		for (int e = 0; e < 4; e++) {
			int32_t p0 = quads[q + e], p1 = quads[q + (e + 1) % 4];
			if (std::find(nb[p0].begin(), nb[p0].end(), p1) == nb[p0].end()) {
				nb[p0].push_back(p1);
				nb[p1].push_back(p0);
			}
		}
	}
	Vector3 half = Vector3(1, 1, 1) * size * 0.5f;
	for (int pass = 0; pass < smooth_passes; pass++) {
		std::vector<Vector3> nv = verts;
		for (size_t k = 0; k < verts.size(); k++) {
			if (nb[k].empty()) continue;
			Vector3 s;
			for (int32_t m : nb[k]) s += verts[m];
			s /= (float)nb[k].size();
			nv[k] = s.clamp(centers[k] - half, centers[k] + half);
		}
		verts.swap(nv);
	}
	PackedInt32Array idx;
	idx.resize(quads.size() / 4 * 6);
	int32_t *w = idx.ptrw();
	size_t t = 0;
	for (size_t q = 0; q < quads.size(); q += 4) {
		int32_t q0 = quads[q], q1 = quads[q + 1], q2 = quads[q + 2], q3 = quads[q + 3];
		if (verts[q0].distance_squared_to(verts[q2]) <= verts[q1].distance_squared_to(verts[q3])) {
			w[t++] = q0; w[t++] = q1; w[t++] = q2;
			w[t++] = q0; w[t++] = q2; w[t++] = q3;
		} else {
			w[t++] = q0; w[t++] = q1; w[t++] = q3;
			w[t++] = q1; w[t++] = q2; w[t++] = q3;
		}
	}
	PackedVector3Array pv;
	pv.resize(verts.size());
	memcpy(pv.ptrw(), verts.data(), verts.size() * sizeof(Vector3));
	out["vertices"] = pv;
	out["indices"] = idx;
	return out;
}
