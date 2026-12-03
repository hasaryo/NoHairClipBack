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
	bool Save();
	void ResetToDefaults() noexcept;

	[[nodiscard]] bool IsEnabled() noexcept;
	void               SetEnabled(bool a_enabled) noexcept;

	[[nodiscard]] bool IsEnableNPCs() noexcept;
	void               SetEnableNPCs(bool a_enabled) noexcept;

	[[nodiscard]] bool IsFollowersOnly() noexcept;
	void               SetFollowersOnly(bool a_followersOnly) noexcept;

	[[nodiscard]] bool IsEnableSMFMenu() noexcept;
	void               SetEnableSMFMenu(bool a_enabled) noexcept;

	[[nodiscard]] float GetMaxNPCDistance() noexcept;
	[[nodiscard]] bool  IsDebugLogging() noexcept;
	void                SetDebugLogging(bool a_enabled) noexcept;

	[[nodiscard]] float GetPruneMinX() noexcept;
	[[nodiscard]] float GetPruneMaxX() noexcept;
	[[nodiscard]] float GetPruneMinY() noexcept;
	[[nodiscard]] float GetPruneMaxY() noexcept;
	[[nodiscard]] float GetPruneMinZ() noexcept;
	[[nodiscard]] float GetPruneMaxZ() noexcept;
	[[nodiscard]] float GetBackpackMaxY() noexcept;
	void                SetBackpackMaxY(float a_value) noexcept;
	[[nodiscard]] bool  IsIncludeAmuletSlot() noexcept;
	[[nodiscard]] bool  IsIncludeCloakSlots() noexcept;
	void                SetIncludeCloakSlots(bool a_enabled) noexcept;

	[[nodiscard]] bool         IsDrapeOverBackpack() noexcept;
	void                       SetDrapeOverBackpack(bool a_enabled) noexcept;
	[[nodiscard]] float        GetCollisionMargin() noexcept;
	void                       SetCollisionMargin(float a_value) noexcept;
	[[nodiscard]] float        GetSideContainment() noexcept;
	void                       SetSideContainment(float a_value) noexcept;
	[[nodiscard]] float        GetRadiusScale() noexcept;
	void                       SetRadiusScale(float a_value) noexcept;
	[[nodiscard]] float        GetReleaseSmoothMs() noexcept;
	void                       SetReleaseSmoothMs(float a_value) noexcept;
	[[nodiscard]] float        GetMaxPushDistance() noexcept;
	void                       SetMaxPushDistance(float a_value) noexcept;
	[[nodiscard]] std::int32_t GetTargetHullTrisPerBone() noexcept;
	[[nodiscard]] float        GetContactFrictionStrength() noexcept;
	[[nodiscard]] float        GetContactFrictionRadius() noexcept;
	[[nodiscard]] float        GetTangentSmoothMs() noexcept;
	[[nodiscard]] float        GetNormalSmoothMs() noexcept;

	[[nodiscard]] bool         IsDebugCheckATestOffset() noexcept;
	[[nodiscard]] float        GetDebugCheckATestOffsetZ() noexcept;
	[[nodiscard]] std::int32_t GetProbeFrameCount() noexcept;
}
