// Port of proxy_bake/src/project.gd: rasterize the proxy in atlas space and gather albedo and
// world normals from the captured views (depth-tested, facing^4 weighted), then pad seams.

#include "geom_native.h"

#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/transform3d.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {

void dilate(std::vector<uint8_t> &data, std::vector<uint8_t> valid, int atlas, int passes, const uint8_t fill[3]) {
	for (int p = 0; p < passes; p++) {
		std::vector<uint8_t> nv = valid;
		bool changed = false;
		for (int y = 0; y < atlas; y++)
			for (int x = 0; x < atlas; x++) {
				int i = x + y * atlas;
				if (valid[i]) continue;
				int r = 0, g = 0, b = 0, k = 0;
				const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; d++) {
					int nx = x + dx[d], ny = y + dy[d];
					if (nx < 0 || ny < 0 || nx >= atlas || ny >= atlas) continue;
					int j = nx + ny * atlas;
					if (valid[j]) {
						r += data[j * 3];
						g += data[j * 3 + 1];
						b += data[j * 3 + 2];
						k++;
					}
				}
				if (k) {
					data[i * 3] = r / k;
					data[i * 3 + 1] = g / k;
					data[i * 3 + 2] = b / k;
					nv[i] = 1;
					changed = true;
				}
			}
		valid.swap(nv);
		if (!changed) break;
	}
	for (size_t i = 0; i < valid.size(); i++) {
		if (!valid[i]) {
			data[i * 3] = fill[0];
			data[i * 3 + 1] = fill[1];
			data[i * 3 + 2] = fill[2];
		}
	}
}

struct View {
	Transform3D inv;
	Vector3 fwd;
	const uint8_t *albedo, *normal, *depth;
	PackedByteArray a, n, d; // keep alive
};

} // namespace

