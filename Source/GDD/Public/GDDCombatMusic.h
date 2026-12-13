#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDCombatMusic.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * Looping fight music (the user's ElevenLabs tracks, ~45 s loops cut by Tools/Audio/cut_combat_music.py):
 *  - boss map (a AGDDBossCharacter is present): MUS_Combat_Boss once the fight with Abi starts;
 *    stops when Abi dies or the player dies
 *  - Lvl_Quarry / Lvl_RiverMill / Lvl_ForestPath: MUS_Combat_Quarry / _River / _Forest once an enemy notices
 *    the player (starts chasing) or is hit; stops when every enemy is dead or the player dies
 * If the player comes back to life while enemies are still engaged, the music starts again.
 */
UCLASS()
class GDD_API UGDDCombatMusicSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	void Evaluate();
	bool IsPlayerAlive() const;
	void Start();
	void Stop(float FadeTime);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;

	/** Sound name for this map (empty = no fight music here). */
	const TCHAR* TrackName = nullptr;
	bool bPlaying = false;
	/** Every enemy is dead: the music never comes back in this map. */
	bool bFinished = false;
	float CheckTimer = 0.f;
};
