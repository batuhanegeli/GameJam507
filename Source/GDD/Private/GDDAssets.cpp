#include "GDDAssets.h"
#include "GDDLog.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "NiagaraSystem.h"
#include "Camera/CameraShakeBase.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	template <typename T>
	T* LoadCached(const FString& Path)
	{
		static TMap<FString, TStrongObjectPtr<UObject>> Cache;
		if (TStrongObjectPtr<UObject>* Found = Cache.Find(Path))
		{
			return Cast<T>(Found->Get());
		}
		T* Obj = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Cache.Add(Path, TStrongObjectPtr<UObject>(Obj));
		return Obj;
	}

	USoundAttenuation* Attenuation()
	{
		static TStrongObjectPtr<USoundAttenuation> Att;
		if (!Att.IsValid())
		{
			USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("GDD_SFXAttenuation"));
			A->Attenuation.bAttenuate = true;
			A->Attenuation.bSpatialize = true;
			A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
			A->Attenuation.AttenuationShapeExtents = FVector(500.f, 0.f, 0.f);
			A->Attenuation.FalloffDistance = 4500.f;
			Att.Reset(A);
		}
		return Att.Get();
	}
}

namespace GDDAssets
{
	USoundBase* Sound(const TCHAR* Name)
	{
		return LoadCached<USoundBase>(FString::Printf(TEXT("/Game/GDD/Audio/%s.%s"), Name, Name));
	}
	UMaterialInterface* RingMaterial() { return LoadCached<UMaterialInterface>(TEXT("/Game/GDD/FX/M_GDD_FXRing.M_GDD_FXRing")); }
	UMaterialInterface* GlowMaterial() { return LoadCached<UMaterialInterface>(TEXT("/Game/GDD/FX/M_GDD_FXGlow.M_GDD_FXGlow")); }
	UStaticMesh* Plane() { return LoadCached<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane")); }
	UStaticMesh* Sphere() { return LoadCached<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")); }
	UStaticMesh* Cylinder() { return LoadCached<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")); }
	UStaticMesh* Cone() { return LoadCached<UStaticMesh>(TEXT("/Engine/BasicShapes/Cone.Cone")); }
	UNiagaraSystem* DarkSmoke() { return LoadCached<UNiagaraSystem>(TEXT("/Game/Nurettin/FX/NS_SwordDarkSmoke.NS_SwordDarkSmoke")); }

	TSubclassOf<UCameraShakeBase> HitShake()
	{
		return LoadCached<UClass>(TEXT("/Game/CameraShake/CS_SwordHit.CS_SwordHit_C"));
	}

	void PlaySFX(const UObject* WorldContext, const TCHAR* Name, const FVector& Location, float Volume, float Pitch, float PitchJitter)
	{
		if (USoundBase* S = Sound(Name))
		{
			UE_LOG(LogGDD, Verbose, TEXT("SFX %s"), Name);
			UGameplayStatics::PlaySoundAtLocation(WorldContext, S, Location, Volume, Pitch * FMath::FRandRange(1.f - PitchJitter, 1.f + PitchJitter), 0.f, Attenuation());
		}
	}

	void PlaySFX2D(const UObject* WorldContext, const TCHAR* Name, float Volume, float Pitch)
	{
		if (USoundBase* S = Sound(Name))
		{
			UE_LOG(LogGDD, Verbose, TEXT("SFX %s"), Name);
			UGameplayStatics::PlaySound2D(WorldContext, S, Volume, Pitch);
		}
	}

	void PlayUISound(const UObject* WorldContext, const TCHAR* Name, float Volume, float Pitch)
	{
		if (USoundBase* S = Sound(Name))
		{
			UE_LOG(LogGDD, Verbose, TEXT("SFX %s"), Name);
			UGameplayStatics::PlaySound2D(WorldContext, S, Volume, Pitch, 0.f, nullptr, nullptr, true);
		}
	}

	void Shake(const UObject* WorldContext, const FVector& Epicenter, float Scale, float InnerRadius, float OuterRadius)
	{
		if (TSubclassOf<UCameraShakeBase> Cls = HitShake())
		{
			// Avoid too many shakes at the same time
			static double LastTime = 0.0;
			const double Now = FPlatformTime::Seconds();
			if (Now - LastTime < 0.08) { return; }
			LastTime = Now;
			UGameplayStatics::PlayWorldCameraShake(WorldContext, Cls, Epicenter, InnerRadius, OuterRadius, 1.f, false);
			(void)Scale;
		}
	}
}
