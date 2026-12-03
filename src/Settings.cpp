// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "Settings.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <string>
#include <string_view>

namespace NoHairClipBack::Settings
{
	namespace
	{
		constexpr const char* kIniPath = "Data/SKSE/Plugins/NoHairClipBack.ini";
		constexpr const char* kMcmIniPath = "Data/MCM/Settings/NoHairClipBack.ini";

		std::atomic<bool>         g_enabled{ true };
		std::atomic<bool>         g_enableNPCs{ false };
		std::atomic<bool>         g_followersOnly{ false };
		std::atomic<bool>         g_enableSMFMenu{ true };
		std::atomic<float>        g_maxNPCDistance{ 2048.0f };
		std::atomic<bool>         g_debugLogging{ true };

		std::atomic<float>        g_pruneMinX{ -45.0f };
		std::atomic<float>        g_pruneMaxX{ 45.0f };
		std::atomic<float>        g_pruneMinY{ -40.0f };
		std::atomic<float>        g_pruneMaxY{ 40.0f };
		std::atomic<float>        g_pruneMinZ{ -26.0f };
		std::atomic<float>        g_pruneMaxZ{ 26.0f };
		std::atomic<float>        g_backpackMaxY{ -2.5f };
		std::atomic<bool>         g_includeAmuletSlot{ false };
		std::atomic<bool>         g_includeCloakSlots{ false };

		std::atomic<bool>         g_drapeOverBackpack{ false };
		std::atomic<float>        g_collisionMargin{ 1.00f };
		std::atomic<float>        g_sideContainment{ 0.65f };
		std::atomic<float>        g_radiusScale{ 1.0f };
		std::atomic<float>        g_releaseSmoothMs{ 80.0f };
		std::atomic<float>        g_maxPushDistance{ 16.0f };
		std::atomic<std::int32_t> g_targetHullTrisPerBone{ 110 };
		std::atomic<float>        g_contactFrictionStrength{ 0.88f };
		std::atomic<float>        g_contactFrictionRadius{ 0.65f };
		std::atomic<float>        g_tangentSmoothMs{ 80.0f };
		std::atomic<float>        g_normalSmoothMs{ 65.0f };

		std::atomic<bool>         g_debugCheckATestOffset{ false };
		std::atomic<float>        g_debugCheckATestOffsetZ{ 5.0f };
		std::atomic<std::int32_t> g_probeFrameCount{ 60 };

		std::string_view StripUtf8Bom(std::string_view a_sv) noexcept
		{
			if (a_sv.size() >= 3 &&
			    static_cast<unsigned char>(a_sv[0]) == 0xEF &&
			    static_cast<unsigned char>(a_sv[1]) == 0xBB &&
			    static_cast<unsigned char>(a_sv[2]) == 0xBF) {
				return a_sv.substr(3);
			}
			return a_sv;
		}

		std::string_view Trim(std::string_view a_sv) noexcept
		{
			constexpr std::string_view kWhitespace = " \t\r\n";
			const auto                 first = a_sv.find_first_not_of(kWhitespace);
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_sv.find_last_not_of(kWhitespace);
			return a_sv.substr(first, last - first + 1);
		}

		bool EqualsIgnoreCase(std::string_view a_lhs, std::string_view a_rhs) noexcept
		{
			if (a_lhs.size() != a_rhs.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_lhs.size(); ++i) {
				if (std::tolower(static_cast<unsigned char>(a_lhs[i])) !=
				    std::tolower(static_cast<unsigned char>(a_rhs[i]))) {
					return false;
				}
			}
			return true;
		}

		bool ParseBool(std::string_view a_val, bool a_fallback) noexcept
		{
			a_val = Trim(a_val);
			if (EqualsIgnoreCase(a_val, "true") || a_val == "1" || EqualsIgnoreCase(a_val, "yes")) {
				return true;
			}
			if (EqualsIgnoreCase(a_val, "false") || a_val == "0" || EqualsIgnoreCase(a_val, "no")) {
				return false;
			}
			return a_fallback;
		}

		float ParseFloat(std::string_view a_val, float a_fallback, float a_min, float a_max) noexcept
		{
			a_val = Trim(a_val);
			if (a_val.empty()) {
				return a_fallback;
			}
			float parsed = a_fallback;
			const auto [ptr, ec] = std::from_chars(a_val.data(), a_val.data() + a_val.size(), parsed);
			if (ec != std::errc{} || ptr != a_val.data() + a_val.size() || !std::isfinite(parsed)) {
				return a_fallback;
			}
			return std::clamp(parsed, a_min, a_max);
		}

