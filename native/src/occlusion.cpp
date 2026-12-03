// Porous-volume occlusion field (impostor_bake). See GeomNative::occlusion_field.

#include "geom_native.h"

#include <godot_cpp/variant/vector3i.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

PackedFloat32Array GeomNative::occlusion_field(const Array &parts, const Vector3 &origin, float size, const Vector3i &dims, const PackedVector3Array &dirs, float extinction) {
	PackedFloat32Array out;
	const int nx = dims.x, ny = dims.y, nz = dims.z;
	if (nx <= 0 || ny <= 0 || nz <= 0 || size <= 0.0f || dirs.is_empty()) {
		return out;
	}
	const size_t sy = nx, sz = (size_t)nx * ny, n = sz * nz;
	std::vector<float> tau(n, 0.0f);
	geom::Soup s = geom::collect(parts);
	const float *p = s.pos.data();
	const float inv = 1.0f / size;
	// Splat: points spread over each triangle (about 4 per voxel face area), area shared among them.
	for (size_t t = 0; t + 2 < s.idx.size(); t += 3) {
		Vector3 a(p[s.idx[t] * 3], p[s.idx[t] * 3 + 1], p[s.idx[t] * 3 + 2]);
		Vector3 b(p[s.idx[t + 1] * 3], p[s.idx[t + 1] * 3 + 1], p[s.idx[t + 1] * 3 + 2]);
		Vector3 c(p[s.idx[t + 2] * 3], p[s.idx[t + 2] * 3 + 1], p[s.idx[t + 2] * 3 + 2]);
		float area = 0.5f * (b - a).cross(c - a).length();
		if (area <= 0.0f) {
			continue;
		}
		int k = std::clamp((int)std::ceil(std::sqrt(area * inv * inv * 4.0f)), 1, 64); // k*k/2 points
		float share = area / (float)(k * (k + 1) / 2);
		for (int i = 0; i < k; i++) {
			for (int j = 0; j < k - i; j++) {
				float u = (i + 1.0f / 3.0f) / k, v = (j + 1.0f / 3.0f) / k;
				Vector3 q = a + (b - a) * u + (c - a) * v;
				int x = (int)std::floor((q.x - origin.x) * inv);
				int y = (int)std::floor((q.y - origin.y) * inv);
				int z = (int)std::floor((q.z - origin.z) * inv);
				if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz) {
					continue;
				}
				tau[x + y * sy + z * sz] += share;
			}
		}
	}
	const float k_tau = 0.5f * extinction * inv * inv;
	for (float &v : tau) {
		v *= k_tau;
	}
	out.resize(n);
	float *o = out.ptrw();
	const int nd = (int)dirs.size();
	const int max_steps = nx + ny + nz;
	for (int z = 0; z < nz; z++) {
		for (int y = 0; y < ny; y++) {
			for (int x = 0; x < nx; x++) {
				float sum = 0.0f;
				for (int d = 0; d < nd; d++) {
					Vector3 dir = dirs[d];
					// march in voxel units from the voxel centre; own voxel counts half
					float px = x + 0.5f, py = y + 0.5f, pz = z + 0.5f;
					float depth = 0.5f * tau[x + y * sy + z * sz];
					for (int step = 0; step < max_steps; step++) {
						px += dir.x;
						py += dir.y;
						pz += dir.z;
						int ix = (int)std::floor(px), iy = (int)std::floor(py), iz = (int)std::floor(pz);
						if (ix < 0 || iy < 0 || iz < 0 || ix >= nx || iy >= ny || iz >= nz) {
							break;
						}
						depth += tau[ix + iy * sy + iz * sz];
						if (depth > 8.0f) {
							break;
						}
					}
					sum += std::exp(-depth);
				}
				o[x + y * sy + z * sz] = sum / nd;
			}
		}
	}
	return out;
}
