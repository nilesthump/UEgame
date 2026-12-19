#include "Revisit/RevisitParticipantActor.h"
#include "Revisit/RevisitConfig.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

ARevisitParticipantActor::ARevisitParticipantActor()
{
    SetCanBeDamaged(false);
    Contact = CreateDefaultSubobject<UBoxComponent>(TEXT("StoryContact"));
    RootComponent = Contact;
    Contact->InitBoxExtent(FVector(28., 33., 90.));
    Contact->SetCanEverAffectNavigation(false); // A07 publishes the actual oriented box once.
    Contact->SetCollisionObjectType(ECC_Pawn);
    Contact->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Contact->SetCollisionResponseToAllChannels(ECR_Block);
    Contact->SetGenerateOverlapEvents(false);
    Contact->CanCharacterStepUpOn = ECB_No;
}

bool ARevisitParticipantActor::BindParticipant(const FRevisitParticipantBinding& Binding,
    experiment::RescueMethod Branch, const URevisitConfig& Config)
{
    if (Current.Entity || !Binding.Entity || !Binding.Revision || !Binding.Epoch ||
        Binding.Role == experiment::RevisitSlot::Nudge || !Config.Resolve(Branch, Binding.Role)) return false;
    const bool bTeacher = Binding.Role == experiment::RevisitSlot::Teacher;
    const FLinearColor Coat = bTeacher ? FLinearColor(.08f,.19f,.39f) : FLinearColor(.46f,.17f,.04f);
    const FLinearColor Boots(.085f,.055f,.05f);
    const FLinearColor Skin(.82f,.53f,.36f);
    const auto Part = [this,&Config](UStaticMesh* Mesh, FVector At, FVector Scale, FLinearColor Tint, double Pitch = 0.)
    {
        auto* Piece = NewObject<UStaticMeshComponent>(this);
        Piece->SetupAttachment(Contact);
        Piece->SetStaticMesh(Mesh);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetRelativeTransform(FTransform(FRotator(Pitch,0.,0.), At, Scale));
        if (auto* Material = Piece->CreateDynamicMaterialInstance(0,Config.Material))
            Material->SetVectorParameterValue(TEXT("Color"), Tint);
        Piece->RegisterComponent();
        Parts.Add(Piece);
    };
    Part(Config.BodyMesh, {0.,0.,6.}, {.41,.48,.73}, Coat);
    Part(Config.HeadMesh, {0.,0.,60.}, {.35,.35,.40}, Skin);
    Part(Config.HeadMesh, {-3.,0.,69.}, {.36,.37,.28}, Boots);
    for (const double Side : {-1.,1.})
    {
        Part(Config.BodyMesh, {0.,11.*Side,-58.}, {.17,.17,.64}, Boots);
        Part(Config.BodyMesh, {9.,24.*Side,12.}, {.14,.14,.46}, Coat, 32.);
        Part(Config.HeadMesh, {21.,24.*Side,-8.}, {.14,.14,.15}, Skin);
        // A practice blade and a tipped staff distinguish the three lessons.
        if (!bTeacher) continue;
        if (Side > 0. && Branch != experiment::RescueMethod::Magic)
        {
            Part(Config.PropMesh, {24.,24.,27.}, {.045,.072,.83}, FLinearColor(.8f,.85f,.9f));
            Part(Config.PropMesh, {24.,24.,3.}, {.07,.27,.05}, Boots);
        }
        if (Side < 0. && Branch != experiment::RescueMethod::Sword)
        {
            Part(Config.BodyMesh, {24.,-24.,-6.}, {.045,.045,1.64}, Boots);
            Part(Config.HeadMesh, {24.,-24.,73.}, {.155,.155,.155}, FLinearColor(.13f,.76f,.90f));
        }
    }
    Current = Binding;
    BoundTransform = GetActorTransform();
    FVector Anchor;
    return CaptureAnchor(Binding, Anchor);
}

bool ARevisitParticipantActor::CaptureAnchor(const FRevisitParticipantBinding& Binding, FVector& Out) const
{
    if (!Current.Entity || Binding != Current || IsActorBeingDestroyed() || IsHidden() || CanBeDamaged() ||
        !Contact->IsRegistered() || !Contact->IsQueryCollisionEnabled() || !GetActorEnableCollision() ||
        Contact->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block ||
        Contact->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block ||
        !GetActorTransform().Equals(BoundTransform) || Parts.IsEmpty()) return false;
    for (const UStaticMeshComponent* Piece : Parts)
        if (!IsValid(Piece) || !Piece->IsRegistered() || !Piece->IsVisible() || !Piece->GetStaticMesh()) return false;
    Out = BoundTransform.TransformPosition(FVector(0.,0.,56.));
    return !Out.ContainsNaN();
}

void ARevisitParticipantActor::Retire()
{
    Current = {};
    SetActorEnableCollision(false);
    Destroy();
}
