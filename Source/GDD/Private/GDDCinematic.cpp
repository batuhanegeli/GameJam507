#include "GDDCinematic.h"
#include "GDDLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "FileMediaSource.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "MediaPlayer.h"
#include "MediaSoundComponent.h"
#include "MediaTexture.h"
#include "Misc/Paths.h"
#include "GDDPlayerHUDBridge.h"
#include "GDDProgressSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"

namespace
{
	constexpr float HintDelay = 1.5f;
	/** If the video has not opened by then, skip it (missing codec etc.) so the game never gets stuck. */
	constexpr float OpenTimeout = 8.f;
}

FString UGDDCinematicWidget::MoviePath(const FString& FileName)
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Movies") / FileName);
}

FString UGDDCinematicWidget::IntroMoviePath()
{
	return MoviePath(TEXT("FirstCinematic.mp4"));
}

bool UGDDCinematicWidget::Play(const FString& FilePath)
{
	if (!IFileManager::Get().FileExists(*FilePath))
	{
		UE_LOG(LogGDD, Warning, TEXT("Cinematic: %s not found"), *FilePath);
		return false;
	}

	// --- Widget: black background, video scaled to fit, skip hint
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	UBorder* Back = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Back"));
	Back->SetBrushColor(FLinearColor::Black);
	Back->SetPadding(FMargin(0.f));
	WidgetTree->RootWidget = Back;

	UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Layers"));
	Back->SetContent(Layers);

	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("Fit"));
	Fit->SetStretch(EStretch::ScaleToFit);
	if (UOverlaySlot* S = Layers->AddChildToOverlay(Fit))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	Video = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Video"));
	Video->SetRenderOpacity(0.f); // fades in from black once the video is playing
	Fit->AddChild(Video);

	SkipHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SkipHint"));
	SkipHint->SetText(FText::FromString(TEXT("[SPACE] Skip")));
	SkipHint->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.f)));
	FSlateFontInfo Font = SkipHint->GetFont();
	Font.Size = 16;
	SkipHint->SetFont(Font);
	if (UOverlaySlot* S = Layers->AddChildToOverlay(SkipHint))
	{
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Bottom);
		S->SetPadding(FMargin(0.f, 0.f, 40.f, 30.f));
	}
	SetIsFocusable(true);
	SetRenderOpacity(0.f); // the black screen fades in first, then the picture

	// --- Media: player -> texture (picture) + sound component (audio)
	Player = NewObject<UMediaPlayer>(this, NAME_None, RF_Transient);
	Player->PlayOnOpen = true;
	Player->SetLooping(false);
	Player->OnMediaOpened.AddDynamic(this, &UGDDCinematicWidget::HandleOpened);
	Player->OnMediaOpenFailed.AddDynamic(this, &UGDDCinematicWidget::HandleOpenFailed);
	Player->OnEndReached.AddDynamic(this, &UGDDCinematicWidget::HandleEndReached);

	Texture = NewObject<UMediaTexture>(this, NAME_None, RF_Transient);
	Texture->AutoClear = true;
	Texture->ClearColor = FLinearColor::Black;
	Texture->SetMediaPlayer(Player);
	Texture->UpdateResource();

	FSlateBrush Brush;
	Brush.SetResourceObject(Texture);
	Brush.ImageSize = FVector2D(1920.f, 1080.f);
	Video->SetBrush(Brush);

	if (UWorld* World = GetWorld())
	{
		Sound = NewObject<UMediaSoundComponent>(World, NAME_None, RF_Transient);
		Sound->bIsUISound = true;               // audible while the game is paused under the video
		Sound->SetTickableWhenPaused(true);     // the component feeds the audio from its tick
		Sound->SetMediaPlayer(Player);
		Sound->SetEnableEnvelopeFollowing(true); // lets the log show that audio is really flowing
		Sound->RegisterComponentWithWorld(World);
		Sound->Start();
	}

	Source = NewObject<UFileMediaSource>(this, NAME_None, RF_Transient);
	Source->SetFilePath(FilePath);
	if (!Player->OpenSource(Source))
	{
		UE_LOG(LogGDD, Warning, TEXT("Cinematic: could not open %s"), *FilePath);
		Cleanup();
		return false;
	}
	UE_LOG(LogGDD, Log, TEXT("Cinematic: opening %s"), *FilePath);
	return true;
}

void UGDDCinematicWidget::HandleOpened(FString OpenedUrl)
{
	bOpened = true;
	UE_LOG(LogGDD, Log, TEXT("Cinematic: playing (%s, %.1f s)"), *OpenedUrl, Player ? Player->GetDuration().GetTotalSeconds() : 0.0);
}

