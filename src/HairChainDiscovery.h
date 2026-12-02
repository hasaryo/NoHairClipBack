// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace NoHairClipBack
{
	struct HairBoneNode
	{
		RE::NiPointer<RE::NiAVObject> bone;
		std::string                   boneName;
		std::int32_t                  parentChainIdx{ -1 };
		RE::NiPointer<RE::NiAVObject> parentBone;

		bool isStandardSkeletonBone{ false };
		bool isAutoRenamePhysicsBone{ false };
		bool isKinematicRoot{ true };
		bool isLeaf{ true };
		bool inferredParent{ false };

		float         restSegmentLength{ 0.0f };
		float         effectiveRadius{ 0.5f };
		RE::NiPoint3  weightedCentroidLocal{ 0.0f, 0.0f, 0.0f };
		RE::NiPoint3  tipOffsetLocal{ 0.0f, 0.0f, 0.0f };
		float         tipLength{ 0.0f };
		std::uint32_t stronglyWeightedVertCount{ 0 };

		// Runtime motion probe (Refinement 2: proves which bones are dynamic vs immovable kinematic roots)
		bool          hasInitialRelHead{ false };
		RE::NiPoint3  initialRelHead{ 0.0f, 0.0f, 0.0f };
		float         maxDeltaRelHead{ 0.0f };
		std::uint32_t probeFrames{ 0 };
		std::uint32_t movingFrames{ 0 };
		bool          hasObservedMotion{ false };
		bool          probeComplete{ false };
	};

	struct HairShapeRef
	{
		RE::NiPointer<RE::BSGeometry> geom;
		std::string                   shapeName;
		bool                          isWig{ false };
		bool                          isDynamicTriShape{ false };
		std::vector<std::uint32_t>    boneIndicesInSkin;
	};

	struct DiscoveredHairRig
	{
		RE::FormID                                actorFormID{ 0 };
		RE::NiPointer<RE::NiAVObject>             headBone;
		std::vector<HairShapeRef>                 shapes;
		std::vector<HairBoneNode>                 bones;
		std::vector<std::vector<std::uint32_t>>   chains;
		std::unordered_set<const RE::BSGeometry*> hairGeomSet;
		bool                                      motionSummaryLogged{ false };
	};

	struct HairGeomSig
	{
		const RE::BSGeometry*     geom{ nullptr };
		const RE::NiSkinInstance* skinInst{ nullptr };
		std::uint32_t             numMatrices{ 0 };
		bool                      operator==(const HairGeomSig&) const noexcept = default;
	};

	namespace HairChainDiscovery
	{
		[[nodiscard]] bool IsStandardSkeletonBoneName(std::string_view a_name) noexcept;

		[[nodiscard]] std::vector<HairGeomSig> CollectActorHairSignature(RE::Actor* a_actor);

		[[nodiscard]] DiscoveredHairRig DiscoverActorHairRig(RE::Actor* a_actor);

		void UpdateHairMotionProbe(DiscoveredHairRig& a_rig, std::int32_t a_probeFrameLimit);

		void LogDiscoveredHairRig(const DiscoveredHairRig& a_rig);
	}
}
