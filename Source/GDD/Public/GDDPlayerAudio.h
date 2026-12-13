#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDPlayerAudio.generated.h"

class UAudioComponent;
class UAnimMontage;

/**
 * The player character's sounds that are not tied to a single ability call:
 *  - footsteps (loop while walking): castle steps inside the castle (Lvl_Castle under a roof), ground steps elsewhere
 *  - hurt sound when health drops, armor sound when dodging (CanDodge true -> false, LeftCtrl)
 *  - sword swings: light (AM_Light_* / LightAttack anims) and heavy (HeavyAttack anim), from montage starts
 *  - E: looping sound while the sword is enchanted (BP_Sword.IsDarkEnchanted)
 *  - "ability ready" when the Q / E cooldown ends
 * Sounds live in /Game/GDD/Audio (Tools/Python/import_sounds.py).
 */
UCLASS()
class GDD_API UGDDPlayerAudioSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	UFUNCTION()
	void HandleMontageStarted(UAnimMontage* Montage);

	void BindPawn(APawn* Pawn);
	void UpdateFootsteps(float DeltaTime, APawn* Pawn);
	bool IsInsideCastle(APawn* Pawn) const;
	void SetLoop(TObjectPtr<UAudioComponent>& Comp, const TCHAR* SoundName, bool bOn, float Volume, float FadeTime);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> StepsGround;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> StepsCastle;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> EnchantLoop;

	TWeakObjectPtr<APawn> BoundPawn;
	double LastHealth = -1.0;
	double LastHurtTime = -10.0;
	int32 LastCanDodge = -1;
	int32 LastEnchanted = -1;
	int32 LastQCooldown = -1;
	int32 LastECooldown = -1;
	bool bInsideCastle = false;
	float RoofCheckTimer = 0.f;
	bool bCastleMap = false;
};
