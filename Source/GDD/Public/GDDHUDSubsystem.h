#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDHUDSubsystem.generated.h"

class SWidget;

/** Shared state of the on-screen text (the Slate widget reads from here). */
struct FGDDHudState
{
	FText Title;
	FText Subtitle;
	FLinearColor TitleColor = FLinearColor(1.f, 0.85f, 0.45f);
	double BannerStart = -100.0;
	double BannerDuration = 0.0;

	FText Objective;
	FText Counter;

	bool bBossVisible = false;
	FText BossName;
	float BossPercent = 1.f;
	float BossPercentLagged = 1.f; // lagging (white) bar
	bool bBossPhase2 = false;
};

/**
 * Objective text, enemy counter and boss health bar shown over the game screen.
 * Created automatically in every game world. Example: UGDDHUDSubsystem::Get(this)->ShowBanner(...)
 */
UCLASS()
class GDD_API UGDDHUDSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UGDDHUDSubsystem* Get(const UObject* WorldContext);

	/** Large title + subtitle at the top of the screen (smooth fade in/out). */
	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void ShowBanner(const FText& Title, const FText& Subtitle, float Duration = 4.f, FLinearColor Color = FLinearColor(1.f, 0.85f, 0.45f), bool bPlaySound = true);

	/** Persistent objective line (empty text -> hidden). */
	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void SetObjective(const FText& Text);

	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void SetCounter(const FText& Text);

	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void ShowBossBar(const FText& Name);

	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void SetBossHealth(float Percent, bool bPhase2);

	UFUNCTION(BlueprintCallable, Category = "GDD|HUD")
	void HideBossBar();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	TSharedPtr<FGDDHudState> State;
	TSharedPtr<SWidget> Widget;
	TWeakObjectPtr<class UGameViewportClient> Viewport;
	bool bRestoreScreenMessages = false;
};
