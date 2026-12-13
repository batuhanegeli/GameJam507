#include "GDDEnemyCharacter.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "GDDEnemyAIController.h"
#include "GDDFX.h"
#include "GDDAssets.h"
#include "GDDLog.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "BrainComponent.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

AGDDEnemyCharacter::AGDDEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	AIControllerClass = AGDDEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement = true;
		Move->RotationRate = FRotator(0.f, 540.f, 0.f);
		Move->MaxWalkSpeed = ChaseSpeed;
	}

	WeaponRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GDD_WeaponRight"));
	WeaponRight->SetupAttachment(GetMesh(), RightHandSocket);
	WeaponRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponRight->SetGenerateOverlapEvents(false);
	WeaponRight->CanCharacterStepUpOn = ECB_No;

	WeaponLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GDD_WeaponLeft"));
	WeaponLeft->SetupAttachment(GetMesh(), LeftHandSocket);
	WeaponLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponLeft->SetGenerateOverlapEvents(false);
	WeaponLeft->CanCharacterStepUpOn = ECB_No;

	Tags.AddUnique(TEXT("Enemy"));
}

void AGDDEnemyCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyWeapons();
	// Show the idle pose in the editor too
	if (IdleAnim && GetMesh())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		GetMesh()->SetAnimation(IdleAnim);
	}
}

void AGDDEnemyCharacter::ApplyWeapons()
{
	if (!GetMesh())
	{
		return;
	}
	if (WeaponRight)
	{
		WeaponRight->SetStaticMesh(RightHandWeaponMesh);
		WeaponRight->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, RightHandSocket);
		WeaponRight->SetRelativeTransform(RightWeaponOffset);
		WeaponRight->SetVisibility(RightHandWeaponMesh != nullptr);
	}
	if (WeaponLeft)
	{
		WeaponLeft->SetStaticMesh(LeftHandWeaponMesh);
		WeaponLeft->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, LeftHandSocket);
		WeaponLeft->SetRelativeTransform(LeftWeaponOffset);
		WeaponLeft->SetVisibility(LeftHandWeaponMesh != nullptr);
	}
}

void AGDDEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	Tags.AddUnique(TEXT("Enemy"));
	EnemyHealth = EnemyMaxHealth;
	ApplyWeapons();

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = ChaseSpeed;
	}

	if (!Controller)
	{
		SpawnDefaultController();
	}

	PlayLooping(IdleAnim);
	// Small random delay so they don't all attack at the same time
	NextAttackTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.3f, 1.2f);
}

void AGDDEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AGDDEnemyCharacter::ProcessEvent(UFunction* Function, void* Parms)
{
	if (bDisableLegacyBlueprintEvents && Function)
	{
		static const FName BlockedEvents[] = {
			TEXT("ReceiveBeginPlay"), TEXT("ReceiveTick"), TEXT("ReceiveAnyDamage"),
			TEXT("ReceivePointDamage"), TEXT("ReceiveRadialDamage")
		};
		const FName FuncName = Function->GetFName();
		for (const FName& Blocked : BlockedEvents)
		{
			if (FuncName == Blocked)
			{
				return;
			}
		}
	}
	Super::ProcessEvent(Function, Parms);
}

AActor* AGDDEnemyCharacter::GetPlayerTarget() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

void AGDDEnemyCharacter::Schedule(float Delay, TFunction<void()>&& Fn)
{
	FTimerHandle Handle;
	FTimerDelegate Delegate = FTimerDelegate::CreateWeakLambda(this, [this, Fn = MoveTemp(Fn)]()
	{
		if (!bDead)
		{
			Fn();
		}
	});
	if (Delay <= 0.f)
	{
		GetWorldTimerManager().SetTimerForNextTick(Delegate);
	}
	else
	{
		GetWorldTimerManager().SetTimer(Handle, Delegate, Delay, false);
	}
}

