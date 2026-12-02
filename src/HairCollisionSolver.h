// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include "ArmorHullBuilder.h"
#include "HairChainDiscovery.h"

#include <chrono>
#include <cstdint>
#include <vector>

namespace NoHairClipBack
{
	struct BoneSolverState
	{
		RE::NiPoint3    smoothedOffSpine2{ 0.0f, 0.0f, 0.0f };
		RE::NiPoint3    smoothedTipDirSpine2{ 0.0f, 0.0f, 0.0f };
		bool            hasSmoothedTipDir{ false };
		RE::NiTransform cachedSolvedWorld;
		bool            hasCachedSolvedWorld{ false };
	};

	struct SolverTelemetry
	{
		std::uint64_t                         frames{ 0 };
		double                                totalSolveUs{ 0.0 };
		double                                maxSolveUs{ 0.0 };
		std::uint64_t                         totalBonesPushed{ 0 };
		float                                 maxPenetration{ 0.0f };
		std::chrono::steady_clock::time_point lastSummaryTime{};
	};

	struct HullPoseCache
	{
		const CompiledBoneHull* hull{ nullptr };
		RE::NiTransform         world;
		RE::NiTransform         invWorld;
		MeshUtils::AABB         worldBounds;
	};

	struct ActorSolverRuntime
	{
		std::vector<BoneSolverState>  bones;
		bool                          hasCachedPose{ false };
		SolverTelemetry               stats;
		RE::NiPointer<RE::NiAVObject> cachedSpine2;
		float                         maxBoneRadius{ 0.75f };
		std::vector<std::uint32_t>    childCounts;
		std::vector<HullPoseCache>    scratchHullCaches;
		std::vector<RE::NiPoint3>     scratchRawPos;
		std::vector<RE::NiMatrix3>    scratchRawRot;
		std::vector<RE::NiPoint3>     scratchSolvedPos;
		std::vector<RE::NiMatrix3>    scratchSolvedRot;
		std::vector<RE::NiMatrix3>    scratchSwingDelta;
	};

	namespace HairCollisionSolver
	{
		void SyncRuntimeToRig(
			const DiscoveredHairRig& a_rig,
			ActorSolverRuntime&      a_runtime);

		void SolveActorHair(
			RE::Actor*                a_actor,
			const DiscoveredHairRig&  a_rig,
			const CompiledArmorHulls& a_hulls,
			float                     a_dtSeconds,
			ActorSolverRuntime&       a_runtime);

		void ApplyCachedSolvedPose(
			const DiscoveredHairRig&  a_rig,
			const ActorSolverRuntime& a_runtime);
	}
}
