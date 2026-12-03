// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "ActorTracker.h"
#include "ArmorExtractor.h"
#include "ArmorHullBuilder.h"
#include "HairChainDiscovery.h"
#include "HairCollisionSolver.h"
#include "MeshUtils.h"
#include "Settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_map>

namespace NoHairClipBack
{
	namespace
	{
		constexpr std::uint32_t kMaxRebuildRetries = 12;
		constexpr double        kRetryIntervalMs = 150.0;

		struct ActorFingerprint
		{
			const RE::BSFadeNode*          fadeNode{ nullptr };
			const RE::NiAVObject*          headBone{ nullptr };
			std::vector<UpperBodyArmorSig> armors;
			std::vector<HairGeomSig>       hairGeoms;
			bool operator==(const ActorFingerprint&) const noexcept = default;
		};

		struct ActorState
		{
			RE::FormID                            actorFormID{ 0 };
			RE::NiPointer<RE::BSFadeNode>         fadeNode;
			ActorFingerprint                      fingerprint;
			bool                                  hasFingerprint{ false };
			DiscoveredHairRig                     hairRig;
			ExtractedArmorSet                     armorSet;
			CompiledArmorHulls                    compiledHulls;
			ActorSolverRuntime                    solverRuntime;
			std::uint64_t                         lastProcessedFrame{ 0 };
			std::uint32_t                         onVisibleFrames{ 0 };
			std::chrono::steady_clock::time_point lastSolveTime{};
			bool                                  hasLastSolveTime{ false };

			bool                                  retryActive{ false };
			std::uint32_t                         retryAttempts{ 0 };
			std::chrono::steady_clock::time_point lastRetryTime{};
		};

		std::mutex                                            g_stateMutex;
		std::unordered_map<RE::FormID, ActorState>            g_actorStates;
		std::unordered_map<const RE::BSFadeNode*, RE::FormID> g_fadeNodeToActor;
		std::atomic<std::uint32_t>                            g_trackedFadeNodeCount{ 0 };
		std::atomic<const RE::BSFadeNode*>                    g_singleFadeNode{ nullptr };
		std::atomic<std::uint64_t>                            g_frameCounter{ 1 };
		std::atomic<bool>                                     g_playerRefreshPending{ false };
		std::atomic<bool>                                     g_deferredHairRetryPending{ false };
		std::atomic<std::uint32_t>                            g_unpausedFramesSinceEmpty{ 0 };
		std::atomic<bool>                                     g_deferredMcmSyncPending{ false };
		std::chrono::steady_clock::time_point                 g_deferredMcmSyncDue{};

		void RefreshFadeNodeIndexLocked()
		{
			g_fadeNodeToActor.clear();
			std::uint32_t       count = 0;
			const RE::BSFadeNode* single = nullptr;

			for (const auto& [actorID, state] : g_actorStates) {
				if (state.fadeNode && !state.hairRig.shapes.empty()) {
					g_fadeNodeToActor.emplace(state.fadeNode.get(), actorID);
					single = state.fadeNode.get();
					++count;
				}
			}

			g_singleFadeNode.store(count == 1 ? single : nullptr, std::memory_order_release);
			g_trackedFadeNodeCount.store(count, std::memory_order_release);
		}

		void CleanupActorLocked(RE::FormID a_actorID)
		{
			if (g_actorStates.erase(a_actorID) > 0) {
				RefreshFadeNodeIndexLocked();
			}
		}

		void ClearAllActors()
		{
			std::scoped_lock lock(g_stateMutex);
			g_actorStates.clear();
			RefreshFadeNodeIndexLocked();
			g_deferredHairRetryPending.store(false, std::memory_order_release);
			g_unpausedFramesSinceEmpty.store(0, std::memory_order_release);
		}