void UGDDCinematicWidget::HandleOpenFailed(FString FailedUrl)
{
	UE_LOG(LogGDD, Warning, TEXT("Cinematic: failed to open %s"), *FailedUrl);
	Finish(TEXT("open failed"));
}

void UGDDCinematicWidget::HandleEndReached()
{
	FadeOutAndFinish(TEXT("ended"));
}

void UGDDCinematicWidget::FadeOutAndFinish(const TCHAR* Reason)
{
	if (!bFadingOut && !bFinished)
	{
		bFadingOut = true;
		FadeReason = Reason;
	}
}

void UGDDCinematicWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bFinished)
	{
		return;
	}
	Age += InDeltaTime;

	// Fade to black (whole widget), then picture fade in (after it opened) / fade out (before finishing)
	BlackAlpha = FMath::Min(1.f, BlackAlpha + InDeltaTime / 0.6f);
	SetRenderOpacity(BlackAlpha);
	const float FadeSpeed = 1.f / 0.8f;
	VideoAlpha = bFadingOut ? VideoAlpha - InDeltaTime * FadeSpeed : ((bOpened && BlackAlpha >= 1.f) ? FMath::Min(1.f, VideoAlpha + InDeltaTime * FadeSpeed) : 0.f);
	if (Video) { Video->SetRenderOpacity(FMath::Clamp(VideoAlpha, 0.f, 1.f)); }
	if (Sound && bFadingOut) { Sound->SetVolumeMultiplier(FMath::Clamp(VideoAlpha, 0.f, 1.f)); }
	if (bFadingOut && VideoAlpha <= 0.f)
	{
		Finish(FadeReason);
		return;
	}

	// Feed the video's audio to the sound component every frame ourselves: a component created at runtime without
	// an owner actor is not guaranteed to tick (and the game is paused under the video)
	if (Sound && !FParse::Param(FCommandLine::Get(), TEXT("gddnoaudiofix")))
	{
		if (!Sound->IsActive()) { Sound->Start(); }
		Sound->UpdatePlayer();
	}
	if (Sound) { AudioPeak = FMath::Max(AudioPeak, Sound->GetEnvelopeValue()); }
	if (bOpened && !bAudioLogged && Age > 4.f && Player)
	{
		bAudioLogged = true;
		UE_LOG(LogGDD, Log, TEXT("Cinematic audio: tracks=%d selected=%d sound=%s active=%d tickRegistered=%d peak=%.3f"),
			Player->GetNumTracks(EMediaPlayerTrack::Audio), Player->GetSelectedTrack(EMediaPlayerTrack::Audio),
			Sound ? TEXT("yes") : TEXT("no"), Sound ? Sound->IsActive() : 0, Sound ? Sound->PrimaryComponentTick.IsTickFunctionRegistered() : 0, AudioPeak);
	}

	if (!bSizeSet && Player && Video)
	{
		const FIntPoint Dim = Player->GetVideoTrackDimensions(INDEX_NONE, INDEX_NONE);
		if (Dim.X > 0 && Dim.Y > 0)
		{
			FSlateBrush Brush = Video->GetBrush();
			Brush.ImageSize = FVector2D(Dim);
			Video->SetBrush(Brush);
			bSizeSet = true;
		}
	}
	if (SkipHint)
	{
		const float A = FMath::Clamp((Age - HintDelay) / 0.6f, 0.f, 1.f) * 0.55f;
		SkipHint->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, A)));
	}
	if (!HasAnyUserFocus() && Age < 2.f)
	{
		SetKeyboardFocus();
	}
	if (!bOpened && Age > OpenTimeout)
	{
		UE_LOG(LogGDD, Warning, TEXT("Cinematic: video did not start within %.0f s, skipping"), OpenTimeout);
		Finish(TEXT("timeout"));
	}

#if !UE_BUILD_SHIPPING
	// Developer test: -gddcinematictest=<seconds> skips after that many seconds
	float TestSkip = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("gddcinematictest="), TestSkip) && TestSkip > 0.f)
	{
		static bool bShot = false;
		if (!bShot && Age > TestSkip * 0.5f)
		{
			bShot = true;
			FScreenshotRequest::RequestScreenshot(TEXT("gdd_cinematic"), true, false);
		}
		if (Age > TestSkip)
		{
			FadeOutAndFinish(TEXT("test skip"));
		}
	}
#endif
}

FReply UGDDCinematicWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Age > 0.5f && (Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Escape
		|| Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Gamepad_Special_Right))
	{
		FadeOutAndFinish(TEXT("skipped"));
	}
	return FReply::Handled();
}

