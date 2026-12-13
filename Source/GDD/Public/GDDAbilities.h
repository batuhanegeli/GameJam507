#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDProgressSubsystem.h"
#include "GDDAbilities.generated.h"

/**
 * Stamina + ability rules for the player's Q / E / R (BP_Sword asks before running an ability).
 *  - Unlocks: Q after Forest, E after RiverMill, R after Quarry (UGDDProgressSubsystem).
 *  - Stamina costs: Q 30, E 50, R 80. Regenerates after a short pause.
 *  - R (ultimate): 20 s cooldown; 5 s invulnerability + full heal. Its HUD slot (next to Q / E) is built here.
 * The stamina is shown in the HUD's yellow bar under the health bar (WBP_PlayerHUD Soul/MaxSoul;
 * SoulFull = ultimate ready, which makes the HUD's "R" pulse).
 */
UCLASS()
class GDD_API UGDDAbilitySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UGDDAbilitySubsystem* Get(const UObject* WorldContext);

	/** Checks unlock / stamina / cooldown; on success spends the stamina (and applies the ultimate's effects). */
	UFUNCTION(BlueprintCallable, Category = "GDD|Abilities")
	bool TryUse(EGDDSkill Skill);

	UFUNCTION(BlueprintPure, Category = "GDD|Abilities")
	bool CanUse(EGDDSkill Skill) const;

	UFUNCTION(BlueprintPure, Category = "GDD|Abilities")
	float GetStaminaCost(EGDDSkill Skill) const;

	UFUNCTION(BlueprintPure, Category = "GDD|Abilities")
	float GetStamina() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category = "GDD|Abilities")
	float GetUltimateCooldownRemaining() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float MaxStamina = 100.f;

	/** Stamina per second, starting RegenDelay seconds after the last ability */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float StaminaRegen = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float RegenDelay = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float CostQ = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float CostE = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float CostR = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float UltimateCooldown = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Abilities")
	float UltimateInvulnerability = 5.f;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	APawn* GetPlayerPawn() const;
	bool IsUnlocked(EGDDSkill Skill) const;
	void PushToHUD() const;
	void SetInvincible(bool bOn);
	void AttachUltimateSlot();
	void UpdateUltimateSlot(float DeltaTime);

	TWeakObjectPtr<UUserWidget> SlotHUD;
	TWeakObjectPtr<class UWidget> UltOverlay;
	TWeakObjectPtr<class UTextBlock> UltText;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> UltMID;

	float UltFlash = 0.f;
	float LastUltRemaining = 0.f;

	float Stamina = 100.f;
	double LastSpend = -100.0;
	double UltReadyAt = 0.0;
	double InvulnerableUntil = -1.0;
	bool bWeSetInvincible = false;
	FString LastDenied;
};

/** Called from BP_Sword right after its own checks pass ("Sword" is filled with self). */
UCLASS()
class GDD_API UGDDAbilityLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "GDD|Abilities", meta = (DefaultToSelf = "Sword"))
	static bool TryUseQ(AActor* Sword);

	UFUNCTION(BlueprintCallable, Category = "GDD|Abilities", meta = (DefaultToSelf = "Sword"))
	static bool TryUseE(AActor* Sword);

	UFUNCTION(BlueprintCallable, Category = "GDD|Abilities", meta = (DefaultToSelf = "Sword"))
	static bool TryUseUltimate(AActor* Sword);
};
