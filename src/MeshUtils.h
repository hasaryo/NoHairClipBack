// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hasaryo
//
// This file is part of No Hair Clipping Backpacks (FSMP) and is licensed under the
// GNU General Public License v3.0 or later with the CommonLibSSE-NG
// Modding Exception. See LICENSE.txt and EXCEPTIONS.md for details.

#pragma once

#include "REX/W32/D3D11.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>
#include <vector>

namespace NoHairClipBack::MeshUtils
{
	inline const char* SafeStr(const char* a_str) noexcept
	{
		return (a_str && a_str[0] != '\0') ? a_str : "<unnamed>";
	}

	inline bool ContainsCaseInsensitive(std::string_view a_haystack, std::string_view a_needle) noexcept
	{
		if (a_needle.empty() || a_haystack.size() < a_needle.size()) {
			return false;
		}
		const auto it = std::search(
			a_haystack.begin(),
			a_haystack.end(),
			a_needle.begin(),
			a_needle.end(),
			[](char a_c1, char a_c2) {
				return std::tolower(static_cast<unsigned char>(a_c1)) ==
				       std::tolower(static_cast<unsigned char>(a_c2));
			});
		return it != a_haystack.end();
	}

	inline float HalfToFloat(std::uint16_t a_h) noexcept
	{
		const std::uint32_t sign = static_cast<std::uint32_t>(a_h & 0x8000u) << 16;
		const std::uint32_t exp = (a_h >> 10) & 0x1Fu;
		const std::uint32_t mant = a_h & 0x03FFu;

		std::uint32_t outBits = 0;
		if (exp == 0) {
			if (mant == 0) {
				outBits = sign;
			} else {
				std::uint32_t m = mant;
				std::uint32_t e = 127 - 14;
				while ((m & 0x0400u) == 0) {
					m <<= 1;
					--e;
				}
				m &= 0x03FFu;
				outBits = sign | (e << 23) | (m << 13);
			}
		} else if (exp == 31) {
			outBits = sign | 0x7F800000u | (mant << 13);
		} else {
			outBits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
		}
		return std::bit_cast<float>(outBits);
	}

	inline std::uint32_t ComputePositionByteWidth(RE::BSGraphics::VertexDesc a_vdesc, std::uint32_t a_stride) noexcept
	{
		using Attr = RE::BSGraphics::Vertex::Attribute;
		const std::uint32_t posOff = a_vdesc.GetAttributeOffset(Attr::VA_POSITION);
		std::uint32_t       nextOff = a_stride;

		constexpr std::array<Attr, 7> kOtherAttrs{
			Attr::VA_TEXCOORD0,
			Attr::VA_TEXCOORD1,
			Attr::VA_NORMAL,
			Attr::VA_BINORMAL,
			Attr::VA_COLOR,
			Attr::VA_SKINNING,
			Attr::VA_EYEDATA
		};

		for (const auto attr : kOtherAttrs) {
			const std::uint32_t off = a_vdesc.GetAttributeOffset(attr);
			if (off > posOff && off < nextOff) {
				nextOff = off;
			}
		}

		return (nextOff > posOff) ? (nextOff - posOff) : 0u;
	}

	struct AABB
	{
		RE::NiPoint3 min{
			(std::numeric_limits<float>::max)(),
			(std::numeric_limits<float>::max)(),
			(std::numeric_limits<float>::max)()
		};
		RE::NiPoint3 max{
			(std::numeric_limits<float>::lowest)(),
			(std::numeric_limits<float>::lowest)(),
			(std::numeric_limits<float>::lowest)()
		};

		void Expand(const RE::NiPoint3& a_p) noexcept
		{
			min.x = (std::min)(min.x, a_p.x);
			min.y = (std::min)(min.y, a_p.y);
			min.z = (std::min)(min.z, a_p.z);
			max.x = (std::max)(max.x, a_p.x);
			max.y = (std::max)(max.y, a_p.y);
			max.z = (std::max)(max.z, a_p.z);
		}

		void Expand(const AABB& a_other) noexcept
		{
			if (!a_other.IsValid()) {
				return;
			}
			Expand(a_other.min);
			Expand(a_other.max);
		}

		[[nodiscard]] bool IsValid() const noexcept
		{
			return min.x <= max.x && min.y <= max.y && min.z <= max.z;
		}

