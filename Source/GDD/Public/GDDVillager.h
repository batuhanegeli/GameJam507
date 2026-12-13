#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GDDVillager.generated.h"

class UCapsuleComponent;
class UPoseableMeshComponent;
class USkeletalMesh;

/**
 * Ambient village character (the Tripo villagers in /Game/GDD/Villagers, placed by Tools/Python/place_villagers.py).
 * The models have no animations, so this keeps them alive procedurally: slow breathing on the chest bone and the
 * head turning toward the player when they come close.
 */
UCLASS()
class GDD_API AGDDVillager : public AActor
{
	GENERATED_BODY()

public:
	AGDDVillager();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Villager")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Villager")
	TObjectPtr<UPoseableMeshComponent> Body;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	TObjectPtr<USkeletalMesh> Mesh;

	/** Yaw that turns the model to face the actor's forward (+X) direction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	float MeshYawOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	FName HeadBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	FName ChestBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	float LookAtRange = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	float MaxHeadYaw = 55.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Villager")
	float BreathAmplitude = 1.5f;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void ApplyMesh();

	FQuat HeadRef = FQuat::Identity;
	FQuat ChestRef = FQuat::Identity;
	bool bHasHead = false;
	bool bHasChest = false;
	float HeadYaw = 0.f;
	float Phase = 0.f;
};