		void RebuildActorState(RE::Actor* a_actor, const char* a_reason, bool a_fromRetry = false)
		{
			if (!a_actor || !Settings::IsEnabled()) {
				return;
			}
			if (!a_actor->IsPlayerRef() && !Settings::IsEnableNPCs()) {
				return;
			}

			const RE::FormID actorID = a_actor->GetFormID();
			auto*            root3D = a_actor->Get3D(false);
			auto*            fadeNode = root3D ? root3D->AsFadeNode() : nullptr;

			if (!fadeNode) {
				std::scoped_lock lock(g_stateMutex);
				auto&            st = g_actorStates[actorID];
				st.actorFormID = actorID;
				if (!a_fromRetry) {
					st.retryActive = true;
					st.retryAttempts = 0;
					st.lastRetryTime = std::chrono::steady_clock::now();
				}
				return;
			}

			ActorFingerprint newFp;
			newFp.fadeNode = fadeNode;
			newFp.headBone = root3D->GetObjectByName("NPC Head [Head]");
			newFp.armors = ArmorExtractor::CollectUpperBodyArmorSignature(a_actor);
			newFp.hairGeoms = HairChainDiscovery::CollectActorHairSignature(a_actor);

			{
				std::scoped_lock lock(g_stateMutex);
				if (const auto it = g_actorStates.find(actorID);
				    it != g_actorStates.end() &&
				    it->second.hasFingerprint &&
				    !it->second.hairRig.shapes.empty() &&
				    it->second.fingerprint == newFp) {
					if (Settings::IsDebugLogging()) {
						logs::info("[RebuildSkip:{}] actor=0x{:08X} unchanged", a_reason, actorID);
					}
					return;
				}
			}

			auto hairRig = HairChainDiscovery::DiscoverActorHairRig(a_actor);
			auto armorSet = ArmorExtractor::ExtractUpperBodyArmor(a_actor, hairRig.hairGeomSet);
			auto compiledHulls = ArmorHullBuilder::BuildArmorHulls(armorSet);

			const bool noHairFound = hairRig.shapes.empty();
			if (a_actor->IsPlayerRef()) {
				if (noHairFound) {
					g_deferredHairRetryPending.store(true, std::memory_order_release);
					if (!a_fromRetry) {
						g_unpausedFramesSinceEmpty.store(0, std::memory_order_release);
					}
				} else {
					g_deferredHairRetryPending.store(false, std::memory_order_release);
					g_unpausedFramesSinceEmpty.store(0, std::memory_order_release);
				}
			}

			{
				std::scoped_lock lock(g_stateMutex);
				auto&            st = g_actorStates[actorID];
				st.actorFormID = actorID;
				st.fadeNode.reset(fadeNode);
				st.fingerprint = std::move(newFp);
				st.hasFingerprint = true;
				st.hairRig = std::move(hairRig);
				st.armorSet = std::move(armorSet);
				st.compiledHulls = std::move(compiledHulls);
				HairCollisionSolver::SyncRuntimeToRig(st.hairRig, st.solverRuntime);
				st.lastProcessedFrame = 0;
				st.onVisibleFrames = 0;
				st.hasLastSolveTime = false;

				if (noHairFound && !a_fromRetry) {
					st.retryActive = true;
					st.retryAttempts = 0;
					st.lastRetryTime = std::chrono::steady_clock::now();
				} else if (!noHairFound) {
					st.retryActive = false;
					st.retryAttempts = 0;
				}
				RefreshFadeNodeIndexLocked();
			}

			if (Settings::IsDebugLogging()) {
				std::scoped_lock lock(g_stateMutex);
				if (auto it = g_actorStates.find(actorID); it != g_actorStates.end()) {
					logs::info(
						"[Rebuild:{}] actor=0x{:08X} player={} fadeNode=0x{:X}",
						a_reason,
						actorID,
						a_actor->IsPlayerRef(),
						reinterpret_cast<std::uintptr_t>(fadeNode));
					HairChainDiscovery::LogDiscoveredHairRig(it->second.hairRig);
					if (it->second.armorSet.boneSubHulls.empty()) {
						logs::info("[ArmorExtract] actor=0x{:08X} no upper-body armor sub-hulls extracted", actorID);
					} else {
						ArmorExtractor::LogArmorReconstructionCheckB(a_actor, it->second.armorSet);
					}
				}
			}
		}

