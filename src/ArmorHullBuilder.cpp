// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "ArmorHullBuilder.h"
#include "Settings.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace NoHairClipBack
{
	namespace
	{
		RE::NiPoint3 SafeNormalize(const RE::NiPoint3& a_v, const RE::NiPoint3& a_fallback = RE::NiPoint3(0.0f, 0.0f, 1.0f)) noexcept
		{
			const float lenSq = a_v.SqrLength();
			if (lenSq > 1e-10f) {
				return a_v * (1.0f / std::sqrt(lenSq));
			}
			return a_fallback;
		}

		RE::NiPoint3 ClosestPointOnSegment(
			const RE::NiPoint3& a_p,
			const RE::NiPoint3& a_a,
			const RE::NiPoint3& a_b) noexcept
		{
			const RE::NiPoint3 ab = a_b - a_a;
			const float        lenSq = ab.SqrLength();
			if (lenSq <= 1e-10f) {
				return a_a;
			}
			const float t = std::clamp((a_p - a_a).Dot(ab) / lenSq, 0.0f, 1.0f);
			return a_a + ab * t;
		}

		// Ericson's ClosestPtPointTriangle returning closest point + Voronoi feature pseudonormal
		void ClosestPointAndNormalOnTriangle(
			const RE::NiPoint3& a_p,
			const CompiledTri&  a_tri,
			RE::NiPoint3&       a_outClosest,
			RE::NiPoint3&       a_outNormal) noexcept
		{
			const RE::NiPoint3& a = a_tri.v0;
			const RE::NiPoint3& b = a_tri.v1;
			const RE::NiPoint3& c = a_tri.v2;

			const RE::NiPoint3 ab = b - a;
			const RE::NiPoint3 ac = c - a;
			const RE::NiPoint3 ap = a_p - a;

			const float d1 = ab.Dot(ap);
			const float d2 = ac.Dot(ap);
			if (d1 <= 0.0f && d2 <= 0.0f) {
				a_outClosest = a;
				a_outNormal = a_tri.vNorm0;
				return;
			}

			const RE::NiPoint3 bp = a_p - b;
			const float        d3 = ab.Dot(bp);
			const float        d4 = ac.Dot(bp);
			if (d3 >= 0.0f && d4 <= d3) {
				a_outClosest = b;
				a_outNormal = a_tri.vNorm1;
				return;
			}

			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
				const float v = d1 / (d1 - d3);
				a_outClosest = a + ab * v;
				a_outNormal = a_tri.eNorm01;
				return;
			}

			const RE::NiPoint3 cp = a_p - c;
			const float        d5 = ab.Dot(cp);
			const float        d6 = ac.Dot(cp);
			if (d6 >= 0.0f && d5 <= d6) {
				a_outClosest = c;
				a_outNormal = a_tri.vNorm2;
				return;
			}

			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
				const float w = d2 / (d2 - d6);
				a_outClosest = a + ac * w;
				a_outNormal = a_tri.eNorm20;
				return;
			}

			const float va = d3 * d6 - d5 * d4;
			if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
				const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
				a_outClosest = b + (c - b) * w;
				a_outNormal = a_tri.eNorm12;
				return;
			}

			const float denom = 1.0f / (va + vb + vc);
			const float v = vb * denom;
			const float w = vc * denom;
			a_outClosest = a + ab * v + ac * w;
			a_outNormal = a_tri.faceNormal;
		}

		bool RayIntersectsAABB(
			const MeshUtils::AABB& a_box,
			const RE::NiPoint3&    a_origin,
			const RE::NiPoint3&    a_invDir,
			float                  a_tMax,
			float&                 a_outTEnter) noexcept
		{
			const float tx1 = (a_box.min.x - a_origin.x) * a_invDir.x;
			const float tx2 = (a_box.max.x - a_origin.x) * a_invDir.x;
			float       tmin = (std::min)(tx1, tx2);
			float       tmax = (std::max)(tx1, tx2);

			const float ty1 = (a_box.min.y - a_origin.y) * a_invDir.y;
			const float ty2 = (a_box.max.y - a_origin.y) * a_invDir.y;
			tmin = (std::max)(tmin, (std::min)(ty1, ty2));
			tmax = (std::min)(tmax, (std::max)(ty1, ty2));

			const float tz1 = (a_box.min.z - a_origin.z) * a_invDir.z;
			const float tz2 = (a_box.max.z - a_origin.z) * a_invDir.z;
			tmin = (std::max)(tmin, (std::min)(tz1, tz2));
			tmax = (std::min)(tmax, (std::max)(tz1, tz2));

			if (tmax >= (std::max)(tmin, 0.0f) && tmin <= a_tMax) {
				a_outTEnter = tmin;
				return true;
			}
			return false;
		}

		bool RayIntersectsTriangle(
			const RE::NiPoint3& a_origin,
			const RE::NiPoint3& a_dir,
			const CompiledTri&  a_tri,
			float               a_tMax,
			float&              a_outT) noexcept
		{
			const RE::NiPoint3 e1 = a_tri.v1 - a_tri.v0;
			const RE::NiPoint3 e2 = a_tri.v2 - a_tri.v0;
			const RE::NiPoint3 pvec = a_dir.Cross(e2);
			const float        det = e1.Dot(pvec);
			if (std::abs(det) < 1e-8f) {
				return false;
			}
			const float        invDet = 1.0f / det;
			const RE::NiPoint3 tvec = a_origin - a_tri.v0;
			const float        u = tvec.Dot(pvec) * invDet;
			if (u < -1e-4f || u > 1.0001f) {
				return false;
			}
			const RE::NiPoint3 qvec = tvec.Cross(e1);
			const float        v = a_dir.Dot(qvec) * invDet;
			if (v < -1e-4f || u + v > 1.0001f) {
				return false;
			}
			const float t = e2.Dot(qvec) * invDet;
			if (t >= 1e-4f && t <= a_tMax) {
				a_outT = t;
				return true;
			}
			return false;
		}

		struct CellKey
		{
			std::int32_t x{ 0 };
			std::int32_t y{ 0 };
			std::int32_t z{ 0 };
			bool operator==(const CellKey&) const noexcept = default;
		};

		struct CellKeyHash
		{
			std::size_t operator()(const CellKey& a_k) const noexcept
			{
				const std::uint64_t ux = static_cast<std::uint32_t>(a_k.x);
				const std::uint64_t uy = static_cast<std::uint32_t>(a_k.y);
				const std::uint64_t uz = static_cast<std::uint32_t>(a_k.z);
				return std::hash<std::uint64_t>{}((ux * 73856093ull) ^ (uy * 19349663ull) ^ (uz * 83492791ull));
			}
		};

		struct TriIndices
		{
			std::uint32_t i0{ 0 };
			std::uint32_t i1{ 0 };
			std::uint32_t i2{ 0 };
		};

		void VoxelClusterMesh(
			const std::vector<BoneLocalTriangle>&                 a_rawTris,
			float                                                 a_cellSize,
			std::vector<RE::NiPoint3>&                            a_outVerts,
			std::vector<TriIndices>&                              a_outTris,
			std::unordered_map<CellKey, std::uint32_t, CellKeyHash>& a_outCellToVert)
		{
			a_outVerts.clear();
			a_outTris.clear();
			a_outCellToVert.clear();

			struct CellAccum
			{
				RE::NiPoint3  sum{ 0.0f, 0.0f, 0.0f };
				std::uint32_t count{ 0 };
				std::uint32_t vertIdx{ 0 };
			};

			const float                                         invCell = 1.0f / (std::max)(a_cellSize, 1e-3f);
			std::unordered_map<CellKey, CellAccum, CellKeyHash> cells;
			cells.reserve(a_rawTris.size());

			const auto quantize = [invCell](const RE::NiPoint3& a_p) -> CellKey {
				return CellKey{
					static_cast<std::int32_t>(std::floor(a_p.x * invCell)),
					static_cast<std::int32_t>(std::floor(a_p.y * invCell)),
					static_cast<std::int32_t>(std::floor(a_p.z * invCell))
				};
			};

			for (const auto& tri : a_rawTris) {
				const std::array<RE::NiPoint3, 3> pts{ tri.v0, tri.v1, tri.v2 };
				for (const auto& p : pts) {
					auto& acc = cells[quantize(p)];
					acc.sum += p;
					++acc.count;
				}
			}

			a_outVerts.reserve(cells.size());
			a_outCellToVert.reserve(cells.size());
			for (auto& [key, acc] : cells) {
				acc.vertIdx = static_cast<std::uint32_t>(a_outVerts.size());
				a_outVerts.push_back(acc.sum * (1.0f / static_cast<float>(acc.count)));
				a_outCellToVert.emplace(key, acc.vertIdx);
			}

			struct TriKey
			{
				std::uint32_t a{ 0 }, b{ 0 }, c{ 0 };
				bool operator==(const TriKey&) const noexcept = default;
			};
			struct TriKeyHash
			{
				std::size_t operator()(const TriKey& a_k) const noexcept
				{
					return std::hash<std::uint64_t>{}(
						(static_cast<std::uint64_t>(a_k.a) << 40) ^
						(static_cast<std::uint64_t>(a_k.b) << 20) ^
						static_cast<std::uint64_t>(a_k.c));
				}
			};

			std::unordered_map<TriKey, bool, TriKeyHash> seenTris;
			seenTris.reserve(a_rawTris.size());
			a_outTris.reserve(a_rawTris.size());

			for (const auto& tri : a_rawTris) {
				const std::uint32_t i0 = cells[quantize(tri.v0)].vertIdx;
				const std::uint32_t i1 = cells[quantize(tri.v1)].vertIdx;
				const std::uint32_t i2 = cells[quantize(tri.v2)].vertIdx;
				if (i0 == i1 || i1 == i2 || i2 == i0) {
					continue;
				}
				const RE::NiPoint3& p0 = a_outVerts[i0];
				const RE::NiPoint3& p1 = a_outVerts[i1];
				const RE::NiPoint3& p2 = a_outVerts[i2];
				if ((p1 - p0).Cross(p2 - p0).SqrLength() < 1e-8f) {
					continue;
				}
				std::array<std::uint32_t, 3> sorted{ i0, i1, i2 };
				std::sort(sorted.begin(), sorted.end());
				const TriKey key{ sorted[0], sorted[1], sorted[2] };
				if (!seenTris.emplace(key, true).second) {
					continue;
				}
				a_outTris.push_back(TriIndices{ i0, i1, i2 });
			}
		}

		CoreCapsule FitInteriorCoreCapsule(
			const std::vector<RE::NiPoint3>& a_verts,
			const std::vector<TriIndices>&   a_tris) noexcept
		{
			CoreCapsule cap;
			if (a_tris.size() < 32) {
				return cap;
			}

			std::vector<RE::NiPoint3> centroids;
			centroids.reserve(a_tris.size());
			for (const auto& t : a_tris) {
				centroids.push_back((a_verts[t.i0] + a_verts[t.i1] + a_verts[t.i2]) * (1.0f / 3.0f));
			}

			std::vector<float> vals(centroids.size());
			auto               computeQuantiles = [&](int a_axis, float& a_q15, float& a_q25, float& a_q50, float& a_q75, float& a_q85) {
				for (std::size_t i = 0; i < centroids.size(); ++i) {
					vals[i] = centroids[i][a_axis];
				}
				const std::size_t n = vals.size();
				auto              nth = [&](std::size_t a_pct) -> float {
					const std::size_t idx = (std::min)(n - 1, (n * a_pct) / 100);
					std::nth_element(vals.begin(), vals.begin() + idx, vals.end());
					return vals[idx];
				};
				a_q15 = nth(15);
				a_q25 = nth(25);
				a_q50 = nth(50);
				a_q75 = nth(75);
				a_q85 = nth(85);
			};

			RE::NiPoint3 q15, q25, q50, q75, q85;
			computeQuantiles(0, q15.x, q25.x, q50.x, q75.x, q85.x);
			computeQuantiles(1, q15.y, q25.y, q50.y, q75.y, q85.y);
			computeQuantiles(2, q15.z, q25.z, q50.z, q75.z, q85.z);

			const RE::NiPoint3 iqr = q75 - q25;
			if ((std::min)({ iqr.x, iqr.y, iqr.z }) < 2.5f) {
				return cap;
			}

			const RE::NiPoint3 span85_15 = q85 - q15;
			int                longAxis = 0;
			if (span85_15.y >= span85_15.x && span85_15.y >= span85_15.z) {
				longAxis = 1;
			} else if (span85_15.z >= span85_15.x && span85_15.z >= span85_15.y) {
				longAxis = 2;
			}
			const int cAxis1 = (longAxis + 1) % 3;
			const int cAxis2 = (longAxis + 2) % 3;

			RE::NiPoint3 a = q50;
			RE::NiPoint3 b = q50;
			a[longAxis] = q25[longAxis];
			b[longAxis] = q75[longAxis];

			std::vector<float>              radialDists;
			std::array<std::size_t, 4>      quadCounts{ 0, 0, 0, 0 };
			radialDists.reserve(centroids.size());

			const float minLong = a[longAxis] - 1.0f;
			const float maxLong = b[longAxis] + 1.0f;
			for (const auto& c : centroids) {
				if (c[longAxis] < minLong || c[longAxis] > maxLong) {
					continue;
				}
				const RE::NiPoint3 qAxis = ClosestPointOnSegment(c, a, b);
				const RE::NiPoint3 v = c - qAxis;
				radialDists.push_back(v.Length());
				const std::size_t qIdx = (v[cAxis1] >= 0.0f ? 1u : 0u) | (v[cAxis2] >= 0.0f ? 2u : 0u);
				++quadCounts[qIdx];
			}

			if (radialDists.size() < 16) {
				return cap;
			}
			const std::size_t minQuadCount = (std::max)(std::size_t{ 2 }, radialDists.size() / 16);
			for (const auto qc : quadCounts) {
				if (qc < minQuadCount) {
					// Open shell (pauldron, collar, cape, front-only plate) — do not fit an interior capsule
					return cap;
				}
			}

			const std::size_t idx10 = (radialDists.size() * 10) / 100;
			std::nth_element(radialDists.begin(), radialDists.begin() + idx10, radialDists.end());
			const float r10 = radialDists[idx10];

			const std::size_t idx25 = (radialDists.size() * 25) / 100;
			std::nth_element(radialDists.begin(), radialDists.begin() + idx25, radialDists.end());
			const float r25 = radialDists[idx25];

			const float radius = (std::min)(0.75f * r25, 0.90f * r10);
			if (radius < 1.0f) {
				return cap;
			}

			const float inset = (std::min)(0.5f * radius, 0.25f * (b[longAxis] - a[longAxis]));
			a[longAxis] += inset;
			b[longAxis] -= inset;

			cap.valid = true;
			cap.radius = radius;
			cap.a = a;
			cap.b = b;
			return cap;
		}

		void BuildBVHRecursive(
			std::vector<CompiledTri>&  a_tris,
			std::vector<HullBVHNode>&  a_nodes,
			std::uint32_t              a_nodeIdx,
			std::uint32_t              a_start,
			std::uint32_t              a_count)
		{
			HullBVHNode& node = a_nodes[a_nodeIdx];
			node.bounds = MeshUtils::AABB{};
			MeshUtils::AABB centroidBounds;
			for (std::uint32_t i = a_start; i < a_start + a_count; ++i) {
				node.bounds.Expand(a_tris[i].bounds);
				centroidBounds.Expand(a_tris[i].centroid);
			}

			if (a_count <= 4) {
				node.leftFirst = a_start;
				node.triCount = a_count;
				return;
			}

			const RE::NiPoint3 cExt = centroidBounds.max - centroidBounds.min;
			int                axis = 0;
			if (cExt.y >= cExt.x && cExt.y >= cExt.z) {
				axis = 1;
			} else if (cExt.z >= cExt.x && cExt.z >= cExt.y) {
				axis = 2;
			}

			if (cExt[axis] < 1e-4f) {
				node.leftFirst = a_start;
				node.triCount = a_count;
				return;
			}

			const std::uint32_t mid = a_start + a_count / 2;
			std::nth_element(
				a_tris.begin() + a_start,
				a_tris.begin() + mid,
				a_tris.begin() + a_start + a_count,
				[axis](const CompiledTri& a_l, const CompiledTri& a_r) {
					return a_l.centroid[axis] < a_r.centroid[axis];
				});

			const std::uint32_t leftIdx = static_cast<std::uint32_t>(a_nodes.size());
			a_nodes.emplace_back();
			a_nodes.emplace_back();

			a_nodes[a_nodeIdx].leftFirst = leftIdx;
			a_nodes[a_nodeIdx].triCount = 0;

			BuildBVHRecursive(a_tris, a_nodes, leftIdx, a_start, mid - a_start);
			BuildBVHRecursive(a_tris, a_nodes, leftIdx + 1, mid, a_start + a_count - mid);
		}
	}

	bool CompiledBoneHull::QueryPenetration(
		const RE::NiPoint3& a_pLocal,
		float               a_probeRadius,
		RE::NiPoint3&       a_outPushLocal,
		float&              a_outPenDepth) const noexcept
	{
		a_outPushLocal = RE::NiPoint3(0.0f, 0.0f, 0.0f);
		a_outPenDepth = 0.0f;

		if (tris.empty() || bvhNodes.empty()) {
			return false;
		}

		if (localBounds.DistSqToPoint(a_pLocal) > a_probeRadius * a_probeRadius) {
			return false;
		}

		constexpr float kInsideCaptureDepth = 1.75f;
		constexpr float kInsideBackfaceCos = -0.55f;

		// 1. Check strictly interior core capsule first for deep torso-cavity penetrations
		bool         inCore = false;
		RE::NiPoint3 coreDir(0.0f, 0.0f, 1.0f);
		float        corePen = 0.0f;
		if (coreCapsule.valid) {
			const RE::NiPoint3 qAxis = ClosestPointOnSegment(a_pLocal, coreCapsule.a, coreCapsule.b);
			const RE::NiPoint3 delta = a_pLocal - qAxis;
			const float        dAxis = delta.Length();
			if (dAxis < coreCapsule.radius) {
				inCore = true;
				coreDir = SafeNormalize(delta, RE::NiPoint3(0.0f, 1.0f, 0.0f));
				corePen = (coreCapsule.radius + a_probeRadius) - dAxis;
			}
		}

		// 2. Tight BVH closest-point query
		const bool  insideLocalAABB = localBounds.Contains(a_pLocal);
		const float maxSearchDist = inCore
			? (corePen + 6.0f)
			: (insideLocalAABB ? (std::max)(a_probeRadius, kInsideCaptureDepth) : a_probeRadius);
		float       bestDistSq = maxSearchDist * maxSearchDist;
		RE::NiPoint3 bestClosest;
		RE::NiPoint3 bestNormal;
		RE::NiPoint3 bestFaceNormal;
		bool         foundSurface = false;

		std::array<std::uint32_t, 64> stack{};
		int                           sp = 0;
		stack[sp++] = 0;

		while (sp > 0) {
			const auto& node = bvhNodes[stack[--sp]];
			if (node.bounds.DistSqToPoint(a_pLocal) >= bestDistSq) {
				continue;
			}
			if (node.triCount > 0) {
				for (std::uint32_t i = 0; i < node.triCount; ++i) {
					const auto& tri = tris[node.leftFirst + i];
					if (tri.bounds.DistSqToPoint(a_pLocal) >= bestDistSq) {
						continue;
					}
					RE::NiPoint3 q;
					RE::NiPoint3 n;
					ClosestPointAndNormalOnTriangle(a_pLocal, tri, q, n);
					const float dSq = (a_pLocal - q).SqrLength();
					if (dSq < bestDistSq) {
						bestDistSq = dSq;
						bestClosest = q;
						bestNormal = n;
						bestFaceNormal = tri.faceNormal;
						foundSurface = true;
					}
				}
			} else {
				const std::uint32_t left = node.leftFirst;
				const std::uint32_t right = left + 1;
				const float         dL = bvhNodes[left].bounds.DistSqToPoint(a_pLocal);
				const float         dR = bvhNodes[right].bounds.DistSqToPoint(a_pLocal);
				if (dL < dR) {
					if (dR < bestDistSq && sp < 63) {
						stack[sp++] = right;
					}
					if (dL < bestDistSq && sp < 63) {
						stack[sp++] = left;
					}
				} else {
					if (dL < bestDistSq && sp < 63) {
						stack[sp++] = left;
					}
					if (dR < bestDistSq && sp < 63) {
						stack[sp++] = right;
					}
				}
			}
		}

		if (inCore) {
			if (foundSurface && bestNormal.Dot(coreDir) > 0.2f) {
				const float signedDist = (a_pLocal - bestClosest).Dot(bestNormal);
				const float surfPen = a_probeRadius - signedDist;
				if (surfPen > corePen) {
					a_outPenDepth = surfPen;
					a_outPushLocal = bestNormal * surfPen;
					return true;
				}
			}
			a_outPenDepth = corePen;
			a_outPushLocal = coreDir * corePen;
			return true;
		}

		if (!foundSurface) {
			return false;
		}

		const RE::NiPoint3 diff = a_pLocal - bestClosest;
		const float        dist = std::sqrt(bestDistSq);
		const float        signedDist = diff.Dot(bestNormal);
		const float        faceSigned = diff.Dot(bestFaceNormal);

		if (dist < a_probeRadius) {
			if (signedDist >= 0.0f && dist > 1e-5f) {
				const float pen = a_probeRadius - dist;
				a_outPenDepth = pen;
				a_outPushLocal = diff * (pen / dist);
				return true;
			}
			const float pen = (std::min)(a_probeRadius - signedDist, a_probeRadius + dist);
			a_outPenDepth = pen;
			a_outPushLocal = bestNormal * pen;
			return true;
		}

		if (insideLocalAABB && faceSigned < kInsideBackfaceCos * dist && signedDist < -0.05f) {
			const RE::NiPoint3 pushDir = SafeNormalize(bestNormal + bestFaceNormal, bestFaceNormal);
			const float        pen = a_probeRadius - faceSigned;
			a_outPenDepth = pen;
			a_outPushLocal = pushDir * pen;
			return true;
		}

		return false;
	}

	bool CompiledBoneHull::RaycastSegment(
		const RE::NiPoint3& a_p0Local,
		const RE::NiPoint3& a_p1Local,
		float&              a_outT,
		RE::NiPoint3&       a_outHitLocal,
		RE::NiPoint3&       a_outNormalLocal) const noexcept
	{
		a_outT = 1.0f;
		a_outHitLocal = a_p1Local;
		a_outNormalLocal = RE::NiPoint3(0.0f, 0.0f, 1.0f);

		if (tris.empty() || bvhNodes.empty()) {
			return false;
		}

		const RE::NiPoint3 dir = a_p1Local - a_p0Local;
		if (dir.SqrLength() < 1e-8f) {
			return false;
		}

		auto safeInv = [](float a_d) noexcept -> float {
			if (std::abs(a_d) < 1e-8f) {
				return (a_d < 0.0f) ? -1e8f : 1e8f;
			}
			return 1.0f / a_d;
		};
		const RE::NiPoint3 invDir(safeInv(dir.x), safeInv(dir.y), safeInv(dir.z));

		float rootTEnter = 0.0f;
		if (!RayIntersectsAABB(localBounds, a_p0Local, invDir, 1.0f, rootTEnter)) {
			return false;
		}

		float        bestT = 1.0001f;
		std::int32_t bestTriIdx = -1;

		std::array<std::uint32_t, 64> stack{};
		int                           sp = 0;
		stack[sp++] = 0;

		while (sp > 0) {
			const auto& node = bvhNodes[stack[--sp]];
			float       nodeTEnter = 0.0f;
			if (!RayIntersectsAABB(node.bounds, a_p0Local, invDir, bestT, nodeTEnter) || nodeTEnter >= bestT) {
				continue;
			}

			if (node.triCount > 0) {
				for (std::uint32_t i = 0; i < node.triCount; ++i) {
					const std::uint32_t triIdx = node.leftFirst + i;
					float               hitT = 0.0f;
					if (RayIntersectsTriangle(a_p0Local, dir, tris[triIdx], bestT, hitT)) {
						if (hitT < bestT) {
							bestT = hitT;
							bestTriIdx = static_cast<std::int32_t>(triIdx);
						}
					}
				}
			} else {
				const std::uint32_t left = node.leftFirst;
				const std::uint32_t right = left + 1;
				float               tL = 0.0f;
				float               tR = 0.0f;
				const bool          hitL = RayIntersectsAABB(bvhNodes[left].bounds, a_p0Local, invDir, bestT, tL);
				const bool          hitR = RayIntersectsAABB(bvhNodes[right].bounds, a_p0Local, invDir, bestT, tR);
				if (hitL && hitR) {
					if (tL < tR) {
						if (sp < 63) stack[sp++] = right;
						if (sp < 63) stack[sp++] = left;
					} else {
						if (sp < 63) stack[sp++] = left;
						if (sp < 63) stack[sp++] = right;
					}
				} else if (hitL) {
					if (sp < 63) stack[sp++] = left;
				} else if (hitR) {
					if (sp < 63) stack[sp++] = right;
				}
			}
		}

		if (bestTriIdx < 0) {
			return false;
		}

		a_outT = bestT;
		a_outHitLocal = a_p0Local + dir * bestT;
		RE::NiPoint3 n = tris[static_cast<std::size_t>(bestTriIdx)].faceNormal;
		if (n.Dot(dir) > 0.0f) {
			n = -n;
		}
		a_outNormalLocal = SafeNormalize(n);
		return true;
	}

	BackpackSample CompiledBoneHull::SampleBackpackEnvelope(const RE::NiPoint3& a_pLocal) const noexcept
	{
		BackpackSample out;
		if (!envelope.valid) {
			return out;
		}

		const float u = a_pLocal.Dot(envelope.localRight);
		const float v = a_pLocal.Dot(envelope.localForward);
		const float w = a_pLocal.Dot(envelope.localUp);
		out.u = u;
		out.v = v;
		out.w = w;

		constexpr float kSoftPad = 3.0f;
		if (u < envelope.minU - kSoftPad || u > envelope.maxU + kSoftPad ||
		    w < envelope.minW - kSoftPad || w > envelope.maxW + kSoftPad) {
			return out;
		}

		const float spanU = (std::max)(envelope.maxU - envelope.minU, 1e-3f);
		const float spanW = (std::max)(envelope.maxW - envelope.minW, 1e-3f);

		const float fu = std::clamp((u - envelope.minU) / spanU, 0.0f, 1.0f) * static_cast<float>(BackpackHeightfield::kGridW - 1);
		const float fw = std::clamp((w - envelope.minW) / spanW, 0.0f, 1.0f) * static_cast<float>(BackpackHeightfield::kGridH - 1);

		const int   x0 = (std::min)(static_cast<int>(fu), BackpackHeightfield::kGridW - 1);
		const int   y0 = (std::min)(static_cast<int>(fw), BackpackHeightfield::kGridH - 1);
		const int   x1 = (std::min)(x0 + 1, BackpackHeightfield::kGridW - 1);
		const int   y1 = (std::min)(y0 + 1, BackpackHeightfield::kGridH - 1);
		const float tx = fu - static_cast<float>(x0);
		const float ty = fw - static_cast<float>(y0);

		auto bilerp = [&](const std::array<float, BackpackHeightfield::kGridW * BackpackHeightfield::kGridH>& a_grid) noexcept {
			const float a = a_grid[y0 * BackpackHeightfield::kGridW + x0];
			const float b = a_grid[y0 * BackpackHeightfield::kGridW + x1];
			const float c = a_grid[y1 * BackpackHeightfield::kGridW + x0];
			const float d = a_grid[y1 * BackpackHeightfield::kGridW + x1];
			const float top = a + (b - a) * tx;
			const float bot = c + (d - c) * tx;
			return top + (bot - top) * ty;
		};

		float edgeFade = 1.0f;
		if (u < envelope.minU) {
			edgeFade *= std::clamp(1.0f - (envelope.minU - u) / kSoftPad, 0.0f, 1.0f);
		} else if (u > envelope.maxU) {
			edgeFade *= std::clamp(1.0f - (u - envelope.maxU) / kSoftPad, 0.0f, 1.0f);
		}
		if (w < envelope.minW) {
			edgeFade *= std::clamp(1.0f - (envelope.minW - w) / kSoftPad, 0.0f, 1.0f);
		} else if (w > envelope.maxW) {
			edgeFade *= std::clamp(1.0f - (w - envelope.maxW) / kSoftPad, 0.0f, 1.0f);
		}

		out.inFootprint = true;
		out.coverage = bilerp(envelope.coverage) * edgeFade;
		out.frontV = bilerp(envelope.frontV);
		out.rearV = bilerp(envelope.rearV);
		out.minU = envelope.sliceMinU[y0] + (envelope.sliceMinU[y1] - envelope.sliceMinU[y0]) * ty;
		out.maxU = envelope.sliceMaxU[y0] + (envelope.sliceMaxU[y1] - envelope.sliceMaxU[y0]) * ty;
		return out;
	}

	namespace ArmorHullBuilder
	{
		namespace
		{
			BackpackHeightfield BuildBackpackHeightfield(const ArmorBoneSubHull& a_srcHull)
			{
				BackpackHeightfield hf;
				if (a_srcHull.triangles.empty()) {
					return hf;
				}

				hf.localRight = a_srcHull.localRight;
				hf.localForward = a_srcHull.localForward;
				hf.localUp = a_srcHull.localUp;

				float minU = (std::numeric_limits<float>::max)();
				float maxU = (std::numeric_limits<float>::lowest)();
				float minV = (std::numeric_limits<float>::max)();
				float maxV = (std::numeric_limits<float>::lowest)();
				float minW = (std::numeric_limits<float>::max)();
				float maxW = (std::numeric_limits<float>::lowest)();

				std::vector<float> allVs;
				allVs.reserve(a_srcHull.triangles.size() * 3);

				for (const auto& tri : a_srcHull.triangles) {
					const std::array<RE::NiPoint3, 3> pts{ tri.v0, tri.v1, tri.v2 };
					for (const auto& p : pts) {
						const float u = p.Dot(hf.localRight);
						const float v = p.Dot(hf.localForward);
						const float w = p.Dot(hf.localUp);
						minU = (std::min)(minU, u);
						maxU = (std::max)(maxU, u);
						minV = (std::min)(minV, v);
						maxV = (std::max)(maxV, v);
						minW = (std::min)(minW, w);
						maxW = (std::max)(maxW, w);
						allVs.push_back(v);
					}
				}

				if (minU > maxU || minW > maxW || allVs.empty()) {
					return hf;
				}

				const std::size_t idx15 = (allVs.size() * 15) / 100;
				std::nth_element(allVs.begin(), allVs.begin() + idx15, allVs.end());
				const float defRearV = allVs[idx15];

				const std::size_t idx80 = (allVs.size() * 80) / 100;
				std::nth_element(allVs.begin(), allVs.begin() + idx80, allVs.end());
				const float defFrontV = allVs[idx80];

				hf.minU = minU;
				hf.maxU = (std::max)(maxU, minU + 0.5f);
				hf.minV = minV;
				hf.maxV = maxV;
				hf.minW = minW;
				hf.maxW = (std::max)(maxW, minW + 0.5f);
				hf.centerU = 0.5f * (hf.minU + hf.maxU);
				hf.defaultFrontV = defFrontV;
				hf.defaultRearV = defRearV;

				constexpr int W = BackpackHeightfield::kGridW;
				constexpr int H = BackpackHeightfield::kGridH;
				constexpr int N = W * H;

				std::array<float, N> rawFrontV{};
				std::array<float, N> rawRearV{};
				std::array<float, N> rawOcc{};
				rawFrontV.fill(defFrontV);
				rawRearV.fill(defRearV);
				rawOcc.fill(0.0f);

				const float spanU = hf.maxU - hf.minU;
				const float spanW = hf.maxW - hf.minW;
				auto        splat = [&](const RE::NiPoint3& a_p) {
					const float u = a_p.Dot(hf.localRight);
					const float v = a_p.Dot(hf.localForward);
					const float w = a_p.Dot(hf.localUp);
					const int   ix = std::clamp(static_cast<int>(((u - hf.minU) / spanU) * static_cast<float>(W - 1) + 0.5f), 0, W - 1);
					const int   iy = std::clamp(static_cast<int>(((w - hf.minW) / spanW) * static_cast<float>(H - 1) + 0.5f), 0, H - 1);
					const int   idx = iy * W + ix;
					if (rawOcc[idx] < 0.5f) {
						rawFrontV[idx] = v;
						rawRearV[idx] = v;
						rawOcc[idx] = 1.0f;
					} else {
						rawFrontV[idx] = (std::max)(rawFrontV[idx], v);
						rawRearV[idx] = (std::min)(rawRearV[idx], v);
					}
				};

				for (const auto& tri : a_srcHull.triangles) {
					splat(tri.v0);
					splat(tri.v1);
					splat(tri.v2);
					splat((tri.v0 + tri.v1) * 0.5f);
					splat((tri.v1 + tri.v2) * 0.5f);
					splat((tri.v2 + tri.v0) * 0.5f);
					splat((tri.v0 + tri.v1 + tri.v2) * (1.0f / 3.0f));
				}

				// Dilate empty cells 1 ring from occupied 4-neighbors so boundaries have no hard cliff
				std::array<float, N> workFront = rawFrontV;
				std::array<float, N> workRear = rawRearV;
				std::array<float, N> workOcc = rawOcc;
				for (int y = 0; y < H; ++y) {
					for (int x = 0; x < W; ++x) {
						const int idx = y * W + x;
						if (rawOcc[idx] > 0.5f) {
							continue;
						}
						float sumF = 0.0f, sumR = 0.0f;
						int   cnt = 0;
						const std::array<std::pair<int, int>, 4> dirs{ std::pair{ -1, 0 }, std::pair{ 1, 0 }, std::pair{ 0, -1 }, std::pair{ 0, 1 } };
						for (const auto& [dx, dy] : dirs) {
							const int nx = x + dx;
							const int ny = y + dy;
							if (nx >= 0 && nx < W && ny >= 0 && ny < H && rawOcc[ny * W + nx] > 0.5f) {
								sumF += rawFrontV[ny * W + nx];
								sumR += rawRearV[ny * W + nx];
								++cnt;
							}
						}
						if (cnt > 0) {
							workFront[idx] = sumF / static_cast<float>(cnt);
							workRear[idx] = sumR / static_cast<float>(cnt);
							workOcc[idx] = 0.35f;
						}
					}
				}

				auto gaussianPass = [](const std::array<float, N>& a_src, std::array<float, N>& a_dst) {
					std::array<float, N> tmp{};
					for (int y = 0; y < H; ++y) {
						for (int x = 0; x < W; ++x) {
							const int xm = (std::max)(0, x - 1);
							const int xp = (std::min)(W - 1, x + 1);
							tmp[y * W + x] = 0.25f * a_src[y * W + xm] + 0.50f * a_src[y * W + x] + 0.25f * a_src[y * W + xp];
						}
					}
					for (int y = 0; y < H; ++y) {
						const int ym = (std::max)(0, y - 1);
						const int yp = (std::min)(H - 1, y + 1);
						for (int x = 0; x < W; ++x) {
							a_dst[y * W + x] = 0.25f * tmp[ym * W + x] + 0.50f * tmp[y * W + x] + 0.25f * tmp[yp * W + x];
						}
					}
				};

				std::array<float, N> tmpGrid{};
				gaussianPass(workFront, tmpGrid);
				gaussianPass(tmpGrid, hf.frontV);

				gaussianPass(workRear, tmpGrid);
				gaussianPass(tmpGrid, hf.rearV);

				gaussianPass(rawOcc, tmpGrid);
				gaussianPass(tmpGrid, hf.coverage);

				for (int i = 0; i < N; ++i) {
					if (rawOcc[i] > 0.5f) {
						hf.frontV[i] = (std::max)(hf.frontV[i], rawFrontV[i]);
						hf.rearV[i] = (std::min)(hf.rearV[i], rawRearV[i]);
					}
				}

				// Compute per-row left/right edges for inward side-leak containment
				std::array<float, H> rowMinU{};
				std::array<float, H> rowMaxU{};
				std::array<bool, H>  rowValid{};
				rowValid.fill(false);

				for (int y = 0; y < H; ++y) {
					int firstX = -1, lastX = -1;
					for (int x = 0; x < W; ++x) {
						if (rawOcc[y * W + x] > 0.5f) {
							if (firstX < 0) firstX = x;
							lastX = x;
						}
					}
					if (firstX >= 0) {
						rowMinU[y] = hf.minU + (static_cast<float>(firstX) / static_cast<float>(W - 1)) * spanU;
						rowMaxU[y] = hf.minU + (static_cast<float>(lastX) / static_cast<float>(W - 1)) * spanU;
						rowValid[y] = true;
					}
				}

				for (int y = 0; y < H; ++y) {
					if (!rowValid[y]) {
						int bestY = -1;
						int bestDist = H + 1;
						for (int oy = 0; oy < H; ++oy) {
							if (rowValid[oy] && std::abs(oy - y) < bestDist) {
								bestDist = std::abs(oy - y);
								bestY = oy;
							}
						}
						if (bestY >= 0) {
							rowMinU[y] = rowMinU[bestY];
							rowMaxU[y] = rowMaxU[bestY];
						} else {
							rowMinU[y] = hf.minU;
							rowMaxU[y] = hf.maxU;
						}
					}
				}

				for (int y = 0; y < H; ++y) {
					const int ym = (std::max)(0, y - 1);
					const int yp = (std::min)(H - 1, y + 1);
					hf.sliceMinU[y] = 0.25f * rowMinU[ym] + 0.50f * rowMinU[y] + 0.25f * rowMinU[yp];
					hf.sliceMaxU[y] = 0.25f * rowMaxU[ym] + 0.50f * rowMaxU[y] + 0.25f * rowMaxU[yp];
				}

				hf.valid = true;
				return hf;
			}
		}

		CompiledArmorHulls BuildArmorHulls(const ExtractedArmorSet& a_armorSet)
		{
			const auto tStart = std::chrono::steady_clock::now();

			CompiledArmorHulls out;
			out.actorFormID = a_armorSet.actorFormID;
			out.totalRawTris = a_armorSet.totalKeptTris;
			out.hulls.reserve(a_armorSet.boneSubHulls.size());

			for (const auto& srcHull : a_armorSet.boneSubHulls) {
				if (!srcHull.bone || srcHull.triangles.empty()) {
					continue;
				}

				CompiledBoneHull compiled;
				compiled.bone = srcHull.bone;
				compiled.boneName = srcHull.boneName;
				compiled.rawTriCount = static_cast<std::uint32_t>(srcHull.triangles.size());
				compiled.decimatedTriCount = BackpackHeightfield::kGridW * BackpackHeightfield::kGridH;
				compiled.localBounds = srcHull.localBounds;
				compiled.envelope = BuildBackpackHeightfield(srcHull);

				if (compiled.envelope.valid) {
					out.totalDecimatedTris += compiled.decimatedTriCount;
					out.hulls.push_back(std::move(compiled));
				}
			}

			const auto tEnd = std::chrono::steady_clock::now();
			out.buildMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();

			if (Settings::IsDebugLogging()) {
				logs::info(
					"[ArmorHullBuild] actor=0x{:08X} backpackHulls={} rawTris={} time={:.2f}ms",
					out.actorFormID,
					out.hulls.size(),
					out.totalRawTris,
					out.buildMs);
				for (const auto& h : out.hulls) {
					logs::info(
						"  [BackpackEnvelope] bone='{}' rawTris={} U=[{:.1f}..{:.1f}] V(rear..front)=[{:.1f}..{:.1f}] W=[{:.1f}..{:.1f}] defV=({:.1f}..{:.1f})",
						h.boneName,
						h.rawTriCount,
						h.envelope.minU,
						h.envelope.maxU,
						h.envelope.minV,
						h.envelope.maxV,
						h.envelope.minW,
						h.envelope.maxW,
						h.envelope.defaultRearV,
						h.envelope.defaultFrontV);
				}
			}
			return out;
		}
	}
}
