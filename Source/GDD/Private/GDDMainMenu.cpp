#include "GDDMainMenu.h"
#include "GDDLog.h"
#include "GDDAssets.h"
#include "GDDCinematic.h"
#include "Camera/PlayerCameraManager.h"
#include "UnrealClient.h"
#include "GDDPlayerHUDBridge.h"
#include "GDDProgressSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	/** The map the game starts on; the main menu is shown over it. */
	const TCHAR* MenuMapName = TEXT("Lvl_StylizedVillage");
	const TCHAR* MenuWidgetPath = TEXT("/Game/UI/MainMenu/Widgets/WBP_MainMenu.WBP_MainMenu_C");
	constexpr float FadeOutTime = 0.35f;
	constexpr float NoticeDuration = 2.0f;

	void SetBoolVar(UObject* Obj, FName Name, bool bValue)
	{
		if (FBoolProperty* B = Obj ? FindFProperty<FBoolProperty>(Obj->GetClass(), Name) : nullptr)
		{
			B->SetPropertyValue_InContainer(Obj, bValue);
		}
	}

	void SetTextVar(UObject* Obj, FName Name, const FText& Value)
	{
		if (FTextProperty* T = Obj ? FindFProperty<FTextProperty>(Obj->GetClass(), Name) : nullptr)
		{
			T->SetPropertyValue_InContainer(Obj, Value);
		}
	}

	/** Re-runs the widget's Blueprint PreConstruct so it refreshes its visuals from its variables. */
	void RefreshVisuals(UUserWidget* W)
	{
		if (UFunction* F = W ? W->FindFunction(TEXT("PreConstruct")) : nullptr)
		{
			FStructOnScope Params(F); // IsDesignTime = false
			W->ProcessEvent(F, Params.GetStructMemory());
		}
	}

	void PlayUISound(const UObject* WorldContext, const TCHAR* Name, float Volume, float Pitch = 1.f)
	{
		if (USoundBase* S = GDDAssets::Sound(Name))
		{
			// bIsUISound: still plays while the game is paused under the menu
			UGameplayStatics::PlaySound2D(WorldContext, S, Volume, Pitch, 0.f, nullptr, nullptr, true);
		}
	}

	bool IsUpKey(const FKey& K) { return K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up; }
	bool IsDownKey(const FKey& K) { return K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down; }
	bool IsAcceptKey(const FKey& K) { return K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom; }
	bool IsBackKey(const FKey& K) { return K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right; }
}

// ---------------------------------------------------------------------------------------------
// UGDDMainMenuWidget
// ---------------------------------------------------------------------------------------------

bool UGDDMainMenuWidget::Setup(TSubclassOf<UUserWidget> MenuClass)
{
	if (!MenuClass)
	{
		return false;
	}
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	Menu = CreateWidget<UUserWidget>(GetOwningPlayer(), MenuClass);
	if (!Menu)
	{
		return false;
	}
	WidgetTree->RootWidget = Menu;

	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible); // receives the mouse even over non-hit-testable art

	// Only PLAY / SETTINGS / EXIT
	for (const TCHAR* Unused : { TEXT("Continue"), TEXT("LoadGame") })
	{
		if (UWidget* W = Menu->GetWidgetFromName(*FString::Printf(TEXT("Btn_%s"), Unused)))
		{
			W->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	struct FDef { const TCHAR* Name; const TCHAR* Label; EAction Action; };
	const FDef Defs[] = {
		{ TEXT("NewGame"),  TEXT("PLAY"),     EAction::Play },
		{ TEXT("Settings"), TEXT("SETTINGS"), EAction::Settings },
		{ TEXT("Exit"),     TEXT("EXIT"),     EAction::Exit },
	};
	for (const FDef& D : Defs)
	{
		UButton* Btn = Cast<UButton>(Menu->GetWidgetFromName(*FString::Printf(TEXT("Btn_%s"), D.Name)));
		UUserWidget* Vis = Cast<UUserWidget>(Menu->GetWidgetFromName(*FString::Printf(TEXT("Vis_%s"), D.Name)));
		if (!Btn)
		{
			UE_LOG(LogGDD, Warning, TEXT("MainMenu: Btn_%s not found in WBP_MainMenu"), D.Name);
			continue;
		}
		const FText Label = FText::FromString(D.Label);
		SetTextVar(Vis, TEXT("Label"), Label);
		if (UTextBlock* Txt = Vis ? Cast<UTextBlock>(Vis->GetWidgetFromName(TEXT("Txt_Label"))) : nullptr)
		{
			Txt->SetText(Label);
		}
		Btn->SetVisibility(ESlateVisibility::Visible);
		switch (D.Action)
		{
		case EAction::Play:     Btn->OnClicked.AddDynamic(this, &UGDDMainMenuWidget::HandlePlayClicked); break;
		case EAction::Settings: Btn->OnClicked.AddDynamic(this, &UGDDMainMenuWidget::HandleSettingsClicked); break;
		case EAction::Exit:     Btn->OnClicked.AddDynamic(this, &UGDDMainMenuWidget::HandleExitClicked); break;
		}
		Entries.Add({ Btn, Vis, D.Action });
	}

	if (UTextBlock* Hint = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("Txt_Hint"))))
	{
		Hint->SetText(FText::FromString(TEXT("[W/S]  Move      [ENTER]  Select")));
	}
	ShowNotice(false);
	Select(0, false);
	return Entries.Num() > 0;
}

