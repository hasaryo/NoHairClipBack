// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "HairCollisionSolver.h"
#include "Settings.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace NoHairClipBack::HairCollisionSolver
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

		RE::NiMatrix3 MakeIdentityMatrix() noexcept
		{
			return RE::NiMatrix3();
		}

		RE::NiMatrix3 MakeSwingRotation(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to) noexcept
		{
			const float fromLenSq = a_from.SqrLength();
			const float toLenSq = a_to.SqrLength();
			if (fromLenSq < 1e-10f || toLenSq < 1e-10f) {
				return MakeIdentityMatrix();
			}

			const RE::NiPoint3 f = a_from * (1.0f / std::sqrt(fromLenSq));
			const RE::NiPoint3 t = a_to * (1.0f / std::sqrt(toLenSq));
			const float        dot = std::clamp(f.Dot(t), -1.0f, 1.0f);

			if (dot > 0.999999f) {
				return MakeIdentityMatrix();
			}

			RE::NiPoint3 axis = f.Cross(t);
			float        axisLenSq = axis.SqrLength();

			if (dot < -0.999999f || axisLenSq < 1e-10f) {
				RE::NiPoint3 ortho(1.0f, 0.0f, 0.0f);
				if (std::abs(f.x) > 0.9f) {
					ortho = RE::NiPoint3(0.0f, 1.0f, 0.0f);
				}
				axis = f.Cross(ortho);
				axisLenSq = axis.SqrLength();
				if (axisLenSq < 1e-10f) {
					return MakeIdentityMatrix();
				}
				const RE::NiPoint3 u = axis * (1.0f / std::sqrt(axisLenSq));
				RE::NiMatrix3      r;
				r.entry[0][0] = 2.0f * u.x * u.x - 1.0f;
				r.entry[0][1] = 2.0f * u.x * u.y;
				r.entry[0][2] = 2.0f * u.x * u.z;
				r.entry[1][0] = 2.0f * u.y * u.x;
				r.entry[1][1] = 2.0f * u.y * u.y - 1.0f;
				r.entry[1][2] = 2.0f * u.y * u.z;
				r.entry[2][0] = 2.0f * u.z * u.x;
				r.entry[2][1] = 2.0f * u.z * u.y;
				r.entry[2][2] = 2.0f * u.z * u.z - 1.0f;
				return r;
			}

			const float        sinA = std::sqrt(axisLenSq);
			const RE::NiPoint3 k = axis * (1.0f / sinA);
			const float        cosA = dot;
			const float        oneMinusCos = 1.0f - cosA;

			const float xx = k.x * k.x;
			const float yy = k.y * k.y;
			const float zz = k.z * k.z;
			const float xy = k.x * k.y;
			const float xz = k.x * k.z;
			const float yz = k.y * k.z;

			RE::NiMatrix3 r;
			r.entry[0][0] = cosA + xx * oneMinusCos;
			r.entry[0][1] = xy * oneMinusCos - k.z * sinA;
			r.entry[0][2] = xz * oneMinusCos + k.y * sinA;
			r.entry[1][0] = xy * oneMinusCos + k.z * sinA;
			r.entry[1][1] = cosA + yy * oneMinusCos;
			r.entry[1][2] = yz * oneMinusCos - k.x * sinA;
			r.entry[2][0] = xz * oneMinusCos - k.y * sinA;
			r.entry[2][1] = yz * oneMinusCos + k.x * sinA;
			r.entry[2][2] = cosA + zz * oneMinusCos;
			return r;
		}

		float Smoothstep(float a_edge0, float a_edge1, float a_x) noexcept
		{
			const float t = std::clamp((a_x - a_edge0) / (std::max)(a_edge1 - a_edge0, 1e-5f), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		bool QueryBackpackWorld(
			const RE::NiPoint3&               a_pWorld,
			float                             a_probeRad,
			float                             a_effRad,
			bool                              a_drapeMode,
			float                             a_sideContainment,
			float                             a_maxPushDist,
			const MeshUtils::AABB&            a_unionBounds,
			const std::vector<HullPoseCache>& a_hullCaches,
			RE::NiPoint3&                     a_outPushWorld,
			float&                            a_outMaxPen) noexcept
		{
			a_outPushWorld = RE::NiPoint3(0.0f, 0.0f, 0.0f);
			a_outMaxPen = 0.0f;

			if (!a_unionBounds.Contains(a_pWorld)) {
				return false;
			}

			RE::NiPoint3 bestPush(0.0f, 0.0f, 0.0f);
			float        bestPen = 0.0f;

			for (const auto& hc : a_hullCaches) {
				if (!hc.worldBounds.Contains(a_pWorld)) {
					continue;
				}
				const RE::NiPoint3 pLocal = hc.invWorld * a_pWorld;
				const float        invScale = (hc.world.scale > 1e-4f) ? (1.0f / hc.world.scale) : 1.0f;
				const float        probeLocal = a_probeRad * invScale;
				const float        effRadLocal = a_effRad * invScale;

				const BackpackSample sample = hc.hull->SampleBackpackEnvelope(pLocal);
				if (!sample.inFootprint || sample.coverage <= 0.05f) {
					continue;
				}

				const float  covWeight = Smoothstep(0.05f, 0.45f, sample.coverage);
				const auto&  env = hc.hull->envelope;
				RE::NiPoint3 pushLocal(0.0f, 0.0f, 0.0f);

				if (!a_drapeMode) {
					// Default: Tuck cleanly behind backpack (unidirectional +V forward into torso-pack gap)
					if (sample.v >= sample.frontV + probeLocal) {
						continue;
					}
					const float targetV = (std::min)(sample.frontV + probeLocal, -1.5f);
					const float pushV = (std::max)(0.0f, targetV - sample.v) * covWeight;
					if (pushV <= 1e-4f) {
						continue;
					}

					float pushU = 0.0f;
					if (a_sideContainment > 1e-4f) {
						const float sliceCenterU = 0.5f * (sample.minU + sample.maxU);
						const float sliceHalfW = 0.5f * (sample.maxU - sample.minU);
						const float safeHalfW = (std::max)(1.0f, sliceHalfW - (1.8f + effRadLocal));
						const float du = sample.u - sliceCenterU;
						const float absDu = std::abs(du);

						if (absDu <= sliceHalfW + 1.5f) {
							float desiredAbsDu = (absDu > safeHalfW)
								? (absDu + (safeHalfW - absDu) * a_sideContainment)
								: absDu;
							desiredAbsDu *= (1.0f - 0.25f * a_sideContainment);
							const float targetU = (du >= 0.0f) ? desiredAbsDu : -desiredAbsDu;
							pushU = (targetU - du) * covWeight;
						}
					}

					pushLocal = env.localForward * pushV + env.localRight * pushU;
				} else {
					// Optional: Drape over outer rear surface of backpack (unidirectional -V backward)
					if (sample.v <= sample.rearV - probeLocal || sample.v >= sample.frontV + 2.5f) {
						continue;
					}
					const float targetV = sample.rearV - probeLocal;
					const float pushV = (std::min)(0.0f, targetV - sample.v) * covWeight;
					if (pushV >= -1e-4f) {
						continue;
					}
					pushLocal = env.localForward * pushV;
				}

				const RE::NiPoint3 pushWorld = (hc.world.rotate * pushLocal) * hc.world.scale;
				const float        penWorld = pushWorld.Length();
				if (penWorld > bestPen) {
					bestPen = penWorld;
					bestPush = pushWorld;
				}
			}

			if (bestPen <= 1e-5f) {
				return false;
			}
			if (bestPen > a_maxPushDist) {
				bestPush = bestPush * (a_maxPushDist / bestPen);
				bestPen = a_maxPushDist;
			}
			a_outPushWorld = bestPush;
			a_outMaxPen = bestPen;
			return true;
		}
	}

	void SyncRuntimeToRig(
		const DiscoveredHairRig& a_rig,
		ActorSolverRuntime&      a_runtime)
	{
		const std::size_t nBones = a_rig.bones.size();
		a_runtime.bones.assign(nBones, BoneSolverState{});
		a_runtime.hasCachedPose = false;
		a_runtime.stats = SolverTelemetry{};
		a_runtime.stats.lastSummaryTime = std::chrono::steady_clock::now();
		a_runtime.cachedSpine2.reset();

		a_runtime.childCounts.assign(nBones, 0);
		float maxRad = 0.25f;
		for (std::size_t i = 0; i < nBones; ++i) {
			const auto& node = a_rig.bones[i];
			maxRad = (std::max)(maxRad, node.effectiveRadius);
			if (node.parentChainIdx >= 0 && static_cast<std::size_t>(node.parentChainIdx) < nBones) {
				++a_runtime.childCounts[static_cast<std::size_t>(node.parentChainIdx)];
			}
		}
		a_runtime.maxBoneRadius = maxRad;

		a_runtime.scratchRawPos.resize(nBones);
		a_runtime.scratchRawRot.resize(nBones);
		a_runtime.scratchSolvedPos.resize(nBones);
		a_runtime.scratchSolvedRot.resize(nBones);
		a_runtime.scratchSwingDelta.assign(nBones, MakeIdentityMatrix());
	}

	void SolveActorHair(
		RE::Actor*                a_actor,
		const DiscoveredHairRig&  a_rig,
		const CompiledArmorHulls& a_hulls,
		float                     a_dtSeconds,
		ActorSolverRuntime&       a_runtime)
	{
		if (!a_actor || a_rig.bones.empty() || a_hulls.hulls.empty()) {
			return;
		}

		bool anyVisibleHair = false;
		for (const auto& s : a_rig.shapes) {
			if (s.geom && !s.geom->GetAppCulled()) {
				anyVisibleHair = true;
				break;
			}
		}
		if (!anyVisibleHair) {
			return;
		}

		if (a_runtime.bones.size() != a_rig.bones.size()) {
			SyncRuntimeToRig(a_rig, a_runtime);
		}

		const auto tStart = std::chrono::steady_clock::now();

		const bool  drapeMode = Settings::IsDrapeOverBackpack();
		const float margin = Settings::GetCollisionMargin();
		const float sideContainment = Settings::GetSideContainment();
		const float radScale = Settings::GetRadiusScale();
		const float maxPush = Settings::GetMaxPushDistance();
		const float smoothMs = Settings::GetReleaseSmoothMs();
		const float maxQueryPad = margin + a_runtime.maxBoneRadius * radScale + 3.0f;

		// 1. Cache live posed transforms for all backpack sub-hulls once this frame
		auto& hullCaches = a_runtime.scratchHullCaches;
		hullCaches.clear();
		if (hullCaches.capacity() < a_hulls.hulls.size()) {
			hullCaches.reserve(a_hulls.hulls.size());
		}
		MeshUtils::AABB unionArmorBounds;

		for (const auto& h : a_hulls.hulls) {
			if (!h.bone || !h.envelope.valid) {
				continue;
			}
			HullPoseCache hc;
			hc.hull = std::addressof(h);
			hc.world = h.bone->world;
			hc.invWorld = hc.world.Invert();
			hc.worldBounds = h.localBounds.TransformBy(hc.world).Expanded(maxQueryPad);
			unionArmorBounds.Expand(hc.worldBounds);
			hullCaches.push_back(hc);
		}

		if (hullCaches.empty() || !unionArmorBounds.IsValid()) {
			return;
		}

		if (!a_runtime.cachedSpine2) {
			if (auto* root = a_actor->Get3D(false)) {
				if (auto* spn2 = root->GetObjectByName("NPC Spine2 [Spn2]")) {
					a_runtime.cachedSpine2.reset(spn2);
				} else {
					a_runtime.cachedSpine2.reset(root);
				}
			}
		}
		RE::NiTransform spine2World;
		RE::NiTransform spine2InvWorld;
		if (a_runtime.cachedSpine2) {
			spine2World = a_runtime.cachedSpine2->world;
			spine2InvWorld = spine2World.Invert();
		}

		const std::size_t nBones = a_rig.bones.size();
		auto&             rawPos = a_runtime.scratchRawPos;
		auto&             rawRot = a_runtime.scratchRawRot;
		auto&             solvedPos = a_runtime.scratchSolvedPos;
		auto&             solvedRot = a_runtime.scratchSolvedRot;
		auto&             swingDelta = a_runtime.scratchSwingDelta;
		const auto&       childCount = a_runtime.childCounts;

		std::fill(swingDelta.begin(), swingDelta.end(), MakeIdentityMatrix());
		for (std::size_t i = 0; i < nBones; ++i) {
			const auto& node = a_rig.bones[i];
			if (node.bone) {
				rawPos[i] = node.bone->world.translate;
				rawRot[i] = node.bone->world.rotate;
			}
		}

		std::uint32_t bonesPushedThisFrame = 0;
		float         maxPenThisFrame = 0.0f;

		// 2. Walk topologically sorted chains root-to-tip
		for (std::size_t i = 0; i < nBones; ++i) {
			const auto& node = a_rig.bones[i];
			auto&       bState = a_runtime.bones[i];

			if (node.isKinematicRoot || !node.bone) {
				solvedPos[i] = rawPos[i];
				solvedRot[i] = rawRot[i];
				swingDelta[i] = MakeIdentityMatrix();
				continue;
			}

			const std::int32_t p = node.parentChainIdx;
			RE::NiPoint3       anchorPos = rawPos[i];
			RE::NiPoint3       rawParentPos = rawPos[i];
			if (p >= 0 && static_cast<std::size_t>(p) < nBones) {
				anchorPos = solvedPos[static_cast<std::size_t>(p)];
				rawParentPos = rawPos[static_cast<std::size_t>(p)];
			} else if (node.parentBone) {
				anchorPos = node.parentBone->world.translate;
				rawParentPos = anchorPos;
			}

			RE::NiPoint3  candPos = rawPos[i];
			RE::NiMatrix3 candRot = rawRot[i];
			if (p >= 0 && static_cast<std::size_t>(p) < nBones) {
				const std::size_t pu = static_cast<std::size_t>(p);
				candPos = solvedPos[pu] + (swingDelta[pu] * (rawPos[i] - rawPos[pu]));
				candRot = swingDelta[pu] * rawRot[i];
			}

			float liveSegLen = (rawPos[i] - rawParentPos).Length();
			if (node.restSegmentLength > 0.1f) {
				liveSegLen = std::clamp(liveSegLen, 0.25f * node.restSegmentLength, 1.35f * node.restSegmentLength);
			}

			const float  effRad = node.effectiveRadius * radScale;
			const float  probeRad = effRad + margin;
			RE::NiPoint3 totalPush(0.0f, 0.0f, 0.0f);
			float        bestSamplePen = 0.0f;

			const bool originInUnion = unionArmorBounds.Contains(candPos);
			const bool anchorInUnion = unionArmorBounds.Contains(anchorPos);

			if (originInUnion) {
				RE::NiPoint3 pushOrigin;
				float        penOrigin = 0.0f;
				if (QueryBackpackWorld(
						candPos,
						probeRad,
						effRad,
						drapeMode,
						sideContainment,
						maxPush,
						unionArmorBounds,
						hullCaches,
						pushOrigin,
						penOrigin)) {
					totalPush = pushOrigin;
					bestSamplePen = penOrigin;
					maxPenThisFrame = (std::max)(maxPenThisFrame, penOrigin);
				}
			}

			if (liveSegLen > 4.0f && (originInUnion || anchorInUnion)) {
				const RE::NiPoint3 midPos = (anchorPos + candPos) * 0.5f;
				if (unionArmorBounds.Contains(midPos)) {
					RE::NiPoint3 pushMid;
					float        penMid = 0.0f;
					if (QueryBackpackWorld(
							midPos,
							probeRad * 0.90f,
							effRad,
							drapeMode,
							sideContainment,
							maxPush,
							unionArmorBounds,
							hullCaches,
							pushMid,
							penMid)) {
						if (penMid > bestSamplePen) {
							totalPush = pushMid;
							bestSamplePen = penMid;
						}
						maxPenThisFrame = (std::max)(maxPenThisFrame, penMid);
					}
				}
			}

			RE::NiPoint3 targetPos = candPos + totalPush;
			if (liveSegLen > 0.1f && totalPush.SqrLength() > 1e-6f) {
				const RE::NiPoint3 segVec = targetPos - anchorPos;
				const float        segD = segVec.Length();
				if (segD > 1e-4f) {
					targetPos = anchorPos + segVec * (liveSegLen / segD);
				}
			}

			// Smooth asymmetric offset filter in Spine2 local space (fast engage, silky release, zero jiggle)
			const RE::NiPoint3 curOffSpine2 = spine2InvWorld.rotate * (targetPos - rawPos[i]);
			const float        curLenSq = curOffSpine2.SqrLength();
			const float        prevLenSq = bState.smoothedOffSpine2.SqrLength();

			if (a_dtSeconds > 0.0f) {
				const float tau = (curLenSq >= prevLenSq)
					? 0.020f
					: (std::max)(smoothMs * 0.001f, 0.010f);
				const float alpha = 1.0f - std::exp(-a_dtSeconds / tau);
				bState.smoothedOffSpine2 = bState.smoothedOffSpine2 + (curOffSpine2 - bState.smoothedOffSpine2) * alpha;
				if (bState.smoothedOffSpine2.SqrLength() < 1e-6f) {
					bState.smoothedOffSpine2 = RE::NiPoint3(0.0f, 0.0f, 0.0f);
				}
			} else {
				bState.smoothedOffSpine2 = curOffSpine2;
			}

			RE::NiPoint3 finalPos = rawPos[i] + (spine2World.rotate * bState.smoothedOffSpine2);
			if (liveSegLen > 0.1f && (finalPos - rawPos[i]).SqrLength() > 1e-6f) {
				const RE::NiPoint3 segVec = finalPos - anchorPos;
				const float        segD = segVec.Length();
				if (segD > 1e-4f) {
					finalPos = anchorPos + segVec * (liveSegLen / segD);
				}
			}

			const RE::NiMatrix3 segSwing = (liveSegLen > 0.1f)
				? MakeSwingRotation(candPos - anchorPos, finalPos - anchorPos)
				: MakeIdentityMatrix();

			// Smooth leaf tip containment against backpack envelope
			RE::NiMatrix3 leafTipSwing = MakeIdentityMatrix();
			if (node.isLeaf && node.tipLength > 0.25f) {
				const RE::NiPoint3 tipOffsetWorld = (segSwing * candRot) * node.tipOffsetLocal;
				RE::NiPoint3       targetTipDirWorld = SafeNormalize(tipOffsetWorld);
				bool               tipHit = false;

				if (unionArmorBounds.DistSqToPoint(finalPos) <=
				    (node.tipLength + probeRad) * (node.tipLength + probeRad)) {
					const RE::NiPoint3 tipWorld = finalPos + tipOffsetWorld;
					RE::NiPoint3       pushTip;
					float              penTip = 0.0f;
					if (QueryBackpackWorld(
							tipWorld,
							probeRad * 0.85f,
							effRad,
							drapeMode,
							sideContainment,
							maxPush,
							unionArmorBounds,
							hullCaches,
							pushTip,
							penTip)) {
						targetTipDirWorld = SafeNormalize(tipOffsetWorld + pushTip, targetTipDirWorld);
						maxPenThisFrame = (std::max)(maxPenThisFrame, penTip);
						tipHit = true;
					}
				}

				const RE::NiPoint3 targetTipDirSpine2 = SafeNormalize(spine2InvWorld.rotate * targetTipDirWorld);
				if (!bState.hasSmoothedTipDir || a_dtSeconds <= 0.0f) {
					bState.smoothedTipDirSpine2 = targetTipDirSpine2;
					bState.hasSmoothedTipDir = true;
				} else {
					const float alphaTip = 1.0f - std::exp(-a_dtSeconds / 0.060f);
					bState.smoothedTipDirSpine2 = SafeNormalize(
						bState.smoothedTipDirSpine2 + (targetTipDirSpine2 - bState.smoothedTipDirSpine2) * alphaTip,
						targetTipDirSpine2);
				}

				if (tipHit || bState.smoothedOffSpine2.SqrLength() > 1e-4f) {
					const RE::NiPoint3 smoothedTipDirWorld = SafeNormalize(spine2World.rotate * bState.smoothedTipDirSpine2);
					leafTipSwing = MakeSwingRotation(tipOffsetWorld, smoothedTipDirWorld);
				}
			}

			solvedPos[i] = finalPos;
			solvedRot[i] = leafTipSwing * segSwing * candRot;
			swingDelta[i] = (p >= 0 && static_cast<std::size_t>(p) < nBones)
				? (segSwing * swingDelta[static_cast<std::size_t>(p)])
				: segSwing;

			if ((finalPos - rawPos[i]).SqrLength() > 1e-5f) {
				++bonesPushedThisFrame;
			}

			if (p >= 0 && static_cast<std::size_t>(p) < nBones) {
				const std::size_t pu = static_cast<std::size_t>(p);
				if (!a_rig.bones[pu].isKinematicRoot && childCount[pu] == 1 && a_rig.bones[pu].bone) {
					solvedRot[pu] = segSwing * solvedRot[pu];
					a_rig.bones[pu].bone->world.rotate = solvedRot[pu];
					a_runtime.bones[pu].cachedSolvedWorld.rotate = solvedRot[pu];
				}
			}

			node.bone->world.translate = solvedPos[i];
			node.bone->world.rotate = solvedRot[i];
			bState.cachedSolvedWorld = node.bone->world;
			bState.hasCachedSolvedWorld = true;
		}

		a_runtime.hasCachedPose = true;

		const auto tEnd = std::chrono::steady_clock::now();
		const double solveUs = std::chrono::duration<double, std::micro>(tEnd - tStart).count();

		auto& st = a_runtime.stats;
		++st.frames;
		st.totalSolveUs += solveUs;
		st.maxSolveUs = (std::max)(st.maxSolveUs, solveUs);
		st.totalBonesPushed += bonesPushedThisFrame;
		st.maxPenetration = (std::max)(st.maxPenetration, maxPenThisFrame);

		if (Settings::IsDebugLogging()) {
			const double sinceLogSec = std::chrono::duration<double>(tEnd - st.lastSummaryTime).count();
			if (sinceLogSec >= 10.0) {
				logs::info(
					"[SolverStats] actor=0x{:08X} hulls={} rawTris={} frames={} avgUs={:.1f} maxUs={:.1f} avgPushed={:.1f}/{} maxPen={:.2f}",
					a_rig.actorFormID,
					a_hulls.hulls.size(),
					a_hulls.totalRawTris,
					st.frames,
					st.totalSolveUs / static_cast<double>(st.frames),
					st.maxSolveUs,
					static_cast<double>(st.totalBonesPushed) / static_cast<double>(st.frames),
					nBones,
					st.maxPenetration);
				st.frames = 0;
				st.totalSolveUs = 0.0;
				st.maxSolveUs = 0.0;
				st.totalBonesPushed = 0;
				st.maxPenetration = 0.0f;
				st.lastSummaryTime = tEnd;
			}
		}
	}

	void ApplyCachedSolvedPose(
		const DiscoveredHairRig&  a_rig,
		const ActorSolverRuntime& a_runtime)
	{
		if (!a_runtime.hasCachedPose || a_runtime.bones.size() != a_rig.bones.size()) {
			return;
		}
		for (std::size_t i = 0; i < a_rig.bones.size(); ++i) {
			const auto& node = a_rig.bones[i];
			const auto& bState = a_runtime.bones[i];
			if (!node.isKinematicRoot && node.bone && bState.hasCachedSolvedWorld) {
				node.bone->world = bState.cachedSolvedWorld;
			}
		}
	}
}