		void SchedulePlayerRefresh(const char* a_reason)
		{
			if (!Settings::IsEnabled()) {
				return;
			}
			if (g_playerRefreshPending.exchange(true, std::memory_order_acq_rel)) {
				return;
			}
			if (auto* tasks = SKSE::GetTaskInterface()) {
				const std::string reasonStr(a_reason ? a_reason : "unknown");
				tasks->AddTask([reasonStr]() {
					g_playerRefreshPending.store(false, std::memory_order_release);
					if (auto* player = RE::PlayerCharacter::GetSingleton()) {
						RebuildActorState(player, reasonStr.c_str());
					}
				});
			} else {
				g_playerRefreshPending.store(false, std::memory_order_release);
			}
		}

		void SyncSettingsFromMCM(const char* a_source)
		{
			const bool prevEnabled = Settings::IsEnabled();
			const bool prevCloaks = Settings::IsIncludeCloakSlots();
			const bool changed = Settings::ReloadFromMCM();
			const bool curEnabled = Settings::IsEnabled();
			const bool curCloaks = Settings::IsIncludeCloakSlots();

			if (changed && prevEnabled != curEnabled) {
				if (!curEnabled) {
					logs::info("[MCM:{}] bEnabled toggled true -> false (clearing cached solver state)", a_source);
					ClearAllActors();
				} else {
					logs::info("[MCM:{}] bEnabled toggled false -> true (rebuilding player state)", a_source);
					SchedulePlayerRefresh("MCM:Enabled");
				}
			} else if (changed && curEnabled && prevCloaks != curCloaks) {
				logs::info("[MCM:{}] bIncludeCloakSlots toggled {} -> {} (rebuilding player state)", a_source, prevCloaks, curCloaks);
				SchedulePlayerRefresh("MCM:CloakSlots");
			}
		}

		struct CheckASnapshot
		{
			std::string   shapeName;
			bool          isWig{ false };
			std::uint32_t preFrameID{ 0 };
			std::uint32_t numMatrices{ 0 };
			bool          worldPtrMatch{ false };
			bool          boneMatricesValid{ false };
		};

		REL::Relocation<void (*)(RE::BSFadeNode*, RE::NiCullingProcess&, std::int32_t)> g_origFadeNodeOnVisible;
		REL::Relocation<void (*)(RE::PlayerCharacter*, float)>                          g_origPlayerUpdate;
		REL::Relocation<void (*)(RE::PlayerCharacter*, bool)>                           g_origPlayerOnItemEquipped;
		REL::Relocation<void (*)(RE::Character*, RE::NiAVObject*, bool)>                g_origCharacterSet3D;
		REL::Relocation<void (*)(RE::Character*, bool)>                                 g_origCharacterOnItemEquipped;