FReply UGDDCinematicWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled(); // swallow clicks so nothing reaches the game underneath
}

void UGDDCinematicWidget::Finish(const TCHAR* Reason)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	UE_LOG(LogGDD, Log, TEXT("Cinematic: finished (%s after %.1f s)"), Reason, Age);
	Cleanup();
	RemoveFromParent();
	OnFinished.ExecuteIfBound();
}

void UGDDCinematicWidget::Cleanup()
{
	if (Player)
	{
		Player->OnMediaOpened.RemoveAll(this);
		Player->OnMediaOpenFailed.RemoveAll(this);
		Player->OnEndReached.RemoveAll(this);
		Player->Close();
	}
	if (Sound)
	{
		Sound->Stop();
		Sound->SetMediaPlayer(nullptr);
		if (Sound->IsRegistered()) { Sound->UnregisterComponent(); }
		Sound = nullptr;
	}
}

void UGDDCinematicWidget::NativeDestruct()
{
	Cleanup();
	Super::NativeDestruct();
}

// =====================================================================================
// Cinematic between maps
// =====================================================================================

namespace
{
	constexpr float ScreenFadeTime = 0.9f;
	constexpr float NextMapFadeIn = 1.4f;
}

bool UGDDCinematicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGDDCinematicSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Arriving from a cinematic: start black and fade the new map in
	UGameInstance* GI = InWorld.GetGameInstance();
	UGDDProgressSubsystem* Progress = GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
	if (Progress && Progress->bFadeInOnNextMap)
	{
		Progress->bFadeInOnNextMap = false;
		auto FadeIn = [this]()
		{
			if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
			{
				if (PC->PlayerCameraManager)
				{
					PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, NextMapFadeIn, FLinearColor::Black, false, false);
				}
			}
		};
		FadeIn();
		FTimerHandle H; // again a moment later, in case the camera manager was replaced while spawning the pawn
		InWorld.GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, FadeIn), 0.05f, false);
	}
}

void UGDDCinematicSubsystem::PlayThenOpenLevel(FName LevelName, const FString& MovieFile)
{
	UWorld* World = GetWorld();
	if (bBusy || !World)
	{
		return;
	}
	bBusy = true;
	PendingLevel = LevelName;
	PendingMovie = MovieFile;
	UE_LOG(LogGDD, Log, TEXT("Cinematic: %s, then %s"), *MovieFile, *LevelName.ToString());

	APlayerController* PC = World->GetFirstPlayerController();
	if (PC)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, ScreenFadeTime, FLinearColor::Black, true, true);
		}
	}
	FTimerHandle H;
	World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateUObject(this, &UGDDCinematicSubsystem::ShowMovie), ScreenFadeTime + 0.1f, false);
}

void UGDDCinematicSubsystem::ShowMovie()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (const UGDDPlayerHUDBridge* Bridge = World ? World->GetSubsystem<UGDDPlayerHUDBridge>() : nullptr)
	{
		if (UUserWidget* HUD = Bridge->GetHUDWidget()) { HUD->SetVisibility(ESlateVisibility::Collapsed); }
	}
	Movie = PC ? CreateWidget<UGDDCinematicWidget>(PC, UGDDCinematicWidget::StaticClass()) : nullptr;
	if (!Movie || !Movie->Play(UGDDCinematicWidget::MoviePath(PendingMovie)))
	{
		Movie = nullptr;
		Travel();
		return;
	}
	Movie->OnFinished.BindUObject(this, &UGDDCinematicSubsystem::Travel);
	Movie->AddToViewport(200);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Movie->TakeWidget());
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(false);
	Movie->SetKeyboardFocus();
	UGameplayStatics::SetGamePaused(World, true);
}

void UGDDCinematicSubsystem::Travel()
{
	Movie = nullptr;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UGDDProgressSubsystem* Progress = GI->GetSubsystem<UGDDProgressSubsystem>())
		{
			Progress->bFadeInOnNextMap = true;
		}
	}
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	UGameplayStatics::SetGamePaused(World, false);
	UE_LOG(LogGDD, Log, TEXT("Cinematic: opening %s"), *PendingLevel.ToString());
	UGameplayStatics::OpenLevel(World, PendingLevel);
}

void UGDDCinematicLibrary::PlayCinematicThenOpenLevel(const UObject* WorldContextObject, FName LevelName, FString MovieFile)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (UGDDCinematicSubsystem* Sub = World ? World->GetSubsystem<UGDDCinematicSubsystem>() : nullptr)
	{
		Sub->PlayThenOpenLevel(LevelName, MovieFile);
	}
	else if (World)
	{
		UGameplayStatics::OpenLevel(World, LevelName);
	}
}