UAnimSequenceBase* AGDDEnemyCharacter::PickRandom(const TArray<TObjectPtr<UAnimSequenceBase>>& Anims) const
{
	TArray<UAnimSequenceBase*, TInlineAllocator<8>> Valid;
	for (UAnimSequenceBase* A : Anims)
	{
		if (A) { Valid.Add(A); }
	}
	return Valid.Num() > 0 ? Valid[FMath::RandRange(0, Valid.Num() - 1)] : nullptr;
}

float AGDDEnemyCharacter::PlayOneShot(UAnimSequenceBase* Anim, float PlayRate)
{
	if (!Anim || !GetMesh())
	{
		return 0.8f / FMath::Max(PlayRate, 0.05f);
	}
	GetMesh()->PlayAnimation(Anim, false);
	GetMesh()->SetPlayRate(PlayRate);
	CurrentLoopAnim = nullptr;
	const float Duration = Anim->GetPlayLength() / FMath::Max(PlayRate, 0.05f);
	OneShotEndTime = GetWorld()->GetTimeSeconds() + Duration;
	return Duration;
}

float AGDDEnemyCharacter::PlaySegment(const FGDDAttackSegment& Segment, float RateMultiplier, TArray<float>* OutHitDelays)
{
	const float Rate = FMath::Max(Segment.PlayRate * RateMultiplier, 0.05f);
	UAnimSequenceBase* Anim = Segment.Anim;
	if (!Anim || !GetMesh())
	{
		if (OutHitDelays) { OutHitDelays->Add(0.4f / Rate); }
		return 0.9f / Rate;
	}
	const float Length = Anim->GetPlayLength();
	const float Start = FMath::Clamp(Segment.StartTime, 0.f, Length);
	const float End = Segment.EndTime > Start ? FMath::Min(Segment.EndTime, Length) : Length;

	GetMesh()->PlayAnimation(Anim, false);
	GetMesh()->SetPlayRate(Rate);
	GetMesh()->SetPosition(Start, false);
	CurrentLoopAnim = nullptr;

	const float Duration = (End - Start) / Rate;
	OneShotEndTime = GetWorld()->GetTimeSeconds() + Duration;

	if (OutHitDelays)
	{
		for (const float Hit : Segment.HitTimes)
		{
			if (Hit >= Start && Hit <= End)
			{
				OutHitDelays->Add((Hit - Start) / Rate);
			}
		}
		if (OutHitDelays->Num() == 0)
		{
			OutHitDelays->Add(Duration * 0.5f);
		}
	}
	return Duration;
}

void AGDDEnemyCharacter::PlayLooping(UAnimSequenceBase* Anim)
{
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("gddnoanim")))
	{
		return; // developer test: show the mesh in its pure reference pose
	}
#endif
	if (!Anim || !GetMesh() || CurrentLoopAnim == Anim)
	{
		return;
	}
	GetMesh()->PlayAnimation(Anim, true);
	GetMesh()->SetPlayRate(1.f);
	CurrentLoopAnim = Anim;
}

void AGDDEnemyCharacter::UpdateLocomotionAnim()
{
	if (bDead || GetWorld()->GetTimeSeconds() < OneShotEndTime)
	{
		return;
	}
	const float Speed = GetVelocity().Size2D();
	const bool bMoving = Speed > 30.f;
	UAnimSequenceBase* Wanted = (bMoving && MoveAnim) ? MoveAnim.Get() : IdleAnim.Get();
	PlayLooping(Wanted);
	if (Wanted && Wanted == MoveAnim && GetMesh() && MoveAnimReferenceSpeed > 0.f)
	{
		// Prevent foot sliding: animation rate = actual speed / animation's natural speed
		GetMesh()->SetPlayRate(FMath::Clamp(Speed / MoveAnimReferenceSpeed, 0.55f, 1.6f));
	}
}

void AGDDEnemyCharacter::FaceTarget(AActor* Target, float DeltaSeconds, float InterpSpeed)
{
	if (!Target)
	{
		return;
	}
	FVector Dir = Target->GetActorLocation() - GetActorLocation();
	Dir.Z = 0.f;
	if (Dir.IsNearlyZero())
	{
		return;
	}
	const FRotator Want = Dir.Rotation();
	SetActorRotation(DeltaSeconds > 0.f ? FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, InterpSpeed) : Want);
}

void AGDDEnemyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead)
	{
		// Corpse: sinks into the ground during the last 2 seconds of its lifetime
		if (CorpseLifeSpan > 0.f && GetWorld()->GetTimeSeconds() > DeathTime + CorpseLifeSpan - 2.f)
		{
			AddActorWorldOffset(FVector(0.f, 0.f, -70.f * DeltaSeconds));
		}
		return;
	}
	if (bBusy && CurrentTarget.IsValid() && !bFacingLocked)
	{
		FaceTarget(CurrentTarget.Get(), DeltaSeconds, 6.f);
	}
	UpdateLocomotionAnim();
}

bool AGDDEnemyCharacter::TryAttack(AActor* Target)
{
	if (bDead || bBusy || !Target)
	{
		return false;
	}
	if (GetWorld()->GetTimeSeconds() < NextAttackTime)
	{
		return false;
	}
	if (MaxSimultaneousAttackers > 0 && !IgnoresAttackerLimit())
	{
		int32 Active = 0;
		for (TActorIterator<AGDDEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->bAttacking && !It->IsDead() && !It->IgnoresAttackerLimit())
			{
				++Active;
			}
		}
		if (Active >= MaxSimultaneousAttackers)
		{
			NextAttackTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.3f, 0.8f);
			return false;
		}
	}
	bAttacking = true;
	PerformAttack(Target);
	return true;
}

void AGDDEnemyCharacter::PerformAttack(AActor* Target)
{
	UE_LOG(LogGDD, Log, TEXT("%s is attacking"), *GetName());
	bBusy = true;
	CurrentTarget = Target;
	FaceTarget(Target, 0.f);
	GetCharacterMovement()->StopMovementImmediately();

	float Duration = 0.f;
	if (AttackMoves.Num() > 0)
	{
		const FGDDAttackSegment& Move = AttackMoves[FMath::RandRange(0, AttackMoves.Num() - 1)];
		TArray<float> HitDelays;
		Duration = PlaySegment(Move, AttackPlayRate, &HitDelays);
		const float Damage = AttackDamage * Move.DamageMultiplier;
		const float Range = AttackRange * 1.25f * Move.RangeMultiplier;
		for (const float Delay : HitDelays)
		{
			Schedule(FMath::Max(0.f, Delay - 0.14f), [this]()
			{
				GDDAssets::PlaySFX(this, TEXT("SFX_Swing"), GetActorLocation(), 0.8f);
			});
			Schedule(Delay, [this, Damage, Range]()
			{
				DealMeleeDamage(CurrentTarget.Get(), Damage, Range);
			});
		}
	}
	else
	{
		UAnimSequenceBase* Anim = PickRandom(AttackAnims);
		Duration = PlayOneShot(Anim, AttackPlayRate);
		Schedule(Duration * AttackHitFraction, [this]()
		{
			DealMeleeDamage(CurrentTarget.Get(), AttackDamage, AttackRange * 1.25f);
		});
	}
	Schedule(Duration, [this]()
	{
		bBusy = false;
		bAttacking = false;
		NextAttackTime = GetWorld()->GetTimeSeconds() + AttackCooldown * FMath::FRandRange(0.8f, 1.2f);
	});
}

