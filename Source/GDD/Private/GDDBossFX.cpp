#include "GDDBossFX.h"
#include "GDDProgressSubsystem.h"
#include "GDDCinematic.h"
#include "Engine/GameInstance.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "GDDFX.h"
#include "GDDAssets.h"
#include "GDDHUDSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

// ---------------- Projectile ----------------

AGDDBossProjectile::AGDDBossProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(55.f);
	Collision->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Collision->SetGenerateOverlapEvents(true);
	RootComponent = Collision;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Collision);
	Light->SetIntensity(3000.f);
	Light->SetAttenuationRadius(450.f);
	Light->SetCastShadows(false);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 1250.f;
	Movement->MaxSpeed = 1250.f;
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;

	InitialLifeSpan = 3.5f;
}

void AGDDBossProjectile::BeginPlay()
{
	Super::BeginPlay();
	Light->SetLightColor(Color);
	Collision->OnComponentBeginOverlap.AddDynamic(this, &AGDDBossProjectile::OnOverlap);

	FGDDFXParams P;
	P.Shape = EGDDFXShape::Sphere;
	P.Color = Color;
	P.Lifetime = 0.f; // persistent, lives with the projectile
	P.SizeStart = P.SizeEnd = 38.f;
	P.IntensityStart = P.IntensityEnd = 5.f;
	P.Sharpness = 1.2f;
	Core = GDDFX::Spawn(GetWorld(), GetActorLocation(), FRotator::ZeroRotator, P);
	if (Core) { Core->FollowActor(this, FVector::ZeroVector); }

	P.SizeStart = P.SizeEnd = 85.f;
	P.IntensityStart = P.IntensityEnd = 1.2f;
	P.Sharpness = 3.f;
	Halo = GDDFX::Spawn(GetWorld(), GetActorLocation(), FRotator::ZeroRotator, P);
	if (Halo) { Halo->FollowActor(this, FVector::ZeroVector); }
}

void AGDDBossProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TrailTimer -= DeltaSeconds;
	if (TrailTimer <= 0.f)
	{
		TrailTimer = 0.04f;
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Sphere;
		P.Color = Color;
		P.Lifetime = 0.35f;
		P.SizeStart = 34.f;
		P.SizeEnd = 6.f;
		P.IntensityStart = 2.f;
		P.IntensityEnd = 0.f;
		P.Sharpness = 1.5f;
		GDDFX::Spawn(GetWorld(), GetActorLocation(), FRotator::ZeroRotator, P);
	}
	Light->SetIntensity(3000.f + 1200.f * FMath::Sin(GetGameTimeSinceCreation() * 25.f));
}

void AGDDBossProjectile::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Core) { Core->Stop(0.1f); }
	if (Halo) { Halo->Stop(0.1f); }
	Super::EndPlay(Reason);
}

void AGDDBossProjectile::Explode()
{
	if (bExploded) { return; }
	bExploded = true;
	GDDFX::Burst(GetWorld(), GetActorLocation(), 170.f, Color, 0.35f, 30000.f);
	GDDFX::Shockwave(GetWorld(), GDDFX::GroundAt(GetWorld(), GetActorLocation(), this), 220.f, Color, 0.4f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Explosion"), GetActorLocation(), 0.55f, 1.4f);
	Destroy();
}

void AGDDBossProjectile::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (OtherActor && OtherActor == UGameplayStatics::GetPlayerPawn(this, 0))
	{
		UGameplayStatics::ApplyDamage(OtherActor, Damage, GetInstigatorController(), GetOwner() ? GetOwner() : this, UDamageType::StaticClass());
		if (ACharacter* C = Cast<ACharacter>(OtherActor))
		{
			C->LaunchCharacter(GetVelocity().GetSafeNormal2D() * 500.f + FVector(0, 0, 250.f), true, true);
		}
		GDDAssets::Shake(this, GetActorLocation(), 1.f);
		Explode();
	}
}

// ---------------- Exit portal (pillar of light) ----------------

