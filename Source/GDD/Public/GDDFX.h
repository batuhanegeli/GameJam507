#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GDDFX.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;

UENUM()
enum class EGDDFXShape : uint8
{
	Ring,     // flat plane on the ground + ring material (shockwaves, warning circles, sword trails)
	Sphere,   // glowing sphere (explosion, energy ball)
	Beam,     // glowing cylinder (light pillar, explosion pillar)
	Spike,    // cone (spike bursting from the ground)
};

/** Start/end values of an effect; interpolated between over its lifetime. */
USTRUCT()
struct FGDDFXParams
{
	GENERATED_BODY()

	EGDDFXShape Shape = EGDDFXShape::Ring;
	FLinearColor Color = FLinearColor(1.f, 0.5f, 0.1f);
	float Lifetime = 0.6f;

	/** Size: radius (cm) for Ring/Sphere, base radius for Beam/Spike. */
	float SizeStart = 100.f;
	float SizeEnd = 200.f;
	/** Beam/Spike height (cm). */
	float HeightStart = 300.f;
	float HeightEnd = 300.f;

	float IntensityStart = 6.f;
	float IntensityEnd = 0.f;
	/** Time for brightness to ramp up from 0 to the start value. */
	float FadeIn = 0.04f;

	// Ring material
	float RingRadius = 0.92f;   // 0-1 (position of the ring)
	float RingWidth = 0.08f;
	float FillStart = 0.f;      // inner fill (0->1 for warning countdown)
	float FillEnd = 0.f;
	float Arc = 6.3f;           // radians; < 6.28 means an arc (sword trail)

	// Glow material
	float Sharpness = 1.5f;

	float SpinDegPerSec = 0.f;
	float LightIntensity = 0.f;   // 0 = no light
	float LightRadius = 600.f;

	/** Ease-out growth (looks natural for shockwaves) */
	bool bEaseOut = true;
};

/** Lightweight effect actor that animates material parameters over time. */
UCLASS(NotPlaceable)
class GDD_API AGDDFXActor : public AActor
{
	GENERATED_BODY()

public:
	AGDDFXActor();
	virtual void Tick(float DeltaSeconds) override;

	void Init(const FGDDFXParams& InParams);
	void FollowActor(AActor* Target, const FVector& Offset) { Follow = Target; FollowOffset = Offset; }
	/** Extend/shorten its lifetime (e.g. a continuous aura). Lifetime <= 0 -> persistent; closed with Stop(). */
	void Stop(float FadeTime = 0.3f);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FGDDFXParams Params;

private:
	void Apply(float Alpha, float FadeMul);
	float Age = 0.f;
	float StopAge = -1.f;
	float StopFade = 0.3f;
	TWeakObjectPtr<AActor> Follow;
	FVector FollowOffset = FVector::ZeroVector;
};

/** Ready-made effect recipes. Each spawns an AGDDFXActor in the world and returns it. */
namespace GDDFX
{
	GDD_API AGDDFXActor* Spawn(UWorld* World, const FVector& Location, const FRotator& Rotation, const FGDDFXParams& Params);

	/** Shockwave ring expanding along the ground. */
	GDD_API AGDDFXActor* Shockwave(UWorld* World, const FVector& Ground, float Radius, FLinearColor Color, float Lifetime = 0.55f, float Intensity = 8.f);
	/** Warning circle: fills from the inside out, the hit happens when Lifetime ends. */
	GDD_API AGDDFXActor* Telegraph(UWorld* World, const FVector& Ground, float Radius, FLinearColor Color, float Lifetime);
	/** Arc-shaped warning (cone area in front). Yaw = direction the arc faces. */
	GDD_API AGDDFXActor* TelegraphArc(UWorld* World, const FVector& Ground, float Yaw, float Radius, float ArcRadians, FLinearColor Color, float Lifetime);
	/** Sword trail: glowing arc on a vertical/tilted plane. */
	GDD_API AGDDFXActor* SlashArc(UWorld* World, const FVector& Center, const FRotator& Rotation, float Radius, FLinearColor Color, float Lifetime = 0.25f);
	/** Glowing explosion sphere + light. */
	GDD_API AGDDFXActor* Burst(UWorld* World, const FVector& Location, float Radius, FLinearColor Color, float Lifetime = 0.4f, float Light = 20000.f);
	/** Pillar of light/energy rising from the ground. */
	GDD_API AGDDFXActor* Pillar(UWorld* World, const FVector& Ground, float Radius, float Height, FLinearColor Color, float Lifetime = 0.7f);
	/** Spikes bursting from the ground all around. */
	GDD_API void Spikes(UWorld* World, const FVector& Ground, float Radius, int32 Count, FLinearColor Color);
	/** Small spark (hit point). */
	GDD_API void HitSpark(UWorld* World, const FVector& Location, FLinearColor Color);
	/** Niagara black smoke (teleport etc.). */
	GDD_API void Smoke(UWorld* World, const FVector& Location, float Scale = 1.f);
	/** Projects onto the ground (ground impact point). Falls back to Location - 90cm if nothing is found. */
	GDD_API FVector GroundAt(UWorld* World, const FVector& Location, const AActor* Ignore = nullptr);
}
