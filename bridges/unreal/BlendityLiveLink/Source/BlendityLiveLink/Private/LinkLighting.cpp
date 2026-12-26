// SPDX-License-Identifier: GPL-2.0-or-later
// Optional lights=1. Frames here are evaluated Blendity world axes, not legacy glTF.
#include "BlendityLinkApplier.h"
#include "BlendityLinkReflection.h"
#include "Components/BoxReflectionCaptureComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/BoxReflectionCapture.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

namespace BlendityLighting
{
using blendity_link::Json;

static bool Between(const Json& Value, double Low, double High)
{
	return Value.type == Json::Num && FMath::IsFinite(Value.num) && Value.num >= Low && Value.num <= High;
}

static bool Code(const Json& Value, int32 Max)
{
	return Between(Value, 0, Max) && Value.num == int32(Value.num);
}

static bool Triple(const Json& V, double Low, double High)
{
	return V.size() == 3 && Between(V[0], Low, High) && Between(V[1], Low, High) && Between(V[2], Low, High);
}

static XYZ SourceXYZ(const Json& V)
{
	return {V[0].num, V[1].num, V[2].num};
}

static FVector Vector(const XYZ& V)
{
	return FVector(V[0], V[1], V[2]);
}

static FVector Axes(const Json& V)
{
	return FVector(V[2].num, V[0].num, V[1].num);
}

static bool Frame(const Json& J, FTransform& Pose)
{
	if (!Triple(J["position"], -1e8, 1e8) || !Triple(J["forward"], -1.001, 1.001) || !Triple(J["up"], -1.001, 1.001))
		return false;
	const FVector X = Axes(J["forward"]), Z = Axes(J["up"]);
	if (FMath::Abs(X.SizeSquared() - 1) > 1.e-4 || FMath::Abs(Z.SizeSquared() - 1) > 1.e-4 ||
		FMath::Abs(X | Z) > 1.e-4)
		return false;
	Pose = FTransform(FRotationMatrix::MakeFromXZ(X, Z).ToQuat(), Axes(J["position"]) * 100.);
	return true;
}

static FLinearColor Tint(const Json& V)
{
	return FLinearColor(V[0].num, V[1].num, V[2].num);
}

struct FEmitter
{
	FTransform Pose;
	UClass* Class = nullptr;
	ELightUnits Units = ELightUnits::Candelas;
	EComponentMobility::Type Mobility = EComponentMobility::Movable;
	float Inner = 0, Outer = 0;
};

static bool Decode(const Json& J, FEmitter& Out, FString& Notes)
{
	if (!Frame(J, Out.Pose) || !Code(J["kind"], 4) || !Code(J["unit"], 4) || !Code(J["assumed_unit"], 4) ||
		!Code(J["mode"], 2) || !Code(J["shadows"], 2) || !Between(J["shadow_strength"], 0, 1) ||
		!Between(J["shadow_radius_m"], 0, 1.e6) || !Between(J["shadow_angle_deg"], 0, 90) ||
		!Between(J["intensity"], 0, 1.e12) || !Between(J["range_m"], 1.e-6, 1.e6) ||
		!Between(J["width_m"], 1.e-6, 1.e6) || !Between(J["height_m"], 1.e-6, 1.e6) ||
		!Triple(J["color"], 0, 1.e4) || !(Between(J["kelvin"], 0, 0) || Between(J["kelvin"], 1000, 40000)) ||
		!Between(J["outer_deg"], 1.e-6, 179.999999) || !Between(J["inner_deg"], 0, J["outer_deg"].num))
		return false;
	const int32 Kind = J["kind"].id();
	const int32 Unit = J["unit"].id(), Assumed = J["assumed_unit"].id();
	if ((Unit == 0) == (Assumed == 0))
		return false;
	const int32 Effective = Unit ? Unit : Assumed;
	if (Kind == 4)
	{
		Notes += TEXT(" Disc light unsupported. Choose a rectangle.");
		return false;
	}
	if ((Kind == 0 && Effective != 1) || (Kind == 1 && Effective != 2 && Effective != 3) ||
		(Kind == 2 && Effective != 2) || (Kind == 3 && Effective != 3 && Effective != 4))
		return false;
	Out.Class = Kind == 0 ? ADirectionalLight::StaticClass() : Kind == 1 ? APointLight::StaticClass() :
		Kind == 2 ? ASpotLight::StaticClass() : ARectLight::StaticClass();
	Out.Units = Effective == 4 ? ELightUnits::Nits : Effective == 3 ? ELightUnits::Lumens : ELightUnits::Candelas;
	Out.Inner = J["inner_deg"].num * .5;
	Out.Outer = J["outer_deg"].num * .5;
	if (Kind == 2 && (Out.Outer > 89 || Out.Inner >= Out.Outer))
		Notes += TEXT(" Unreal clamps extreme cone angles.");
	const int32 Mode = J["mode"].id();
	Out.Mobility = Mode == 2 ? EComponentMobility::Static :
		Mode == 1 ? EComponentMobility::Stationary : EComponentMobility::Movable;
	if (Mode)
		Notes += TEXT(" Static or mixed lighting needs durable assets and a native bake.");
	if (Assumed)
		Notes += TEXT(" Legacy intensity uses assumed units.");
	if (J["shadow_strength"].num > 0 && J["shadow_strength"].num < 1)
		Notes += TEXT(" Partial shadows approximated at full strength.");
	return true;
}

static void Configure(ULightComponent& Light, const Json& J, const FEmitter& E)
{
	// Static components reject runtime setters. Configure before assigning final mobility.
	Light.SetMobility(EComponentMobility::Movable);
	if (ULocalLightComponent* Local = Cast<ULocalLightComponent>(&Light))
	{
		Local->SetIntensityUnits(E.Units);
		Local->SetAttenuationRadius(J["range_m"].num * 100);
	}
	const bool Soft = J["shadows"].num == 2;
	if (UPointLightComponent* Point = Cast<UPointLightComponent>(&Light))
	{
		Point->SetUseInverseSquaredFalloff(true);
		Point->SetSourceRadius(Soft ? J["shadow_radius_m"].num * 100 : 0);
	}
	if (USpotLightComponent* Spot = Cast<USpotLightComponent>(&Light))
	{
		Spot->SetOuterConeAngle(E.Outer);
		Spot->SetInnerConeAngle(E.Inner);
	}
	if (URectLightComponent* Rect = Cast<URectLightComponent>(&Light))
	{
		Rect->SetSourceWidth(J["width_m"].num * 100);
		Rect->SetSourceHeight(J["height_m"].num * 100);
	}
	if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(&Light))
	{
		Sun->SetLightSourceAngle(Soft ? J["shadow_angle_deg"].num : 0);
		Sun->SetAtmosphereSunLight(false);
	}
	FLinearColor Color = Tint(J["color"]);
	const float Peak = FMath::Max(1.f, Color.GetMax());
	Light.SetLightColor(Color / Peak);
	Light.SetIntensity(J["intensity"].num * Peak);
	Light.SetUseTemperature(J["kelvin"].num > 0);
	if (J["kelvin"].num > 0)
		Light.SetTemperature(J["kelvin"].num);
	Light.SetCastShadows(J["shadows"].num != 0 && J["shadow_strength"].num > 0);
	Light.SetMobility(E.Mobility);
}

