// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include "MeshUtils.h"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace NoHairClipBack
{
	struct BoneLocalTriangle
	{
		RE::NiPoint3 v0;
		RE::NiPoint3 v1;
		RE::NiPoint3 v2;
	};

	struct ArmorBoneSubHull
	{
		RE::NiPointer<RE::NiAVObject>   bone;
		std::string                     boneName;
		std::vector<BoneLocalTriangle>  triangles;
		MeshUtils::AABB                 localBounds;
		RE::NiPoint3                    localRight{ 1.0f, 0.0f, 0.0f };
		RE::NiPoint3                    localForward{ 0.0f, 1.0f, 0.0f };
		RE::NiPoint3                    localUp{ 0.0f, 0.0f, 1.0f };
		std::uint32_t                   sourceShapeCount{ 0 };
	};

	struct ExtractedArmorSet
	{
		RE::FormID                    actorFormID{ 0 };
		std::vector<RE::FormID>       sourceArmorFormIDs;
		std::vector<ArmorBoneSubHull> boneSubHulls;
		std::uint32_t                 totalRawTris{ 0 };
		std::uint32_t                 totalKeptTris{ 0 };
		std::uint32_t                 totalPrunedByBounds{ 0 };
		std::uint32_t                 totalPrunedByBone{ 0 };
		double                        extractMs{ 0.0 };
	};

	struct UpperBodyArmorSig
	{
		RE::FormID            formID{ 0 };
		const RE::NiAVObject* partClone{ nullptr };
		std::uint64_t         vertHash{ 0 };
		bool                  operator==(const UpperBodyArmorSig&) const noexcept = default;
	};

	namespace ArmorExtractor
	{
		[[nodiscard]] bool IsTargetUpperBodyArmor(const RE::TESObjectARMO* a_armo) noexcept;

		[[nodiscard]] std::vector<UpperBodyArmorSig> CollectUpperBodyArmorSignature(RE::Actor* a_actor);

		[[nodiscard]] bool IsExcludedArmorBoneName(std::string_view a_boneName) noexcept;

		[[nodiscard]] ExtractedArmorSet ExtractUpperBodyArmor(
			RE::Actor*                                       a_actor,
			const std::unordered_set<const RE::BSGeometry*>& a_excludedHairGeoms);

		void LogArmorReconstructionCheckB(
			RE::Actor*               a_actor,
			const ExtractedArmorSet& a_armorSet);
	}
}
