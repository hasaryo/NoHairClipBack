// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#include "ArmorExtractor.h"
#include "Settings.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace NoHairClipBack::ArmorExtractor
{
	namespace
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;

		constexpr std::uint32_t kExtraBackSlotMask =
			std::to_underlying(Slot::kModChestPrimary) |
			std::to_underlying(Slot::kModMisc1) |
			std::to_underlying(Slot::kModMisc2);

		constexpr std::uint32_t kHeadOnlySlotMask =
			std::to_underlying(Slot::kHead) |
			std::to_underlying(Slot::kHair) |
			std::to_underlying(Slot::kLongHair) |
			std::to_underlying(Slot::kCirclet);

		RE::NiPoint3 SafeNormalizeOr(const RE::NiPoint3& a_v, const RE::NiPoint3& a_fallback) noexcept
		{
			const float lenSq = a_v.SqrLength();
			if (lenSq > 1e-10f) {
				return a_v * (1.0f / std::sqrt(lenSq));
			}
			return a_fallback;
		}

		RE::NiAVObject* FindActorBoneByName(RE::Actor* a_actor, const char* a_name)
		{
			if (!a_actor || !a_name) {
				return nullptr;
			}
			auto* root = a_actor->Get3D(false);
			return root ? root->GetObjectByName(a_name) : nullptr;
		}

		std::uint64_t HashCloneSampledVerts(RE::NiAVObject* a_clone)
		{
			if (!a_clone) {
				return 0;
			}
			std::uint64_t h = 14695981039346656037ull;
			auto          mix = [&](std::uint64_t a_v) {
				h ^= a_v;
				h *= 1099511628211ull;
			};

			RE::BSVisit::TraverseScenegraphGeometries(a_clone, [&](RE::BSGeometry* a_geom) {
				if (!a_geom || a_geom->GetAppCulled() || MeshUtils::IsCollisionProxyGeometry(a_geom)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				const RE::BSGraphics::TriShape* td = nullptr;
				std::uint32_t                   vertCount = 0;

				if (const auto* skinInst = a_geom->GetGeometryRuntimeData().skinInstance.get()) {
					const auto* skinPart = skinInst->skinPartition.get();
					if (skinPart && skinPart->partitions.data() && skinPart->numPartitions > 0) {
						td = skinPart->partitions[0].buffData;
						vertCount = skinPart->vertexCount > 0
							? skinPart->vertexCount
							: static_cast<std::uint32_t>(skinPart->partitions[0].vertices);
					}
				} else if (auto* triShape = a_geom->AsTriShape()) {
					td = a_geom->GetGeometryRuntimeData().rendererData;
					vertCount = triShape->GetTrishapeRuntimeData().vertexCount;
				}

				if (!td || !td->rawVertexData) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				auto          vdesc = td->vertexDesc;
				std::uint32_t stride = vdesc.GetSize();
				if (td->vertexBuffer) {
					REX::W32::D3D11_BUFFER_DESC vbDesc{};
					td->vertexBuffer->GetDesc(&vbDesc);
					if (vertCount == 0 && stride > 0) {
						vertCount = vbDesc.byteWidth / stride;
					} else if (vertCount > 0 && (vbDesc.byteWidth % vertCount) == 0) {
						stride = vbDesc.byteWidth / vertCount;
					}
				}
				if (vertCount == 0 || stride < 6 || !vdesc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				const std::uint32_t posOff = vdesc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_POSITION);
				const std::uint32_t posWidth = MeshUtils::ComputePositionByteWidth(vdesc, stride);
				const bool          isFloat =
					vdesc.HasFlag(RE::BSGraphics::Vertex::VF_FULLPREC) ||
					vdesc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED) ||
					posWidth >= 12;
				if ((isFloat && posOff + 12 > stride) || (!isFloat && posOff + 6 > stride)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				mix(vertCount);
				const std::uint32_t samples = (std::min)(vertCount, 16u);
				const auto*         base = td->rawVertexData;
				for (std::uint32_t s = 0; s < samples; ++s) {
					const std::uint32_t v = (samples == 1) ? 0u : (s * (vertCount - 1)) / (samples - 1);
					const auto*         vp = base + static_cast<std::size_t>(v) * stride + posOff;
					float               x = 0.0f, y = 0.0f, z = 0.0f;
					if (isFloat) {
						std::memcpy(&x, vp + 0, sizeof(float));
						std::memcpy(&y, vp + 4, sizeof(float));
						std::memcpy(&z, vp + 8, sizeof(float));
					} else {
						std::uint16_t hx = 0, hy = 0, hz = 0;
						std::memcpy(&hx, vp + 0, sizeof(std::uint16_t));
						std::memcpy(&hy, vp + 2, sizeof(std::uint16_t));
						std::memcpy(&hz, vp + 4, sizeof(std::uint16_t));
						x = MeshUtils::HalfToFloat(hx);
						y = MeshUtils::HalfToFloat(hy);
						z = MeshUtils::HalfToFloat(hz);
					}
					if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
						mix(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(x * 100.0f))));
						mix(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(y * 100.0f))));
						mix(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(z * 100.0f))));
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});

			return h;
		}
	}

	bool IsTargetUpperBodyArmor(const RE::TESObjectARMO* a_armo) noexcept
	{
		if (!a_armo) {
			return false;
		}
		const std::uint32_t mask = a_armo->GetSlotMask().underlying();
		if ((mask & (std::to_underlying(Slot::kBody) | kHeadOnlySlotMask)) != 0) {
			return false;
		}
		if ((mask & std::to_underlying(Slot::kModBack)) != 0) {
			return true;
		}
		if ((mask & kExtraBackSlotMask) != 0) {
			if (Settings::IsIncludeCloakSlots()) {
				return true;
			}
			const std::string_view name = MeshUtils::SafeStr(a_armo->GetName());
			if (MeshUtils::ContainsCaseInsensitive(name, "backpack") ||
			    MeshUtils::ContainsCaseInsensitive(name, "rucksack") ||
			    MeshUtils::ContainsCaseInsensitive(name, "knapsack") ||
			    MeshUtils::ContainsCaseInsensitive(name, "satchel") ||
			    MeshUtils::ContainsCaseInsensitive(name, "pack")) {
				return true;
			}
		}
		return false;
	}

	std::vector<UpperBodyArmorSig> CollectUpperBodyArmorSignature(RE::Actor* a_actor)
	{
		std::vector<UpperBodyArmorSig> sig;
		if (!a_actor) {
			return sig;
		}
		const auto& biped = a_actor->GetBiped(false);
		if (!biped) {
			return sig;
		}
		std::unordered_set<const RE::NiAVObject*> seenClones;
		for (std::uint32_t i = 0; i < RE::BIPED_OBJECTS::kEditorTotal; ++i) {
			const auto& bipObj = biped->objects[i];
			if (!bipObj.item || !bipObj.partClone) {
				continue;
			}
			const auto* armo = bipObj.item->As<RE::TESObjectARMO>();
			if (!IsTargetUpperBodyArmor(armo)) {
				continue;
			}
			auto* clone = bipObj.partClone.get();
			if (!seenClones.insert(clone).second) {
				continue;
			}
			sig.push_back(UpperBodyArmorSig{
				armo->GetFormID(),
				clone,
				HashCloneSampledVerts(clone) });
		}
		std::sort(sig.begin(), sig.end(), [](const UpperBodyArmorSig& a_l, const UpperBodyArmorSig& a_r) {
			if (a_l.formID != a_r.formID) {
				return a_l.formID < a_r.formID;
			}
			if (a_l.partClone != a_r.partClone) {
				return a_l.partClone < a_r.partClone;
			}
			return a_l.vertHash < a_r.vertHash;
		});
		return sig;
	}

	bool IsExcludedArmorBoneName(std::string_view a_boneName) noexcept
	{
		if (a_boneName.empty()) {
			return true;
		}

		// Refinement 1: Exclude only non-upper-body / head / forearm / hand / lower-body / hair bones.
		// All torso, neck, clavicle, upper-arm, breast (3BA/BHUNP), pauldron, cloak, and backpack bones bind automatically.
		static constexpr std::array<std::string_view, 36> kExcludedTokens{
			"NPC Head",
			"Head [",
			"Face",
			"Jaw",
			"Eye",
			"Brow",
			"Tongue",
			"Ear",
			"Hair",
			"hdtSSEPhysics_AutoRename_Head_",
			"Forearm",
			"LLar",
			"RLar",
			"LLt1",
			"RLt1",
			"LLt2",
			"RLt2",
			"Hand",
			"LHnd",
			"RHnd",
			"Finger",
			"Thumb",
			"Weapon",
			"Shield",
			"Quiver",
			"Magic",
			"Pelvis",
			"Thigh",
			"Calf",
			"Foot",
			"Toe",
			"Butt",
			"Tail",
			"Genital",
			"Vagina",
			"Penis"
		};

		for (const auto token : kExcludedTokens) {
			if (MeshUtils::ContainsCaseInsensitive(a_boneName, token)) {
				return true;
			}
		}
		if (MeshUtils::ContainsCaseInsensitive(a_boneName, "Pussy") ||
		    MeshUtils::ContainsCaseInsensitive(a_boneName, "Anus") ||
		    MeshUtils::ContainsCaseInsensitive(a_boneName, "Skirt")) {
			return true;
		}
		return false;
	}

	ExtractedArmorSet ExtractUpperBodyArmor(
		RE::Actor*                                       a_actor,
		const std::unordered_set<const RE::BSGeometry*>& a_excludedHairGeoms)
	{
		const auto tStart = std::chrono::steady_clock::now();
		ExtractedArmorSet result;
		if (!a_actor) {
			return result;
		}
		result.actorFormID = a_actor->GetFormID();

		const auto& biped = a_actor->GetBiped(false);
		if (!biped) {
			return result;
		}

		auto* spine2Node = FindActorBoneByName(a_actor, "NPC Spine2 [Spn2]");
		RE::NiTransform spine2WorldInv;
		bool            hasSpine2 = false;
		if (spine2Node) {
			spine2WorldInv = spine2Node->world.Invert();
			hasSpine2 = true;
		} else if (auto* root = a_actor->Get3D(false)) {
			spine2WorldInv = root->world.Invert();
			spine2WorldInv.translate.z -= 105.0f;
			hasSpine2 = true;
		}

		const float minX = Settings::GetPruneMinX();
		const float maxX = Settings::GetPruneMaxX();
		const float minY = Settings::GetPruneMinY();
		const float maxY = (std::min)(Settings::GetPruneMaxY(), Settings::GetBackpackMaxY());
		const float minZ = Settings::GetPruneMinZ();
		const float maxZ = Settings::GetPruneMaxZ();

		std::unordered_set<RE::FormID>                      seenArmors;
		std::unordered_set<const RE::NiAVObject*>           seenClones;
		std::unordered_set<const void*>                     seenIndexBuffers;

		struct TempSubHull
		{
			RE::NiAVObject*                bone{ nullptr };
			std::string                    boneName;
			std::vector<BoneLocalTriangle> triangles;
			MeshUtils::AABB                localBounds;
			std::unordered_set<const RE::BSGeometry*> shapes;
		};
		std::unordered_map<RE::NiAVObject*, TempSubHull> subHullMap;

		for (std::uint32_t i = 0; i < RE::BIPED_OBJECTS::kEditorTotal; ++i) {
			const auto& bipObj = biped->objects[i];
			if (!bipObj.item || !bipObj.partClone) {
				continue;
			}
			const auto* armo = bipObj.item->As<RE::TESObjectARMO>();
			if (!IsTargetUpperBodyArmor(armo)) {
				continue;
			}
			auto* clone = bipObj.partClone.get();
			if (!seenClones.insert(clone).second) {
				continue;
			}
			if (seenArmors.insert(armo->GetFormID()).second) {
				result.sourceArmorFormIDs.push_back(armo->GetFormID());
			}

			RE::BSVisit::TraverseScenegraphGeometries(clone, [&](RE::BSGeometry* a_geom) {
				if (!a_geom || a_geom->GetAppCulled()) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				if (a_excludedHairGeoms.contains(a_geom) || MeshUtils::IsCollisionProxyGeometry(a_geom)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				const auto*         skinInst = a_geom->GetGeometryRuntimeData().skinInstance.get();
				const auto*         skinData = skinInst ? skinInst->skinData.get() : nullptr;
				const auto*         skinPart = skinInst ? skinInst->skinPartition.get() : nullptr;
				const std::uint32_t slotMask = armo->GetSlotMask().underlying();

				if (!skinInst) {
					// Rigid unskinned BSTriShape (e.g. some backpacks, rigid pauldrons, or accessories)
					if (a_geom->parent) {
						const std::string_view pName = MeshUtils::SafeStr(a_geom->parent->name.c_str());
						if (IsExcludedArmorBoneName(pName)) {
							return RE::BSVisit::BSVisitControl::kContinue;
						}
					}

					auto*       triShape = a_geom->AsTriShape();
					const auto* td = a_geom->GetGeometryRuntimeData().rendererData;
					if (!triShape || !td || !td->rawVertexData || !td->rawIndexData) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}

					const auto&         tsData = triShape->GetTrishapeRuntimeData();
					auto                vdesc = td->vertexDesc;
					const std::uint32_t stride = vdesc.GetSize();
					std::uint32_t       vertCount = tsData.vertexCount;
					std::uint32_t       triCount = tsData.triangleCount;

					if (td->vertexBuffer && stride > 0) {
						REX::W32::D3D11_BUFFER_DESC vbDesc{};
						td->vertexBuffer->GetDesc(&vbDesc);
						if (vbDesc.byteWidth >= stride) {
							vertCount = vbDesc.byteWidth / stride;
						}
					}
					if (td->indexBuffer) {
						REX::W32::D3D11_BUFFER_DESC ibDesc{};
						td->indexBuffer->GetDesc(&ibDesc);
						if (ibDesc.byteWidth >= 6) {
							triCount = ibDesc.byteWidth / (sizeof(std::uint16_t) * 3);
						}
					}
					if (vertCount == 0 || triCount == 0 || !vdesc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX) || stride < 6) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}

					const std::uint32_t posOff = vdesc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_POSITION);
					const std::uint32_t posByteWidth = MeshUtils::ComputePositionByteWidth(vdesc, stride);
					const bool          isFloatPos = vdesc.HasFlag(RE::BSGraphics::Vertex::VF_FULLPREC) || posByteWidth >= 12;
					if ((isFloatPos && posOff + 12 > stride) || (!isFloatPos && posOff + 6 > stride)) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}

					if (!seenIndexBuffers.insert(td->rawIndexData).second) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}

					std::vector<RE::NiPoint3> positions(vertCount);
					std::vector<bool>         validPos(vertCount, false);
					const auto*               vtxBase = td->rawVertexData;
					for (std::uint32_t v = 0; v < vertCount; ++v) {
						const auto* vp = vtxBase + static_cast<std::size_t>(v) * stride + posOff;
						float       x = 0.0f, y = 0.0f, z = 0.0f;
						if (isFloatPos) {
							std::memcpy(&x, vp + 0, sizeof(float));
							std::memcpy(&y, vp + 4, sizeof(float));
							std::memcpy(&z, vp + 8, sizeof(float));
						} else {
							std::uint16_t hx = 0, hy = 0, hz = 0;
							std::memcpy(&hx, vp + 0, sizeof(std::uint16_t));
							std::memcpy(&hy, vp + 2, sizeof(std::uint16_t));
							std::memcpy(&hz, vp + 4, sizeof(std::uint16_t));
							x = MeshUtils::HalfToFloat(hx);
							y = MeshUtils::HalfToFloat(hy);
							z = MeshUtils::HalfToFloat(hz);
						}
						if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
							positions[v] = RE::NiPoint3(x, y, z);
							validPos[v] = true;
						}
					}

					std::uint32_t rigidKeptTris = 0;
					for (std::uint32_t t = 0; t < triCount; ++t) {
						++result.totalRawTris;
						const std::uint16_t i0 = td->rawIndexData[t * 3 + 0];
						const std::uint16_t i1 = td->rawIndexData[t * 3 + 1];
						const std::uint16_t i2 = td->rawIndexData[t * 3 + 2];
						if (i0 >= vertCount || i1 >= vertCount || i2 >= vertCount ||
						    !validPos[i0] || !validPos[i1] || !validPos[i2]) {
							continue;
						}
						const RE::NiPoint3& p0 = positions[i0];
						const RE::NiPoint3& p1 = positions[i1];
						const RE::NiPoint3& p2 = positions[i2];
						if ((p1 - p0).Cross(p2 - p0).SqrLength() < 1e-10f) {
							continue;
						}
						if (hasSpine2) {
							const RE::NiPoint3 centroidLocal = (p0 + p1 + p2) * (1.0f / 3.0f);
							const RE::NiPoint3 centroidWorld = a_geom->world * centroidLocal;
							const RE::NiPoint3 centroidSpine2 = spine2WorldInv * centroidWorld;
							if (centroidSpine2.x < minX || centroidSpine2.x > maxX ||
							    centroidSpine2.y < minY || centroidSpine2.y > maxY ||
							    centroidSpine2.z < minZ || centroidSpine2.z > maxZ) {
								++result.totalPrunedByBounds;
								continue;
							}
						}
						auto& subHull = subHullMap[a_geom];
						if (!subHull.bone) {
							subHull.bone = a_geom;
							subHull.boneName = MeshUtils::SafeStr(a_geom->name.c_str());
						}
						subHull.shapes.insert(a_geom);
						subHull.localBounds.Expand(p0);
						subHull.localBounds.Expand(p1);
						subHull.localBounds.Expand(p2);
						subHull.triangles.push_back(BoneLocalTriangle{ p0, p1, p2 });
						++rigidKeptTris;
						++result.totalKeptTris;
					}

					if (Settings::IsDebugLogging() && triCount > 0) {
						logs::info(
							"  [ArmorShape] '{}' slotMask=0x{:08X} skinned=false rawTris={} keptTris={} bindNode='{}'",
							MeshUtils::SafeStr(a_geom->name.c_str()),
							slotMask,
							triCount,
							rigidKeptTris,
							MeshUtils::SafeStr(a_geom->name.c_str()));
					}
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				if (!skinData || !skinPart || !skinInst->bones || !skinPart->partitions.data() || skinPart->numPartitions == 0) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				const std::uint32_t boneCount = skinData->GetBoneCount();
				if (boneCount == 0 || boneCount >= 1024) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}

				std::vector<bool> boneExcluded(boneCount, true);
				std::int32_t      spine2SkinIdx = -1;
				for (std::uint32_t b = 0; b < boneCount; ++b) {
					const auto* bone = skinInst->bones[b];
					if (!bone) {
						continue;
					}
					const std::string_view bname = MeshUtils::SafeStr(bone->name.c_str());
					if (!IsExcludedArmorBoneName(bname)) {
						boneExcluded[b] = false;
						if (bname == "NPC Spine2 [Spn2]") {
							spine2SkinIdx = static_cast<std::int32_t>(b);
						}
					}
				}

				const auto*         parts = skinPart->partitions.data();
				const std::uint32_t numParts = (std::min)(skinPart->numPartitions, 256u);

				std::uint32_t                            shapeRawTris = 0;
				std::uint32_t                            shapeKeptTris = 0;
				std::unordered_map<std::string, std::uint32_t> shapeBoneCounts;

				for (std::uint32_t p = 0; p < numParts; ++p) {
					const auto& part = parts[p];
					if (!part.buffData) {
						continue;
					}
					const void* idxIdentity = part.buffData->rawIndexData
						? static_cast<const void*>(part.buffData->rawIndexData)
						: static_cast<const void*>(part.triList);
					if (!idxIdentity || !seenIndexBuffers.insert(idxIdentity).second) {
						continue;
					}

					MeshUtils::PartitionMeshData pmd;
					if (!MeshUtils::ExtractPartitionMeshData(a_geom, skinPart, skinData, part, false, pmd)) {
						continue;
					}

					const std::size_t vertCount = pmd.positions.size();
					for (std::uint32_t t = 0; t < pmd.triCount; ++t) {
						++result.totalRawTris;
						++shapeRawTris;

						std::uint16_t i0 = pmd.indices[t * 3 + 0];
						std::uint16_t i1 = pmd.indices[t * 3 + 1];
						std::uint16_t i2 = pmd.indices[t * 3 + 2];
						if (pmd.useVertexMap) {
							if (i0 >= pmd.partVertCount || i1 >= pmd.partVertCount || i2 >= pmd.partVertCount) {
								continue;
							}
							i0 = pmd.vertexMap[i0];
							i1 = pmd.vertexMap[i1];
							i2 = pmd.vertexMap[i2];
						}
						if (i0 >= vertCount || i1 >= vertCount || i2 >= vertCount) {
							continue;
						}
						if (!pmd.validPos[i0] || !pmd.validPos[i1] || !pmd.validPos[i2]) {
							continue;
						}

						// Sum weights across the 3 vertices to find the triangle's dominant bone
						std::array<std::pair<std::uint16_t, float>, 12> accum{};
						std::size_t                                     accumCount = 0;
						const std::array<std::uint16_t, 3>              triVerts{ i0, i1, i2 };
						for (const auto vi : triVerts) {
							const auto& sw = pmd.skinWeights[vi];
							for (std::uint8_t k = 0; k < sw.count; ++k) {
								const std::uint16_t bi = sw.boneIndices[k];
								const float         bw = sw.weights[k];
								bool                found = false;
								for (std::size_t a = 0; a < accumCount; ++a) {
									if (accum[a].first == bi) {
										accum[a].second += bw;
										found = true;
										break;
									}
								}
								if (!found && accumCount < accum.size()) {
									accum[accumCount++] = { bi, bw };
								}
							}
						}

						std::uint16_t domBoneIdx = 0xFFFFu;
						if (accumCount == 0) {
							if (spine2SkinIdx >= 0) {
								domBoneIdx = static_cast<std::uint16_t>(spine2SkinIdx);
							} else {
								++result.totalPrunedByBone;
								continue;
							}
						} else {
							domBoneIdx = accum[0].first;
							float domWeight = accum[0].second;
							for (std::size_t a = 1; a < accumCount; ++a) {
								if (accum[a].second > domWeight) {
									domWeight = accum[a].second;
									domBoneIdx = accum[a].first;
								}
							}
						}

						if (domBoneIdx >= boneCount || boneExcluded[domBoneIdx]) {
							++result.totalPrunedByBone;
							continue;
						}

						auto* domBone = skinInst->bones[domBoneIdx];
						if (!domBone) {
							++result.totalPrunedByBone;
							continue;
						}

						const RE::NiTransform& skinToBone = skinData->GetBoneDataSkinToBone(domBoneIdx);
						const RE::NiPoint3     p0 = skinToBone * pmd.positions[i0];
						const RE::NiPoint3     p1 = skinToBone * pmd.positions[i1];
						const RE::NiPoint3     p2 = skinToBone * pmd.positions[i2];

						if ((p1 - p0).Cross(p2 - p0).SqrLength() < 1e-10f) {
							continue;
						}

						if (spine2SkinIdx >= 0 || hasSpine2) {
							RE::NiPoint3 centroidSpine2;
							if (spine2SkinIdx >= 0) {
								const RE::NiPoint3 centroidSkin = (pmd.positions[i0] + pmd.positions[i1] + pmd.positions[i2]) * (1.0f / 3.0f);
								centroidSpine2 = skinData->GetBoneDataSkinToBone(static_cast<std::uint32_t>(spine2SkinIdx)) * centroidSkin;
							} else {
								const RE::NiPoint3 centroidLocal = (p0 + p1 + p2) * (1.0f / 3.0f);
								const RE::NiPoint3 centroidWorld = domBone->world * centroidLocal;
								centroidSpine2 = spine2WorldInv * centroidWorld;
							}

							if (centroidSpine2.x < minX || centroidSpine2.x > maxX ||
							    centroidSpine2.y < minY || centroidSpine2.y > maxY ||
							    centroidSpine2.z < minZ || centroidSpine2.z > maxZ) {
								++result.totalPrunedByBounds;
								continue;
							}
						}

						auto& subHull = subHullMap[domBone];
						if (!subHull.bone) {
							subHull.bone = domBone;
							subHull.boneName = MeshUtils::SafeStr(domBone->name.c_str());
						}
						subHull.shapes.insert(a_geom);
						subHull.localBounds.Expand(p0);
						subHull.localBounds.Expand(p1);
						subHull.localBounds.Expand(p2);
						subHull.triangles.push_back(BoneLocalTriangle{ p0, p1, p2 });
						++shapeBoneCounts[subHull.boneName];
						++shapeKeptTris;
						++result.totalKeptTris;
					}
				}

				if (Settings::IsDebugLogging() && shapeRawTris > 0) {
					std::vector<std::pair<std::string, std::uint32_t>> sortedBones(
						shapeBoneCounts.begin(),
						shapeBoneCounts.end());
					std::sort(
						sortedBones.begin(),
						sortedBones.end(),
						[](const auto& a_l, const auto& a_r) { return a_l.second > a_r.second; });
					std::string topStr;
					const std::size_t nTop = (std::min)(sortedBones.size(), std::size_t{ 4 });
					for (std::size_t ti = 0; ti < nTop; ++ti) {
						if (ti > 0) {
							topStr += ", ";
						}
						topStr += sortedBones[ti].first + ":" + std::to_string(sortedBones[ti].second);
					}
					logs::info(
						"  [ArmorShape] '{}' slotMask=0x{:08X} skinned=true parts={} rawTris={} keptTris={} topBones=[{}]",
						MeshUtils::SafeStr(a_geom->name.c_str()),
						slotMask,
						numParts,
						shapeRawTris,
						shapeKeptTris,
						topStr);
				}

				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}

		result.boneSubHulls.reserve(subHullMap.size());
		for (auto& [bonePtr, temp] : subHullMap) {
			if (temp.triangles.empty()) {
				continue;
			}
			ArmorBoneSubHull hull;
			hull.bone.reset(temp.bone);
			hull.boneName = std::move(temp.boneName);
			hull.triangles = std::move(temp.triangles);
			hull.localBounds = temp.localBounds;
			hull.sourceShapeCount = static_cast<std::uint32_t>(temp.shapes.size());
			if (spine2Node && hull.bone && hull.bone.get() != spine2Node) {
				const RE::NiMatrix3 invBoneRot = hull.bone->world.rotate.Transpose();
				const RE::NiMatrix3 relRot = invBoneRot * spine2Node->world.rotate;
				const RE::NiPoint3  rawR(relRot.entry[0][0], relRot.entry[1][0], relRot.entry[2][0]);
				const RE::NiPoint3  rawF(relRot.entry[0][1], relRot.entry[1][1], relRot.entry[2][1]);
				hull.localForward = SafeNormalizeOr(rawF, RE::NiPoint3(0.0f, 1.0f, 0.0f));
				hull.localRight = SafeNormalizeOr(
					rawR - hull.localForward * rawR.Dot(hull.localForward),
					RE::NiPoint3(1.0f, 0.0f, 0.0f));
				hull.localUp = SafeNormalizeOr(
					hull.localRight.Cross(hull.localForward),
					RE::NiPoint3(0.0f, 0.0f, 1.0f));
			}
			result.boneSubHulls.push_back(std::move(hull));
		}

		std::sort(
			result.boneSubHulls.begin(),
			result.boneSubHulls.end(),
			[](const ArmorBoneSubHull& a_lhs, const ArmorBoneSubHull& a_rhs) {
				return a_lhs.triangles.size() > a_rhs.triangles.size();
			});

		const auto tEnd = std::chrono::steady_clock::now();
		result.extractMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
		return result;
	}

	void LogArmorReconstructionCheckB(
		RE::Actor*               a_actor,
		const ExtractedArmorSet& a_armorSet)
	{
		if (!a_actor) {
			return;
		}

		const auto* spine2 = FindActorBoneByName(a_actor, "NPC Spine2 [Spn2]");
		const auto* neck = FindActorBoneByName(a_actor, "NPC Neck [Neck]");
		const RE::NiPoint3 spine2Pos = spine2 ? spine2->world.translate : RE::NiPoint3();
		const RE::NiPoint3 neckPos = neck ? neck->world.translate : RE::NiPoint3();

		logs::info(
			"[ArmorExtract] actor=0x{:08X} armors={} subHulls={} tris=(kept={}/raw={}, prunedBounds={}, prunedBone={}) time={:.2f}ms",
			a_armorSet.actorFormID,
			a_armorSet.sourceArmorFormIDs.size(),
			a_armorSet.boneSubHulls.size(),
			a_armorSet.totalKeptTris,
			a_armorSet.totalRawTris,
			a_armorSet.totalPrunedByBounds,
			a_armorSet.totalPrunedByBone,
			a_armorSet.extractMs);

		logs::info(
			"  [CheckB:Ref] NPC Spine2=({:.2f}, {:.2f}, {:.2f}) | NPC Neck=({:.2f}, {:.2f}, {:.2f})",
			spine2Pos.x,
			spine2Pos.y,
			spine2Pos.z,
			neckPos.x,
			neckPos.y,
			neckPos.z);

		for (const auto& hull : a_armorSet.boneSubHulls) {
			if (!hull.bone) {
				continue;
			}
			const auto         worldAABB = hull.localBounds.TransformBy(hull.bone->world);
			const RE::NiPoint3 worldCenter = worldAABB.Centroid();
			const RE::NiPoint3 relSpine2 = worldCenter - spine2Pos;
			const RE::NiPoint3 bonePos = hull.bone->world.translate;

			logs::info(
				"  [CheckB:SubHull] bone='{}' tris={} shapes={} localAABB=[({:.2f},{:.2f},{:.2f})..({:.2f},{:.2f},{:.2f})] posedWorldAABB=[({:.2f},{:.2f},{:.2f})..({:.2f},{:.2f},{:.2f})] boneWorld=({:.2f},{:.2f},{:.2f}) centerRelSpine2=({:.2f},{:.2f},{:.2f})",
				hull.boneName,
				hull.triangles.size(),
				hull.sourceShapeCount,
				hull.localBounds.min.x,
				hull.localBounds.min.y,
				hull.localBounds.min.z,
				hull.localBounds.max.x,
				hull.localBounds.max.y,
				hull.localBounds.max.z,
				worldAABB.min.x,
				worldAABB.min.y,
				worldAABB.min.z,
				worldAABB.max.x,
				worldAABB.max.y,
				worldAABB.max.z,
				bonePos.x,
				bonePos.y,
				bonePos.z,
				relSpine2.x,
				relSpine2.y,
				relSpine2.z);
		}
	}
}