		[[nodiscard]] bool Intersects(const AABB& a_other) const noexcept
		{
			return min.x <= a_other.max.x && max.x >= a_other.min.x &&
			       min.y <= a_other.max.y && max.y >= a_other.min.y &&
			       min.z <= a_other.max.z && max.z >= a_other.min.z;
		}

		[[nodiscard]] RE::NiPoint3 Centroid() const noexcept
		{
			return RE::NiPoint3(
				0.5f * (min.x + max.x),
				0.5f * (min.y + max.y),
				0.5f * (min.z + max.z));
		}

		[[nodiscard]] AABB TransformBy(const RE::NiTransform& a_xform) const noexcept
		{
			AABB out;
			if (!IsValid()) {
				return out;
			}
			for (int ix = 0; ix < 2; ++ix) {
				for (int iy = 0; iy < 2; ++iy) {
					for (int iz = 0; iz < 2; ++iz) {
						const RE::NiPoint3 corner(
							ix ? max.x : min.x,
							iy ? max.y : min.y,
							iz ? max.z : min.z);
						out.Expand(a_xform * corner);
					}
				}
			}
			return out;
		}

		[[nodiscard]] AABB Expanded(float a_pad) const noexcept
		{
			AABB out;
			if (!IsValid()) {
				return out;
			}
			out.min = RE::NiPoint3(min.x - a_pad, min.y - a_pad, min.z - a_pad);
			out.max = RE::NiPoint3(max.x + a_pad, max.y + a_pad, max.z + a_pad);
			return out;
		}

		[[nodiscard]] bool Contains(const RE::NiPoint3& a_p) const noexcept
		{
			return a_p.x >= min.x && a_p.x <= max.x &&
			       a_p.y >= min.y && a_p.y <= max.y &&
			       a_p.z >= min.z && a_p.z <= max.z;
		}

		[[nodiscard]] float DistSqToPoint(const RE::NiPoint3& a_p) const noexcept
		{
			float dSq = 0.0f;
			for (int i = 0; i < 3; ++i) {
				const float v = a_p[i];
				if (v < min[i]) {
					const float d = min[i] - v;
					dSq += d * d;
				} else if (v > max[i]) {
					const float d = v - max[i];
					dSq += d * d;
				}
			}
			return dSq;
		}
	};

	inline bool IsCollisionProxyGeometry(RE::BSGeometry* a_geom)
	{
		if (!a_geom) {
			return true;
		}
		if (!a_geom->GetGeometryRuntimeData().shaderProperty) {
			return true;
		}
		const std::string_view name = SafeStr(a_geom->name.c_str());
		static constexpr std::array<std::string_view, 9> kProxyTokens{
			"virtual",
			"3bca_",
			"colhead",
			"colwig",
			"colbody",
			"_bdo_col",
			"_hp2col",
			"collision",
			"hdtcol"
		};
		for (const auto token : kProxyTokens) {
			if (ContainsCaseInsensitive(name, token)) {
				return true;
			}
		}
		return false;
	}

	inline bool HasHDTExtraData(const RE::NiAVObject* a_obj)
	{
		if (!a_obj) {
			return false;
		}
		const auto* extra = a_obj->GetExtraData("HDT Skinned Mesh Physics Object");
		if (extra) {
			return true;
		}
		return false;
	}

