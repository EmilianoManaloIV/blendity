// Test-only translation unit for the scratch BlendityLiveLink editor module.
#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "UObject/UnrealType.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "StaticMeshAttributes.h"

namespace Geometry1138
{
static FString Quote(const FString& S)
{
    return TEXT("\"") + S.ReplaceCharWithEscapedChar() + TEXT("\"");
}

static FString Array(const TArray<FString>& Values)
{
    return TEXT("[") + FString::Join(Values, TEXT(",")) + TEXT("]");
}

static void Add(TArray<FString>& Out, double X)
{
    Out.Add(FString::Printf(TEXT("%.12g"), X));
}

static void Vector(TArray<FString>& Out, FVector3f V)
{
    Add(Out, V.X);
    Add(Out, V.Y);
    Add(Out, V.Z);
}

static bool Pixel(UMaterialInterface* Material, FName Param, FColor& Color)
{
    UTexture* Texture = nullptr;
    if (!Material || !Material->GetTextureParameterValue(FMaterialParameterInfo(Param), Texture))
        return false;
    UTexture2D* Image = Cast<UTexture2D>(Texture);
    auto* Data = Image ? Image->GetPlatformData() : nullptr;
    if (!Data || Data->PixelFormat != PF_B8G8R8A8 || Data->Mips.IsEmpty())
        return false;
    auto& Bulk = Data->Mips[0].BulkData;
    if (Bulk.GetBulkDataSize() < 4 || !Bulk.IsBulkDataLoaded())
        return false;
    const auto* Pixels = static_cast<const FColor*>(Bulk.LockReadOnly());
    if (Pixels)
        Color = Pixels[0];
    Bulk.Unlock();
    return Pixels != nullptr;
}

static bool Scalar(UMaterialInterface* M, FName Name, float& Value)
{
    return M && M->GetScalarParameterValue(FMaterialParameterInfo(Name), Value);
}

static FString Surface(UStaticMeshComponent* Component)
{
    FString Out;
    auto* Paint = Component->GetMaterial(0);
    auto* Local = Component->GetMaterial(1);
    float Value = 0;
    FColor Mask, Base;
    if (Scalar(Local, TEXT("Roughness"), Value))
    {
        UTexture* Bound = nullptr;
        const bool UsesMap = Local->GetTextureParameterValue(FMaterialParameterInfo(TEXT("ORM")), Bound) && Bound;
        if (!UsesMap || Pixel(Local, TEXT("ORM"), Mask))
        {
            if (UsesMap)
                Value *= Mask.G / 255.f;
            Out += FString::Printf(TEXT(",\"localRoughness\":%.9g"), Value);
        }
    }
    if (Pixel(Paint, TEXT("ORM"), Mask))
    {
        Out += FString::Printf(TEXT(",\"paint\":{\"occlusion\":%.9g"), Mask.R / 255.f);
        if (Scalar(Paint, TEXT("Roughness"), Value))
            Out += FString::Printf(TEXT(",\"roughness\":%.9g"), Value * Mask.G / 255.f);
        if (Scalar(Paint, TEXT("Metallic"), Value))
            Out += FString::Printf(TEXT(",\"metallic\":%.9g"), Value * Mask.B / 255.f);
        if (Scalar(Paint, TEXT("Opacity"), Value) && Pixel(Paint, TEXT("BaseMap"), Base))
            Out += FString::Printf(TEXT(",\"opacity\":%.9g"), Value * Mask.A * Base.A / 65025.f);
        Out += TEXT("}");
    }
    return Out;
}

static FString Read(UStaticMeshComponent* Component, const FString& Key)
{
    UStaticMesh* Mesh = Component->GetStaticMesh();
    TArray<FString> World, Materials, P, N, T, UV0, UV2, Slots;
    const FMatrix Matrix = Component->GetComponentTransform().ToMatrixWithScale();
    for (int Row = 0; Row < 3; ++Row)
        for (int Col = 0; Col < 4; ++Col)
            Add(World, Matrix.M[Col][Row]);
    for (int Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
        Materials.Add(Quote(GetNameSafe(Component->GetMaterial(Slot))));
    const FIntProperty* Property = FindFProperty<FIntProperty>(Component->GetClass(), TEXT("ForcedLodModel"));
    const int Forced = Property ? Property->GetPropertyValue_InContainer(Component) : 0;
    const int Level = Forced > 0 ? Forced - 1 : 0;
    if (Mesh->IsMeshDescriptionValid(Level))
    {
        const FMeshDescription& Desc = *Mesh->GetMeshDescription(Level);
        FStaticMeshConstAttributes Attr(Desc);
        const auto UV = Attr.GetVertexInstanceUVs();
        for (FTriangleID Triangle : Desc.Triangles().GetElementIDs())
        {
            Add(Slots, Desc.GetTrianglePolygonGroup(Triangle).GetValue());
            for (FVertexInstanceID Corner : Desc.GetTriangleVertexInstances(Triangle))
            {
                Vector(P, Attr.GetVertexPositions()[Desc.GetVertexInstanceVertex(Corner)]);
                Vector(N, Attr.GetVertexInstanceNormals()[Corner]);
                Vector(T, Attr.GetVertexInstanceTangents()[Corner]);
                Add(T, Attr.GetVertexInstanceBinormalSigns()[Corner]);
                for (int Channel = 0; Channel < FMath::Min<int32>(2, UV.GetNumChannels()); ++Channel)
                {
                    const auto Coord = UV.Get(Corner, Channel);
                    auto& Target = Channel ? UV2 : UV0;
                    Add(Target, Coord.X);
                    Add(Target, Coord.Y);
                }
            }
        }
    }
    FString Out = TEXT("{\"mesh\":") + Quote(Mesh->GetPathName()) + TEXT(",\"path\":") + Quote(Component->GetPathName())
        + TEXT(",\"world\":") + Array(World) + TEXT(",\"materials\":") + Array(Materials)
        + TEXT(",\"slots\":") + Array(Slots) + TEXT(",\"p\":") + Array(P) + TEXT(",\"n\":") + Array(N)
        + TEXT(",\"t\":") + Array(T) + TEXT(",\"uv0\":") + Array(UV0) + TEXT(",\"uv2\":") + Array(UV2);
    if (Key == TEXT("b") && Component->GetNumMaterials() >= 2)
        Out += Surface(Component);
    if (Forced > 0)
        Out += FString::Printf(TEXT(",\"level\":%d"), Level);
    else if (Mesh->GetName() == TEXT("LOD0") || Mesh->GetName() == TEXT("LOD1"))
        Out += TEXT(",\"level\":") + Mesh->GetName().Right(1);
    return Out + TEXT("}");
}

static void Capture(const TArray<FString>& Args)
{
    const FString File = Args.Num() ? Args[0] : FPlatformMisc::GetEnvironmentVariable(TEXT("LL1138_OUT"));
    if (!GEditor || File.IsEmpty() || IFileManager::Get().FileExists(*File))
        return;
    TArray<FString> Fields{TEXT("\"engine\":\"Unreal\"")};
    TSet<FString> Seen;
    for (TActorIterator<AActor> It(GEditor->GetEditorWorldContext().World()); It; ++It)
    {
        const FString Key = It->GetActorLabel();
        if (Key != TEXT("a") && Key != TEXT("b") && Key != TEXT("modifier") && Key != TEXT("lod") && Key != TEXT("skin"))
            continue;
        TInlineComponentArray<UStaticMeshComponent*> Components;
        It->GetComponents(Components);
        for (UStaticMeshComponent* Component : Components)
        {
            if (!Component->GetStaticMesh())
                continue;
            if (Seen.Contains(Key))
                return;
            Seen.Add(Key);
            Fields.Add(Quote(Key) + TEXT(":") + Read(Component, Key));
        }
    }
    FFileHelper::SaveStringToFile(TEXT("{") + FString::Join(Fields, TEXT(",")) + TEXT("}"),
        *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_NoReplaceExisting);
}

static FAutoConsoleCommand Command(TEXT("Blendity.Geometry1138"), TEXT("Write receiver measurements to a fresh JSON path"),
    FConsoleCommandWithArgsDelegate::CreateStatic(&Capture));
}
