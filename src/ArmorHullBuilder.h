// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include "ArmorExtractor.h"
#include "MeshUtils.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace NoHairClipBack
{
	struct CompiledTri
	{
		RE::NiPoint3    v0;
		RE::NiPoint3    v1;
		RE::NiPoint3    v2;
		RE::NiPoint3    faceNormal;
		RE::NiPoint3    vNorm0;
		RE::NiPoint3    vNorm1;
		RE::NiPoint3    vNorm2;
		RE::NiPoint3    eNorm01;
		RE::NiPoint3    eNorm12;
		RE::NiPoint3    eNorm20;
		RE::NiPoint3    centroid;
		MeshUtils::AABB bounds;
	};

	struct CoreCapsule
	{
		bool         valid{ false };
		RE::NiPoint3 a{ 0.0f, 0.0f, 0.0f };
		RE::NiPoint3 b{ 0.0f, 0.0f, 0.0f };
		float        radius{ 0.0f };
	};

	struct HullBVHNode
	{
		MeshUtils::AABB bounds;
		std::uint32_t   leftFirst{ 0 };
		std::uint32_t   triCount{ 0 };
	};

	struct BackpackHeightfield
	{
		static constexpr int kGridW = 16;
		static constexpr int kGridH = 16;

		bool         valid{ false };
		RE::NiPoint3 localRight{ 1.0f, 0.0f, 0.0f };
		RE::NiPoint3 localForward{ 0.0f, 1.0f, 0.0f };
		RE::NiPoint3 localUp{ 0.0f, 0.0f, 1.0f };

		float minU{ 0.0f };
		float maxU{ 0.0f };
		float minW{ 0.0f };
		float maxW{ 0.0f };
		float minV{ 0.0f };
		float maxV{ 0.0f };
		float centerU{ 0.0f };
		float defaultFrontV{ -5.0f };
		float defaultRearV{ -20.0f };

		std::array<float, kGridW * kGridH> frontV{};
		std::array<float, kGridW * kGridH> rearV{};
		std::array<float, kGridW * kGridH> coverage{};
		std::array<float, kGridH>          sliceMinU{};
		std::array<float, kGridH>          sliceMaxU{};
	};

	struct BackpackSample
	{
		bool  inFootprint{ false };
		float coverage{ 0.0f };
		float frontV{ 0.0f };
		float rearV{ 0.0f };
		float minU{ 0.0f };
		float maxU{ 0.0f };
		float u{ 0.0f };
		float v{ 0.0f };
		float w{ 0.0f };
	};

	struct CompiledBoneHull
	{
		RE::NiPointer<RE::NiAVObject> bone;
		std::string                   boneName;
		std::uint32_t                 rawTriCount{ 0 };
		std::uint32_t                 decimatedTriCount{ 0 };
		MeshUtils::AABB               localBounds;
		CoreCapsule                   coreCapsule;
		BackpackHeightfield           envelope;
		std::vector<CompiledTri>      tris;
		std::vector<HullBVHNode>      bvhNodes;

		[[nodiscard]] BackpackSample SampleBackpackEnvelope(const RE::NiPoint3& a_pLocal) const noexcept;

		[[nodiscard]] bool QueryPenetration(
			const RE::NiPoint3& a_pLocal,
			float               a_probeRadius,
			RE::NiPoint3&       a_outPushLocal,
			float&              a_outPenDepth) const noexcept;

		[[nodiscard]] bool RaycastSegment(
			const RE::NiPoint3& a_p0Local,
			const RE::NiPoint3& a_p1Local,
			float&              a_outT,
			RE::NiPoint3&       a_outHitLocal,
			RE::NiPoint3&       a_outNormalLocal) const noexcept;
	};

	struct CompiledArmorHulls
	{
		RE::FormID                    actorFormID{ 0 };
		std::vector<CompiledBoneHull> hulls;
		std::uint32_t                 totalRawTris{ 0 };
		std::uint32_t                 totalDecimatedTris{ 0 };
		double                        buildMs{ 0.0 };
	};

	namespace ArmorHullBuilder
	{
		[[nodiscard]] CompiledArmorHulls BuildArmorHulls(const ExtractedArmorSet& a_armorSet);
	}
}
