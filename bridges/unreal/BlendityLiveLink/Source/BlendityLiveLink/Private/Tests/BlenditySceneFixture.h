// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace BlenditySceneFixture
{
inline void UInt(std::vector<uint8_t>& Bytes, uint32_t Value)
{
	for (int Shift = 0; Shift < 32; Shift += 8) Bytes.push_back(uint8_t(Value >> Shift));
}

inline void Float(std::vector<uint8_t>& Bytes, float Value)
{
	uint32_t Bits;
	std::memcpy(&Bits, &Value, sizeof(Bits));
	UInt(Bytes, Bits);
}

inline std::vector<uint8_t> Container(std::string Json, const std::vector<uint8_t>& Binary)
{
	while (Json.size() % 4) Json.push_back(' ');
	std::vector<uint8_t> Bytes;
	for (uint32_t Word : {0x46546c67u, 2u, uint32_t(28 + Json.size() + Binary.size()),
		uint32_t(Json.size()), 0x4e4f534au}) UInt(Bytes, Word);
	Bytes.insert(Bytes.end(), Json.begin(), Json.end());
	UInt(Bytes, uint32_t(Binary.size()));
	UInt(Bytes, 0x004e4942u);
	Bytes.insert(Bytes.end(), Binary.begin(), Binary.end());
	return Bytes;
}

// Two primitives with reversed source material slots and distinct UV channels.
inline std::vector<uint8_t> Stairs(float Width, bool bTwoSections = true, bool bSecondaryUV = true)
{
	std::string Views, Accessors, Primitives;
	std::vector<uint8_t> Binary;
	unsigned Index = 0;
	const auto Accessor = [&](size_t Offset, const char* Type, unsigned Component)
	{
		if (Index) { Views += ","; Accessors += ","; }
		Views += R"({"buffer":0,"byteOffset":)" + std::to_string(Offset) +
			R"(,"byteLength":)" + std::to_string(Binary.size() - Offset) + "}";
		Accessors += R"({"bufferView":)" + std::to_string(Index) +
			R"(,"componentType":)" + std::to_string(Component) + R"(,"count":3,"type":")" + Type + "\"}";
		return std::to_string(Index++);
	};
	for (unsigned Section = 0; Section < (bTwoSections ? 2u : 1u); ++Section)
	{
		const float Height = float(Section);
		size_t Start = Binary.size();
		for (float Value : {0.f, Height, 0.f, Width, Height, 0.f, 0.f, Height, 1.f}) Float(Binary, Value);
		const std::string Pos = Accessor(Start, "VEC3", 5126);
		Start = Binary.size();
		for (float Value : {0.f, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 0.f}) Float(Binary, Value);
		const std::string Normals = Accessor(Start, "VEC3", 5126);
		Start = Binary.size();
		for (float Value : {0.f, 0.f, 1.f, 0.f, 0.f, 1.f}) Float(Binary, Value);
		const std::string UV0 = Accessor(Start, "VEC2", 5126);
		std::string UV1;
		if (bSecondaryUV)
		{
			const float U = Section ? .625f : .125f;
			Start = Binary.size();
			for (float Value : {U, .25f, U + .25f, .25f, U, .5f}) Float(Binary, Value);
			UV1 = R"(,"TEXCOORD_1":)" + Accessor(Start, "VEC2", 5126);
		}
		Start = Binary.size();
		UInt(Binary, 0);
		UInt(Binary, 1);
		UInt(Binary, 2);
		const std::string Indices = Accessor(Start, "SCALAR", 5125);
		if (!Primitives.empty()) Primitives += ",";
		Primitives += R"({"attributes":{"POSITION":)" + Pos + R"(,"NORMAL":)" + Normals +
			R"(,"TEXCOORD_0":)" + UV0 + UV1 + R"(},"indices":)" + Indices + R"(,"extras":{"slot":)" +
			std::to_string(1 - Section) + "}}";
	}
	return Container(R"({"asset":{"version":"2.0"},"meshes":[{"primitives":[)" + Primitives +
		R"(]}],"accessors":[)" + Accessors + R"(],"bufferViews":[)" + Views + "]}", Binary);
}
}
