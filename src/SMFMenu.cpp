// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "SMFMenu.h"

#include "ActorTracker.h"
#include "SKSEMenuFramework.h"
#include "Settings.h"

#include <chrono>

namespace NoHairClipBack::SMFMenu
{
	namespace
	{
		std::chrono::steady_clock::time_point g_saveFeedbackTime{};
		bool                                  g_saveFeedbackOk = false;
		bool                                  g_showSaveFeedback = false;

		void HelpText(const char* a_text)
		{
			ImGuiMCP::TextDisabled("%s", a_text);
		}

		void __stdcall RenderSettings()
		{
			// --- General ---
			ImGuiMCP::SeparatorText("General");

			bool enabled = Settings::IsEnabled();
			if (ImGuiMCP::Checkbox("Enable No Hair Clipping Backpacks", &enabled)) {
				ActorTracker::SetModEnabled(enabled);
			}
			HelpText("Master switch: toggles runtime backpack hair collision on or off immediately.");

			bool debugLog = Settings::IsDebugLogging();
			if (ImGuiMCP::Checkbox("Debug Logging", &debugLog)) {
				Settings::SetDebugLogging(debugLog);
			}
			HelpText("Writes diagnostic traces to NoHairClipBack.log.");

			ImGuiMCP::Spacing();

			// --- Backpack Hair Behavior ---
			ImGuiMCP::SeparatorText("Backpack Hair Behavior");

			bool drapeOver = Settings::IsDrapeOverBackpack();
			if (ImGuiMCP::Checkbox("Drape Over Backpack", &drapeOver)) {
				Settings::SetDrapeOverBackpack(drapeOver);
			}
			HelpText("OFF (default): Tuck back hair behind the backpack. ON: Drape over the outer rear surface.");

			float margin = Settings::GetCollisionMargin();
			if (ImGuiMCP::SliderFloat("Clearance Margin", &margin, 0.0f, 4.0f, "%.2f")) {
				Settings::SetCollisionMargin(margin);
			}
			HelpText("Extra clearance outside the backpack envelope surface in Skyrim units (default: 1.00).");

			float sideContainment = Settings::GetSideContainment();
			if (ImGuiMCP::SliderFloat("Side Leak Containment", &sideContainment, 0.0f, 1.0f, "%.2f")) {
				Settings::SetSideContainment(sideContainment);
			}
			HelpText("Tucks edge back-hair strands inward behind the backpack silhouette (default: 0.65).");

			float smoothMs = Settings::GetReleaseSmoothMs();
			if (ImGuiMCP::SliderFloat("Release Smoothing (ms)", &smoothMs, 10.0f, 200.0f, "%.0f ms")) {
				Settings::SetReleaseSmoothMs(smoothMs);
			}
			HelpText("Smooth release time constant in milliseconds (default: 80 ms).");

			float radiusScale = Settings::GetRadiusScale();
			if (ImGuiMCP::SliderFloat("Hair Strand Radius Scale", &radiusScale, 0.0f, 3.0f, "%.2f")) {
				Settings::SetRadiusScale(radiusScale);
			}
			HelpText("Multiplier applied to each hair bone's cross-sectional radius (default: 1.00).");

			float maxPush = Settings::GetMaxPushDistance();
			if (ImGuiMCP::SliderFloat("Max Push Distance", &maxPush, 1.0f, 30.0f, "%.1f")) {
				Settings::SetMaxPushDistance(maxPush);
			}
			HelpText("Maximum single-bone pushback distance in Skyrim units (default: 16.0).");

			ImGuiMCP::Spacing();

			// --- Gear Detection ---
			ImGuiMCP::SeparatorText("Gear Detection");

			bool includeCloaks = Settings::IsIncludeCloakSlots();
			if (ImGuiMCP::Checkbox("Include Cloaks & Capes (Slots 46/48/60)", &includeCloaks)) {
				Settings::SetIncludeCloakSlots(includeCloaks);
				ActorTracker::RefreshPlayerState("SMF:CloakSlots");
			}
			HelpText("Also extract cloaks, capes, and back gear in slots 46, 48, and 60 alongside backpacks (slot 47).");

			float backpackMaxY = Settings::GetBackpackMaxY();
			if (ImGuiMCP::SliderFloat("Chest Strap Prune Max Y", &backpackMaxY, -15.0f, 5.0f, "%.1f")) {
				Settings::SetBackpackMaxY(backpackMaxY);
				ActorTracker::RefreshPlayerState("SMF:BackpackMaxY");
			}
			HelpText("Forward Y cutoff in Spine2 rest space to prune front shoulder straps (default: -2.5).");

			ImGuiMCP::Spacing();
			ImGuiMCP::Separator();
			ImGuiMCP::Spacing();

			// --- Persistence Actions ---
			if (ImGuiMCP::Button("Save Settings")) {
				g_saveFeedbackOk = Settings::Save();
				g_saveFeedbackTime = std::chrono::steady_clock::now();
				g_showSaveFeedback = true;
			}

			ImGuiMCP::SameLine();

			if (ImGuiMCP::Button("Reset to Defaults")) {
				Settings::ResetToDefaults();
				ActorTracker::SetModEnabled(Settings::IsEnabled());
				ActorTracker::RefreshPlayerState("SMF:ResetDefaults");
				g_saveFeedbackOk = Settings::Save();
				g_saveFeedbackTime = std::chrono::steady_clock::now();
				g_showSaveFeedback = true;
			}

			if (g_showSaveFeedback) {
				const double elapsed = std::chrono::duration<double>(
					std::chrono::steady_clock::now() - g_saveFeedbackTime).count();
				if (elapsed < 3.0) {
					ImGuiMCP::SameLine();
					if (g_saveFeedbackOk) {
						ImGuiMCP::TextColored(ImGuiMCP::ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Saved to NoHairClipBack.ini");
					} else {
						ImGuiMCP::TextColored(ImGuiMCP::ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Failed to save INI!");
					}
				} else {
					g_showSaveFeedback = false;
				}
			}
		}
	}

	void Register()
	{
		if (!Settings::IsEnableSMFMenu()) {
			logs::info("[SMF] SKSE Menu Framework registration skipped (bEnableSMFMenu=false)");
			return;
		}
		if (auto* dataHandler = RE::TESDataHandler::GetSingleton();
		    dataHandler && dataHandler->LookupModByName("NoHairClipBack.esp") != nullptr) {
			logs::info("[SMF] NoHairClipBack.esp is active (MCM Helper mode); skipping SKSE Menu Framework registration");
			return;
		}
		if (!SKSEMenuFramework::IsInstalled()) {
			logs::info("[SMF] SKSE Menu Framework not detected; skipping ImGui menu registration");
			return;
		}

		SKSEMenuFramework::SetSection("No Hair Clipping Backpacks (FSMP)");
		SKSEMenuFramework::AddSectionItem("Settings", RenderSettings);
		logs::info("[SMF] Registered 'No Hair Clipping Backpacks (FSMP)' menu with SKSE Menu Framework");
	}
}
