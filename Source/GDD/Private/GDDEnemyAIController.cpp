#include "GDDEnemyAIController.h"
#include "GDDEnemyCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"

AGDDEnemyAIController::AGDDEnemyAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	bSetControlRotationFromPawnOrientation = true;
}

void AGDDEnemyAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AGDDEnemyCharacter* Enemy = Cast<AGDDEnemyCharacter>(GetPawn());
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy || !Player || Enemy->IsDead())
	{
		return;
	}

	const float Dist = FVector::Dist2D(Enemy->GetActorLocation(), Player->GetActorLocation());
	if (!bAggro)
	{
		// Once it notices the player it doesn't let go
		bAggro = Dist <= Enemy->SightRange;
		if (!bAggro)
		{
			return;
		}
	}

	if (Enemy->IsBusy())
	{
		StopMovement();
		return;
	}

	if (Dist <= Enemy->AttackRange)
	{
		StopMovement();
		Enemy->TryAttack(Player);
		return;
	}

	RepathTimer -= DeltaSeconds;
	const bool bFollowing = GetPathFollowingComponent() && GetPathFollowingComponent()->GetStatus() == EPathFollowingStatus::Moving;
	if (!bFollowing || RepathTimer <= 0.f)
	{
		RepathTimer = 0.4f;
		const EPathFollowingRequestResult::Type Result = MoveToActor(Player, Enemy->AttackRange * 0.6f, true, true, true);
		if (Result != EPathFollowingRequestResult::Failed)
		{
			return;
		}
	}
	else
	{
		return;
	}

	// No NavMesh: walk straight toward the player
	const FVector Dir = (Player->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
	Enemy->AddMovementInput(Dir, 1.f);
}
