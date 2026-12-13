#include "GDDFX.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "GDDAssets.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"

AGDDFXActor::AGDDFXActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->bReceivesDecals = false;
	Mesh->SetMobility(EComponentMobility::Movable);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Mesh);
	Light->SetCastShadows(false);
	Light->SetIntensity(0.f);
	Light->SetUsingAbsoluteScale(true);
	Light->SetVisibility(false);

	SetActorEnableCollision(false);
}

void AGDDFXActor::Init(const FGDDFXParams& InParams)
{
	Params = InParams;
	UStaticMesh* M = nullptr;
	UMaterialInterface* Mat = nullptr;
	switch (Params.Shape)
	{
	case EGDDFXShape::Ring:   M = GDDAssets::Plane();    Mat = GDDAssets::RingMaterial(); break;
	case EGDDFXShape::Sphere: M = GDDAssets::Sphere();   Mat = GDDAssets::GlowMaterial(); break;
	case EGDDFXShape::Beam:   M = GDDAssets::Cylinder(); Mat = GDDAssets::GlowMaterial(); break;
	case EGDDFXShape::Spike:  M = GDDAssets::Cone();     Mat = GDDAssets::GlowMaterial(); break;
	}
	Mesh->SetStaticMesh(M);
	if (Mat)
	{
		MID = UMaterialInstanceDynamic::Create(Mat, this);
		Mesh->SetMaterial(0, MID);
	}
	if (Params.LightIntensity > 0.f)
	{
		Light->SetVisibility(true);
		Light->SetLightColor(Params.Color);
		Light->SetAttenuationRadius(Params.LightRadius);
		if (Params.Shape == EGDDFXShape::Beam || Params.Shape == EGDDFXShape::Spike)
		{
			Light->SetRelativeLocation(FVector(0, 0, 10)); // close to the base
		}
	}
	Apply(0.f, Params.FadeIn > 0.f ? 0.f : 1.f);
}

void AGDDFXActor::Stop(float FadeTime)
{
	if (StopAge < 0.f)
	{
		StopAge = Age;
		StopFade = FMath::Max(FadeTime, 0.01f);
	}
}

void AGDDFXActor::Apply(float Alpha, float FadeMul)
{
	const float A = Params.bEaseOut ? 1.f - FMath::Pow(1.f - Alpha, 3.f) : Alpha;
	const float Size = FMath::Lerp(Params.SizeStart, Params.SizeEnd, A);
	const float Height = FMath::Lerp(Params.HeightStart, Params.HeightEnd, A);
	const float Intensity = FMath::Lerp(Params.IntensityStart, Params.IntensityEnd, Alpha) * FadeMul;

	switch (Params.Shape)
	{
	case EGDDFXShape::Ring:   SetActorScale3D(FVector(Size / 50.f, Size / 50.f, 1.f)); break; // plane 100x100
	case EGDDFXShape::Sphere: SetActorScale3D(FVector(Size / 50.f)); break;
	case EGDDFXShape::Beam:
	case EGDDFXShape::Spike:  SetActorScale3D(FVector(Size / 50.f, Size / 50.f, Height / 100.f)); break;
	}

	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Params.Color);
		MID->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		MID->SetScalarParameterValue(TEXT("Radius"), Params.RingRadius);
		MID->SetScalarParameterValue(TEXT("Width"), Params.RingWidth);
		MID->SetScalarParameterValue(TEXT("Fill"), FMath::Lerp(Params.FillStart, Params.FillEnd, Alpha));
		MID->SetScalarParameterValue(TEXT("Arc"), Params.Arc);
		MID->SetScalarParameterValue(TEXT("Sharpness"), Params.Sharpness);
	}
	if (Params.LightIntensity > 0.f)
	{
		const float Base = Params.IntensityStart > 0.f ? Intensity / Params.IntensityStart : FadeMul;
		Light->SetIntensity(Params.LightIntensity * FMath::Clamp(Base, 0.f, 2.f));
	}
}

void AGDDFXActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	if (Follow.IsValid())
	{
		SetActorLocation(Follow->GetActorLocation() + FollowOffset);
	}
	if (Params.SpinDegPerSec != 0.f)
	{
		AddActorLocalRotation(FRotator(0.f, Params.SpinDegPerSec * DeltaSeconds, 0.f));
	}

	const bool bPersistent = Params.Lifetime <= 0.f;
	const float Alpha = bPersistent ? 0.f : FMath::Clamp(Age / Params.Lifetime, 0.f, 1.f);
	float FadeMul = Params.FadeIn > 0.f ? FMath::Clamp(Age / Params.FadeIn, 0.f, 1.f) : 1.f;
	if (StopAge >= 0.f)
	{
		FadeMul *= 1.f - FMath::Clamp((Age - StopAge) / StopFade, 0.f, 1.f);
	}
	Apply(Alpha, FadeMul);

	if ((!bPersistent && Age >= Params.Lifetime) || (StopAge >= 0.f && Age - StopAge >= StopFade))
	{
		Destroy();
	}
}

namespace GDDFX
{
	AGDDFXActor* Spawn(UWorld* World, const FVector& Location, const FRotator& Rotation, const FGDDFXParams& Params)
	{
		if (!World || World->bIsTearingDown)
		{
			return nullptr;
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AGDDFXActor* A = World->SpawnActor<AGDDFXActor>(AGDDFXActor::StaticClass(), Location, Rotation, SP);
		if (A)
		{
			A->Init(Params);
		}
		return A;
	}

	AGDDFXActor* Shockwave(UWorld* World, const FVector& Ground, float Radius, FLinearColor Color, float Lifetime, float Intensity)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Ring;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius * 0.15f;
		P.SizeEnd = Radius;
		P.IntensityStart = Intensity * 0.6f;
		P.IntensityEnd = 0.f;
		P.RingRadius = 0.85f;
		P.RingWidth = 0.15f;
		P.FillStart = 0.25f;
		P.FillEnd = 0.f;
		P.LightIntensity = 2500.f;
		P.LightRadius = Radius * 1.6f;
		return Spawn(World, Ground + FVector(0, 0, 4), FRotator::ZeroRotator, P);
	}