static bool Decimal(const Json& Value, uint64& Out)
{
	const auto& S = Value.str;
	if (S.empty() || S.size() > 20 || (S.size() > 1 && S[0] == '0'))
		return false;
	Out = 0;
	for (char C : S)
	{
		if (C < '0' || C > '9' || Out > (MAX_uint64 - (C - '0')) / 10)
			return false;
		Out = Out * 10 + (C - '0');
	}
	return true;
}

struct FBatch
{
	uint64 Revision = 0;
	TArray<TWeakObjectPtr<AActor>> Actors;
	TWeakObjectPtr<USceneComponent> Hidden;

	bool HasSun = false;

	void Hide(AActor* Legacy)
	{
		if (Legacy && Legacy->GetRootComponent() && Legacy->GetRootComponent()->IsVisible())
		{
			Hidden = Legacy->GetRootComponent();
			Hidden->SetVisibility(false);
		}
	}

	bool Protected() const
	{
		for (const auto& A : Actors)
			if (A.IsValid() && (!A->HasAnyFlags(RF_Transient) || A->ActorHasTag(TEXT("BlendityLocalOverride"))))
				return true;
		return false;
	}

	void Clear()
	{
		if (Hidden.IsValid() && IsValid(Hidden->GetOwner()) && Hidden->GetOwner()->HasAnyFlags(RF_Transient) &&
			!Hidden->GetOwner()->ActorHasTag(TEXT("BlendityLocalOverride")))
			Hidden->SetVisibility(true);
		for (const auto& A : Actors)
			if (A.IsValid() && A->HasAnyFlags(RF_Transient) && !A->ActorHasTag(TEXT("BlendityLocalOverride")))
				A->Destroy(false, false);
	}

