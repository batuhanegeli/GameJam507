#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDCinematic.generated.h"

class UMediaPlayer;
class UMediaTexture;
class UFileMediaSource;
class UMediaSoundComponent;
class UImage;
class UTextBlock;
class UGDDCinematicWidget;

/**
 * Full-screen video player built in C++ (no asset needed): plays Content/Movies/<file> with its sound,
 * works while the game is paused, and calls OnFinished when the video ends, fails to open, or is skipped
 * (Space / Enter / Esc / gamepad A or Start).
 */
UCLASS()
class GDD_API UGDDCinematicWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Content/Movies/FirstCinematic.mp4: played after PLAY in the main menu. */
	static FString IntroMoviePath();

	/** Full path of a video in Content/Movies. */
	static FString MoviePath(const FString& FileName);

	/** Builds the widget and starts playback. Returns false if the file is missing. */
	bool Play(const FString& FilePath);

	FSimpleDelegate OnFinished;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleOpened(FString OpenedUrl);

	UFUNCTION()
	void HandleOpenFailed(FString FailedUrl);

	UFUNCTION()
	void HandleEndReached();

	void Finish(const TCHAR* Reason);
	/** Fades the picture out to black, then finishes. */
	void FadeOutAndFinish(const TCHAR* Reason);
	void Cleanup();

	UPROPERTY(Transient)
	TObjectPtr<UMediaPlayer> Player;

	UPROPERTY(Transient)
	TObjectPtr<UMediaTexture> Texture;

	UPROPERTY(Transient)
	TObjectPtr<UFileMediaSource> Source;

	UPROPERTY(Transient)
	TObjectPtr<UMediaSoundComponent> Sound;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Video;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SkipHint;

	float Age = 0.f;
	float VideoAlpha = 0.f;
	float BlackAlpha = 0.f;
	bool bFadingOut = false;
	const TCHAR* FadeReason = TEXT("");
	bool bOpened = false;
	bool bFinished = false;
	bool bSizeSet = false;
	bool bAudioLogged = false;
	float AudioPeak = 0.f;
};

/**
 * Plays a video between two maps: the screen fades to black, the video fades in, plays (game paused), fades out,
 * then the next map loads and fades in from black. Used by the exit light of maps whose Level Director has an
 * ExitMovie (Lvl_RiverMill -> Level2Cinematic.mp4).
 */
UCLASS()
class GDD_API UGDDCinematicSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	void PlayThenOpenLevel(FName LevelName, const FString& MovieFile);

	bool IsPlaying() const { return bBusy; }

private:
	void ShowMovie();
	void Travel();

	UPROPERTY(Transient)
	TObjectPtr<UGDDCinematicWidget> Movie;

	FName PendingLevel;
	FString PendingMovie;
	bool bBusy = false;
};

UCLASS()
class GDD_API UGDDCinematicLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Fade to black -> play Content/Movies/<MovieFile> -> open LevelName (fades in). */
	UFUNCTION(BlueprintCallable, Category = "GDD|Cinematic", meta = (WorldContext = "WorldContextObject"))
	static void PlayCinematicThenOpenLevel(const UObject* WorldContextObject, FName LevelName, FString MovieFile = TEXT("Level2Cinematic.mp4"));
};
