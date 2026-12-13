#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GDDProgressSubsystem.h"
#include "GDDLevelDirector.generated.h"

class AGDDExitPortal;
class UBillboardComponent;

/**
 * One is placed in each combat map.
 * When all GDD enemies in the map are dead: unlocks an ability (Q/E), shows a message and opens the exit portal.
 * Entering the portal loads the NextLevelName map.
 */
UCLASS()
class GDD_API AGDDLevelDirector : public AActor
{
	GENERATED_BODY()

public:
	AGDDLevelDirector();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	EGDDSkill SkillToUnlock = EGDDSkill::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FName NextLevelName;

	/** Video (in Content/Movies) played when the player enters the exit light, before NextLevelName loads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FString ExitMovie;

	/** Where the portal appears when the level is cleared (world coordinates). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD", meta = (MakeEditWidget = "true"))
	FVector ExitLocation = FVector::ZeroVector;

	/** Title / subtitle shown at the top of the screen when the level starts */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Texts")
	FText StartTitle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Texts")
	FText StartSubtitle;

	/** When the level is cleared (if empty: "AREA CLEARED" / "Go to the light!") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Texts")
	FText ClearTitle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Texts")
	FText ClearSubtitle;

	/** Persistent objective line on screen (for the whole level) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Texts")
	FText ObjectiveText;

	/** Legacy (unused) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FString StartMessage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	FString ClearedMessage;

	/** Keeps legacy "LevelTrigger" actors in the map (BP_ForestLevelTrigger etc.) disabled until the level is cleared. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	bool bLockLegacyLevelTriggers = true;

	/** Re-enable the legacy triggers when the level is cleared? (false: only the GDD portal is used) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	bool bReenableLegacyTriggersOnClear = false;

	/** Delay before entering the portal (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float PortalDelay = 1.5f;

	UFUNCTION(BlueprintPure, Category = "GDD")
	int32 GetRemainingEnemies() const { return LastAlive; }

	UFUNCTION(BlueprintPure, Category = "GDD")
	int32 GetTotalEnemies() const { return MaxSeen; }

	UFUNCTION(BlueprintPure, Category = "GDD")
	bool IsLevelCleared() const { return bCleared; }

	UFUNCTION(BlueprintPure, Category = "GDD")
	bool IsBossLevel() const { return bBossLevel; }

	UFUNCTION(BlueprintCallable, Category = "GDD")
	void CompleteLevel();

protected:
	virtual void BeginPlay() override;

	void Poll();
	void SetLegacyTriggersEnabled(bool bEnabled);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBillboardComponent> Icon;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> LockedTriggers;

	UPROPERTY(Transient)
	TObjectPtr<AGDDExitPortal> Portal;

	FTimerHandle PollTimer;
	bool bTestMode = false;
	bool bTestKill = false;
	float TestNextKillTime = 0.f;
	void RunTestStep();
	int32 LastAlive = -1;
	int32 MaxSeen = 0;
	bool bCleared = false;
	bool bBossLevel = false;
	void ShowStart();
};
