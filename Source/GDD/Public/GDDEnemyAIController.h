#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GDDEnemyAIController.generated.h"

/** Simple chase + attack AI. Uses pathfinding if a NavMesh exists, otherwise walks straight to the player. */
UCLASS()
class GDD_API AGDDEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AGDDEnemyAIController();
	virtual void Tick(float DeltaSeconds) override;

	/** True once this enemy has noticed the player (it then chases until it dies). */
	bool IsAggro() const { return bAggro; }

protected:
	float RepathTimer = 0.f;
	bool bAggro = false;
};