bool AGDDEnemyCharacter::DealMeleeDamage(AActor* Target, float Damage, float Range, float MinFacingDot)
{
	if (!Target || bDead)
	{
		return false;
	}
	FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const float VerticalGap = FMath::Abs(ToTarget.Z);
	ToTarget.Z = 0.f;
	if (ToTarget.Size() > Range || VerticalGap > 250.f)
	{
		return false;
	}
	if (MinFacingDot > -1.f && FVector::DotProduct(GetActorForwardVector(), ToTarget.GetSafeNormal()) < MinFacingDot)
	{
		return false;
	}
	UGameplayStatics::ApplyDamage(Target, Damage, GetController(), this, UDamageType::StaticClass());
	UE_LOG(LogGDD, Log, TEXT("%s -> %s damage %.0f"), *GetName(), *Target->GetName(), Damage);
	const FVector HitLoc = Target->GetActorLocation() + FVector(0, 0, 30) - ToTarget.GetSafeNormal() * 30.f;
	GDDFX::HitSpark(GetWorld(), HitLoc, HitFXColor);
	GDDAssets::PlaySFX(this, TEXT("SFX_Hit"), HitLoc, 0.9f);
	return true;
}

float AGDDEnemyCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	// Shield: blocks part of the hits coming from the front
	bool bBlocked = false;
	if (FrontalBlockFraction > 0.f && DamageCauser)
	{
		const FVector ToCauser = (DamageCauser->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(GetActorForwardVector(), ToCauser) > 0.5f)
		{
			DamageAmount *= (1.f - FrontalBlockFraction);
			bBlocked = true;
		}
	}
	const FVector Chest = GetActorLocation() + FVector(0, 0, 30);
	if (bBlocked)
	{
		GDDAssets::PlaySFX(this, TEXT("SFX_Clang"), Chest, 0.8f);
		GDDFX::HitSpark(GetWorld(), Chest + GetActorForwardVector() * 40.f, FLinearColor(1.f, 0.85f, 0.4f));
	}
	else
	{
		GDDFX::HitSpark(GetWorld(), Chest, FLinearColor(1.f, 0.2f, 0.1f));
		GDDAssets::PlaySFX(this, TEXT("SFX_ArmorHit"), Chest, 0.85f);
		if (FMath::FRand() < 0.45f)
		{
			GDDAssets::PlaySFX(this, TEXT("SFX_Hurt"), Chest, 0.6f, 1.f, 0.15f);
		}
	}

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	EnemyHealth = FMath::Clamp(EnemyHealth - DamageAmount, 0.f, EnemyMaxHealth);

	if (EnemyHealth <= 0.f)
	{
		Die(EventInstigator);
		return DamageAmount;
	}

	if (bInterruptedByHits || !bBusy)
	{
		if (UAnimSequenceBase* Hit = PickRandom(HitAnims))
		{
			GetWorldTimerManager().ClearAllTimersForObject(this);
			bBusy = true;
			bAttacking = false;
			const float Dur = PlayOneShot(Hit, 1.2f);
			Schedule(Dur, [this]() { bBusy = false; });
			NextAttackTime = FMath::Max(NextAttackTime, GetWorld()->GetTimeSeconds() + Dur + 0.3f);
		}
	}
	return Applied > 0.f ? Applied : DamageAmount;
}

void AGDDEnemyCharacter::Die(AController* Killer)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	bBusy = true;
	DeathTime = GetWorld()->GetTimeSeconds();
	UE_LOG(LogGDD, Log, TEXT("%s died"), *GetName());
	GDDAssets::PlaySFX(this, TEXT("SFX_EnemyDeath"), GetActorLocation(), 1.f);
	GDDFX::Shockwave(GetWorld(), GDDFX::GroundAt(GetWorld(), GetActorLocation(), this), 160.f, FLinearColor(0.6f, 0.5f, 0.4f), 0.5f, 2.f);
	GetWorldTimerManager().ClearAllTimersForObject(this);

	Tags.Remove(TEXT("Enemy"));

	if (AController* C = GetController())
	{
		C->StopMovement();
		if (AAIController* AIC = Cast<AAIController>(C))
		{
			if (UBrainComponent* Brain = AIC->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("Dead"));
			}
		}
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (UAnimSequenceBase* Death = PickRandom(DeathAnims))
	{
		PlayOneShot(Death, 1.f);
	}
	SetLifeSpan(CorpseLifeSpan);

	OnEnemyDied.Broadcast(this);
	DetachFromControllerPendingDestroy();
}