	AActor* Add(UWorld& World, UClass* Class, const FTransform& Pose)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		Params.bHideFromSceneOutliner = true;
		AActor* Actor = World.SpawnActor<AActor>(Class, Pose, Params);
		if (Actor)
			Actors.Add(Actor);
		return Actor;
	}
};

struct FGroups : TMap<FString, FBatch>
{
	TMap<TWeakObjectPtr<AActor>, int64> Owners;
	FDelegateHandle Destroyed;
};
static void RemoveOwner(FGroups& Groups, int64 Owner);
static TMap<FBlendityLinkApplier*, FGroups>& Sessions()
{
	static TMap<FBlendityLinkApplier*, FGroups> Map;
	return Map;
}

static void Reset(FBlendityLinkApplier& Link)
{
	FGroups Groups;
	if (Sessions().RemoveAndCopyValue(&Link, Groups))
	{
		if (Link.GetWorld() && Groups.Destroyed.IsValid())
			Link.GetWorld()->RemoveOnActorDestroyedHandler(Groups.Destroyed);
		for (auto& Pair : Groups)
			Pair.Value.Clear();
	}
}

static bool Emitters(UWorld& World, const Json& Lights, FBatch& Next, FString& Notes)
{
	if (Lights.type != Json::Arr || Lights.size() > 128)
		return false;
	TArray<FEmitter> All;
	for (const Json& J : Lights.arr)
	{
		FEmitter E;
		FString Warning;
		const bool Valid = Between(J["ordinal"], All.Num(), All.Num()) && Decode(J, E, Warning);
		if (!Warning.IsEmpty() && !Notes.Contains(Warning))
			Notes += Warning;
		if (!Valid)
			return false;
		All.Add(E);
	}
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const FEmitter& E = All[I];
		AActor* Actor = Next.Add(World, E.Class, E.Pose);
		ULightComponent* Light = Actor ? Actor->FindComponentByClass<ULightComponent>() : nullptr;
		if (!Light)
			return false;
		Next.HasSun |= Actor->IsA<ADirectionalLight>();
		Configure(*Light, Lights[I], E);
	}
	return true;
}

static FName ProbeOwnerTag(uint64 Owner)
{
	return FName(*FString::Printf(TEXT("BlendityProbeOwner:%llu"), Owner));
}

static bool ProtectedProbe(UWorld& World, uint64 Owner)
{
	const FName Tag = ProbeOwnerTag(Owner);
	for (TActorIterator<ABoxReflectionCapture> It(&World); It; ++It)
		if (It->ActorHasTag(Tag) && (!It->HasAnyFlags(RF_Transient) || It->ActorHasTag(TEXT("BlendityLocalOverride"))))
			return true;
	return false;
}

