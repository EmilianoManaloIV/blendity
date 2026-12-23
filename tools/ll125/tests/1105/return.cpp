// SPDX-License-Identifier: GPL-2.0-or-later
// Compile with BlendityLinkProtocol.cpp and the module Private and Public include directories.
#define BLENDITY_RETURN_PORTABLE
#include "BlendityLinkSnapshot.h"
#include <cassert>
#include <iostream>

int main()
{
	using namespace blendity_return;
	Session S{"house", "ue1", "house", "s1", 9};
	const std::string Key = "v1/house/room/i1/wall";
	const Fields Bases{{"transform","7"}, {"hierarchy","6"}, {"light","3"}, {"camera","5"}, {"material","4"}};
	const Fields Old{{"transform",transform(0,0,0,0,0,0,1,1,1,1)}, {"hierarchy","root"}};
	auto Now = Old;
	assert(S.proposal(Key,"7",Bases,Old,Now).empty());
	Now["transform"] = transform(0,100,0,0,0,0,1,1,1,1);
	const auto Line = S.proposal(Key,"7",Bases,Old,Now);
	Json J;
	assert(blendity_link::parse_json(Line.data(),Line.size(),J));
	assert(J["sequence"].str == "9" && J["changes"].size() == 1 && J["changes"][0]["base"].str == "7");
	assert(J["changes"][0]["value"].str == "[1,0,0,0,0,0,1,1,1,1]");
	assert(transform(300,100,200,-.5,.5,-.5,.5,3,1,2) == "[1,2,3,0.5,-0.5,-0.5,0.5,1,2,3]");
	assert(transform(0,0,0,0,0,0,1,0,1,1).empty());
	assert(transform(NAN,0,0,0,0,0,1,1,1,1).empty());
	assert(!revision("18446744073709551616") && !revision("01"));
	assert(S.proposal(Key,"0",Bases,Old,Now).empty());
	assert(S.proposal(Key,"7",{},Old,Now).empty());
	Now["hierarchy"] = "v1/foreign/room/i1/root";
	assert(S.proposal(Key,"7",Bases,Old,Now).empty());
	Now["hierarchy"] = "v1/house/room/i1/parent";
	assert(!S.proposal(Key,"7",Bases,Old,Now).empty());
	for (auto Name : {"light","camera","material"})
		assert(!S.proposal(Key,"7",Bases,{{Name,"[1]"}},{{Name,"[2]"}}).empty());
	S.Pending = true;
	assert(S.proposal(Key,"7",Bases,Old,Now).empty());
	auto Ack = [&](std::string Origin, std::string Status) {
		std::string A = R"({"kind":"ack","project":"house","revision":"8","origin":")" + Origin +
		                R"(","status":")" + Status + R"(","sequence":")" + std::to_string(S.Next) + R"("})";
		assert(blendity_link::parse_json(A.data(),A.size(),J));
		return S.acknowledge(J);
	};
	assert(!Ack("other","applied") && !Ack("ue1","review") && Ack("ue1","applied"));
	assert(!S.acknowledge(J) && S.AwaitSource && S.proposal(Key,"7",Bases,Old,Now).empty());
	S = {"house","ue1","house","s1",10};
	assert(S.proposal(Key,"7",Bases,Now,Now).empty());
	S.Pending = true;
	assert(Ack("ue1","conflict") && !S.Pending && S.AwaitSource);
	assert(!S.accepts_source({"house","ue1","house","s1",10}));
	Session Fresh{"house","ue1","house","s1",11};
	assert(S.accepts_source(Fresh));
	S = Fresh;
	S.Pending = true;
	assert(!S.acknowledge(J) && S.Pending);
	S = {};
	assert(S.proposal(Key,"7",Bases,Old,Now).empty());
	std::cout << Line << '\n';
}
