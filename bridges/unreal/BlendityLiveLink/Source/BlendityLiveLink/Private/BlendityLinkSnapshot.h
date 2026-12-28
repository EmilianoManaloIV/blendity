// SPDX-License-Identifier: GPL-2.0-or-later
// Send to Blendity (round 374, task 0351): the open level - or the selected actors - written as a Blendity snapshot
// (docs/LIVELINK.md): Unreal's own FBX exporter's model and snapshot.json (blendity_link::snapshot_json) with each
// actor's transform, lights, cameras and Blueprint class. It goes into the inbox Blendity's discovery file names, so
// Blendity imports it within a second; without Blendity running, into Saved/Blendity for a drop.
#pragma once

#ifndef BLENDITY_RETURN_PORTABLE
#include "CoreMinimal.h"
#include "BlendityLinkProtocol.h"

class FBlendityLinkApplier;
namespace BlendityReturnEdits
{
void Invalidate(FBlendityLinkApplier& App, const blendity_link::Message& M);
}

/* Writes the snapshot; true and where it went (or why not) in `Message`. */
bool BlendityWriteSnapshot(bool bSelectedOnly, FString& Message);

#endif

#include "BlendityLinkProtocol.h"
#include <charconv>
#include <cmath>
#include <map>
#include <initializer_list>

// Portable portion of the negotiated edits=1 adapter. Never serialize labels or asset paths.
namespace blendity_return
{
using Fields = std::map<std::string, std::string>;
using blendity_link::Json;

inline uint64_t revision(const std::string& S)
{
	uint64_t N = 0;
	if (S.empty() || S.size() > 20 || S.front() == '0')
		return 0;
	const auto R = std::from_chars(S.data(), S.data() + S.size(), N);
	return R.ec == std::errc{} && R.ptr == S.data() + S.size() ? N : 0;
}

inline bool token(const std::string& S, size_t Limit = 128)
{
	return !S.empty() && S.size() <= Limit &&
	       S.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:") == std::string::npos;
}

inline bool identity(const std::string& Key, const std::string& Scene)
{
	if (Key.size() > 518 || Key.find("v1/" + Scene + "/") != 0)
		return false;
	size_t Start = 3;
	for (int I = 0; I < 4; ++I)
	{
		const auto End = Key.find('/', Start);
		const auto Part = Key.substr(Start, End - Start);
		if (!token(Part) || Part.find_first_of(".:") != std::string::npos || (End == std::string::npos) != (I == 3))
			return false;
		Start = End + 1;
	}
	return true;
}

inline std::string numbers(std::initializer_list<double> Values)
{
	std::string S = "[";
	for (double V : Values)
	{
		const float F = static_cast<float>(V);
		if (!std::isfinite(F))
			return {};
		char Buf[48];
		auto R = std::to_chars(Buf, Buf + sizeof(Buf), F == 0 ? 0.f : F, std::chars_format::general);
		if (R.ec != std::errc{})
			return {};
		if (S.size() > 1)
			S += ',';
		S.append(Buf, R.ptr);
	}
	return S + "]";
}

// Undo both the Unreal conversion and livelink.cpp trs_from X mirror, in parent space.
inline std::string transform(double X, double Y, double Z, double Qx, double Qy, double Qz, double W,
                             double Sx, double Sy, double Sz)
{
	if (!float(Sx) || !float(Sy) || !float(Sz) || std::abs(Qx*Qx + Qy*Qy + Qz*Qz + W*W - 1) > 1.e-5)
		return {};
	const double Sign = W < 0 ? -1 : 1;
	return numbers({Y / 100, Z / 100, X / 100, Sign * Qy, Sign * Qz, Sign * Qx, Sign * W, Sy, Sz, Sx});
}

struct Session
{
	std::string Project, Peer, Scene, Binding;
	uint64_t Next = 0;
	bool Pending = false, AwaitSource = false;

	bool valid() const
	{
		return token(Project) && token(Peer, 64) && token(Scene) && token(Binding) && Next;
	}

	bool accepts_source(const Session& Offered) const
	{
		if (Pending || !Offered.valid())
			return false;
		return !valid() || (Project == Offered.Project && Peer == Offered.Peer && Scene == Offered.Scene &&
		                    Binding == Offered.Binding && (AwaitSource ? Offered.Next > Next : Offered.Next == Next));
	}

	std::string proposal(const std::string& Key, const std::string& Topology, const Fields& Bases,
	                     const Fields& Before, const Fields& Now) const
	{
		if (!valid() || Pending || AwaitSource || !identity(Key, Scene) || !revision(Topology) || Before.size() != Now.size())
			return {};
		std::string Rows;
		for (const auto& Pair : Now)
		{
			const auto& Name = Pair.first;
			const auto& V = Pair.second;
			auto Old = Before.find(Name);
			if (Old == Before.end() || V.empty() || V.size() > 518)
				return {};
			if (Name == "hierarchy")
			{
				if (V != "root" && (!identity(V, Scene) || V == Key))
					return {};
			}
			else if ((Name != "transform" && Name != "camera" && Name != "light" && Name != "material") ||
			         V.find_first_not_of("0123456789+-.e[],") != std::string::npos)
				return {};
			if (Old->second == V)
				continue;
			auto Base = Bases.find(Name);
			if (Base == Bases.end() || !revision(Base->second))
				return {};
			if (!Rows.empty())
				Rows += ",";
			Rows += "{\"target\":\"" + Key + "\",\"field\":\"" + Name + "\",\"base\":\"" + Base->second + "\",\"value\":\"" + V + "\"}";
		}
		if (Rows.empty())
			return {};
		return "{\"t\":\"ll125_proposal\",\"v\":1,\"feature\":\"edits\",\"version\":1,\"kind\":\"proposal\",\"peer\":\"" + Peer +
		       "\",\"scene\":\"" + Scene + "\",\"session\":\"" + Binding + "\",\"project\":\"" + Project +
		       "\",\"origin\":\"" + Peer + "\",\"sequence\":\"" + std::to_string(Next) + "\",\"topology\":\"" + Topology +
		       "\",\"changes\":[" + Rows + "]}";
	}

	// The submitted actor stays inactive until authoritative readback, even after a terminal receipt.
	bool acknowledge(const Json& J)
	{
		const auto& S = J["status"].string();
		if (!Pending || J["kind"].string() != "ack" || J["project"].string() != Project ||
		    J["origin"].string() != Peer || revision(J["sequence"].string()) != Next || !revision(J["revision"].string()) ||
		    (S != "applied" && S != "unchanged" && S != "replay" && S != "conflict" && S != "rejected" &&
		     S != "invalid" && S != "forbidden" && S != "disabled"))
			return false;
		Pending = false;
		// ADR 0217 requires a fresh sequence even when a conflict made no journal entry.
		AwaitSource = true;
		return true;
	}
};
}
