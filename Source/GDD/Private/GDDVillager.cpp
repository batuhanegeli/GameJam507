#include "GDDVillager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

AGDDVillager::AGDDVillager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(35.f, 50.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	Capsule->SetCanEverAffectNavigation(false);
	RootComponent = Capsule;

	Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Capsule);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
}

void AGDDVillager::ApplyMesh()
{
	if (Body->GetSkinnedAsset() != Mesh)
	{
		Body->SetSkinnedAssetAndUpdate(Mesh);
	}
	if (!Mesh)
	{
		return;
	}
	// Feet (mesh bottom) on the capsule's bottom
	const FBoxSphereBounds B = Mesh->GetBounds();
	const float Bottom = B.Origin.Z - B.BoxExtent.Z;
	const float Half = FMath::Max(B.BoxExtent.Z, 20.f);
	Capsule->SetCapsuleSize(FMath::Min(35.f, Half), Half);
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -Half - Bottom), FRotator(0.f, MeshYawOffset, 0.f));
}

void AGDDVillager::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMesh();
}

void AGDDVillager::BeginPlay()
{
	Super::BeginPlay();
	ApplyMesh();
	Phase = FMath::FRandRange(0.f, 2.f * PI);
	bHasHead = !HeadBone.IsNone() && Body->GetBoneIndex(HeadBone) != INDEX_NONE;
	bHasChest = !ChestBone.IsNone() && Body->GetBoneIndex(ChestBone) != INDEX_NONE;
	if (bHasHead) { HeadRef = Body->GetBoneRotationByName(HeadBone, EBoneSpaces::ComponentSpace).Quaternion(); }
	if (bHasChest) { ChestRef = Body->GetBoneRotationByName(ChestBone, EBoneSpaces::ComponentSpace).Quaternion(); }
}

void AGDDVillager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds * 1.6f;

	// Breathing: tiny rock of the chest around the model's sideways axis
	if (bHasChest)
	{
		const FVector Side = FRotator(0.f, -MeshYawOffset, 0.f).RotateVector(FVector::RightVector); // actor's right, in mesh space
		const FQuat Breath(Side, FMath::DegreesToRadians(FMath::Sin(Phase) * BreathAmplitude));
		Body->SetBoneRotationByName(ChestBone, (Breath * ChestRef).Rotator(), EBoneSpaces::ComponentSpace);
	}

	// Head follows the player within range (yaw only, clamped)
	if (bHasHead)
	{
		float Target = 0.f;
		if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const FVector To = P->GetActorLocation() - GetActorLocation();
			if (To.Size2D() < LookAtRange)
			{
				const float Yaw = FRotator::NormalizeAxis(To.Rotation().Yaw - GetActorRotation().Yaw);
				Target = FMath::Abs(Yaw) < 110.f ? FMath::Clamp(Yaw, -MaxHeadYaw, MaxHeadYaw) : 0.f;
			}
		}
		HeadYaw = FMath::FInterpTo(HeadYaw, Target, DeltaSeconds, 2.5f);
		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(HeadYaw + FMath::Sin(Phase * 0.37f) * 3.f));
		Body->SetBoneRotationByName(HeadBone, (Turn * HeadRef).Rotator(), EBoneSpaces::ComponentSpace);
	}
}
