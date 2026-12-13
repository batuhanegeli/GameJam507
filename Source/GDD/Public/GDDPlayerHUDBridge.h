#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDPlayerHUDBridge.generated.h"

class UUserWidget;

/**
 * Connects WBP_PlayerHUD to the game:
 *  - Creates the HUD at game start (on maps that have a player character).
 *  - Binds the health bar to the player's actual Health/MaxHealth.
 *  - Binds the sword (trust) bar to the map's enemy kill ratio; it fills when the level is cleared.
 *  - Binds the Q/E cooldowns to the actual cooldown on the sword (BP_Sword).
 *  - Opens the upgrade cards at the end of each level, applies the chosen card's effect to the game
 *    and carries it across maps (UGDDProgressSubsystem).
 */
UCLASS()
class GDD_API UGDDPlayerHUDBridge : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	UFUNCTION(BlueprintPure, Category = "GDD|HUD")
	UUserWidget* GetHUDWidget() const { return HUD; }

private:
	bool TryCreate();
	void DumpClass(UClass* Cls) const;
	void SyncHealth();
	void SyncSkills(float DeltaTime);
	void SyncTrust(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUD;

	TWeakObjectPtr<APawn> PlayerPawn;
	TWeakObjectPtr<UObject> LastSword;
	TMap<FName, double> SwordBase;
	double LastPushedMaxHealth = 100.0;
	double QStart = -1.0;
	double EStart = -1.0;
	double ExpPerKill = 0.0;
	int32 KilledApplied = 0;
	bool bKeepTrustFull = false;
	float SkillTestTime = 0.f;
	int32 SkillTestStep = 0;
	bool bCardsWereOpen = false;
	bool bBegun = false;
	float TestCardTime = 0.f;
	bool bTestShot = false;
};