AGDDExitPortal::AGDDExitPortal()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetBoxExtent(FVector(170.f, 170.f, 220.f));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	RootComponent = Trigger;

	auto MakeMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Trigger);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetGenerateOverlapEvents(false);
		return C;
	};

	// Cylinder 100x100x100; tall, soft beam
	Beam = MakeMesh(TEXT("Beam"));
	Beam->SetRelativeScale3D(FVector(3.2f, 3.2f, 14.f));
	Beam->SetRelativeLocation(FVector(0, 0, 700.f - 220.f));

	InnerBeam = MakeMesh(TEXT("InnerBeam"));
	InnerBeam->SetRelativeScale3D(FVector(1.1f, 1.1f, 16.f));
	InnerBeam->SetRelativeLocation(FVector(0, 0, 800.f - 220.f));

	GroundRing = MakeMesh(TEXT("GroundRing"));
	GroundRing->SetRelativeScale3D(FVector(5.f, 5.f, 1.f));
	GroundRing->SetRelativeLocation(FVector(0, 0, -215.f));

	GroundRing2 = MakeMesh(TEXT("GroundRing2"));
	GroundRing2->SetRelativeScale3D(FVector(3.2f, 3.2f, 1.f));
	GroundRing2->SetRelativeLocation(FVector(0, 0, -213.f));

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Trigger);
	Light->SetRelativeLocation(FVector(0, 0, 0.f));
	Light->SetIntensity(9000.f);
	Light->SetAttenuationRadius(1600.f);
	Light->SetCastShadows(false);
	Light->SetVolumetricScatteringIntensity(4.f);

	SkyLightBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("SkyLightBeam"));
	SkyLightBeam->SetupAttachment(Trigger);
	SkyLightBeam->SetRelativeLocation(FVector(0, 0, 1600.f));
	SkyLightBeam->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	SkyLightBeam->SetIntensity(50000.f);
	SkyLightBeam->SetAttenuationRadius(2600.f);
	SkyLightBeam->SetInnerConeAngle(4.f);
	SkyLightBeam->SetOuterConeAngle(9.f);
	SkyLightBeam->SetVolumetricScatteringIntensity(8.f);
	SkyLightBeam->SetCastShadows(false);

	Hum = CreateDefaultSubobject<UAudioComponent>(TEXT("Hum"));
	Hum->SetupAttachment(Trigger);
	Hum->bAutoActivate = false;
}

void AGDDExitPortal::BeginPlay()
{
	Super::BeginPlay();

	auto Setup = [this](UStaticMeshComponent* C, UStaticMesh* Mesh, UMaterialInterface* Mat)
	{
		C->SetStaticMesh(Mesh);
		if (Mat)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat, this);
			C->SetMaterial(0, M);
			MIDs.Add(M);
		}
	};
	Setup(Beam, GDDAssets::Cylinder(), GDDAssets::GlowMaterial());
	Setup(InnerBeam, GDDAssets::Cylinder(), GDDAssets::GlowMaterial());
	Setup(GroundRing, GDDAssets::Plane(), GDDAssets::RingMaterial());
	Setup(GroundRing2, GDDAssets::Plane(), GDDAssets::RingMaterial());

	Light->SetLightColor(Color);
	SkyLightBeam->SetLightColor(Color);
	if (USoundBase* S = GDDAssets::Sound(TEXT("SFX_PortalHum")))
	{
		Hum->SetSound(S);
	}

	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AGDDExitPortal::OnOverlap);
	SetPortalActive(bActive);
}

void AGDDExitPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bActive) { return; }
	Age += DeltaSeconds;
	const float Appear = FMath::Clamp((Age - ActivatedAt) / 1.2f, 0.f, 1.f);
	const float Pulse = 0.85f + 0.15f * FMath::Sin(Age * 2.6f);

	auto SetGlow = [&](int32 Index, float Intensity, float Sharp)
	{
		if (MIDs.IsValidIndex(Index))
		{
			MIDs[Index]->SetVectorParameterValue(TEXT("Color"), Color);
			MIDs[Index]->SetScalarParameterValue(TEXT("Intensity"), Intensity * Appear * Pulse);
			MIDs[Index]->SetScalarParameterValue(TEXT("Sharpness"), Sharp);
		}
	};
	SetGlow(0, 1.2f, 2.2f);   // outer beam: faint
	SetGlow(1, 3.5f, 1.4f);   // inner core: bright
	if (MIDs.IsValidIndex(2))
	{
		MIDs[2]->SetVectorParameterValue(TEXT("Color"), Color);
		MIDs[2]->SetScalarParameterValue(TEXT("Intensity"), 4.f * Appear * Pulse);
		MIDs[2]->SetScalarParameterValue(TEXT("Radius"), 0.9f);
		MIDs[2]->SetScalarParameterValue(TEXT("Width"), 0.06f);
		MIDs[2]->SetScalarParameterValue(TEXT("Fill"), 0.25f);
		MIDs[2]->SetScalarParameterValue(TEXT("Arc"), 6.3f);
	}
	if (MIDs.IsValidIndex(3))
	{
		// Wave ring spreading from inside out
		const float Wave = FMath::Fmod(Age * 0.6f, 1.f);
		MIDs[3]->SetVectorParameterValue(TEXT("Color"), Color);
		MIDs[3]->SetScalarParameterValue(TEXT("Intensity"), 6.f * (1.f - Wave) * Appear);
		MIDs[3]->SetScalarParameterValue(TEXT("Radius"), 0.2f + 0.75f * Wave);
		MIDs[3]->SetScalarParameterValue(TEXT("Width"), 0.08f);
		MIDs[3]->SetScalarParameterValue(TEXT("Fill"), 0.f);
		MIDs[3]->SetScalarParameterValue(TEXT("Arc"), 6.3f);
	}
	GroundRing->AddLocalRotation(FRotator(0.f, 25.f * DeltaSeconds, 0.f));
	InnerBeam->AddLocalRotation(FRotator(0.f, 60.f * DeltaSeconds, 0.f));
	Light->SetIntensity(9000.f * Appear * Pulse);
	SkyLightBeam->SetIntensity(50000.f * Appear);
}

void AGDDExitPortal::SetPortalActive(bool bInActive)
{
	const bool bWasActive = bActive;
	bActive = bInActive;
	SetActorHiddenInGame(!bActive);
	SetActorTickEnabled(bActive);
	Trigger->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	Light->SetVisibility(bActive);
	SkyLightBeam->SetVisibility(bActive);
	if (bActive && !bWasActive)
	{
		ActivatedAt = Age;
		if (HasActorBegunPlay())
		{
			Hum->Play();
			GDDAssets::PlaySFX(this, TEXT("SFX_PortalOpen"), GetActorLocation(), 1.f, 1.f, 0.f);
			GDDFX::Shockwave(GetWorld(), GetActorLocation() - FVector(0, 0, 215.f), 600.f, Color, 1.2f, 6.f);
			GDDFX::Pillar(GetWorld(), GetActorLocation() - FVector(0, 0, 215.f), 180.f, 2500.f, Color, 1.0f);
		}
		// If the player is already inside
		TArray<AActor*> Overlapping;
		Trigger->GetOverlappingActors(Overlapping);
		for (AActor* A : Overlapping)
		{
			OnOverlap(Trigger, A, nullptr, 0, false, FHitResult());
		}
	}
	else if (!bActive)
	{
		Hum->Stop();
	}
}

void AGDDExitPortal::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bActive || bTravelling || NextLevelName.IsNone())
	{
		return;
	}
	if (OtherActor && OtherActor == UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bTravelling = true;
		GDDAssets::PlaySFX2D(this, TEXT("SFX_Teleport"), 1.f, 0.8f);
		if (!MovieFile.IsEmpty())
		{
			if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this)) { HUD->SetObjective(FText::GetEmpty()); }
			if (UGDDCinematicSubsystem* Cine = GetWorld()->GetSubsystem<UGDDCinematicSubsystem>())
			{
				Cine->PlayThenOpenLevel(NextLevelName, MovieFile); // fades to black, plays, then opens the level
				return;
			}
		}
		GDDFX::Pillar(GetWorld(), GetActorLocation() - FVector(0, 0, 215.f), 260.f, 3000.f, FLinearColor(1.f, 1.f, 1.f), 0.8f);
		if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
		{
			HUD->SetObjective(FText::GetEmpty());
		}
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.6f, FLinearColor(0.85f, 0.95f, 1.f), false, true);
		}
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateUObject(this, &AGDDExitPortal::Travel), 0.65f, false);
	}
}

void AGDDExitPortal::Travel()
{
	if (bReturnToMainMenu)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UGDDProgressSubsystem* Progress = GI->GetSubsystem<UGDDProgressSubsystem>())
			{
				Progress->ResetForNewGame();
			}
		}
	}
	UGameplayStatics::OpenLevel(this, NextLevelName);
}
