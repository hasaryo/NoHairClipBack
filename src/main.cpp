// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "ActorTracker.h"
#include "SMFMenu.h"
#include "Settings.h"

namespace
{
	bool SetupLog()
	{
		auto path = logs::log_directory();
		if (!path) {
			return false;
		}

		*path /= "NoHairClipBack.log";

		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));

		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");

		spdlog::set_default_logger(std::move(logger));
		return true;
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}

		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			logs::info("SKSE event: kDataLoaded");
			NoHairClipBack::ActorTracker::Register();
			NoHairClipBack::SMFMenu::Register();
			break;

		case SKSE::MessagingInterface::kPostLoadGame:
			logs::info("SKSE event: kPostLoadGame (success={})", a_msg->data != nullptr);
			if (a_msg->data != nullptr) {
				NoHairClipBack::ActorTracker::OnPostLoadGame();
			}
			break;

		case SKSE::MessagingInterface::kNewGame:
			logs::info("SKSE event: kNewGame");
			NoHairClipBack::ActorTracker::OnNewGame();
			break;

		default:
			break;
		}
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, SKSE::InitInfo{ .log = false });

	if (!SetupLog()) {
		return false;
	}

	const auto runtimeVer = REL::Module::get().version();
	logs::info(
		"{} v{} loaded | Skyrim runtime v{}",
		SKSE::GetPluginName(),
		SKSE::GetPluginVersion().string("."),
		runtimeVer.string("."));

	NoHairClipBack::Settings::Load();

	if (const auto* messaging = SKSE::GetMessagingInterface()) {
		if (!messaging->RegisterListener(OnSKSEMessage)) {
			logs::error("Failed to register SKSE messaging listener");
			return false;
		}
		logs::info("Registered SKSE messaging listener");
	} else {
		logs::error("SKSE::GetMessagingInterface() returned null");
		return false;
	}

	return true;
}
