#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDTestSubsystem.generated.h"

/** Developer test only (-gddtest): on maps without a Level Director (Village), walks the player to the sword pickup.
 *  -gddcam="X,Y,Z,Pitch,Yaw;..." takes screenshots from fixed camera spots instead. */
UCLASS()
class GDD_API UGDDTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void Step();
	void CamStep();
	FTimerHandle Timer;
	/** -gddcam="X,Y,Z,Pitch,Yaw;...": screenshots (no UI) from these camera spots, then quits. */
	TArray<FTransform> CamSpots;
	int32 CamIndex = 0;
	bool bCamShotPending = false;
	TWeakObjectPtr<class ACameraActor> Cam;
};