void UGDDMainMenuWidget::Select(int32 Index, bool bSound)
{
	if (!Entries.IsValidIndex(Index) || Index == Selected)
	{
		return;
	}
	bool bButtonHasFocus = false;
	for (const FEntry& E : Entries)
	{
		bButtonHasFocus |= E.Button.IsValid() && E.Button->HasKeyboardFocus();
	}
	Selected = Index;
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		if (UUserWidget* Vis = Entries[i].Visual.Get())
		{
			SetBoolVar(Vis, TEXT("Selected"), i == Selected);
			RefreshVisuals(Vis);
		}
	}
	// Enter on a focused button clicks that button, so keep focus on the highlighted one
	if (bButtonHasFocus && Entries[Selected].Button.IsValid())
	{
		Entries[Selected].Button->SetKeyboardFocus();
	}
	if (bSound)
	{
		PlayUISound(this, TEXT("SFX_UI_Hover"), 0.7f);
	}
}

void UGDDMainMenuWidget::HandlePlayClicked() { Run(EAction::Play); }
void UGDDMainMenuWidget::HandleSettingsClicked() { Run(EAction::Settings); }
void UGDDMainMenuWidget::HandleExitClicked() { Run(EAction::Exit); }

void UGDDMainMenuWidget::Activate(int32 Index)
{
	if (Entries.IsValidIndex(Index))
	{
		Run(Entries[Index].Action);
	}
}

void UGDDMainMenuWidget::Run(EAction Action)
{
	if (bClosing)
	{
		return;
	}
	PlayUISound(this, TEXT("SFX_UI_Click"), 0.9f);
	switch (Action)
	{
	case EAction::Play:
		bClosing = true;
		SetVisibility(ESlateVisibility::HitTestInvisible);
		OnPlay.ExecuteIfBound();
		break;

	case EAction::Settings:
		ShowNotice(true); // no settings screen yet: "COMING SOON"
		break;

	case EAction::Exit:
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
		break;
	}
}

void UGDDMainMenuWidget::ShowNotice(bool bShow)
{
	NoticeTime = bShow ? NoticeDuration : 0.f;
	if (UWidget* Notice = Menu ? Menu->GetWidgetFromName(TEXT("Txt_Notice")) : nullptr)
	{
		Notice->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

int32 UGDDMainMenuWidget::EntryUnder(const FVector2D& ScreenPos) const
{
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		const UButton* Btn = Entries[i].Button.Get();
		if (Btn && Btn->IsVisible() && Btn->GetCachedGeometry().IsUnderLocation(ScreenPos))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

void UGDDMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bClosing)
	{
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			if (i != Selected && Entries[i].Button.IsValid() && Entries[i].Button->IsHovered())
			{
				Select(i, true);
				break;
			}
		}
	}

	if (NoticeTime > 0.f)
	{
		NoticeTime -= InDeltaTime;
		if (NoticeTime <= 0.f)
		{
			ShowNotice(false);
		}
	}

	if (bClosing)
	{
		FadeAlpha = FMath::Max(0.f, FadeAlpha - InDeltaTime / FadeOutTime);
		SetRenderOpacity(FadeAlpha);
		if (FadeAlpha <= 0.f)
		{
			RemoveFromParent();
		}
	}
}

