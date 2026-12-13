#include "GDDCombatMusic.h"
#include "GDDLog.h"
#include "GDDAssets.h"
#include "GDDBossCharacter.h"
#include "GDDEnemyAIController.h"
#include "GDDEnemyCharacter.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr float MusicVolume = 0.55f;
	constexpr float FadeInTime = 1.5f;
	constexpr float FadeOutCleared = 3.f;
	constexpr float FadeOutPlayerDied = 1.5f;
}

bool UGDDCombatMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UGDDCombatMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDCombatMusicSubsystem, STATGROUP_Tickables);
}

void UGDDCombatMusicSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FString Map = InWorld.GetMapName();
	if (Map.Contains(TEXT("Quarry")))      { TrackName = TEXT("MUS_Combat_Quarry"); }
	else if (Map.Contains(TEXT("River")))  { TrackName = TEXT("MUS_Combat_River"); }
	else if (Map.Contains(TEXT("Forest"))) { TrackName = TEXT("MUS_Combat_Forest"); }
	// Boss maps are detected in Evaluate (any AGDDBossCharacter switches to MUS_Combat_Boss).
}

void UGDDCombatMusicSubsystem::Deinitialize()
{
	if (Music) { Music->Stop(); Music = nullptr; }
	Super::Deinitialize();
}

void UGDDCombatMusicSubsystem::Tick(float DeltaTime)
{
	CheckTimer -= DeltaTime;
	if (CheckTimer > 0.f || bFinished)
	{
		return;
	}
	CheckTimer = 0.2f;
	Evaluate();
}

bool UGDDCombatMusicSubsystem::IsPlayerAlive() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Pawn || Pawn->IsActorBeingDestroyed())
	{
		return false;
	}
	const FProperty* P = FindFProperty<FProperty>(Pawn->GetClass(), TEXT("Health"));
	if (const FDoubleProperty* D = CastField<FDoubleProperty>(P)) { return D->GetPropertyValue_InContainer(Pawn) > 0.0; }
	if (const FFloatProperty* F = CastField<FFloatProperty>(P)) { return F->GetPropertyValue_InContainer(Pawn) > 0.f; }
	return true;
}

void UGDDCombatMusicSubsystem::Evaluate()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Boss map: the fight with Abi
	for (TActorIterator<AGDDBossCharacter> It(World); It; ++It)
	{
		TrackName = TEXT("MUS_Combat_Boss");
		if (It->IsDead())
		{
			UE_LOG(LogGDD, Log, TEXT("Combat music: Abi defeated, music ends"));
			Stop(FadeOutCleared);
			bFinished = true;
			return;
		}
		const bool bFight = It->HasFightStarted() && IsPlayerAlive();
		if (bFight && !bPlaying) { Start(); }
		else if (!bFight && bPlaying) { Stop(FadeOutPlayerDied); }
		return;
	}

	if (!TrackName)
	{
		return;
	}

	// Regular combat map: music while any enemy is chasing / fighting the player
	int32 Alive = 0;
	int32 Engaged = 0;
	for (TActorIterator<AGDDEnemyCharacter> It(World); It; ++It)
	{
		if (It->IsDead() || !It->bCountsForLevelProgress)
		{
			continue;
		}
		++Alive;
		const AGDDEnemyAIController* AI = Cast<AGDDEnemyAIController>(It->GetController());
		if ((AI && AI->IsAggro()) || It->EnemyHealth < It->EnemyMaxHealth)
		{
			++Engaged;
		}
	}

	if (Alive == 0)
	{
		if (bPlaying) { UE_LOG(LogGDD, Log, TEXT("Combat music: all enemies dead, music ends")); }
		Stop(FadeOutCleared);
		bFinished = true; // the map is cleared, no more fights here
		return;
	}

	// Once started it keeps playing between enemy groups, until every enemy is dead or the player dies
	const bool bFight = (bPlaying || Engaged > 0) && IsPlayerAlive();
	if (bFight && !bPlaying) { Start(); }
	else if (!bFight && bPlaying) { Stop(FadeOutPlayerDied); }
}

void UGDDCombatMusicSubsystem::Start()
{
	if (!Music)
	{
		USoundBase* Sound = GDDAssets::Sound(TrackName);
		if (!Sound)
		{
			UE_LOG(LogGDD, Warning, TEXT("Combat music: /Game/GDD/Audio/%s not found"), TrackName);
			bFinished = true;
			return;
		}
		Music = UGameplayStatics::CreateSound2D(GetWorld(), Sound, MusicVolume, 1.f, 0.f, nullptr, false, false);
	}
	if (Music)
	{
		Music->FadeIn(FadeInTime, MusicVolume);
		bPlaying = true;
		UE_LOG(LogGDD, Log, TEXT("Combat music: %s started"), TrackName);
	}
}

void UGDDCombatMusicSubsystem::Stop(float FadeTime)
{
	if (Music && bPlaying)
	{
		Music->FadeOut(FadeTime, 0.f);
		UE_LOG(LogGDD, Log, TEXT("Combat music: %s stopped"), TrackName);
	}
	bPlaying = false;
}
