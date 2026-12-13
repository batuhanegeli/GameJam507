#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GDDProgressSubsystem.generated.h"

UENUM(BlueprintType)
enum class EGDDSkill : uint8
{
	None          UMETA(DisplayName = "None"),
	Q_AreaAttack  UMETA(DisplayName = "Q - Area Attack"),
	E_MagicAttack UMETA(DisplayName = "E - Magic Attack"),
	R_Ultimate    UMETA(DisplayName = "R - Ultimate"),
};

/**
 * Game progress that persists across map transitions (unlocked abilities).
 * Finds the sword's (BP_Sword) "AreaAttackUnlocked" / "MagicAttackUnlocked" variables by name and enables them.
 */
UCLASS()
class GDD_API UGDDProgressSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "GDD|Progress")
	void UnlockSkill(EGDDSkill Skill);

	UFUNCTION(BlueprintPure, Category = "GDD|Progress")
	bool IsSkillUnlocked(EGDDSkill Skill) const;

	/** Back to a fresh game (after Abi is defeated and the player returns to the main menu). */
	UFUNCTION(BlueprintCallable, Category = "GDD|Progress")
	void ResetForNewGame();

	/** Sets the bool variables of unlocked abilities to true on all actors in the world. */
	UFUNCTION(BlueprintCallable, Category = "GDD|Progress", meta = (WorldContext = "WorldContextObject"))
	void ApplyUnlocksToWorld(const UObject* WorldContextObject) const;

	static FName GetSkillVariableName(EGDDSkill Skill);

	/** Upgrades (cards) -- preserved across maps. */
	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	int32 PowerLevel = 1;

	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	double DamageMultiplier = 1.0;

	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	double CooldownMultiplier = 1.0;

	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	double AttackSpeedMultiplier = 1.0;

	/** 0 = the character's own default */
	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	double MaxHealth = 0.0;

	/** Health potions left for the whole game (not refilled between maps). */
	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	int32 HealthPotions = 2;

	/** The main menu was already shown this session (not shown again when returning to the village). */
	UPROPERTY(BlueprintReadWrite, Category = "GDD|Progress")
	bool bMainMenuShown = false;

	/** The next map starts black and fades in (after a cinematic between maps). */
	bool bFadeInOnNextMap = false;

private:
	UPROPERTY()
	bool bQUnlocked = false;

	UPROPERTY()
	bool bEUnlocked = false;

	UPROPERTY()
	bool bRUnlocked = false;
};
