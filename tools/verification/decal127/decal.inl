// SPDX-License-Identifier: GPL-2.0-or-later
	auto* Link = Client.GetApplier();
	if (!Link) return false;
	auto Deliver = [&](const TCHAR* File, int32 MessageCount)
	{
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *FPaths::Combine(FPaths::ProjectDir(), File))) return false;
		int32 Sent = 0;
		const int32 Expected = Client.Messages + MessageCount;
		Peer->SetNonBlocking(true);
		return Pump([&]()
		{
			int32 Written = 0;
			if (Sent < Data.Num() && Peer->Send(Data.GetData() + Sent, Data.Num() - Sent, Written))
				Sent += Written;
			return Sent == Data.Num() && Client.Messages == Expected;
		});
	};
	auto Inspect = [&](const TCHAR* Label, bool bOverlay, int32 Width, bool bMoved = false)
	{
		auto* Actor = Cast<AStaticMeshActor>(Link->FindByName(Label));
		if (!TestNotNull(Label, Actor)) return;
		auto* Comp = Actor->GetStaticMeshComponent();
		auto* Mesh = Comp->GetStaticMesh().Get();
		if (!TestNotNull(TEXT("mesh"), Mesh)) return;
		const auto* Description = Mesh->GetMeshDescription(0);
		if (!TestNotNull(TEXT("draw mesh"), Description)) return;
		TestTrue(TEXT("triangles"), Description->Triangles().Num() > 0);
		auto* Material = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0));
		if (!TestNotNull(TEXT("material"), Material)) return;
		auto* Map = Cast<UTexture2D>(Material->K2_GetTextureParameterValue(TEXT("BaseMap")));
		if (!TestNotNull(TEXT("base texture"), Map)) return;
		if (Width) TestEqual(TEXT("texture width"), Map->GetSizeX(), Width);
		TestEqual(TEXT("transparent overlay"), Material->GetBlendMode() == BLEND_Translucent, bOverlay);
		if (!TestTrue(TEXT("received usable image"), Map->GetPlatformData() && Map->GetPlatformData()->Mips.Num() > 0)) return;
		if (Width == 16)
		{
			auto& Mip = Map->GetPlatformData()->Mips[0];
			const auto* Pixels = static_cast<const FColor*>(Mip.BulkData.LockReadOnly());
			if (!Pixels) { Mip.BulkData.Unlock(); AddError(TEXT("Unreadable pixels")); return; }
			TestTrue(TEXT("asymmetric red mark"), Pixels[4 * 16 + (bMoved ? 12 : 3)].R > 230);
			TestEqual(TEXT("alpha edge"), int32(Pixels[6 * 16 + 7].A), bOverlay ? 128 : 255);
			if (bOverlay) TestEqual(TEXT("transparent corner"), int32(Pixels[4 * 16 + 12].A), 0);
			Mip.BulkData.Unlock();
		}
		UE_LOG(LogTemp, Display, TEXT("Decal1640 %s triangles %d width %d mode %d"),Label,Description->Triangles().Num(),Map->GetSizeX(),int(Material->GetBlendMode()));
	};
	auto CheckRestored = [&](const TCHAR* Label)
	{
		TArray<uint8> Data;
		blendity_link::Json Metadata;
		if (!TestTrue(TEXT("capture metadata"),
			FFileHelper::LoadFileToArray(Data, *FPaths::Combine(FPaths::ProjectDir(), TEXT("capture.json"))) &&
			blendity_link::parse_json(reinterpret_cast<const char*>(Data.GetData()), Data.Num(), Metadata)))
			return false;
		if (!Metadata.has("restored")) return true;
		const auto& Expected = Metadata["restored"];
		const auto& C = Expected["color"];
		if (!TestTrue(TEXT("restored factors"), C.size() == 4 && Expected.has("metallic") && Expected.has("roughness")))
			return false;
		auto* Actor = Cast<AStaticMeshActor>(Link->FindByName(Label));
		if (!TestNotNull(TEXT("restored host"), Actor)) return false;
		auto* Material = Cast<UMaterialInstanceDynamic>(Actor->GetStaticMeshComponent()->GetMaterial(0));
		if (!TestNotNull(TEXT("restored material"), Material)) return false;
		const FLinearColor Color = Material->K2_GetVectorParameterValue(TEXT("Color"));
		const FLinearColor Target(C[0].number(), C[1].number(), C[2].number(), C[3].number());
		const float Metallic = Material->K2_GetScalarParameterValue(TEXT("Metallic"));
		const float Roughness = Material->K2_GetScalarParameterValue(TEXT("Roughness"));
		auto* Map = Material->K2_GetTextureParameterValue(TEXT("BaseMap"));
		if (Expected.has("rgba"))
		{
			auto* Texture = Cast<UTexture2D>(Map);
			const int32 Side = Expected["side"].id();
			const auto& RGBA = Expected["rgba"];
			if (!TestTrue(TEXT("restored image"), Texture && Side == 8 && RGBA.size() == 4 &&
				Texture->GetSizeX() == Side && Texture->GetSizeY() == Side &&
				Texture->GetPlatformData() && Texture->GetPlatformData()->Mips.Num() > 0))
				return false;
			auto& Mip = Texture->GetPlatformData()->Mips[0];
			if (!TestTrue(TEXT("restored mip size"), Mip.BulkData.GetBulkDataSize() == Side * Side * sizeof(FColor)))
				return false;
			const auto* Pixels = static_cast<const FColor*>(Mip.BulkData.LockReadOnly());
			const FColor Pixel(RGBA[0].id(), RGBA[1].id(), RGBA[2].id(), RGBA[3].id());
			TestTrue(TEXT("restored host pixels"), Pixels && std::all_of(Pixels, Pixels + Side * Side,
				[Pixel](const FColor& Value) { return Value == Pixel; }));
			Mip.BulkData.Unlock();
		}
		else
		{
			auto* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
			TestTrue(TEXT("host composite cleared"), White && Map == White);
		}
		TestTrue(TEXT("restored opaque mode"), Material->GetBlendMode() == BLEND_Opaque);
		TestTrue(TEXT("restored color and alpha"), Color.Equals(Target, 0.0001f));
		TestTrue(TEXT("restored metallic"), FMath::IsNearlyEqual(Metallic, float(Expected["metallic"].number())));
		TestTrue(TEXT("restored roughness"), FMath::IsNearlyEqual(Roughness, float(Expected["roughness"].number())));
		UE_LOG(LogTemp, Display, TEXT("Decal1640 restored %s color %s metallic %f roughness %f map %s mode %d"),
			Label, *Color.ToString(), Metallic, Roughness, *GetNameSafe(Map), int(Material->GetBlendMode()));
		return true;
	};
	FString Capture;
	if (FFileHelper::LoadFileToString(Capture, *FPaths::Combine(FPaths::ProjectDir(), TEXT("capture.txt"))))
	{
		TArray<FString> Counts;
		Capture.ParseIntoArrayWS(Counts);
		if (Counts.Num() != 3) return false;
		const bool bPlaque = FPaths::FileExists(FPaths::ProjectDir() / TEXT("plaque.fixture"));
		const TCHAR* Overlay = bPlaque ? TEXT("Decal mark") : TEXT("Decal Arrow");
		const TCHAR* Host = bPlaque ? TEXT("Plaque") : TEXT("Cube");
		if (!Deliver(TEXT("place.bin"), FCString::Atoi(*Counts[0]))) return false;
		Inspect(Overlay, true, 0);
		Inspect(Host, false, 0);
		if (!Deliver(TEXT("move.bin"), FCString::Atoi(*Counts[1]))) return false;
		Inspect(Overlay, true, 0);
		Inspect(Host, false, 0);
		if (!Deliver(TEXT("remove.bin"), FCString::Atoi(*Counts[2]))) return false;
		TestNull(TEXT("removed overlay"), Link->FindByName(Overlay));
		TestNotNull(TEXT("original host"), Link->FindByName(Host));
		return CheckRestored(Host);
	}
	if (!Deliver(TEXT("place.bin"), 14)) return false;
	Inspect(TEXT("Wrapped"),true,16);
	Inspect(TEXT("Projected"),false,16);
	Inspect(TEXT("Other"),false,8);
	if (!Deliver(TEXT("move.bin"),3)) return false;
	Inspect(TEXT("Wrapped"),true,16);
	Inspect(TEXT("Projected"),false,16,true);
	if (!Deliver(TEXT("remove.bin"),2)) return false;
	TestNull(TEXT("removed overlay"), Link->FindByName(TEXT("Wrapped")));
	Inspect(TEXT("Projected"),false,8);
	Inspect(TEXT("Other"),false,8);
	return true;
}
#endif
