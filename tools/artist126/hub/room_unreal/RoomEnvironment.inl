// SPDX-License-Identifier: GPL-2.0-or-later
// Inserted inside BlendityLighting in the disposable module only.
AActor* RoomEnvironment(const FBlendityLinkApplier& Link)
{
    for (const auto& Session : Sessions())
    {
        if (Session.Key != &Link) continue;
        const FBatch* Batch = Session.Value.Find(TEXT("environment_0"));
        if (!Batch || Batch->Actors.Num() != 1 || Batch->Protected()) return nullptr;
        auto* Sky = Cast<ASkyLight>(Batch->Actors[0].Get());
        if (!IsValid(Sky) || !Sky->HasAnyFlags(RF_Transient) || Sky->GetWorld() != Link.GetWorld())
            return nullptr;
        return Sky;
    }
    return nullptr;
}