static bool Probe(UWorld& World, const Json& J, uint64 Owner, FBatch& Next, FString& Notes)
{
	if (J.has("retire"))
		return J["retire"].boolean(); // Empty replacement retires only the selected kind.
	FTransform Eye;
	if (!Frame(J, Eye) || !Triple(J["center"], -1.e8, 1.e8) || !Triple(J["size_m"], 1.e-4, 1.e6) ||
		!Code(J["kind"], 1))
		return false;
	if (J["kind"].num == 0)
	{
		Notes += TEXT(" Irradiance volumes require native GI. No samples imported.");
		return false;
	}
	if (!Between(J["blend_m"], 0, 1.e6) || !Between(J["intensity"], 0, 1.e6))
		return false;
	// 1079 supplies a world AABB and an independent capture eye. UE scale is half extent.
	const auto Placement = PlaceBox(SourceXYZ(J["center"]), SourceXYZ(J["size_m"]), SourceXYZ(J["position"]), J["blend_m"].num);
	const FVector Extent = Vector(Placement.HalfExtent);
	AActor* Actor = Next.Add(World, ABoxReflectionCapture::StaticClass(),
		FTransform(FQuat::Identity, Vector(Placement.Center), Extent));
	auto* Box = Actor ? Actor->FindComponentByClass<UBoxReflectionCaptureComponent>() : nullptr;
	if (!Box)
		return false;
	Actor->Tags.Add(ProbeOwnerTag(Owner));
	Box->SetWorldScale3D(Extent);
	Box->CaptureOffset = Vector(Placement.EyeOffset);
	Box->BoxTransitionDistance = Placement.Transition;
	Box->Brightness = J["intensity"].num;
	Box->MarkRenderStateDirty();
	// The new transient capture has no saved cubemap. Queue its native render
	// update without generating another build-data ID or dirtying the map.
	Box->MarkDirtyForRecaptureOrUpload();
	Notes += TEXT(" Queued a native box reflection recapture. Source samples and projection settings ignored.");
	return true;
}

static bool Environment(UWorld& World, const Json& J, AActor* Legacy, const FBatch* Old, FBatch& Next, FString& Notes)
{
	uint64 Asset;
	if (!Code(J["mode"], 3) || !Decimal(J["hdri_asset"], Asset) || !Between(J["rotation_deg"], -1.e9, 1.e9) ||
		!Between(J["strength"], 0, 1.e6) || !Between(J["ground_albedo"], 0, 1) ||
		!Triple(J["sky"], 0, 1.e4) || !Triple(J["ground"], 0, 1.e4) || !Triple(J["color"], 0, 1.e4))
		return false;
	const int32 Mode = J["mode"].id();
	for (TActorIterator<ASkyLight> It(&World); It; ++It)
		if (*It != Legacy && !(Old && Old->Actors.Contains(*It)))
		{
			Notes += TEXT(" Existing SkyLight preserved. Disable the linked environment.");
			return false;
		}
	if (Mode == 1)
	{
		for (TActorIterator<ASkyAtmosphere> It(&World); It; ++It)
			if (!(Old && Old->Actors.Contains(*It)))
			{
				Notes += TEXT(" Existing atmosphere preserved.");
				return false;
			}
		auto* Air = Cast<ASkyAtmosphere>(Next.Add(World, ASkyAtmosphere::StaticClass(), FTransform::Identity));
		if (!Air)
			return false;
		const float Albedo = J["ground_albedo"].num;
		if (!Triple(J["sun_direction"], -1.001, 1.001) || Axes(J["sun_direction"]).IsNearlyZero())
			return false;
		Air->GetComponent()->SetMobility(EComponentMobility::Movable);
		Air->GetComponent()->OverrideAtmosphereLightDirection(0, Axes(J["sun_direction"]).GetSafeNormal());
		Air->GetComponent()->SetGroundAlbedo(FLinearColor(Albedo, Albedo, Albedo).ToFColor(true));
		Notes += TEXT(" Native atmosphere approximates source sky. Check sun and turbidity locally.");
	}
	auto* Actor = Cast<ASkyLight>(Next.Add(World, ASkyLight::StaticClass(), FTransform::Identity));
	if (!Actor)
		return false;
	auto* Sky = Actor->GetLightComponent();
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->SetIntensity(J["strength"].num);
	Sky->SetLightColor(Tint(Mode == 3 ? J["color"] : J["sky"]));
	Sky->SetLowerHemisphereColor(Tint(Mode == 3 ? J["color"] : J["ground"]));
	if (Mode == 2)
	{
		const float Yaw = FRotator::ClampAxis(J["rotation_deg"].num);
		Sky->SetSourceCubemapAngle(Yaw);
		Notes += FString::Printf(TEXT(" HDRI %llu unavailable. Captured sky fallback. Bind a local cubemap at %.2f degrees."), Asset, Yaw);
	}
	else if (Mode == 0)
		Notes += TEXT(" Gradient approximated by sky and ground tints.");
	return true;
}