	AGDDFXActor* Telegraph(UWorld* World, const FVector& Ground, float Radius, FLinearColor Color, float Lifetime)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Ring;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius;
		P.SizeEnd = Radius;
		P.IntensityStart = 0.9f;
		P.IntensityEnd = 2.2f;
		P.FadeIn = 0.12f;
		P.RingRadius = 0.95f;
		P.RingWidth = 0.05f;
		P.FillStart = 0.05f;
		P.FillEnd = 0.7f;
		P.bEaseOut = false;
		P.SpinDegPerSec = 40.f;
		return Spawn(World, Ground + FVector(0, 0, 3), FRotator::ZeroRotator, P);
	}

	AGDDFXActor* TelegraphArc(UWorld* World, const FVector& Ground, float Yaw, float Radius, float ArcRadians, FLinearColor Color, float Lifetime)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Ring;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius;
		P.SizeEnd = Radius;
		P.IntensityStart = 0.9f;
		P.IntensityEnd = 2.2f;
		P.FadeIn = 0.1f;
		P.RingRadius = 0.95f;
		P.RingWidth = 0.05f;
		P.FillStart = 0.05f;
		P.FillEnd = 0.7f;
		P.Arc = ArcRadians;
		P.bEaseOut = false;
		return Spawn(World, Ground + FVector(0, 0, 3), FRotator(0.f, Yaw, 0.f), P);
	}

	AGDDFXActor* SlashArc(UWorld* World, const FVector& Center, const FRotator& Rotation, float Radius, FLinearColor Color, float Lifetime)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Ring;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius * 0.7f;
		P.SizeEnd = Radius * 1.1f;
		P.IntensityStart = 5.f;
		P.IntensityEnd = 0.f;
		P.RingRadius = 0.8f;
		P.RingWidth = 0.2f;
		P.Arc = 2.4f;
		P.LightIntensity = 1500.f;
		P.LightRadius = Radius * 2.f;
		return Spawn(World, Center, Rotation, P);
	}

	AGDDFXActor* Burst(UWorld* World, const FVector& Location, float Radius, FLinearColor Color, float Lifetime, float Light)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Sphere;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius * 0.3f;
		P.SizeEnd = Radius;
		P.IntensityStart = 3.f;
		P.IntensityEnd = 0.f;
		P.Sharpness = 2.5f;
		P.LightIntensity = Light * 0.2f;
		P.LightRadius = Radius * 4.f;
		return Spawn(World, Location, FRotator::ZeroRotator, P);
	}

	AGDDFXActor* Pillar(UWorld* World, const FVector& Ground, float Radius, float Height, FLinearColor Color, float Lifetime)
	{
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Beam;
		P.Color = Color;
		P.Lifetime = Lifetime;
		P.SizeStart = Radius;
		P.SizeEnd = Radius * 0.3f;
		P.HeightStart = Height * 0.2f;
		P.HeightEnd = Height;
		P.IntensityStart = 2.4f;
		P.IntensityEnd = 0.f;
		P.Sharpness = 1.6f;
		P.LightIntensity = 4000.f;
		P.LightRadius = Radius * 6.f;
		// Cylinder pivot is at its center: rest the base on the ground
		return Spawn(World, Ground + FVector(0, 0, Height * 0.5f), FRotator::ZeroRotator, P);
	}

	void Spikes(UWorld* World, const FVector& Ground, float Radius, int32 Count, FLinearColor Color)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const float Ang = (2.f * PI * i) / Count + FMath::FRandRange(-0.2f, 0.2f);
			const float R = Radius * FMath::FRandRange(0.55f, 1.f);
			const FVector Pos = Ground + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, 0.f);
			FGDDFXParams P;
			P.Shape = EGDDFXShape::Spike;
			P.Color = Color;
			P.Lifetime = 0.7f;
			P.SizeStart = 22.f;
			P.SizeEnd = 30.f;
			P.HeightStart = 20.f;
			P.HeightEnd = FMath::FRandRange(110.f, 190.f);
			P.IntensityStart = 3.f;
			P.IntensityEnd = 0.f;
			P.Sharpness = 0.8f;
			// Tilted outward
			const FRotator Rot(FMath::FRandRange(-18.f, -8.f), FMath::RadiansToDegrees(Ang), 0.f);
			Spawn(World, Pos + FVector(0, 0, 40), FRotator(Rot.Pitch, Rot.Yaw, 0.f), P);
		}
	}

	void HitSpark(UWorld* World, const FVector& Location, FLinearColor Color)
	{
		Burst(World, Location, 45.f, Color, 0.18f, 3000.f);
		FGDDFXParams P;
		P.Shape = EGDDFXShape::Ring;
		P.Color = Color;
		P.Lifetime = 0.2f;
		P.SizeStart = 10.f;
		P.SizeEnd = 70.f;
		P.IntensityStart = 4.f;
		P.RingRadius = 0.85f;
		P.RingWidth = 0.15f;
		const FRotator Rot(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(0.f, 360.f), 0.f);
		Spawn(World, Location, Rot, P);
	}

	void Smoke(UWorld* World, const FVector& Location, float Scale)
	{
		if (UNiagaraSystem* NS = GDDAssets::DarkSmoke())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, NS, Location, FRotator::ZeroRotator, FVector(Scale), true, true, ENCPoolMethod::None, true);
		}
	}

	FVector GroundAt(UWorld* World, const FVector& Location, const AActor* Ignore)
	{
		if (World)
		{
			FHitResult Hit;
			FCollisionQueryParams QP(SCENE_QUERY_STAT(GDDGround), false, Ignore);
			if (APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
			{
				QP.AddIgnoredActor(Player);
			}
			if (World->LineTraceSingleByChannel(Hit, Location + FVector(0, 0, 250), Location - FVector(0, 0, 1500), ECC_Visibility, QP))
			{
				return Hit.ImpactPoint;
			}
		}
		return Location - FVector(0, 0, 90);
	}
}