FReply UGDDMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bClosing)
	{
		return FReply::Handled();
	}
	const FKey Key = InKeyEvent.GetKey();
	const int32 Num = Entries.Num();
	if (Num > 0 && IsUpKey(Key))
	{
		Select((FMath::Max(Selected, 0) + Num - 1) % Num, true);
		return FReply::Handled();
	}
	if (Num > 0 && IsDownKey(Key))
	{
		Select((Selected + 1) % Num, true);
		return FReply::Handled();
	}
	if (IsAcceptKey(Key) && !InKeyEvent.IsRepeat())
	{
		Activate(Selected);
		return FReply::Handled();
	}
	if (IsBackKey(Key))
	{
		ShowNotice(false);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UGDDMainMenuWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bClosing)
	{
		const int32 Hover = EntryUnder(InMouseEvent.GetScreenSpacePosition());
		if (Hover != INDEX_NONE)
		{
			Select(Hover, true);
		}
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UGDDMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bClosing && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const int32 Hit = EntryUnder(InMouseEvent.GetScreenSpacePosition());
		if (Hit != INDEX_NONE)
		{
			Select(Hit, false);
			Activate(Hit);
		}
	}
	return FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

FReply UGDDMainMenuWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

// ---------------------------------------------------------------------------------------------
// UGDDMainMenuSubsystem
// ---------------------------------------------------------------------------------------------

bool UGDDMainMenuSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGDDMainMenuSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const UGameInstance* GI = InWorld.GetGameInstance();
	const UGDDProgressSubsystem* Progress = GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
	bWanted = InWorld.GetMapName().Contains(MenuMapName)
		&& (!FParse::Param(FCommandLine::Get(), TEXT("gddtest")) || FParse::Param(FCommandLine::Get(), TEXT("gddendshots")))
		&& !FCString::Strifind(FCommandLine::Get(), TEXT("gddcam="))
		&& !(Progress && Progress->bMainMenuShown);
	WaitTime = 0.f;
}

void UGDDMainMenuSubsystem::Deinitialize()
{
	if (Menu)
	{
		Menu->RemoveFromParent();
		Menu = nullptr;
	}
	if (Cinematic)
	{
		Cinematic->OnFinished.Unbind();
		Cinematic->RemoveFromParent();
		Cinematic = nullptr;
	}
	if (Music)
	{
		Music->Stop();
		Music = nullptr;
	}
	Super::Deinitialize();
}

TStatId UGDDMainMenuSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDMainMenuSubsystem, STATGROUP_Tickables);
}

void UGDDMainMenuSubsystem::Tick(float DeltaTime)
{
	if (bWanted && !Menu)
	{
		WaitTime += DeltaTime;
		if (TryOpen())
		{
			bWanted = false;
			WaitTime = 0.f;
		}
		else if (WaitTime > 5.f)
		{
			UE_LOG(LogGDD, Warning, TEXT("MainMenu: could not open (no local player controller)"));
			bWanted = false;
		}
		return;
	}

	if (Cinematic)
	{
		SetPlayerHUDHidden(true);
	}

#if !UE_BUILD_SHIPPING
	// Developer test: -gddmenuplay presses PLAY two seconds after the menu opens
	// -gddendshots: screenshot of the menu reached after the ending
	static bool bMenuShot = false;
	if (Menu && !bMenuShot && WaitTime > 2.f && FParse::Param(FCommandLine::Get(), TEXT("gddendshots")))
	{
		bMenuShot = true;
		FScreenshotRequest::RequestScreenshot(TEXT("gdd_end_4_main_menu"), true, false);
		UE_LOG(LogGDD, Log, TEXT("TEST: main menu after the ending"));
	}
	if (Menu && !Menu->IsClosing() && WaitTime > 2.f && FParse::Param(FCommandLine::Get(), TEXT("gddmenuplay")))
	{
		Menu->RemoveFromParent();
		HandlePlay();
		return;
	}
#endif

	if (Menu && !Menu->IsClosing())
	{
		// The player HUD is created a moment after the map starts: keep it hidden under the menu
		SetPlayerHUDHidden(true);

		// Make sure the menu has keyboard/gamepad focus during the first second (PIE / window activation)
		WaitTime += DeltaTime;
		if (WaitTime < 1.f && !Menu->HasAnyUserFocus())
		{
			Menu->SetKeyboardFocus();
		}
	}
}