		std::int32_t ParseInt(std::string_view a_val, std::int32_t a_fallback, std::int32_t a_min, std::int32_t a_max) noexcept
		{
			a_val = Trim(a_val);
			if (a_val.empty()) {
				return a_fallback;
			}
			std::int32_t parsed = a_fallback;
			const auto [ptr, ec] = std::from_chars(a_val.data(), a_val.data() + a_val.size(), parsed);
			if (ec != std::errc{} || ptr != a_val.data() + a_val.size()) {
				return a_fallback;
			}
			return std::clamp(parsed, a_min, a_max);
		}
	}

	void Load()
	{
		std::ifstream file(kIniPath);
		if (!file.is_open()) {
			logs::info("[Settings] '{}' not found — using built-in defaults", kIniPath);
			return;
		}

		std::string currentSection;
		std::string line;
		bool        isFirstLine = true;
		while (std::getline(file, line)) {
			std::string_view sv = line;
			if (isFirstLine) {
				sv = StripUtf8Bom(sv);
				isFirstLine = false;
			}
			if (const auto semi = sv.find(';'); semi != std::string_view::npos) {
				sv = sv.substr(0, semi);
			}
			if (const auto hash = sv.find('#'); hash != std::string_view::npos) {
				sv = sv.substr(0, hash);
			}

			const auto trimmed = Trim(sv);
			if (trimmed.empty()) {
				continue;
			}

			if (trimmed.front() == '[' && trimmed.back() == ']') {
				currentSection = std::string(Trim(trimmed.substr(1, trimmed.size() - 2)));
				continue;
			}

			const auto eq = trimmed.find('=');
			if (eq == std::string_view::npos) {
				continue;
			}

			const auto key = Trim(trimmed.substr(0, eq));
			const auto val = Trim(trimmed.substr(eq + 1));

			if (EqualsIgnoreCase(currentSection, "General")) {
				if (EqualsIgnoreCase(key, "bEnabled")) {
					g_enabled.store(ParseBool(val, true), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bEnableNPCs")) {
					g_enableNPCs.store(ParseBool(val, false), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bFollowersOnly")) {
					g_followersOnly.store(ParseBool(val, false), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bEnableSMFMenu")) {
					g_enableSMFMenu.store(ParseBool(val, true), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fMaxNPCDistance")) {
					g_maxNPCDistance.store(ParseFloat(val, 2048.0f, 256.0f, 16384.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bDebugLogging")) {
					g_debugLogging.store(ParseBool(val, true), std::memory_order_relaxed);
				}
			} else if (EqualsIgnoreCase(currentSection, "Extraction")) {
				if (EqualsIgnoreCase(key, "fPruneMinX")) {
					g_pruneMinX.store(ParseFloat(val, -45.0f, -200.0f, 0.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fPruneMaxX")) {
					g_pruneMaxX.store(ParseFloat(val, 45.0f, 0.0f, 200.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fPruneMinY")) {
					g_pruneMinY.store(ParseFloat(val, -40.0f, -200.0f, 0.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fPruneMaxY")) {
					g_pruneMaxY.store(ParseFloat(val, 40.0f, 0.0f, 200.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fPruneMinZ")) {
					g_pruneMinZ.store(ParseFloat(val, -26.0f, -200.0f, 0.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fPruneMaxZ")) {
					g_pruneMaxZ.store(ParseFloat(val, 26.0f, 0.0f, 200.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fBackpackMaxY")) {
					g_backpackMaxY.store(ParseFloat(val, -2.5f, -15.0f, 5.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bIncludeAmuletSlot")) {
					g_includeAmuletSlot.store(ParseBool(val, false), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "bIncludeCloakSlots")) {
					g_includeCloakSlots.store(ParseBool(val, false), std::memory_order_relaxed);
				}
			} else if (EqualsIgnoreCase(currentSection, "Solver")) {
				if (EqualsIgnoreCase(key, "bDrapeOverBackpack")) {
					g_drapeOverBackpack.store(ParseBool(val, false), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fCollisionMargin")) {
					g_collisionMargin.store(ParseFloat(val, 1.00f, 0.0f, 5.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fSideContainment")) {
					g_sideContainment.store(ParseFloat(val, 0.65f, 0.0f, 1.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fRadiusScale")) {
					g_radiusScale.store(ParseFloat(val, 1.0f, 0.0f, 3.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fReleaseSmoothMs")) {
					g_releaseSmoothMs.store(ParseFloat(val, 80.0f, 0.0f, 500.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fMaxPushDistance")) {
					g_maxPushDistance.store(ParseFloat(val, 16.0f, 1.0f, 30.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "iTargetHullTrisPerBone")) {
					g_targetHullTrisPerBone.store(ParseInt(val, 110, 24, 400), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fContactFrictionStrength")) {
					g_contactFrictionStrength.store(ParseFloat(val, 0.88f, 0.0f, 0.98f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fContactFrictionRadius")) {
					g_contactFrictionRadius.store(ParseFloat(val, 0.65f, 0.05f, 5.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fTangentSmoothMs")) {
					g_tangentSmoothMs.store(ParseFloat(val, 80.0f, 0.0f, 500.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fNormalSmoothMs")) {
					g_normalSmoothMs.store(ParseFloat(val, 65.0f, 0.0f, 300.0f), std::memory_order_relaxed);
				}
			} else if (EqualsIgnoreCase(currentSection, "Debug")) {
				if (EqualsIgnoreCase(key, "bDebugCheckATestOffset")) {
					g_debugCheckATestOffset.store(ParseBool(val, false), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "fDebugCheckATestOffsetZ")) {
					g_debugCheckATestOffsetZ.store(ParseFloat(val, 5.0f, -50.0f, 50.0f), std::memory_order_relaxed);
				} else if (EqualsIgnoreCase(key, "iProbeFrameCount")) {
					g_probeFrameCount.store(ParseInt(val, 60, 10, 600), std::memory_order_relaxed);
				}
			}
		}

		logs::info(
			"[Settings] Loaded '{}': bEnabled={}, bEnableNPCs={}, bDebugLogging={}, margin={:.2f}, radScale={:.2f}, smoothMs={:.1f}, maxPush={:.1f}, targetTris={}, friction=({:.2f}, r={:.2f}), tangMs={:.1f}, normMs={:.1f}, bDebugCheckATestOffset={}, iProbeFrameCount={}",
			kIniPath,
			IsEnabled(),
			IsEnableNPCs(),
			IsDebugLogging(),
			GetCollisionMargin(),
			GetRadiusScale(),
			GetReleaseSmoothMs(),
			GetMaxPushDistance(),
			GetTargetHullTrisPerBone(),
			GetContactFrictionStrength(),
			GetContactFrictionRadius(),
			GetTangentSmoothMs(),
			GetNormalSmoothMs(),
			IsDebugCheckATestOffset(),
			GetProbeFrameCount());

		ReloadFromMCM();
	}

	bool ReloadFromMCM()
	{
		std::ifstream file(kMcmIniPath);
		if (!file.is_open()) {
			return false;
		}

		bool  foundEnabled = false;
		bool  mcmEnabled = false;
		bool  foundDebugLogging = false;
		bool  mcmDebugLogging = false;
		bool  foundIncludeCloaks = false;
		bool  mcmIncludeCloaks = false;
		bool  foundDrape = false;
		bool  mcmDrape = false;
		bool  foundMargin = false;
		float mcmMargin = 1.00f;
		bool  foundSideContainment = false;
		float mcmSideContainment = 0.65f;
		bool  foundReleaseSmooth = false;
		float mcmReleaseSmooth = 80.0f;

		std::string currentSection;
		std::string line;
		bool        isFirstLine = true;
		while (std::getline(file, line)) {
			std::string_view sv = line;
			if (isFirstLine) {
				sv = StripUtf8Bom(sv);
				isFirstLine = false;
			}
			if (const auto semi = sv.find(';'); semi != std::string_view::npos) {
				sv = sv.substr(0, semi);
			}
			if (const auto hash = sv.find('#'); hash != std::string_view::npos) {
				sv = sv.substr(0, hash);
			}

			const auto trimmed = Trim(sv);
			if (trimmed.empty()) {
				continue;
			}

			if (trimmed.front() == '[' && trimmed.back() == ']') {
				currentSection = std::string(Trim(trimmed.substr(1, trimmed.size() - 2)));
				continue;
			}

			const auto eq = trimmed.find('=');
			if (eq == std::string_view::npos) {
				continue;
			}

			const auto key = Trim(trimmed.substr(0, eq));
			const auto val = Trim(trimmed.substr(eq + 1));

			if (EqualsIgnoreCase(currentSection, "General")) {
				if (EqualsIgnoreCase(key, "bEnabled")) {
					mcmEnabled = ParseBool(val, g_enabled.load(std::memory_order_relaxed));
					foundEnabled = true;
				} else if (EqualsIgnoreCase(key, "bDebugLogging")) {
					mcmDebugLogging = ParseBool(val, g_debugLogging.load(std::memory_order_relaxed));
					foundDebugLogging = true;
				}
			} else if (EqualsIgnoreCase(currentSection, "Extraction")) {
				if (EqualsIgnoreCase(key, "bIncludeCloakSlots")) {
					mcmIncludeCloaks = ParseBool(val, g_includeCloakSlots.load(std::memory_order_relaxed));
					foundIncludeCloaks = true;
				}
			} else if (EqualsIgnoreCase(currentSection, "Solver")) {
				if (EqualsIgnoreCase(key, "bDrapeOverBackpack")) {
					mcmDrape = ParseBool(val, g_drapeOverBackpack.load(std::memory_order_relaxed));
					foundDrape = true;
				} else if (EqualsIgnoreCase(key, "fCollisionMargin")) {
					mcmMargin = ParseFloat(val, g_collisionMargin.load(std::memory_order_relaxed), 0.0f, 5.0f);
					foundMargin = true;
				} else if (EqualsIgnoreCase(key, "fSideContainment")) {
					mcmSideContainment = ParseFloat(val, g_sideContainment.load(std::memory_order_relaxed), 0.0f, 1.0f);
					foundSideContainment = true;
				} else if (EqualsIgnoreCase(key, "fReleaseSmoothMs")) {
					mcmReleaseSmooth = ParseFloat(val, g_releaseSmoothMs.load(std::memory_order_relaxed), 0.0f, 500.0f);
					foundReleaseSmooth = true;
				}
			}
		}

		bool anyChanged = false;
		if (foundEnabled) {
			const bool prev = g_enabled.load(std::memory_order_relaxed);
			if (mcmEnabled != prev) {
				g_enabled.store(mcmEnabled, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundDebugLogging) {
			const bool prev = g_debugLogging.load(std::memory_order_relaxed);
			if (mcmDebugLogging != prev) {
				g_debugLogging.store(mcmDebugLogging, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundIncludeCloaks) {
			const bool prev = g_includeCloakSlots.load(std::memory_order_relaxed);
			if (mcmIncludeCloaks != prev) {
				g_includeCloakSlots.store(mcmIncludeCloaks, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundDrape) {
			const bool prev = g_drapeOverBackpack.load(std::memory_order_relaxed);
			if (mcmDrape != prev) {
				g_drapeOverBackpack.store(mcmDrape, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundMargin) {
			const float prev = g_collisionMargin.load(std::memory_order_relaxed);
			if (std::fabs(mcmMargin - prev) > 1e-4f) {
				g_collisionMargin.store(mcmMargin, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundSideContainment) {
			const float prev = g_sideContainment.load(std::memory_order_relaxed);
			if (std::fabs(mcmSideContainment - prev) > 1e-4f) {
				g_sideContainment.store(mcmSideContainment, std::memory_order_relaxed);
				anyChanged = true;
			}
		}
		if (foundReleaseSmooth) {
			const float prev = g_releaseSmoothMs.load(std::memory_order_relaxed);
			if (std::fabs(mcmReleaseSmooth - prev) > 1e-4f) {
				g_releaseSmoothMs.store(mcmReleaseSmooth, std::memory_order_relaxed);
				anyChanged = true;
			}
		}

		if (anyChanged) {
			logs::info(
				"[MCM] Loaded '{}' (bEnabled={}, bDebugLogging={}, drape={}, margin={:.2f}, sideCont={:.2f}, smoothMs={:.1f}, cloaks={})",
				kMcmIniPath,
				IsEnabled(),
				IsDebugLogging(),
				IsDrapeOverBackpack(),
				GetCollisionMargin(),
				GetSideContainment(),
				GetReleaseSmoothMs(),
				IsIncludeCloakSlots());
		}
		return anyChanged;
	}

	bool IsEnabled() noexcept { return g_enabled.load(std::memory_order_relaxed); }
	void SetEnabled(bool a_enabled) noexcept { g_enabled.store(a_enabled, std::memory_order_relaxed); }

	bool IsEnableNPCs() noexcept { return g_enableNPCs.load(std::memory_order_relaxed); }
	void SetEnableNPCs(bool a_enabled) noexcept { g_enableNPCs.store(a_enabled, std::memory_order_relaxed); }

	bool IsFollowersOnly() noexcept { return g_followersOnly.load(std::memory_order_relaxed); }
	void SetFollowersOnly(bool a_followersOnly) noexcept { g_followersOnly.store(a_followersOnly, std::memory_order_relaxed); }

	bool IsEnableSMFMenu() noexcept { return g_enableSMFMenu.load(std::memory_order_relaxed); }
	void SetEnableSMFMenu(bool a_enabled) noexcept { g_enableSMFMenu.store(a_enabled, std::memory_order_relaxed); }

	float GetMaxNPCDistance() noexcept { return g_maxNPCDistance.load(std::memory_order_relaxed); }
	bool  IsDebugLogging() noexcept { return g_debugLogging.load(std::memory_order_relaxed); }
	void  SetDebugLogging(bool a_enabled) noexcept { g_debugLogging.store(a_enabled, std::memory_order_relaxed); }

	float GetPruneMinX() noexcept { return g_pruneMinX.load(std::memory_order_relaxed); }
	float GetPruneMaxX() noexcept { return g_pruneMaxX.load(std::memory_order_relaxed); }
	float GetPruneMinY() noexcept { return g_pruneMinY.load(std::memory_order_relaxed); }
	float GetPruneMaxY() noexcept { return g_pruneMaxY.load(std::memory_order_relaxed); }
	float GetPruneMinZ() noexcept { return g_pruneMinZ.load(std::memory_order_relaxed); }
	float GetPruneMaxZ() noexcept { return g_pruneMaxZ.load(std::memory_order_relaxed); }
	float GetBackpackMaxY() noexcept { return g_backpackMaxY.load(std::memory_order_relaxed); }
	void  SetBackpackMaxY(float a_value) noexcept { g_backpackMaxY.store(std::clamp(a_value, -15.0f, 5.0f), std::memory_order_relaxed); }
	bool  IsIncludeAmuletSlot() noexcept { return g_includeAmuletSlot.load(std::memory_order_relaxed); }
	bool  IsIncludeCloakSlots() noexcept { return g_includeCloakSlots.load(std::memory_order_relaxed); }
	void  SetIncludeCloakSlots(bool a_enabled) noexcept { g_includeCloakSlots.store(a_enabled, std::memory_order_relaxed); }

	bool         IsDrapeOverBackpack() noexcept { return g_drapeOverBackpack.load(std::memory_order_relaxed); }
	void         SetDrapeOverBackpack(bool a_enabled) noexcept { g_drapeOverBackpack.store(a_enabled, std::memory_order_relaxed); }
	float        GetCollisionMargin() noexcept { return g_collisionMargin.load(std::memory_order_relaxed); }
	void         SetCollisionMargin(float a_value) noexcept { g_collisionMargin.store(std::clamp(a_value, 0.0f, 5.0f), std::memory_order_relaxed); }
	float        GetSideContainment() noexcept { return g_sideContainment.load(std::memory_order_relaxed); }
	void         SetSideContainment(float a_value) noexcept { g_sideContainment.store(std::clamp(a_value, 0.0f, 1.0f), std::memory_order_relaxed); }
	float        GetRadiusScale() noexcept { return g_radiusScale.load(std::memory_order_relaxed); }
	void         SetRadiusScale(float a_value) noexcept { g_radiusScale.store(std::clamp(a_value, 0.0f, 3.0f), std::memory_order_relaxed); }
	float        GetReleaseSmoothMs() noexcept { return g_releaseSmoothMs.load(std::memory_order_relaxed); }
	void         SetReleaseSmoothMs(float a_value) noexcept { g_releaseSmoothMs.store(std::clamp(a_value, 0.0f, 500.0f), std::memory_order_relaxed); }
	float        GetMaxPushDistance() noexcept { return g_maxPushDistance.load(std::memory_order_relaxed); }
	void         SetMaxPushDistance(float a_value) noexcept { g_maxPushDistance.store(std::clamp(a_value, 1.0f, 30.0f), std::memory_order_relaxed); }
	std::int32_t GetTargetHullTrisPerBone() noexcept { return g_targetHullTrisPerBone.load(std::memory_order_relaxed); }
	float        GetContactFrictionStrength() noexcept { return g_contactFrictionStrength.load(std::memory_order_relaxed); }
	float        GetContactFrictionRadius() noexcept { return g_contactFrictionRadius.load(std::memory_order_relaxed); }
	float        GetTangentSmoothMs() noexcept { return g_tangentSmoothMs.load(std::memory_order_relaxed); }
	float        GetNormalSmoothMs() noexcept { return g_normalSmoothMs.load(std::memory_order_relaxed); }

	bool         IsDebugCheckATestOffset() noexcept { return g_debugCheckATestOffset.load(std::memory_order_relaxed); }
	float        GetDebugCheckATestOffsetZ() noexcept { return g_debugCheckATestOffsetZ.load(std::memory_order_relaxed); }
	std::int32_t GetProbeFrameCount() noexcept { return g_probeFrameCount.load(std::memory_order_relaxed); }

	void ResetToDefaults() noexcept
	{
		g_enabled.store(true, std::memory_order_relaxed);
		g_debugLogging.store(true, std::memory_order_relaxed);
		g_backpackMaxY.store(-2.5f, std::memory_order_relaxed);
		g_includeAmuletSlot.store(false, std::memory_order_relaxed);
		g_includeCloakSlots.store(false, std::memory_order_relaxed);
		g_drapeOverBackpack.store(false, std::memory_order_relaxed);
		g_collisionMargin.store(1.00f, std::memory_order_relaxed);
		g_sideContainment.store(0.65f, std::memory_order_relaxed);
		g_radiusScale.store(1.0f, std::memory_order_relaxed);
		g_releaseSmoothMs.store(80.0f, std::memory_order_relaxed);
		g_maxPushDistance.store(16.0f, std::memory_order_relaxed);
	}

	bool Save()
	{
		std::ofstream out(kIniPath, std::ios::binary | std::ios::trunc);
		if (!out.is_open()) {
			logs::error("[Settings] Failed to open '{}' for saving settings", kIniPath);
			return false;
		}

		out << "[General]\n";
		out << "bEnabled = " << (IsEnabled() ? "true" : "false") << "\n";
		out << "bEnableNPCs = " << (IsEnableNPCs() ? "true" : "false") << "\n";
		out << "bFollowersOnly = " << (IsFollowersOnly() ? "true" : "false") << "\n";
		out << "bEnableSMFMenu = " << (IsEnableSMFMenu() ? "true" : "false") << "\n";
		out << "fMaxNPCDistance = " << std::format("{:.1f}", GetMaxNPCDistance()) << "\n";
		out << "bDebugLogging = " << (IsDebugLogging() ? "true" : "false") << "\n\n";

		out << "[Extraction]\n";
		out << "fPruneMinX = " << std::format("{:.1f}", GetPruneMinX()) << "\n";
		out << "fPruneMaxX = " << std::format("{:.1f}", GetPruneMaxX()) << "\n";
		out << "fPruneMinY = " << std::format("{:.1f}", GetPruneMinY()) << "\n";
		out << "fPruneMaxY = " << std::format("{:.1f}", GetPruneMaxY()) << "\n";
		out << "fPruneMinZ = " << std::format("{:.1f}", GetPruneMinZ()) << "\n";
		out << "fPruneMaxZ = " << std::format("{:.1f}", GetPruneMaxZ()) << "\n";
		out << "fBackpackMaxY = " << std::format("{:.1f}", GetBackpackMaxY()) << "\n";
		out << "bIncludeAmuletSlot = " << (IsIncludeAmuletSlot() ? "true" : "false") << "\n";
		out << "bIncludeCloakSlots = " << (IsIncludeCloakSlots() ? "true" : "false") << "\n\n";

		out << "[Solver]\n";
		out << "bDrapeOverBackpack = " << (IsDrapeOverBackpack() ? "true" : "false") << "\n";
		out << "fCollisionMargin = " << std::format("{:.2f}", GetCollisionMargin()) << "\n";
		out << "fSideContainment = " << std::format("{:.2f}", GetSideContainment()) << "\n";
		out << "fRadiusScale = " << std::format("{:.2f}", GetRadiusScale()) << "\n";
		out << "fReleaseSmoothMs = " << std::format("{:.1f}", GetReleaseSmoothMs()) << "\n";
		out << "fMaxPushDistance = " << std::format("{:.1f}", GetMaxPushDistance()) << "\n";
		out << "iTargetHullTrisPerBone = " << GetTargetHullTrisPerBone() << "\n\n";

		out << "[Debug]\n";
		out << "bDebugCheckATestOffset = " << (IsDebugCheckATestOffset() ? "true" : "false") << "\n";
		out << "fDebugCheckATestOffsetZ = " << std::format("{:.1f}", GetDebugCheckATestOffsetZ()) << "\n";
		out << "iProbeFrameCount = " << GetProbeFrameCount() << "\n";
		out.flush();

		logs::info("[Settings] Saved settings to '{}'", kIniPath);
		return true;
	}
}