		void Hook_FadeNodeOnVisible(RE::BSFadeNode* a_this, RE::NiCullingProcess& a_process, std::int32_t a_alphaGroupIndex)
		{
			const auto trackedCount = g_trackedFadeNodeCount.load(std::memory_order_acquire);
			if (!a_this || trackedCount == 0 || !Settings::IsEnabled() ||
			    (trackedCount == 1 && a_this != g_singleFadeNode.load(std::memory_order_acquire))) {
				g_origFadeNodeOnVisible(a_this, a_process, a_alphaGroupIndex);
				return;
			}

			bool                        shouldLogCheckA = false;
			bool                        appliedTestOffset = false;
			RE::FormID                  matchedActorID = 0;
			std::vector<CheckASnapshot> checkASnapshots;
			std::string                 sampleBoneName;
			float                       samplePreZ = 0.0f;
			float                       samplePostZ = 0.0f;

			{
				std::scoped_lock lock(g_stateMutex);
				const auto       mapIt = g_fadeNodeToActor.find(a_this);
				if (mapIt != g_fadeNodeToActor.end()) {
					matchedActorID = mapIt->second;
					auto stateIt = g_actorStates.find(matchedActorID);
					if (stateIt != g_actorStates.end()) {
						auto&      st = stateIt->second;
						auto*      ui = RE::UI::GetSingleton();
						const bool paused = ui && ui->GameIsPaused();
						const auto frame = g_frameCounter.load(std::memory_order_relaxed);
						const auto now = std::chrono::steady_clock::now();

						if (paused) {
							// Bug #4 fix: Re-apply last solved bone transforms while paused (Console / TFC / Photo Mode).
							if (st.solverRuntime.hasCachedPose) {
								HairCollisionSolver::ApplyCachedSolvedPose(st.hairRig, st.solverRuntime);
							} else if (!st.compiledHulls.hulls.empty() && !Settings::IsDebugCheckATestOffset()) {
								if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(matchedActorID)) {
									HairCollisionSolver::SolveActorHair(actor, st.hairRig, st.compiledHulls, 0.0f, st.solverRuntime);
								}
							}
						} else if (st.lastProcessedFrame != frame) {
							st.lastProcessedFrame = frame;

							float dt = 0.016f;
							if (st.hasLastSolveTime) {
								dt = std::clamp(
									std::chrono::duration<float>(now - st.lastSolveTime).count(),
									0.0005f,
									0.1f);
							}
							st.lastSolveTime = now;
							st.hasLastSolveTime = true;

							HairChainDiscovery::UpdateHairMotionProbe(st.hairRig, Settings::GetProbeFrameCount());
							++st.onVisibleFrames;

							const std::uint32_t probeLimit = static_cast<std::uint32_t>(Settings::GetProbeFrameCount());
							shouldLogCheckA = Settings::IsDebugLogging() &&
								(st.onVisibleFrames == 1 || st.onVisibleFrames == 10 || st.onVisibleFrames == probeLimit);

							if (Settings::IsDebugCheckATestOffset()) {
								const float offsetZ = Settings::GetDebugCheckATestOffsetZ();
								for (std::size_t bi = 0; bi < st.hairRig.bones.size(); ++bi) {
									auto& b = st.hairRig.bones[bi];
									if (!b.isKinematicRoot && b.hasObservedMotion && b.bone) {
										if (!appliedTestOffset) {
											sampleBoneName = b.boneName;
											samplePreZ = b.bone->world.translate.z;
											samplePostZ = samplePreZ + offsetZ;
											appliedTestOffset = true;
										}
										b.bone->world.translate.z += offsetZ;
										if (bi < st.solverRuntime.bones.size()) {
											st.solverRuntime.bones[bi].cachedSolvedWorld = b.bone->world;
											st.solverRuntime.bones[bi].hasCachedSolvedWorld = true;
											st.solverRuntime.hasCachedPose = true;
										}
									}
								}
							} else if (!st.compiledHulls.hulls.empty()) {
								if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(matchedActorID)) {
									HairCollisionSolver::SolveActorHair(actor, st.hairRig, st.compiledHulls, dt, st.solverRuntime);
								}
							}

							if (shouldLogCheckA) {
								for (const auto& s : st.hairRig.shapes) {
									if (!s.geom) {
										continue;
									}
									const auto* skinInst = s.geom->GetGeometryRuntimeData().skinInstance.get();
									if (!skinInst) {
										continue;
									}
									CheckASnapshot snap;
									snap.shapeName = s.shapeName;
									snap.isWig = s.isWig;
									snap.preFrameID = skinInst->frameID;
									snap.numMatrices = skinInst->numMatrices;
									snap.boneMatricesValid = (skinInst->boneMatrices != nullptr);
									snap.worldPtrMatch = true;
									if (skinInst->bones && skinInst->boneWorldTransforms) {
										for (const auto bi : s.boneIndicesInSkin) {
											if (bi < skinInst->numMatrices) {
												if (skinInst->boneWorldTransforms[bi] != &skinInst->bones[bi]->world) {
													snap.worldPtrMatch = false;
													break;
												}
											}
										}
									} else {
										snap.worldPtrMatch = false;
									}
									checkASnapshots.push_back(std::move(snap));
								}
							}
						}
					}
				}
			}

			g_origFadeNodeOnVisible(a_this, a_process, a_alphaGroupIndex);

