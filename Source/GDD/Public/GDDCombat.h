#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDCombat.generated.h"

/**
 * Combat itself (light combo, heavy, Q spin, E ignite, R ultimate, VFX and damage) lives in BP_Sword
 * (/Game/Nurettin/Sword). This subsystem is only a developer test:
 * -gddcombattest presses every attack in turn and takes a screenshot of each (non-shipping builds).
 */
UCLASS()
class GDD_API UGDDCombatTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	float TestTime = 0.f;
	int32 TestStep = 0;
};
