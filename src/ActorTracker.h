// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

namespace NoHairClipBack
{
	class ActorTracker final :
		public RE::BSTEventSink<RE::TESEquipEvent>,
		public RE::BSTEventSink<SKSE::NiNodeUpdateEvent>,
		public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
		public RE::BSTEventSink<RE::TESObjectLoadedEvent>,
		public RE::BSTEventSink<RE::TESDeathEvent>
	{
	public:
		static ActorTracker* GetSingleton();
		static void          Register();
		static void          OnPostLoadGame();
		static void          OnNewGame();
		static void          SetModEnabled(bool a_enabled);
		static void          RefreshPlayerState(const char* a_reason = "Manual");

		static void OnPlayerUpdateTick(RE::PlayerCharacter* a_player);
		static void OnPlayerItemEquippedSync(RE::PlayerCharacter* a_player);
		static void OnNPC3DAttached(RE::Character* a_npc);
		static void OnNPCItemEquipped(RE::Character* a_npc);
		static void OnActor3DDetaching(RE::FormID a_actorID);

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESEquipEvent*               a_event,
			RE::BSTEventSource<RE::TESEquipEvent>* a_eventSource) override;

		RE::BSEventNotifyControl ProcessEvent(
			const SKSE::NiNodeUpdateEvent*               a_event,
			RE::BSTEventSource<SKSE::NiNodeUpdateEvent>* a_eventSource) override;

		RE::BSEventNotifyControl ProcessEvent(
			const RE::MenuOpenCloseEvent*               a_event,
			RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_eventSource) override;

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESObjectLoadedEvent*               a_event,
			RE::BSTEventSource<RE::TESObjectLoadedEvent>* a_eventSource) override;

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESDeathEvent*               a_event,
			RE::BSTEventSource<RE::TESDeathEvent>* a_eventSource) override;

	private:
		ActorTracker() = default;
		~ActorTracker() override = default;
		ActorTracker(const ActorTracker&) = delete;
		ActorTracker(ActorTracker&&) = delete;
		ActorTracker& operator=(const ActorTracker&) = delete;
		ActorTracker& operator=(ActorTracker&&) = delete;
	};
}
