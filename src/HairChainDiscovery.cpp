// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "HairChainDiscovery.h"
#include "MeshUtils.h"
#include "Settings.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <unordered_map>

namespace NoHairClipBack::HairChainDiscovery
{
	namespace
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;

		constexpr std::uint32_t kWigSlotMask =
			std::to_underlying(Slot::kHair) |
			std::to_underlying(Slot::kLongHair);

		constexpr std::uint32_t kNonWigArmorSlotMask =
			std::to_underlying(Slot::kBody) |
			std::to_underlying(Slot::kModChestPrimary) |
			std::to_underlying(Slot::kModBack) |
			std::to_underlying(Slot::kModChestSecondary) |
			std::to_underlying(Slot::kModShoulder);

		bool IsNonHairFaceGenPartName(std::string_view a_name) noexcept
		{
			static constexpr std::array<std::string_view, 12> kNonHairTokens{
				"MaleHead",
				"FemaleHead",
				"Eyes",
				"Brows",
				"Mouth",
				"Teeth",
				"Tongue",
				"Beard",
				"Scar",
				"Ears",
				"Lashes",
				"HeadRear"
			};
			for (const auto token : kNonHairTokens) {
				if (MeshUtils::ContainsCaseInsensitive(a_name, token)) {
					return true;
				}
			}
			return false;
		}

		bool HasHeadAndCandidateHairBone(
			RE::BSGeometry*             a_geom,
			std::vector<std::uint32_t>& a_outCandidateIndices,
			RE::NiAVObject*&            a_outHeadBone)
		{
			a_outCandidateIndices.clear();
			const auto* skinInst = a_geom ? a_geom->GetGeometryRuntimeData().skinInstance.get() : nullptr;
			const auto* skinData = skinInst ? skinInst->skinData.get() : nullptr;
			if (!skinInst || !skinData || !skinInst->bones) {
				return false;
			}

			const std::uint32_t boneCount = skinData->GetBoneCount();
			if (boneCount == 0 || boneCount >= 1024) {
				return false;
			}

			bool hasHead = false;
			for (std::uint32_t b = 0; b < boneCount; ++b) {
				auto* bone = skinInst->bones[b];
				if (!bone) {
					continue;
				}
				const std::string_view bname = MeshUtils::SafeStr(bone->name.c_str());
				if (bname == "NPC Head [Head]") {
					hasHead = true;
					if (!a_outHeadBone) {
						a_outHeadBone = bone;
					}
				} else if (!IsStandardSkeletonBoneName(bname)) {
					a_outCandidateIndices.push_back(b);
				}
			}
			return hasHead && !a_outCandidateIndices.empty();
		}