static FString GroupKey(const std::string& Type, uint64 Owner)
{
	return FString::Printf(TEXT("%s_%llu"), UTF8_TO_TCHAR(Type.c_str()), Owner);
}

// Give only one managed directional the atmosphere slot, and only for a managed atmosphere.
static void RefreshSun(FGroups& Groups)
{
	const FBatch* Sky = Groups.Find(TEXT("environment_0"));
	const bool HasAir = Sky && Sky->Actors.Num() && Sky->Actors[0].IsValid() && Sky->Actors[0]->IsA<ASkyAtmosphere>();
	bool Taken = false;
	for (auto& Pair : Groups)
	{
		if (!Pair.Value.HasSun || Pair.Value.Protected())
			continue;
		for (auto& Actor : Pair.Value.Actors)
		{
			if (auto* Sun = Cast<ADirectionalLight>(Actor.Get()))
			{
				auto* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
				if (Light)
				{
					Light->SetAtmosphereSunLight(HasAir && !Taken);
					Taken = true;
				}
			}
		}
	}
}

static bool Recapture(FBlendityLinkApplier& Link, FString& Result)
{
	UWorld* World = Link.GetWorld();
	if (!Link.CanWrite(Result) || !World || World->WorldType != EWorldType::Editor)
		return false;
	int32 Count = 0;
	if (const FGroups* Groups = Sessions().Find(&Link))
	{
		for (const auto& Pair : *Groups)
		{
			if (Pair.Value.Protected()) continue;
			for (const auto& Actor : Pair.Value.Actors)
			{
				auto* Box = Actor.IsValid() ? Actor->FindComponentByClass<UBoxReflectionCaptureComponent>() : nullptr;
				if (!Box || !Box->IsRegistered() || !Box->IsVisible()) continue;
				Box->MarkDirtyForRecaptureOrUpload();
				++Count;
			}
		}
	}
	Result = Count ? FString::Printf(TEXT("Queued %d linked native box captures."), Count) :
		TEXT("No receiver-owned box reflection captures to rebuild.");
	return Count > 0;
}

static const bool RegisteredRecapture =
	FBlendityLinkApplier::RegisterAction(TEXT("Recapture linked reflections"), Recapture);