bool UGDDMainMenuSubsystem::TryOpen()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController())
	{
		return false;
	}

	UClass* Cls = LoadClass<UUserWidget>(nullptr, MenuWidgetPath);
	UGDDMainMenuWidget* NewMenu = Cls ? CreateWidget<UGDDMainMenuWidget>(PC, UGDDMainMenuWidget::StaticClass()) : nullptr;
	if (!NewMenu || !NewMenu->Setup(Cls))
	{
		UE_LOG(LogGDD, Error, TEXT("MainMenu: failed to create %s"), MenuWidgetPath);
		bWanted = false;
		return false;
	}

	Menu = NewMenu;
	Menu->OnPlay.BindUObject(this, &UGDDMainMenuSubsystem::HandlePlay);
	Menu->AddToViewport(100);

	// Main menu music (keeps playing while the game is paused under the menu)
	if (USoundBase* Song = GDDAssets::Sound(TEXT("MUS_MainMenu")))
	{
		Music = UGameplayStatics::CreateSound2D(World, Song, 0.6f, 1.f, 0.f, nullptr, false, true);
		if (Music)
		{
			Music->bIsUISound = true;
			Music->FadeIn(1.5f, 0.6f);
			UE_LOG(LogGDD, Log, TEXT("MainMenu: music started (%s)"), *Song->GetName());
		}
	}

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	UGameplayStatics::SetGamePaused(World, true);
	SetPlayerHUDHidden(true);

	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UGDDProgressSubsystem* Progress = GI->GetSubsystem<UGDDProgressSubsystem>())
		{
			Progress->bMainMenuShown = true;
		}
	}
	UE_LOG(LogGDD, Log, TEXT("MainMenu: opened on %s"), *World->GetMapName());
	return true;
}

void UGDDMainMenuSubsystem::HandlePlay()
{
	Menu = nullptr; // the widget fades itself out and removes itself from the viewport
	if (Music)
	{
		Music->FadeOut(1.f, 0.f);
		Music = nullptr;
	}

	// Intro cinematic first (the game stays paused under it); the first map starts when it ends
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UGDDCinematicWidget* Movie = PC ? CreateWidget<UGDDCinematicWidget>(PC, UGDDCinematicWidget::StaticClass()) : nullptr;
	if (Movie && Movie->Play(UGDDCinematicWidget::IntroMoviePath()))
	{
		Cinematic = Movie;
		Cinematic->OnFinished.BindUObject(this, &UGDDMainMenuSubsystem::StartGameplay);
		Cinematic->AddToViewport(200);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Cinematic->TakeWidget());
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(false);
		Cinematic->SetKeyboardFocus();
		UE_LOG(LogGDD, Log, TEXT("MainMenu: PLAY -> intro cinematic"));
		return;
	}
	StartGameplay();
}

void UGDDMainMenuSubsystem::StartGameplay()
{
	Cinematic = nullptr;
	UWorld* World = GetWorld();
	if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	UGameplayStatics::SetGamePaused(World, false);
	SetPlayerHUDHidden(false);
	// From the black end of the video, fade into the game
	if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 1.5f, FLinearColor::Black, false, false);
		}
	}
	if (Music)
	{
		Music->FadeOut(2.f, 0.f);
		Music = nullptr;
	}
	Menu = nullptr;
	UE_LOG(LogGDD, Log, TEXT("MainMenu: game started"));
}

void UGDDMainMenuSubsystem::SetPlayerHUDHidden(bool bHidden)
{
	if (bHidden)
	{
		const UGDDPlayerHUDBridge* Bridge = GetWorld() ? GetWorld()->GetSubsystem<UGDDPlayerHUDBridge>() : nullptr;
		UUserWidget* HUD = Bridge ? Bridge->GetHUDWidget() : nullptr;
		if (HUD && HUD != HiddenHUD.Get() && HUD->GetVisibility() != ESlateVisibility::Collapsed)
		{
			HUDVisibility = HUD->GetVisibility();
			HUD->SetVisibility(ESlateVisibility::Collapsed);
			HiddenHUD = HUD;
		}
	}
	else if (UUserWidget* HUD = HiddenHUD.Get())
	{
		HUD->SetVisibility(HUDVisibility);
		HiddenHUD.Reset();
	}
}
