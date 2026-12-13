#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GDDBossFX.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPointLightComponent;
class USpotLightComponent;
class UProjectileMovementComponent;
class UBoxComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;
class AGDDFXActor;

/** The boss's "Dark Wave" projectile: a glowing energy orb. Explodes on contact with the player. */
UCLASS()
class GDD_API AGDDBossProjectile : public AActor
{
	GENERATED_BODY()

public:
	AGDDBossProjectile();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Damage = 15.f;

	FLinearColor Color = FLinearColor(0.55f, 0.1f, 1.f);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Explode();

	UPROPERTY(Transient)
	TObjectPtr<AGDDFXActor> Core;

	UPROPERTY(Transient)
	TObjectPtr<AGDDFXActor> Halo;

	float TrailTimer = 0.f;
	bool bExploded = false;
};

/** PILLAR OF LIGHT that appears when the level is cleared. Loads the next map when the player steps inside. */
UCLASS()
class GDD_API AGDDExitPortal : public AActor
{
	GENERATED_BODY()

public:
	AGDDExitPortal();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Trigger;

	/** Soft light beam (additive, doesn't look solid) */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Beam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> InnerBeam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> GroundRing;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> GroundRing2;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> SkyLightBeam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAudioComponent> Hum;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FName NextLevelName;

	/** If set (file in Content/Movies): fade to black, play this video, then open NextLevelName. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FString MovieFile;

	/** End of the game: reset progress and go back to the main menu (NextLevelName = the menu map). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	bool bReturnToMainMenu = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FLinearColor Color = FLinearColor(0.35f, 0.8f, 1.f);

	UFUNCTION(BlueprintCallable, Category = "GDD")
	void SetPortalActive(bool bActive);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Travel();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	bool bActive = false;
	bool bTravelling = false;
	float Age = 0.f;
	float ActivatedAt = -1.f;
};