			if (shouldLogCheckA && !checkASnapshots.empty()) {
				std::scoped_lock lock(g_stateMutex);
				if (auto it = g_actorStates.find(matchedActorID); it != g_actorStates.end()) {
					const auto& shapes = it->second.hairRig.shapes;
					for (std::size_t i = 0; i < checkASnapshots.size() && i < shapes.size(); ++i) {
						const auto&         snap = checkASnapshots[i];
						const auto*         skinInst = shapes[i].geom ? shapes[i].geom->GetGeometryRuntimeData().skinInstance.get() : nullptr;
						const std::uint32_t postFrameID = skinInst ? skinInst->frameID : 0;
						logs::info(
							"  [CheckA:Frame{}] shape='{}' wig={} preFrameID={} postFrameID={} numMatrices={} worldPtrMatch={} boneMatricesValid={} testOffsetApplied={} sampleBone='{}' preZ={:.2f} postZ={:.2f}",
							it->second.onVisibleFrames,
							snap.shapeName,
							snap.isWig,
							snap.preFrameID,
							postFrameID,
							snap.numMatrices,
							snap.worldPtrMatch,
							snap.boneMatricesValid,
							appliedTestOffset,
							sampleBoneName.empty() ? "<none>" : sampleBoneName,
							samplePreZ,
							samplePostZ);
					}
				}
			}
		}

		void Hook_PlayerUpdate(RE::PlayerCharacter* a_this, float a_delta)
		{
			g_frameCounter.fetch_add(1, std::memory_order_relaxed);
			g_origPlayerUpdate(a_this, a_delta);

			if (a_this) {
				ActorTracker::OnPlayerUpdateTick(a_this);
			}
		}

		void Hook_PlayerOnItemEquipped(RE::PlayerCharacter* a_this, bool a_playAnim)
		{
			g_origPlayerOnItemEquipped(a_this, a_playAnim);
			if (a_this && Settings::IsEnabled()) {
				ActorTracker::OnPlayerItemEquippedSync(a_this);
			}
		}

		void Hook_CharacterSet3D(RE::Character* a_this, RE::NiAVObject* a_object, bool a_queue3DTasks)
		{
			if (a_this && a_object == nullptr && !a_this->IsPlayerRef()) {
				ActorTracker::OnActor3DDetaching(a_this->GetFormID());
			}

			g_origCharacterSet3D(a_this, a_object, a_queue3DTasks);

			if (a_this && a_object != nullptr && !a_this->IsPlayerRef() &&
			    Settings::IsEnabled() && Settings::IsEnableNPCs()) {
				ActorTracker::OnNPC3DAttached(a_this);
			}
		}

		void Hook_CharacterOnItemEquipped(RE::Character* a_this, bool a_playAnim)
		{
			g_origCharacterOnItemEquipped(a_this, a_playAnim);
			if (a_this && !a_this->IsPlayerRef() &&
			    Settings::IsEnabled() && Settings::IsEnableNPCs()) {
				ActorTracker::OnNPCItemEquipped(a_this);
			}
		}

		void InstallHooks()
		{
			static std::atomic<bool> installed{ false };
			if (installed.exchange(true, std::memory_order_acq_rel)) {
				return;
			}

			REL::Relocation<std::uintptr_t> fadeVtbl{ RE::BSFadeNode::VTABLE[0] };
			g_origFadeNodeOnVisible = fadeVtbl.write_vfunc(0x34, Hook_FadeNodeOnVisible);

			REL::Relocation<std::uintptr_t> playerVtbl{ RE::PlayerCharacter::VTABLE[0] };
			g_origPlayerUpdate = playerVtbl.write_vfunc(0x0AD, Hook_PlayerUpdate);
			g_origPlayerOnItemEquipped = playerVtbl.write_vfunc(0x0B2, Hook_PlayerOnItemEquipped);

			REL::Relocation<std::uintptr_t> characterVtbl{ RE::Character::VTABLE[0] };
			g_origCharacterSet3D = characterVtbl.write_vfunc(0x06C, Hook_CharacterSet3D);
			g_origCharacterOnItemEquipped = characterVtbl.write_vfunc(0x0B2, Hook_CharacterOnItemEquipped);

			logs::info(
				"[ActorTracker] Installed vtable hooks: BSFadeNode::OnVisible(0x34 -> 0x{:X}), PlayerCharacter::Update(0x0AD -> 0x{:X}), PlayerCharacter::OnItemEquipped(0x0B2 -> 0x{:X}), Character::Set3D(0x06C -> 0x{:X}), Character::OnItemEquipped(0x0B2 -> 0x{:X})",
				g_origFadeNodeOnVisible.address(),
				g_origPlayerUpdate.address(),
				g_origPlayerOnItemEquipped.address(),
				g_origCharacterSet3D.address(),
				g_origCharacterOnItemEquipped.address());
		}
	}

	ActorTracker* ActorTracker::GetSingleton()
	{
		static ActorTracker singleton;
		return std::addressof(singleton);
	}

	void ActorTracker::Register()
	{
		InstallHooks();

		auto* singleton = GetSingleton();
		if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
			holder->AddEventSink<RE::TESEquipEvent>(singleton);
			holder->AddEventSink<RE::TESObjectLoadedEvent>(singleton);
			holder->AddEventSink<RE::TESDeathEvent>(singleton);
		}
		if (auto* niNodeSrc = SKSE::GetNiNodeUpdateEventSource()) {
			niNodeSrc->AddEventSink(singleton);
		}
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(singleton);
		}
		logs::info("[ActorTracker] Registered event sinks");
	}

	void ActorTracker::OnPostLoadGame()
	{
		ClearAllActors();
		Settings::ReloadFromMCM();
		SchedulePlayerRefresh("kPostLoadGame");
	}

	void ActorTracker::OnNewGame()
	{
		ClearAllActors();
		Settings::ReloadFromMCM();
		SchedulePlayerRefresh("kNewGame");
	}

	void ActorTracker::SetModEnabled(bool a_enabled)
	{
		const bool prev = Settings::IsEnabled();
		Settings::SetEnabled(a_enabled);
		if (prev == a_enabled) {
			return;
		}
		if (!a_enabled) {
			logs::info("[Settings] Mod disabled via menu (clearing cached solver state)");
			ClearAllActors();
		} else {
			logs::info("[Settings] Mod enabled via menu (rebuilding player state)");
			SchedulePlayerRefresh("Menu:Enabled");
		}
	}

	void ActorTracker::RefreshPlayerState(const char* a_reason)
	{
		if (Settings::IsEnabled()) {
			SchedulePlayerRefresh(a_reason ? a_reason : "Menu:Refresh");
		}
	}

	void ActorTracker::OnPlayerUpdateTick(RE::PlayerCharacter* a_player)
	{
		if (!a_player) {
			return;
		}

		if (g_deferredMcmSyncPending.load(std::memory_order_acquire)) {
			const auto nowMcm = std::chrono::steady_clock::now();
			bool       syncDue = false;
			{
				std::scoped_lock lock(g_stateMutex);
				if (g_deferredMcmSyncPending.load(std::memory_order_relaxed) && nowMcm >= g_deferredMcmSyncDue) {
					g_deferredMcmSyncPending.store(false, std::memory_order_release);
					syncDue = true;
				}
			}
			if (syncDue) {
				SyncSettingsFromMCM("JournalMenu:CloseDeferred");
			}
		}

		if (!Settings::IsEnabled()) {
			return;
		}

		// Bug #3 fix: also perform a one-shot deferred re-check after the first 10 unpaused frames if hair was empty on load
		if (g_deferredHairRetryPending.load(std::memory_order_acquire)) {
			auto* ui = RE::UI::GetSingleton();
			if (!ui || !ui->GameIsPaused()) {
				const auto count = g_unpausedFramesSinceEmpty.fetch_add(1, std::memory_order_relaxed) + 1;
				if (count == 10) {
					g_deferredHairRetryPending.store(false, std::memory_order_release);
					RebuildActorState(a_player, "DeferredUnpausedCheck", true);
					return;
				}
			}
		}

		const RE::FormID playerID = a_player->GetFormID();
		bool             retryDue = false;
		const auto       now = std::chrono::steady_clock::now();

		{
			std::scoped_lock lock(g_stateMutex);
			if (auto it = g_actorStates.find(playerID); it != g_actorStates.end() && it->second.retryActive) {
				const double elapsedMs = std::chrono::duration<double, std::milli>(now - it->second.lastRetryTime).count();
				if (elapsedMs >= kRetryIntervalMs) {
					it->second.lastRetryTime = now;
					++it->second.retryAttempts;
					if (it->second.retryAttempts > kMaxRebuildRetries) {
						it->second.retryActive = false;
					} else {
						retryDue = true;
					}
				}
			}
		}

		if (retryDue) {
			RebuildActorState(a_player, "Retry", true);
		}
	}

	void ActorTracker::OnPlayerItemEquippedSync(RE::PlayerCharacter* a_player)
	{
		if (a_player && Settings::IsEnabled()) {
			SchedulePlayerRefresh("Player::OnItemEquipped");
		}
	}

	void ActorTracker::OnNPC3DAttached(RE::Character*)
	{
		// Milestone 4: NPC queue plumbing
	}

	void ActorTracker::OnNPCItemEquipped(RE::Character*)
	{
		// Milestone 4: NPC queue plumbing
	}

	void ActorTracker::OnActor3DDetaching(RE::FormID a_actorID)
	{
		if (a_actorID == 0) {
			return;
		}
		std::scoped_lock lock(g_stateMutex);
		CleanupActorLocked(a_actorID);
	}

	RE::BSEventNotifyControl ActorTracker::ProcessEvent(
		const RE::TESEquipEvent* a_event,
		RE::BSTEventSource<RE::TESEquipEvent>*)
	{
		if (!a_event || !a_event->actor || !Settings::IsEnabled()) {
			return RE::BSEventNotifyControl::kContinue;
		}
		auto* actor = a_event->actor->As<RE::Actor>();
		if (actor && actor->IsPlayerRef()) {
			SchedulePlayerRefresh(a_event->equipped ? "TESEquipEvent:Equipped" : "TESEquipEvent:Unequipped");
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl ActorTracker::ProcessEvent(
		const SKSE::NiNodeUpdateEvent* a_event,
		RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*)
	{
		if (!a_event || !a_event->reference || !Settings::IsEnabled()) {
			return RE::BSEventNotifyControl::kContinue;
		}
		auto* actor = a_event->reference->As<RE::Actor>();
		if (actor && actor->IsPlayerRef()) {
			SchedulePlayerRefresh("NiNodeUpdateEvent");
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl ActorTracker::ProcessEvent(
		const RE::MenuOpenCloseEvent* a_event,
		RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		if (!a_event || a_event->opening) {
			return RE::BSEventNotifyControl::kContinue;
		}
		if (a_event->menuName == RE::JournalMenu::MENU_NAME) {
			if (auto* tasks = SKSE::GetTaskInterface()) {
				tasks->AddTask([]() {
					SyncSettingsFromMCM("JournalMenu:Close");
				});
			}
			{
				std::scoped_lock lock(g_stateMutex);
				g_deferredMcmSyncDue = std::chrono::steady_clock::now() + std::chrono::milliseconds(350);
				g_deferredMcmSyncPending.store(true, std::memory_order_release);
			}
			return RE::BSEventNotifyControl::kContinue;
		}
		if (!Settings::IsEnabled()) {
			return RE::BSEventNotifyControl::kContinue;
		}
		if (a_event->menuName == "RaceSex Menu" ||
		    a_event->menuName == "InventoryMenu" ||
		    a_event->menuName == "Loading Menu") {
			SchedulePlayerRefresh("MenuClose");
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl ActorTracker::ProcessEvent(
		const RE::TESObjectLoadedEvent* a_event,
		RE::BSTEventSource<RE::TESObjectLoadedEvent>*)
	{
		if (!a_event || !a_event->loaded || a_event->formID != 0x14 || !Settings::IsEnabled()) {
			return RE::BSEventNotifyControl::kContinue;
		}
		SchedulePlayerRefresh("TESObjectLoaded:Player");
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl ActorTracker::ProcessEvent(
		const RE::TESDeathEvent* a_event,
		RE::BSTEventSource<RE::TESDeathEvent>*)
	{
		if (!a_event || !a_event->actorDying) {
			return RE::BSEventNotifyControl::kContinue;
		}
		const RE::FormID id = a_event->actorDying->GetFormID();
		if (id != 0 && id != 0x14) {
			std::scoped_lock lock(g_stateMutex);
			CleanupActorLocked(id);
		}
		return RE::BSEventNotifyControl::kContinue;
	}
}
