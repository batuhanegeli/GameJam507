#include "GDDTestSubsystem.h"
#include "GDDLevelDirector.h"
#include "GDDLog.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraActor.h"
#include "UnrealClient.h"
#include "Kismet/KismetSystemLibrary.h"

bool UGDDTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	FString Cams;
	return FParse::Param(FCommandLine::Get(), TEXT("gddtest")) || FParse::Value(FCommandLine::Get(), TEXT("gddcam="), Cams, false);
#endif
}

void UGDDTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld())
	{
		return;
	}
	FString Cams;
	if (FParse::Value(FCommandLine::Get(), TEXT("gddcam="), Cams, false))
	{
		Cams.TrimQuotesInline();
		TArray<FString> Spots;
		Cams.ParseIntoArray(Spots, TEXT(";"));
		for (const FString& Spot : Spots)
		{
			TArray<FString> V;
			Spot.ParseIntoArray(V, TEXT(","));
			if (V.Num() >= 5)
			{
				CamSpots.Add(FTransform(FRotator(FCString::Atof(*V[3]), FCString::Atof(*V[4]), 0.f),
					FVector(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2]))));
			}
		}
		UE_LOG(LogGDD, Log, TEXT("TEST: %d camera spots"), CamSpots.Num());
		InWorld.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &UGDDTestSubsystem::CamStep), 0.8f, true, 4.0f);
		return;
	}
	bool bHasPickup = false;
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		bHasPickup |= It->GetClass()->GetName().Contains(TEXT("Pickup"));
	}
	if (!bHasPickup)
	{
		return; // On maps with enemies, the Level Director runs the test steps
	}
	UE_LOG(LogGDD, Log, TEXT("GDD TEST (pickup map): %s"), *InWorld.GetMapName());
	InWorld.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &UGDDTestSubsystem::Step), 2.0f, true, 3.0f);
}

void UGDDTestSubsystem::Step()
{
	UWorld* World = GetWorld();
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Player)
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->GetClass()->GetName().Contains(TEXT("Pickup")))
		{
			UE_LOG(LogGDD, Log, TEXT("TEST: walking player onto %s"), *It->GetName());
			if (FVector::Dist(Player->GetActorLocation(), It->GetActorLocation()) > 150.f)
			{
				Player->TeleportTo(It->GetActorLocation() + FVector(0, 0, 60), Player->GetActorRotation());
				return;
			}
			// Interaction: F key
			if (APlayerController* PC = Cast<APlayerController>(Player->GetController()))
			{
				UE_LOG(LogGDD, Log, TEXT("TEST: pressing F"));
				PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Pressed, 1.f));
				PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.f));
			}
			return;
		}
	}
}

void UGDDTestSubsystem::CamStep()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (bCamShotPending)
	{
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_cam_%02d"), CamIndex), false, false);
		bCamShotPending = false;
		++CamIndex;
		return;
	}
	if (CamIndex >= CamSpots.Num())
	{
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		return;
	}
	if (!Cam.IsValid())
	{
		Cam = World->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	Cam->SetActorTransform(CamSpots[CamIndex]);
	PC->SetViewTarget(Cam.Get());
	bCamShotPending = true;
}
