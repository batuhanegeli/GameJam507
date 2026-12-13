#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDMainMenu.generated.h"

class UButton;

/**
 * Hosts WBP_MainMenu and drives it from C++ (the widget itself has no button logic):
 *  - PLAY (Btn_NewGame relabelled), SETTINGS, EXIT. Continue / Load Game are hidden.
 *  - Mouse hover/click, W/S or arrow keys, Enter/Space and the gamepad all work.
 *  - Btn_X is the clickable UButton, Vis_X (WBP_MenuButton) inside it is the art; the highlight uses
 *    WBP_MenuButton's own "Selected" variable + PreConstruct visuals.
 */
UCLASS()
class GDD_API UGDDMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Creates the inner WBP_MainMenu. Call before AddToViewport. */
	bool Setup(TSubclassOf<UUserWidget> MenuClass);

	/** Fires once the menu has faded out after PLAY. */
	FSimpleDelegate OnPlay;

	bool IsClosing() const { return bClosing; }

protected:
	UFUNCTION()
	void HandlePlayClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleExitClicked();

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	enum class EAction : uint8 { Play, Settings, Exit };

	struct FEntry
	{
		TWeakObjectPtr<UButton> Button;
		TWeakObjectPtr<UUserWidget> Visual;
		EAction Action;
	};

	void Select(int32 Index, bool bSound);
	void Activate(int32 Index);
	void Run(EAction Action);
	int32 EntryUnder(const FVector2D& ScreenPos) const;
	void ShowNotice(bool bShow);

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> Menu;

	TArray<FEntry> Entries;
	int32 Selected = INDEX_NONE;
	float NoticeTime = 0.f;
	float FadeAlpha = 1.f;
	bool bClosing = false;
};

/**
 * Opens the main menu when the start map (Lvl_StylizedVillage) begins.
 * The game is paused under the menu; PLAY plays the intro cinematic (Content/Movies/FirstCinematic.mp4),
 * then unpauses and hands control to the player.
 * Shown once per game session (not again on a reload/return to the village). Skipped with -gddtest.
 */
UCLASS()
class GDD_API UGDDMainMenuSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "GDD|Menu")
	bool IsMenuOpen() const { return Menu != nullptr; }

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	bool TryOpen();
	void HandlePlay();
	void StartGameplay();
	void SetPlayerHUDHidden(bool bHidden);

	UPROPERTY(Transient)
	TObjectPtr<UGDDMainMenuWidget> Menu;

	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> Music;

	UPROPERTY(Transient)
	TObjectPtr<class UGDDCinematicWidget> Cinematic;

	TWeakObjectPtr<UUserWidget> HiddenHUD;
	ESlateVisibility HUDVisibility = ESlateVisibility::SelfHitTestInvisible;
	bool bWanted = false;
	float WaitTime = 0.f;
};