static bool ApplyLighting(FBlendityLinkApplier& Link, const blendity_link::Message& Message)
{
	const Json& J = Message.json;
	const Json& Body = J["body"];
	const auto& Type = Body["type"].str;
	uint64 Owner, Revision;
	UWorld* World = Link.GetWorld();
	if (!World || J["t"].str != "ll125_lights" || !Between(J["v"], 1, 1) ||
		!Decimal(J["owner"], Owner) || Owner > MAX_int64 || !Decimal(J["revision"], Revision) || !Revision ||
		(Type != "lights" && Type != "environment" && Type != "probe") || (Type == "environment") != (Owner == 0))
	{
		UE_LOG(LogTemp, Warning, TEXT("Blendity lighting rejected invalid envelope. Request a new snapshot."));
		return false;
	}
	uint64 PlacementRevision;
	if (Type == "probe" && (Body["owner"].str != J["owner"].str ||
		!Code(Body["kind"], 1) || !Decimal(Body["revision"], PlacementRevision) || PlacementRevision != Revision))
	{
		UE_LOG(LogTemp, Warning, TEXT("Blendity probe owner or placement revision invalid."));
		return false;
	}
	const FString Key = GroupKey(Type == "probe" && Body["kind"].num == 0 ? "irradiance" : Type, Owner);
	FGroups& Groups = Sessions().FindOrAdd(&Link);
	FBatch* Old = Groups.Find(Key);
	if (Type == "probe")
	{
		// Reflection and irradiance may coexist, but share the owner's probe revision stream.
		const FBatch* Other = Groups.Find(GroupKey(Body["kind"].num == 0 ? "probe" : "irradiance", Owner));
		if (Other && Revision <= Other->Revision)
			return false;
	}
	AActor* Legacy = Type == "environment" ? Link.GetSky() : Type == "lights" ? Cast<ALight>(Link.GetLightPart(Owner)) : nullptr;
	AActor* Parent = Owner ? Link.Alive(Owner) : nullptr;
	const bool LocalProbe = Type == "probe" && Body["kind"].num == 1 && ProtectedProbe(*World, Owner);
	if (LocalProbe || (Old && Old->Protected()) || (Parent && Parent->ActorHasTag(TEXT("BlendityLocalOverride"))) ||
		(Legacy && (!Legacy->HasAnyFlags(RF_Transient) || Legacy->ActorHasTag(TEXT("BlendityLocalOverride")))))
	{
		UE_LOG(LogTemp, Warning, TEXT("Blendity preserved local lighting for %s."), *Key);
		return false;
	}
	// A legacy class change can replace the companion before a rejected extension.
	if (Old)
	{
		Old->Hide(Legacy);
		if (Revision <= Old->Revision)
			return false;
	}
	FBatch Next;
	Next.Revision = Revision;
	FString Notes;
	const bool Ok = Type == "lights" ? Emitters(*World, Body["lights"], Next, Notes) :
		Type == "probe" ? Probe(*World, Body, Owner, Next, Notes) : Environment(*World, Body, Legacy, Old, Next, Notes);
	if (!Ok)
	{
		Next.Clear();
		UE_LOG(LogTemp, Warning, TEXT("Blendity rejected %s. Check dimensions, units and frame or reduce to 128 lights.%s"), *Key, *Notes);
		return false;
	}
	const bool SunChanged = Type == "environment" || Next.HasSun || (Old && Old->HasSun);
	if (Old)
		Old->Clear();
	Next.Hide(Legacy);
	Groups.Add(Key, MoveTemp(Next));
	if (Parent)
	{
		Groups.Owners.Add(Parent, Owner);
		if (!Groups.Destroyed.IsValid())
		{
			// Listen to the tracked parent only. Replacing a legacy child must keep the batch.
			Groups.Destroyed = World->AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda(
				[KeyLink = &Link](AActor* Actor)
				{
					FGroups* State = Sessions().Find(KeyLink);
					int64 Id;
					if (State && State->Owners.RemoveAndCopyValue(Actor, Id))
						RemoveOwner(*State, Id);
				}));
		}
	}
	if (SunChanged)
		RefreshSun(Groups);
	if (!Notes.IsEmpty())
		UE_LOG(LogTemp, Warning, TEXT("Blendity %s.%s"), *Key, *Notes);
	return true;
}

static void Receive(FBlendityLinkApplier& Link, const blendity_link::Message& Message)
{
	Link.Receipt(Message.json, ApplyLighting(Link, Message));
}

// 1071 v4 uses probes as a capability flag. Delivery stays on the lights envelope.
static void CapabilityOnly(FBlendityLinkApplier&, const blendity_link::Message&) {}
static const bool EnvironmentCapability = FBlendityLinkApplier::RegisterFeature("environment", 1, CapabilityOnly);
static const bool ProbeCapability = FBlendityLinkApplier::RegisterFeature("probes", 1, CapabilityOnly);
static const bool Registered = FBlendityLinkApplier::RegisterFeature("lights", 1, Receive, Reset);