		std::optional<std::string> InferPredecessorName(std::string_view a_name)
		{
			// Match trailing digits (e.g. "..._02" -> "..._01", "... 2" -> "... 1", "...F2" -> "...F1")
			if (a_name.empty() || !std::isdigit(static_cast<unsigned char>(a_name.back()))) {
				return std::nullopt;
			}
			std::size_t digitStart = a_name.size();
			while (digitStart > 0 && std::isdigit(static_cast<unsigned char>(a_name[digitStart - 1]))) {
				--digitStart;
			}
			const auto numStr = a_name.substr(digitStart);
			int        val = 0;
			for (const char c : numStr) {
				val = val * 10 + (c - '0');
			}
			if (val <= 1) {
				return std::nullopt;
			}
			const int  prevVal = val - 1;
			std::string prevNum = std::to_string(prevVal);
			if (prevNum.size() < numStr.size()) {
				prevNum.insert(0, numStr.size() - prevNum.size(), '0');
			}
			std::string out(a_name.substr(0, digitStart));
			out += prevNum;
			return out;
		}
	}

	bool IsStandardSkeletonBoneName(std::string_view a_name) noexcept
	{
		if (a_name.empty()) {
			return true;
		}
		if (MeshUtils::ContainsCaseInsensitive(a_name, "hdtSSEPhysics_AutoRename_")) {
			return false;
		}

		static constexpr std::array<std::string_view, 30> kSkeletonPrefixes{
			"NPC Root",
			"NPC COM",
			"NPC Pelvis",
			"NPC Spine",
			"NPC Neck",
			"NPC Head",
			"NPC L Clavicle",
			"NPC R Clavicle",
			"NPC L UpperArm",
			"NPC R UpperArm",
			"NPC L Forearm",
			"NPC R Forearm",
			"NPC L Hand",
			"NPC R Hand",
			"NPC L Thigh",
			"NPC R Thigh",
			"NPC L Calf",
			"NPC R Calf",
			"NPC L Foot",
			"NPC R Foot",
			"NPC L Toe",
			"NPC R Toe",
			"NPC L Finger",
			"NPC R Finger",
			"L Breast",
			"R Breast",
			"NPC L Breast",
			"NPC R Breast",
			"NPC Belly",
			"CME "
		};
		for (const auto prefix : kSkeletonPrefixes) {
			if (MeshUtils::ContainsCaseInsensitive(a_name, prefix)) {
				return true;
			}
		}
		return false;
	}

	std::vector<HairGeomSig> CollectActorHairSignature(RE::Actor* a_actor)
	{
		std::vector<HairGeomSig> sig;
		if (!a_actor) {
			return sig;
		}

		RE::NiAVObject* headBonePtr = nullptr;
		if (auto* root = a_actor->Get3D(false)) {
			headBonePtr = root->GetObjectByName("NPC Head [Head]");
		}

		std::unordered_set<const RE::BSGeometry*> seenGeoms;
		std::vector<std::uint32_t>                candBones;

		if (auto* faceNode = a_actor->GetFaceNodeSkinned()) {
			RE::BSVisit::TraverseScenegraphGeometries(faceNode, [&](RE::BSGeometry* a_geom) {
				if (!a_geom || !seenGeoms.insert(a_geom).second) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				if (MeshUtils::IsCollisionProxyGeometry(a_geom)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const std::string_view gname = MeshUtils::SafeStr(a_geom->name.c_str());
				if (IsNonHairFaceGenPartName(gname)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				if (HasHeadAndCandidateHairBone(a_geom, candBones, headBonePtr)) {
					const auto* skinInst = a_geom->GetGeometryRuntimeData().skinInstance.get();
					sig.push_back(HairGeomSig{
						a_geom,
						skinInst,
						skinInst ? skinInst->numMatrices : 0 });
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		if (const auto& biped = a_actor->GetBiped(false)) {
			std::unordered_set<const RE::NiAVObject*> seenClones;
			for (std::uint32_t i = 0; i < RE::BIPED_OBJECTS::kEditorTotal; ++i) {
				const auto& bipObj = biped->objects[i];
				if (!bipObj.item || !bipObj.partClone) {
					continue;
				}
				auto* clone = bipObj.partClone.get();
				if (!seenClones.insert(clone).second) {
					continue;
				}
				const auto* armo = bipObj.item->As<RE::TESObjectARMO>();
				if (!armo) {
					continue;
				}
				const std::uint32_t slotMask = armo->GetSlotMask().underlying();
				const bool          hasHairSlot = (slotMask & kWigSlotMask) != 0;
				if (!hasHairSlot && (slotMask & kNonWigArmorSlotMask) != 0) {
					continue;
				}
				const bool          hasHDT = MeshUtils::HasHDTExtraDataInSubtree(clone);
				if (!hasHairSlot && !hasHDT) {
					continue;
				}

				RE::BSVisit::TraverseScenegraphGeometries(clone, [&](RE::BSGeometry* a_geom) {
					if (!a_geom || a_geom->GetAppCulled() || !seenGeoms.insert(a_geom).second) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
					if (MeshUtils::IsCollisionProxyGeometry(a_geom)) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
					if (HasHeadAndCandidateHairBone(a_geom, candBones, headBonePtr)) {
						if (hasHairSlot || MeshUtils::HasHDTExtraData(a_geom)) {
							const auto* skinInst = a_geom->GetGeometryRuntimeData().skinInstance.get();
							sig.push_back(HairGeomSig{
								a_geom,
								skinInst,
								skinInst ? skinInst->numMatrices : 0 });
						}
					}
					return RE::BSVisit::BSVisitControl::kContinue;
				});
			}
		}

		std::sort(sig.begin(), sig.end(), [](const HairGeomSig& a_l, const HairGeomSig& a_r) {
			return a_l.geom < a_r.geom;
		});
		return sig;
	}

	DiscoveredHairRig DiscoverActorHairRig(RE::Actor* a_actor)
	{
		DiscoveredHairRig rig;
		if (!a_actor) {
			return rig;
		}
		rig.actorFormID = a_actor->GetFormID();

		RE::NiAVObject* headBonePtr = nullptr;
		if (auto* root = a_actor->Get3D(false)) {
			headBonePtr = root->GetObjectByName("NPC Head [Head]");
		}

		struct CandidateGeom
		{
			RE::BSGeometry*           geom{ nullptr };
			bool                      isWig{ false };
			std::vector<std::uint32_t> candidateSkinBones;
		};
		std::vector<CandidateGeom>                   candidateGeoms;
		std::unordered_set<const RE::BSGeometry*>    seenGeoms;

		// 1. FaceGen hair headparts (do not skip culled shapes at discovery time; Dynamic Helmet Hair may un-cull them shortly after load)
		if (auto* faceNode = a_actor->GetFaceNodeSkinned()) {
			RE::BSVisit::TraverseScenegraphGeometries(faceNode, [&](RE::BSGeometry* a_geom) {
				if (!a_geom || !seenGeoms.insert(a_geom).second) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				if (MeshUtils::IsCollisionProxyGeometry(a_geom)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const std::string_view gname = MeshUtils::SafeStr(a_geom->name.c_str());
				if (IsNonHairFaceGenPartName(gname)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				std::vector<std::uint32_t> candBones;
				if (HasHeadAndCandidateHairBone(a_geom, candBones, headBonePtr)) {
					candidateGeoms.push_back(CandidateGeom{ a_geom, false, std::move(candBones) });
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		// 2. Equipped SMP wigs
		if (const auto& biped = a_actor->GetBiped(false)) {
			std::unordered_set<const RE::NiAVObject*> seenClones;
			for (std::uint32_t i = 0; i < RE::BIPED_OBJECTS::kEditorTotal; ++i) {
				const auto& bipObj = biped->objects[i];
				if (!bipObj.item || !bipObj.partClone) {
					continue;
				}
				auto* clone = bipObj.partClone.get();
				if (!seenClones.insert(clone).second) {
					continue;
				}
				const auto* armo = bipObj.item->As<RE::TESObjectARMO>();
				if (!armo) {
					continue;
				}
				const std::uint32_t slotMask = armo->GetSlotMask().underlying();
				const bool          hasHairSlot = (slotMask & kWigSlotMask) != 0;
				if (!hasHairSlot && (slotMask & kNonWigArmorSlotMask) != 0) {
					continue;
				}
				const bool          hasHDT = MeshUtils::HasHDTExtraDataInSubtree(clone);
				if (!hasHairSlot && !hasHDT) {
					continue;
				}

				RE::BSVisit::TraverseScenegraphGeometries(clone, [&](RE::BSGeometry* a_geom) {
					if (!a_geom || a_geom->GetAppCulled() || !seenGeoms.insert(a_geom).second) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
					if (MeshUtils::IsCollisionProxyGeometry(a_geom)) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
					std::vector<std::uint32_t> candBones;
					if (HasHeadAndCandidateHairBone(a_geom, candBones, headBonePtr)) {
						if (hasHairSlot || MeshUtils::HasHDTExtraData(a_geom)) {
							candidateGeoms.push_back(CandidateGeom{ a_geom, true, std::move(candBones) });
						}
					}
					return RE::BSVisit::BSVisitControl::kContinue;
				});
			}
		}

		if (headBonePtr) {
			rig.headBone.reset(headBonePtr);
		}

		if (candidateGeoms.empty()) {
			return rig;
		}

		struct BoneAccum
		{
			RE::NiAVObject*           bone{ nullptr };
			std::string               boneName;
			bool                      isAutoRename{ false };
			const RE::NiSkinData*     primarySkinData{ nullptr };
			RE::NiTransform           primarySkinToBone;
			RE::NiPoint3              weightedPosSum{ 0.0f, 0.0f, 0.0f };
			float                     weightSum{ 0.0f };
			std::vector<RE::NiPoint3> localSamples;
			std::uint32_t             strongVerts{ 0 };
		};

		std::unordered_map<RE::NiAVObject*, BoneAccum> boneMap;
		std::vector<RE::NiAVObject*>                   boneOrder;
		std::unordered_map<const RE::NiSkinData*, std::unordered_map<const RE::NiAVObject*, RE::NiTransform>>
			skinToBoneByShape;

		for (auto& cg : candidateGeoms) {
			HairShapeRef shapeRef;
			shapeRef.geom.reset(cg.geom);
			shapeRef.shapeName = MeshUtils::SafeStr(cg.geom->name.c_str());
			shapeRef.isWig = cg.isWig;
			shapeRef.isDynamicTriShape = (cg.geom->AsDynamicTriShape() != nullptr);
			shapeRef.boneIndicesInSkin = cg.candidateSkinBones;
			rig.hairGeomSet.insert(cg.geom);
			rig.shapes.push_back(std::move(shapeRef));

			const auto* skinInst = cg.geom->GetGeometryRuntimeData().skinInstance.get();
			const auto* skinData = skinInst ? skinInst->skinData.get() : nullptr;
			const auto* skinPart = skinInst ? skinInst->skinPartition.get() : nullptr;
			if (!skinInst || !skinData || !skinPart || !skinInst->bones || !skinPart->partitions.data() || skinPart->numPartitions == 0) {
				continue;
			}

			const std::uint32_t boneCount = skinData->GetBoneCount();
			std::unordered_set<std::uint32_t> candSet(cg.candidateSkinBones.begin(), cg.candidateSkinBones.end());

			auto& shapeBoneMap = skinToBoneByShape[skinData];
			if (shapeBoneMap.empty()) {
				for (std::uint32_t b = 0; b < boneCount; ++b) {
					if (auto* bPtr = skinInst->bones[b]) {
						shapeBoneMap.emplace(bPtr, skinData->GetBoneDataSkinToBone(b));
					}
				}
			}

			for (const auto bi : cg.candidateSkinBones) {
				if (bi >= boneCount || !skinInst->bones[bi]) {
					continue;
				}
				auto* bonePtr = skinInst->bones[bi];
				auto [it, inserted] = boneMap.try_emplace(bonePtr);
				if (inserted) {
					it->second.bone = bonePtr;
					it->second.boneName = MeshUtils::SafeStr(bonePtr->name.c_str());
					it->second.isAutoRename = MeshUtils::ContainsCaseInsensitive(
						it->second.boneName,
						"hdtSSEPhysics_AutoRename_");
					boneOrder.push_back(bonePtr);
				}
				if (!it->second.primarySkinData) {
					it->second.primarySkinData = skinData;
					it->second.primarySkinToBone = skinData->GetBoneDataSkinToBone(bi);
				}
			}

			const auto*         parts = skinPart->partitions.data();
			const std::uint32_t numParts = (std::min)(skinPart->numPartitions, 256u);
			std::unordered_set<const void*> seenVertexStreams;

			for (std::uint32_t p = 0; p < numParts; ++p) {
				const auto& part = parts[p];
				if (!part.buffData) {
					continue;
				}
				const void* vtxIdentity = part.buffData->rawVertexData
					? static_cast<const void*>(part.buffData->rawVertexData)
					: static_cast<const void*>(part.buffData);
				if (!seenVertexStreams.insert(vtxIdentity).second) {
					continue;
				}

				MeshUtils::PartitionMeshData pmd;
				if (!MeshUtils::ExtractPartitionMeshData(cg.geom, skinPart, skinData, part, true, pmd)) {
					continue;
				}

				const std::size_t vertCount = pmd.positions.size();
				for (std::size_t v = 0; v < vertCount; ++v) {
					if (!pmd.validPos[v]) {
						continue;
					}
					const auto& sw = pmd.skinWeights[v];
					for (std::uint8_t k = 0; k < sw.count; ++k) {
						const std::uint16_t bi = sw.boneIndices[k];
						const float         w = sw.weights[k];
						if (w < 0.35f || !candSet.contains(bi) || bi >= boneCount) {
							continue;
						}
						auto* bonePtr = skinInst->bones[bi];
						if (!bonePtr) {
							continue;
						}
						auto& acc = boneMap[bonePtr];
						const RE::NiPoint3 pLocal = skinData->GetBoneDataSkinToBone(bi) * pmd.positions[v];
						acc.weightedPosSum += pLocal * w;
						acc.weightSum += w;
						acc.localSamples.push_back(pLocal);
						++acc.strongVerts;
					}
				}
			}
		}

		if (boneOrder.empty()) {
			return rig;
		}

		// Build initial unsorted bone list
		std::unordered_map<RE::NiAVObject*, std::size_t> ptrToIdx;
		std::unordered_map<std::string, std::size_t>     nameToIdx;
		rig.bones.reserve(boneOrder.size());

		for (auto* bPtr : boneOrder) {
			const auto& acc = boneMap[bPtr];
			HairBoneNode node;
			node.bone.reset(bPtr);
			node.boneName = acc.boneName;
			node.isStandardSkeletonBone = false;
			node.isAutoRenamePhysicsBone = acc.isAutoRename;
			node.isKinematicRoot = true;  // Protected until live motion is observed
			node.stronglyWeightedVertCount = acc.strongVerts;

			if (acc.weightSum > 1e-5f) {
				node.weightedCentroidLocal = acc.weightedPosSum / acc.weightSum;
			}

			const std::size_t idx = rig.bones.size();
			ptrToIdx.emplace(bPtr, idx);
			nameToIdx.emplace(node.boneName, idx);
			rig.bones.push_back(std::move(node));
		}

		// Reconstruct parent-child topology
		for (std::size_t i = 0; i < rig.bones.size(); ++i) {
			auto&       node = rig.bones[i];
			auto*       parentObj = node.bone ? node.bone->parent : nullptr;
			std::int32_t parentIdx = -1;

			if (parentObj) {
				if (auto it = ptrToIdx.find(parentObj); it != ptrToIdx.end() && it->second != i) {
					parentIdx = static_cast<std::int32_t>(it->second);
				}
			}

			if (parentIdx < 0) {
				if (const auto prevName = InferPredecessorName(node.boneName)) {
					if (auto it = nameToIdx.find(*prevName); it != nameToIdx.end() && it->second != i) {
						parentIdx = static_cast<std::int32_t>(it->second);
						node.inferredParent = true;
					}
				}
			}

			node.parentChainIdx = parentIdx;
			if (parentIdx >= 0) {
				node.parentBone = rig.bones[static_cast<std::size_t>(parentIdx)].bone;
				rig.bones[static_cast<std::size_t>(parentIdx)].isLeaf = false;
			} else if (parentObj) {
				node.parentBone.reset(parentObj);
			} else if (rig.headBone) {
				node.parentBone = rig.headBone;
			}
		}

		// Topological sort root-to-tip
		std::vector<std::size_t> topoOrder;
		topoOrder.reserve(rig.bones.size());
		std::vector<std::uint8_t> visited(rig.bones.size(), 0);

		auto visit = [&](auto& self, std::size_t idx) -> void {
			if (visited[idx] == 2) {
				return;
			}
			if (visited[idx] == 1) {
				// Cycle guard
				rig.bones[idx].parentChainIdx = -1;
				return;
			}
			visited[idx] = 1;
			const auto pIdx = rig.bones[idx].parentChainIdx;
			if (pIdx >= 0 && static_cast<std::size_t>(pIdx) < rig.bones.size()) {
				self(self, static_cast<std::size_t>(pIdx));
			}
			visited[idx] = 2;
			topoOrder.push_back(idx);
		};

		for (std::size_t i = 0; i < rig.bones.size(); ++i) {
			visit(visit, i);
		}

		std::vector<std::size_t> oldToNew(rig.bones.size(), 0);
		std::vector<HairBoneNode> sortedBones;
		sortedBones.reserve(rig.bones.size());
		for (std::size_t newIdx = 0; newIdx < topoOrder.size(); ++newIdx) {
			oldToNew[topoOrder[newIdx]] = newIdx;
			sortedBones.push_back(std::move(rig.bones[topoOrder[newIdx]]));
		}
		auto tryGetOtherInBindLocal = [&](const RE::NiAVObject* a_bonePtr, const RE::NiAVObject* a_otherPtr, RE::NiPoint3& a_outLocal) -> bool {
			if (!a_bonePtr || !a_otherPtr) {
				return false;
			}
			const auto accIt = boneMap.find(const_cast<RE::NiAVObject*>(a_bonePtr));
			if (accIt == boneMap.end() || !accIt->second.primarySkinData) {
				return false;
			}
			const auto shapeIt = skinToBoneByShape.find(accIt->second.primarySkinData);
			if (shapeIt == skinToBoneByShape.end()) {
				return false;
			}
			const auto otherIt = shapeIt->second.find(a_otherPtr);
			if (otherIt == shapeIt->second.end()) {
				return false;
			}
			const RE::NiPoint3 otherOriginSkin = otherIt->second.Invert() * RE::NiPoint3(0.0f, 0.0f, 0.0f);
			a_outLocal = accIt->second.primarySkinToBone * otherOriginSkin;
			return true;
		};

		for (auto& node : sortedBones) {
			if (node.parentChainIdx >= 0) {
				node.parentChainIdx = static_cast<std::int32_t>(oldToNew[static_cast<std::size_t>(node.parentChainIdx)]);
			}
			if (node.bone && node.parentBone) {
				RE::NiPoint3 parentBindLocal;
				if (tryGetOtherInBindLocal(node.bone.get(), node.parentBone.get(), parentBindLocal)) {
					node.restSegmentLength = parentBindLocal.Length();
				}
				if (node.restSegmentLength < 1e-4f) {
					node.restSegmentLength = node.bone->local.translate.Length();
				}
				if (node.restSegmentLength < 1e-4f) {
					node.restSegmentLength = (node.bone->world.translate - node.parentBone->world.translate).Length();
				}
			}
		}
		rig.bones = std::move(sortedBones);

		// Build explicit root-to-tip chains for diagnostics & Milestone 2 traversal
		std::vector<std::vector<std::uint32_t>> children(rig.bones.size());
		for (std::size_t i = 0; i < rig.bones.size(); ++i) {
			if (rig.bones[i].parentChainIdx >= 0) {
				children[static_cast<std::size_t>(rig.bones[i].parentChainIdx)].push_back(static_cast<std::uint32_t>(i));
			}
		}

		// Compute bind-pose perpendicular effectiveRadius (55th percentile, [0.25, 0.85])
		// and leaf-only axial tipOffsetLocal (90th percentile, capped <= min(1.25 * restSegLen, 12.0)).
		for (std::size_t i = 0; i < rig.bones.size(); ++i) {
			auto& node = rig.bones[i];
			const auto accIt = node.bone ? boneMap.find(node.bone.get()) : boneMap.end();
			if (accIt == boneMap.end() || accIt->second.localSamples.empty()) {
				node.effectiveRadius = 0.40f;
				continue;
			}

			RE::NiPoint3 axisLocal(0.0f, 0.0f, -1.0f);
			bool         hasAxis = false;

			if (!children[i].empty() && node.bone) {
				const auto* childBone = rig.bones[children[i].front()].bone.get();
				RE::NiPoint3 dir;
				if (childBone && tryGetOtherInBindLocal(node.bone.get(), childBone, dir) && dir.SqrLength() > 1e-6f) {
					dir.Unitize();
					axisLocal = dir;
					hasAxis = true;
				}
			}
			if (!hasAxis && node.bone && node.parentBone) {
				RE::NiPoint3 parentDir;
				if (tryGetOtherInBindLocal(node.bone.get(), node.parentBone.get(), parentDir) && parentDir.SqrLength() > 1e-6f) {
					parentDir.Unitize();
					axisLocal = -parentDir;
					hasAxis = true;
				}
			}
			if (!hasAxis && node.weightedCentroidLocal.SqrLength() > 1e-6f) {
				axisLocal = node.weightedCentroidLocal;
				axisLocal.Unitize();
			}

			const auto&        samples = accIt->second.localSamples;
			std::vector<float> perpDists;
			std::vector<float> axialProjs;
			perpDists.reserve(samples.size());
			if (node.isLeaf) {
				axialProjs.reserve(samples.size());
			}

			for (const auto& p : samples) {
				const float        proj = p.Dot(axisLocal);
				const RE::NiPoint3 perp = p - axisLocal * proj;
				perpDists.push_back(perp.Length());
				if (node.isLeaf && proj > 0.0f) {
					axialProjs.push_back(proj);
				}
			}

			if (!perpDists.empty()) {
				const std::size_t idx55 = (perpDists.size() * 55) / 100;
				std::nth_element(perpDists.begin(), perpDists.begin() + idx55, perpDists.end());
				node.effectiveRadius = std::clamp(perpDists[idx55], 0.25f, 0.85f);
			}

			if (node.isLeaf && !axialProjs.empty()) {
				const std::size_t idx90 = (axialProjs.size() * 90) / 100;
				std::nth_element(axialProjs.begin(), axialProjs.begin() + idx90, axialProjs.end());
				const float capLen = (std::min)(1.25f * (std::max)(node.restSegmentLength, 2.0f), 12.0f);
				const float tipLen = std::clamp(axialProjs[idx90], 0.0f, capLen);
				node.tipLength = tipLen;
				node.tipOffsetLocal = axisLocal * tipLen;
			}
		}
		auto collectChains = [&](auto& self, std::uint32_t idx, std::vector<std::uint32_t>& current) -> void {
			current.push_back(idx);
			if (children[idx].empty()) {
				rig.chains.push_back(current);
			} else {
				for (const auto childIdx : children[idx]) {
					self(self, childIdx, current);
				}
			}
			current.pop_back();
		};
		std::vector<std::uint32_t> scratch;
		for (std::size_t i = 0; i < rig.bones.size(); ++i) {
			if (rig.bones[i].parentChainIdx < 0) {
				collectChains(collectChains, static_cast<std::uint32_t>(i), scratch);
			}
		}

		return rig;
	}

	void UpdateHairMotionProbe(DiscoveredHairRig& a_rig, std::int32_t a_probeFrameLimit)
	{
		if (!a_rig.headBone || a_rig.bones.empty()) {
			return;
		}

		const RE::NiTransform headInv = a_rig.headBone->world.Invert();
		std::uint32_t         completedCount = 0;

		for (auto& node : a_rig.bones) {
			if (!node.bone) {
				continue;
			}
			if (node.probeComplete) {
				++completedCount;
				continue;
			}

			const RE::NiPoint3 relHead = headInv * node.bone->world.translate;
			if (!node.hasInitialRelHead) {
				node.initialRelHead = relHead;
				node.hasInitialRelHead = true;
				node.probeFrames = 1;
				continue;
			}

			const float delta = (relHead - node.initialRelHead).Length();
			if (delta > node.maxDeltaRelHead) {
				node.maxDeltaRelHead = delta;
			}
			if (delta >= 0.01f) {
				++node.movingFrames;
				node.hasObservedMotion = true;
				node.isKinematicRoot = false;
			}
			++node.probeFrames;

			if (node.probeFrames >= static_cast<std::uint32_t>(a_probeFrameLimit)) {
				node.probeComplete = true;
				++completedCount;
			}
		}

		if (!a_rig.motionSummaryLogged && completedCount == a_rig.bones.size()) {
			a_rig.motionSummaryLogged = true;
			std::uint32_t dynamicCount = 0;
			std::uint32_t kinematicCount = 0;
			for (const auto& node : a_rig.bones) {
				if (node.isKinematicRoot) {
					++kinematicCount;
				} else {
					++dynamicCount;
				}
			}
			logs::info(
				"[HairProbe] actor=0x{:08X} complete ({} frames): dynamic={} kinematicRoot(protected)={}",
				a_rig.actorFormID,
				a_probeFrameLimit,
				dynamicCount,
				kinematicCount);
		}
	}

	void LogDiscoveredHairRig(const DiscoveredHairRig& a_rig)
	{
		logs::info(
			"[HairDiscovery] actor=0x{:08X} shapes={} candidateBones={} chains={}",
			a_rig.actorFormID,
			a_rig.shapes.size(),
			a_rig.bones.size(),
			a_rig.chains.size());

		for (const auto& s : a_rig.shapes) {
			logs::info(
				"  [HairShape] name='{}' wig={} dynamic={} candBones={}",
				s.shapeName,
				s.isWig,
				s.isDynamicTriShape,
				s.boneIndicesInSkin.size());
		}

		const std::size_t maxLogBones = (std::min)(a_rig.bones.size(), std::size_t{ 24 });
		for (std::size_t i = 0; i < maxLogBones; ++i) {
			const auto& b = a_rig.bones[i];
			logs::info(
				"  [HairBone {:02}] '{}' parentIdx={} inferred={} leaf={} autoRename={} len={:.2f} rad={:.2f} tipLen={:.2f} tipLocal=({:.2f},{:.2f},{:.2f}) strongVerts={}",
				i,
				b.boneName,
				b.parentChainIdx,
				b.inferredParent,
				b.isLeaf,
				b.isAutoRenamePhysicsBone,
				b.restSegmentLength,
				b.effectiveRadius,
				b.tipLength,
				b.tipOffsetLocal.x,
				b.tipOffsetLocal.y,
				b.tipOffsetLocal.z,
				b.stronglyWeightedVertCount);
		}
		if (a_rig.bones.size() > maxLogBones) {
			logs::info("  [HairBone ...] ({} more bones omitted)", a_rig.bones.size() - maxLogBones);
		}
	}
}