Dictionary GeomNative::project(const Dictionary &mesh, const Dictionary &cap, int atlas, float depth_tol) {
	PackedVector3Array verts = mesh["vertices"];
	PackedVector3Array norms = mesh["normals"];
	PackedFloat32Array tans = mesh["tangents"];
	PackedVector2Array uvs = mesh["uvs"];
	PackedInt32Array idx = mesh["indices"];
	Array views_in = cap["views"];
	const int size = cap["size"];
	const float ortho = cap["ortho"];
	const float near_d = cap["near"];
	const float far_d = cap["far"];

	std::vector<View> views(views_in.size());
	for (int64_t i = 0; i < views_in.size(); i++) {
		Dictionary v = views_in[i];
		Basis b = v["basis"];
		Vector3 o = v["origin"];
		views[i].inv = Transform3D(b, o).affine_inverse();
		views[i].fwd = -b.get_column(2);
		views[i].a = v["albedo"];
		views[i].n = v["normal"];
		views[i].d = v["depth"];
		views[i].albedo = views[i].a.ptr();
		views[i].normal = views[i].n.ptr();
		views[i].depth = views[i].d.ptr();
	}

	const int n_tex = atlas * atlas;
	std::vector<float> col(n_tex * 3, 0.0f), nrm(n_tex * 3, 0.0f), wsum(n_tex, 0.0f);
	std::vector<uint8_t> covered(n_tex, 0);
	std::vector<Vector3> tn(n_tex), tt(n_tex), tb(n_tex);
	const Vector3 *V = verts.ptr();
	const Vector3 *N = norms.ptr();
	const float *T = tans.ptr();
	const Vector2 *UV = uvs.ptr();
	const int32_t *I = idx.ptr();

	for (int64_t t = 0; t + 2 < idx.size(); t += 3) {
		int i0 = I[t], i1 = I[t + 1], i2 = I[t + 2];
		Vector2 a = UV[i0] * atlas, b = UV[i1] * atlas, c = UV[i2] * atlas;
		float area = (b - a).cross(c - a);
		if (std::fabs(area) < 1e-9f) continue;
		int lox = std::clamp((int)std::floor(std::min(a.x, std::min(b.x, c.x))), 0, atlas - 1);
		int loy = std::clamp((int)std::floor(std::min(a.y, std::min(b.y, c.y))), 0, atlas - 1);
		int hix = std::clamp((int)std::ceil(std::max(a.x, std::max(b.x, c.x))), 0, atlas - 1);
		int hiy = std::clamp((int)std::ceil(std::max(a.y, std::max(b.y, c.y))), 0, atlas - 1);
		Vector3 t0(T[i0 * 4], T[i0 * 4 + 1], T[i0 * 4 + 2]);
		Vector3 t1(T[i1 * 4], T[i1 * 4 + 1], T[i1 * 4 + 2]);
		Vector3 t2(T[i2 * 4], T[i2 * 4 + 1], T[i2 * 4 + 2]);
		float tsign = T[i0 * 4 + 3];
		for (int py = loy; py <= hiy; py++)
			for (int px = lox; px <= hix; px++) {
				Vector2 p(px + 0.5f, py + 0.5f);
				float w0 = (b - p).cross(c - p) / area;
				float w1 = (c - p).cross(a - p) / area;
				float w2 = 1.0f - w0 - w1;
				if (w0 < -0.01f || w1 < -0.01f || w2 < -0.01f) continue;
				int ti = px + py * atlas;
				if (covered[ti]) continue;
				covered[ti] = 1;
				Vector3 pos = V[i0] * w0 + V[i1] * w1 + V[i2] * w2;
				Vector3 n = (N[i0] * w0 + N[i1] * w1 + N[i2] * w2).normalized();
				Vector3 tg = t0 * w0 + t1 * w1 + t2 * w2;
				tg = (tg - n * n.dot(tg)).normalized();
				tn[ti] = n;
				tt[ti] = tg;
				tb[ti] = n.cross(tg) * tsign;
				for (const View &v : views) {
					float facing = -n.dot(v.fwd);
					if (facing <= 0.1f) continue;
					Vector3 l = v.inv.xform(pos);
					int sx = (int)((l.x / ortho + 0.5f) * size);
					int sy = (int)((0.5f - l.y / ortho) * size);
					if (sx < 0 || sy < 0 || sx >= size || sy >= size) continue;
					int o = (sx + sy * size) * 4;
					if (v.depth[o + 3] == 0) continue;
					float dd = near_d + (v.depth[o] + v.depth[o + 1] / 255.0f) / 255.0f * (far_d - near_d);
					if (std::fabs(-l.z - dd) > depth_tol) continue;
					float w = facing * facing * facing * facing;
					col[ti * 3] += v.albedo[o] * w;
					col[ti * 3 + 1] += v.albedo[o + 1] * w;
					col[ti * 3 + 2] += v.albedo[o + 2] * w;
					nrm[ti * 3] += (v.normal[o] / 127.5f - 1.0f) * w;
					nrm[ti * 3 + 1] += (v.normal[o + 1] / 127.5f - 1.0f) * w;
					nrm[ti * 3 + 2] += (v.normal[o + 2] / 127.5f - 1.0f) * w;
					wsum[ti] += w;
				}
			}
	}

	std::vector<uint8_t> alb(n_tex * 3, 0), nb(n_tex * 3, 0), valid(n_tex, 0);
	int64_t seen = 0;
	for (int ti = 0; ti < n_tex; ti++) {
		if (wsum[ti] <= 0.0f) continue;
		seen++;
		valid[ti] = 1;
		float w = wsum[ti];
		for (int k = 0; k < 3; k++) {
			alb[ti * 3 + k] = (uint8_t)std::clamp((int)(col[ti * 3 + k] / w), 0, 255);
		}
		Vector3 wn = Vector3(nrm[ti * 3], nrm[ti * 3 + 1], nrm[ti * 3 + 2]).normalized();
		Vector3 ts(wn.dot(tt[ti]), wn.dot(tb[ti]), wn.dot(tn[ti]));
		if (ts.z < 0.0f) ts = Vector3(0, 0, 1);
		ts = ts.normalized();
		nb[ti * 3] = (uint8_t)std::clamp((int)((ts.x * 0.5f + 0.5f) * 255.0f), 0, 255);
		nb[ti * 3 + 1] = (uint8_t)std::clamp((int)((ts.y * 0.5f + 0.5f) * 255.0f), 0, 255);
		nb[ti * 3 + 2] = (uint8_t)std::clamp((int)((ts.z * 0.5f + 0.5f) * 255.0f), 0, 255);
	}
	const uint8_t gray[3] = { 128, 128, 128 }, flat[3] = { 128, 128, 255 };
	dilate(alb, valid, atlas, 8, gray);
	dilate(nb, valid, atlas, 8, flat);

	PackedByteArray alb_out, nrm_out;
	alb_out.resize(alb.size());
	nrm_out.resize(nb.size());
	memcpy(alb_out.ptrw(), alb.data(), alb.size());
	memcpy(nrm_out.ptrw(), nb.data(), nb.size());
	Dictionary out;
	out["albedo"] = alb_out;
	out["normal"] = nrm_out;
	out["seen"] = seen;
	out["covered"] = (int64_t)std::count(covered.begin(), covered.end(), (uint8_t)1);
	return out;
}