	inline bool HasHDTExtraDataInSubtree(RE::NiAVObject* a_root)
	{
		if (!a_root) {
			return false;
		}
		bool found = false;
		RE::BSVisit::TraverseScenegraphObjects(a_root, [&](RE::NiAVObject* a_obj) {
			if (HasHDTExtraData(a_obj)) {
				found = true;
				return RE::BSVisit::BSVisitControl::kStop;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return found;
	}

	struct VertexWeightSample
	{
		std::array<std::uint16_t, 4> boneIndices{ 0, 0, 0, 0 };
		std::array<float, 4>         weights{ 0.0f, 0.0f, 0.0f, 0.0f };
		std::uint8_t                 count{ 0 };
	};

	struct PartitionMeshData
	{
		std::vector<RE::NiPoint3>       positions;
		std::vector<bool>               validPos;
		std::vector<VertexWeightSample> skinWeights;
		const std::uint16_t*            indices{ nullptr };
		std::uint32_t                   triCount{ 0 };
		bool                            useVertexMap{ false };
		const std::uint16_t*            vertexMap{ nullptr };
		std::uint16_t                   partVertCount{ 0 };
		bool                            hasSkinWeights{ false };
	};

	inline void AddBoneWeight(VertexWeightSample& a_sample, std::uint16_t a_boneIdx, float a_weight) noexcept
	{
		if (a_weight <= 1e-5f) {
			return;
		}
		for (std::uint8_t i = 0; i < a_sample.count; ++i) {
			if (a_sample.boneIndices[i] == a_boneIdx) {
				a_sample.weights[i] += a_weight;
				return;
			}
		}
		if (a_sample.count < 4) {
			a_sample.boneIndices[a_sample.count] = a_boneIdx;
			a_sample.weights[a_sample.count] = a_weight;
			++a_sample.count;
		} else {
			std::uint8_t minIdx = 0;
			for (std::uint8_t i = 1; i < 4; ++i) {
				if (a_sample.weights[i] < a_sample.weights[minIdx]) {
					minIdx = i;
				}
			}
			if (a_weight > a_sample.weights[minIdx]) {
				a_sample.boneIndices[minIdx] = a_boneIdx;
				a_sample.weights[minIdx] = a_weight;
			}
		}
	}

	inline bool ExtractPartitionMeshData(
		RE::BSGeometry*                     a_geom,
		const RE::NiSkinPartition*          a_skinPart,
		const RE::NiSkinData*               a_skinData,
		const RE::NiSkinPartition::Partition& a_part,
		bool                                a_preferDynamicData,
		PartitionMeshData&                  a_out)
	{
		auto* td = a_part.buffData;
		if (!td || !a_skinPart || !a_skinData) {
			return false;
		}

		auto          vdesc = td->vertexDesc;
		std::uint32_t actualStride = vdesc.GetSize();
		std::uint32_t vbBytes = 0;
		if (td->vertexBuffer) {
			REX::W32::D3D11_BUFFER_DESC vbDesc{};
			td->vertexBuffer->GetDesc(&vbDesc);
			vbBytes = vbDesc.byteWidth;
		}

		std::uint32_t vertCount = a_skinPart->vertexCount > 0 ? a_skinPart->vertexCount : static_cast<std::uint32_t>(a_part.vertices);
		if (vertCount == 0 && actualStride > 0 && vbBytes > 0) {
			vertCount = vbBytes / actualStride;
		}
		if (vertCount > 0 && vbBytes > 0 && (vbBytes % vertCount) == 0) {
			actualStride = vbBytes / vertCount;
		}
		if (vertCount == 0) {
			return false;
		}

		a_out.positions.assign(vertCount, RE::NiPoint3());
		a_out.validPos.assign(vertCount, false);
		a_out.skinWeights.assign(vertCount, VertexWeightSample{});

		bool readDynamicPos = false;
		if (a_preferDynamicData) {
			if (auto* dynShape = a_geom ? a_geom->AsDynamicTriShape() : nullptr) {
				auto& dynData = dynShape->GetDynamicTrishapeRuntimeData();
				RE::BSSpinLockGuard locker(dynData.lock);
				if (dynData.dynamicData && dynData.dataSize >= vertCount * 16u) {
					const auto* floats = static_cast<const float*>(dynData.dynamicData);
					for (std::uint32_t v = 0; v < vertCount; ++v) {
						const float x = floats[v * 4 + 0];
						const float y = floats[v * 4 + 1];
						const float z = floats[v * 4 + 2];
						if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
							a_out.positions[v] = RE::NiPoint3(x, y, z);
							a_out.validPos[v] = true;
						}
					}
					readDynamicPos = true;
				}
			}
		}

		const auto* vtxBase = td->rawVertexData;
		if (!readDynamicPos) {
			if (!vtxBase || actualStride < 6) {
				return false;
			}
			const std::uint32_t posOff = vdesc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_POSITION);
			const std::uint32_t posByteWidth = ComputePositionByteWidth(vdesc, actualStride);
			const bool          isFloatPos =
				vdesc.HasFlag(RE::BSGraphics::Vertex::VF_FULLPREC) ||
				vdesc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED) ||
				posByteWidth >= 12;

			if ((isFloatPos && posOff + 12 > actualStride) || (!isFloatPos && posOff + 6 > actualStride)) {
				return false;
			}

			for (std::uint32_t v = 0; v < vertCount; ++v) {
				const auto* vp = vtxBase + static_cast<std::size_t>(v) * actualStride + posOff;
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
					x = HalfToFloat(hx);
					y = HalfToFloat(hy);
					z = HalfToFloat(hz);
				}
				if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
					a_out.positions[v] = RE::NiPoint3(x, y, z);
					a_out.validPos[v] = true;
				}
			}
		}

		// Extract skinning weights
		const std::uint32_t boneCount = a_skinData->GetBoneCount();
		bool                gotWeights = false;

		if (vtxBase && actualStride >= 12 && vdesc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED)) {
			const std::uint32_t skinOff = vdesc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_SKINNING);
			if (skinOff + 12 <= actualStride) {
				for (std::uint32_t v = 0; v < vertCount; ++v) {
					const auto* sp = vtxBase + static_cast<std::size_t>(v) * actualStride + skinOff;
					for (std::uint32_t k = 0; k < 4; ++k) {
						std::uint16_t hw = 0;
						std::memcpy(&hw, sp + k * 2, sizeof(std::uint16_t));
						const float        w = HalfToFloat(hw);
						// In SE/AE BSGraphics::TriShape::rawVertexData, sp[8..11] are ALREADY global bone indices
						// into NiSkinInstance::bones[], NOT partition-local indices into part.bones[].
						const std::uint16_t globalBone = sp[8 + k];
						if (!std::isfinite(w) || w <= 1e-5f) {
							continue;
						}
						if (globalBone < boneCount) {
							AddBoneWeight(a_out.skinWeights[v], globalBone, w);
							gotWeights = true;
						}
					}
				}
			}
		}

		if (!gotWeights && a_part.weights && a_part.bonePalette && a_part.bonesPerVertex > 0 && a_part.vertices > 0) {
			const std::uint32_t bpv = a_part.bonesPerVertex;
			for (std::uint16_t pv = 0; pv < a_part.vertices; ++pv) {
				const std::uint32_t gv = a_part.vertexMap ? a_part.vertexMap[pv] : pv;
				if (gv >= vertCount) {
					continue;
				}
				for (std::uint32_t k = 0; k < bpv; ++k) {
					const float        w = a_part.weights[pv * bpv + k];
					const std::uint8_t localBone = a_part.bonePalette[pv * bpv + k];
					if (!std::isfinite(w) || w <= 1e-5f) {
						continue;
					}
					std::uint16_t globalBone = localBone;
					if (a_part.bones && a_part.numBones > 0) {
						if (localBone >= a_part.numBones) {
							continue;
						}
						globalBone = a_part.bones[localBone];
					}
					if (globalBone < boneCount) {
						AddBoneWeight(a_out.skinWeights[gv], globalBone, w);
						gotWeights = true;
					}
				}
			}
		}

		if (!gotWeights && boneCount > 0 && boneCount < 1024) {
			for (std::uint32_t b = 0; b < boneCount; ++b) {
				const auto*         bvd = a_skinData->GetBoneDataBoneVertData(b);
				const std::uint16_t nVerts = a_skinData->GetBoneDataVerts(b);
				if (!bvd || nVerts == 0) {
					continue;
				}
				for (std::uint16_t j = 0; j < nVerts; ++j) {
					const std::uint16_t gv = bvd[j].vert;
					const float         w = bvd[j].weight;
					if (gv < vertCount && std::isfinite(w) && w > 1e-5f) {
						AddBoneWeight(a_out.skinWeights[gv], static_cast<std::uint16_t>(b), w);
						gotWeights = true;
					}
				}
			}
		}
		a_out.hasSkinWeights = gotWeights;

		// Indices
		a_out.indices = td->rawIndexData ? td->rawIndexData : a_part.triList;
		a_out.triCount = a_part.triangles;
		if (td->rawIndexData && td->indexBuffer) {
			REX::W32::D3D11_BUFFER_DESC ibDesc{};
			td->indexBuffer->GetDesc(&ibDesc);
			if (ibDesc.byteWidth >= 6) {
				a_out.triCount = ibDesc.byteWidth / (sizeof(std::uint16_t) * 3);
			}
		} else if (!td->rawIndexData && a_part.triList && a_part.vertexMap && a_part.vertices > 0 && vertCount > a_part.vertices) {
			bool allInPart = true;
			for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(a_part.triangles) * 3u; ++k) {
				if (a_part.triList[k] >= a_part.vertices) {
					allInPart = false;
					break;
				}
			}
			a_out.useVertexMap = allInPart;
		}
		a_out.vertexMap = a_part.vertexMap;
		a_out.partVertCount = a_part.vertices;

		return a_out.indices != nullptr && a_out.triCount > 0;
	}
}
