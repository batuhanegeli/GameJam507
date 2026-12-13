#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class USoundBase;
class UMaterialInterface;
class UStaticMesh;
class UNiagaraSystem;
class UCameraShakeBase;
class UWorld;

/** Shortcut access to GDD's sound / effect assets (under /Game/GDD). */
namespace GDDAssets
{
	GDD_API USoundBase* Sound(const TCHAR* Name);
	GDD_API UMaterialInterface* RingMaterial();
	GDD_API UMaterialInterface* GlowMaterial();
	GDD_API UStaticMesh* Plane();
	GDD_API UStaticMesh* Sphere();
	GDD_API UStaticMesh* Cylinder();
	GDD_API UStaticMesh* Cone();
	GDD_API UNiagaraSystem* DarkSmoke();
	GDD_API TSubclassOf<UCameraShakeBase> HitShake();

	/** 3D sound (attenuates with distance). Volume/Pitch multipliers, PitchJitter random deviation. */
	GDD_API void PlaySFX(const UObject* WorldContext, const TCHAR* Name, const FVector& Location, float Volume = 1.f, float Pitch = 1.f, float PitchJitter = 0.08f);
	/** 2D sound (heard the same everywhere): UI / music. */
	GDD_API void PlaySFX2D(const UObject* WorldContext, const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	/** 2D sound that also plays while the game is paused (menus, level-up cards). */
	GDD_API void PlayUISound(const UObject* WorldContext, const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	/** Camera shake (falls off with distance from the center). */
	GDD_API void Shake(const UObject* WorldContext, const FVector& Epicenter, float Scale = 1.f, float InnerRadius = 300.f, float OuterRadius = 2500.f);
}
