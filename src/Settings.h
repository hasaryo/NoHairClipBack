// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include <cstdint>

namespace NoHairClipBack::Settings
{
	void Load();
	bool ReloadFromMCM();

	[[nodiscard]] bool IsEnabled() noexcept;
	void               SetEnabled(bool a_enabled) noexcept;

	[[nodiscard]] bool IsEnableNPCs() noexcept;
	void               SetEnableNPCs(bool a_enabled) noexcept;

	[[nodiscard]] bool IsFollowersOnly() noexcept;
	void               SetFollowersOnly(bool a_followersOnly) noexcept;

	[[nodiscard]] float GetMaxNPCDistance() noexcept;
	[[nodiscard]] bool  IsDebugLogging() noexcept;

	[[nodiscard]] float GetPruneMinX() noexcept;
	[[nodiscard]] float GetPruneMaxX() noexcept;
	[[nodiscard]] float GetPruneMinY() noexcept;
	[[nodiscard]] float GetPruneMaxY() noexcept;
	[[nodiscard]] float GetPruneMinZ() noexcept;
	[[nodiscard]] float GetPruneMaxZ() noexcept;
	[[nodiscard]] float GetBackpackMaxY() noexcept;
	[[nodiscard]] bool  IsIncludeAmuletSlot() noexcept;
	[[nodiscard]] bool  IsIncludeCloakSlots() noexcept;

	[[nodiscard]] bool         IsDrapeOverBackpack() noexcept;
	[[nodiscard]] float        GetCollisionMargin() noexcept;
	[[nodiscard]] float        GetSideContainment() noexcept;
	[[nodiscard]] float        GetRadiusScale() noexcept;
	[[nodiscard]] float        GetReleaseSmoothMs() noexcept;
	[[nodiscard]] float        GetMaxPushDistance() noexcept;
	[[nodiscard]] std::int32_t GetTargetHullTrisPerBone() noexcept;
	[[nodiscard]] float        GetContactFrictionStrength() noexcept;
	[[nodiscard]] float        GetContactFrictionRadius() noexcept;
	[[nodiscard]] float        GetTangentSmoothMs() noexcept;
	[[nodiscard]] float        GetNormalSmoothMs() noexcept;

	[[nodiscard]] bool         IsDebugCheckATestOffset() noexcept;
	[[nodiscard]] float        GetDebugCheckATestOffsetZ() noexcept;
	[[nodiscard]] std::int32_t GetProbeFrameCount() noexcept;
}