static void RemoveOwner(FGroups& Groups, int64 Owner)
{
	bool SunChanged = false;
	for (const char* Type : {"lights", "probe", "irradiance"})
	{
		FBatch Old;
		if (Groups.RemoveAndCopyValue(GroupKey(Type, Owner), Old))
		{
			SunChanged |= Old.HasSun;
			Old.Clear();
		}
	}
	if (SunChanged)
		RefreshSun(Groups);
}
} // namespace BlendityLighting

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityLightingConversion, "Blendity.LiveLink.Lighting.Conversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityLightingConversion::RunTest(const FString&)
{
	using namespace BlendityLighting;
	const std::string Spot = R"({"ordinal":0,"position":[1,2,3],"forward":[0,0,1],"up":[0,1,0],"kind":2,"unit":2,"assumed_unit":0,"intensity":100,"color":[1,1,1],"kelvin":0,"range_m":10,"inner_deg":20,"outer_deg":40,"width_m":1,"height_m":1,"mode":0,"shadows":2,"shadow_strength":1,"shadow_radius_m":0,"shadow_angle_deg":0})";
	Json Fixture;
	FEmitter E;
	FString Notes;
	if (!TestTrue(TEXT("spot"), blendity_link::parse_json(Spot.data(), Spot.size(), Fixture) && Decode(Fixture, E, Notes)))
		return false;
	TestTrue(TEXT("metres, full cones and candela"), E.Pose.GetTranslation().Equals(FVector(300,100,200)) &&
		E.Inner == 10 && E.Outer == 20 && E.Units == ELightUnits::Candelas);
	auto Change = [&](const char* Key, double Value)
	{
		for (auto& Field : Fixture.obj)
			if (Field.first == Key)
				Field.second.num = Value;
	};
	Change("kind", 4);
	Change("unit", 3);
	TestTrue(TEXT("disc reported"), !Decode(Fixture, E, Notes) && Notes.Contains(TEXT("Disc")));
	Change("kind", 0);
	Change("unit", 1);
	for (auto& Field : Fixture.obj)
		if (Field.first == "forward")
			Swap(Field.second.arr[0].num, Field.second.arr[2].num);
	TestTrue(TEXT("rotated sun"), Decode(Fixture, E, Notes) && E.Pose.GetRotation().GetForwardVector().Equals(FVector::RightVector));

	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	{
		FBlendityLinkApplier Link(World);
		auto Send = [&](int32 Revision, const std::string& Payload)
		{
			const std::string Line = R"({"t":"ll125_lights","v":1,"owner":"42","revision":")" + std::to_string(Revision)
				+ R"(","body":{"type":"lights","lights":[)" + Payload + "]}}";
			blendity_link::Message Msg;
			if (blendity_link::parse_json(Line.data(), Line.size(), Msg.json))
				Receive(Link, Msg);
		};
		auto Legacy = [&](const std::string& Type, const std::string& Line)
		{
			blendity_link::Message Msg;
			Msg.type = Type;
			if (blendity_link::parse_json(Line.data(), Line.size(), Msg.json))
				Link.Apply(Msg);
		};
		Legacy("object", R"({"id":42,"kind":"light","name":"Fixture"})");
		Legacy("light", R"({"id":42,"type":"spot"})");
		Send(2, Spot);
		auto& Groups = Sessions().FindChecked(&Link);
		auto& Actors = Groups.FindOrAdd(TEXT("lights_42")).Actors;
		if (TestTrue(TEXT("one managed actor"), Actors.Num() == 1 && Actors[0].IsValid()))
		{
			TWeakObjectPtr<AActor> First = Actors[0];
			auto* Light = First->FindComponentByClass<USpotLightComponent>();
			TestTrue(TEXT("ideal axial lux at one and two metres"), Light && Light->bUseInverseSquaredFalloff &&
				Light->IntensityUnits == ELightUnits::Candelas && Light->Intensity == 100 && Light->Intensity / 4 == 25);
			Send(1, "");
			Send(2, Spot);
			TestTrue(TEXT("stale and replay ignored"), First.IsValid() && Actors.Num() == 1 && Actors[0] == First);
			Legacy("light", R"({"id":42,"type":"area"})");
			std::string Disc = Spot;
			Disc.replace(Disc.find(R"("kind":2)"), 8, R"("kind":4)");
			Send(3, Disc);
			AActor* Replacement = Link.GetLightPart(42);
			TestTrue(TEXT("rejected disc leaves only previous spot visible"), First.IsValid() && Replacement &&
				!Replacement->GetRootComponent()->IsVisible());
			Send(4, "");
			TestFalse(TEXT("retired"), First.IsValid());
		}
		Send(5, Spot);
		Legacy("delete", R"({"id":42})");
		TestFalse(TEXT("deletion retires owner"), Groups.Contains(TEXT("lights_42")));
		auto SendProbe = [&](int32 Revision, int32 Kind, bool Retire)
		{
			const std::string Rev = std::to_string(Revision);
			const std::string Line = R"({"t":"ll125_lights","v":1,"owner":"42","revision":")" + Rev +
				R"(","body":{"type":"probe","owner":"42","revision":")" + Rev + R"(","kind":)" + std::to_string(Kind) +
				(Retire ? R"(,"retire":true}})" :
				R"(,"position":[1,2,3],"forward":[0,0,1],"up":[0,1,0],"center":[3,2,3],"size_m":[6,4,8],"blend_m":1,"intensity":1}})");
			blendity_link::Message Msg;
			if (blendity_link::parse_json(Line.data(), Line.size(), Msg.json))
				Receive(Link, Msg);
		};
		AActor* Authored = World->SpawnActor<ABoxReflectionCapture>();
		SendProbe(6, 1, false);
		auto& Boxes = Groups.FindOrAdd(TEXT("probe_42")).Actors;
		TWeakObjectPtr<AActor> Box = Boxes.Num() ? Boxes[0].Get() : nullptr;
		auto* Capture = Box.IsValid() ? Box->FindComponentByClass<UBoxReflectionCaptureComponent>() : nullptr;
		TestTrue(TEXT("native reflection center, extent, eye and transition"), Capture &&
			Box->GetActorLocation().Equals(FVector(300,300,200)) &&
			Capture->GetComponentTransform().GetScale3D().Equals(FVector(400,300,200)) &&
			Capture->CaptureOffset.Equals(FVector(0,-200,0)) && Capture->BoxTransitionDistance == 100);
		SendProbe(7, 0, true);
		SendProbe(6, 1, true);
		TestTrue(TEXT("other kind and stale retirement preserve box"), Box.IsValid());
		SendProbe(8, 1, true);
		TestTrue(TEXT("retire managed reflection only"), !Box.IsValid() && IsValid(Authored));
		SendProbe(9, 0, false);
		TestTrue(TEXT("unsupported irradiance leaves prior retirement"), Groups.FindChecked(TEXT("irradiance_42")).Revision == 7);
		SendProbe(10, 1, false);
		const FBatch* Updated = Groups.Find(TEXT("probe_42"));
		TWeakObjectPtr<AActor> Local = Updated && Updated->Actors.Num() == 1 ? Updated->Actors[0] : nullptr;
		if (TestTrue(TEXT("reflection can rebuild after retirement"), Local.IsValid()))
		{
			Local->Tags.Add(TEXT("BlendityLocalOverride"));
			SendProbe(11, 1, false);
			SendProbe(12, 1, true);
			const auto* Managed = Groups.Find(TEXT("probe_42"));
			TestTrue(TEXT("local override survives replacement and retirement"),
				Local.IsValid() && Managed && Managed->Actors.Contains(Local));
		}
		Reset(Link);
		TestTrue(TEXT("local override survives disconnect"), Local.IsValid());
		TestFalse(TEXT("session cleared"), Sessions().Contains(&Link));
		SendProbe(13, 1, false);
		TestTrue(TEXT("reconnect preserves local capture without a duplicate"),
			Local.IsValid() && !Sessions().FindChecked(&Link).Contains(TEXT("probe_42")));
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
