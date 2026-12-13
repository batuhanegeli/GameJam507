#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GDDEnemyCharacter.generated.h"

class UStaticMeshComponent;
class UAnimSequenceBase;
class UStaticMesh;

/** The section of an attack animation to play and its hit moments. */
USTRUCT(BlueprintType)
struct FGDDAttackSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	TObjectPtr<UAnimSequenceBase> Anim;

	/** Start time of the animation (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float StartTime = 0.f;

	/** End time in seconds (0 = end of animation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float EndTime = 0.f;

	/** Animation times (seconds) at which damage is applied (each one is a separate hit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	TArray<float> HitTimes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float PlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float DamageMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD")
	float RangeMultiplier = 1.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGDDEnemyDiedSignature, class AGDDEnemyCharacter*, Enemy);

/**
 * C++ base for all enemies.
 * - Chases the player; when in range, plays an attack animation and deals damage at the animation's hit moment.
 * - Attaches weapons (sword / spear / shield) to the hand bones.
 * - Plays a hit animation when damaged and a death animation when killed.
 * Does not require an Animation Blueprint (single-animation mode with the state machine in C++).
 */
UCLASS(Blueprintable)
class GDD_API AGDDEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AGDDEnemyCharacter();

	// ---------- Weapons ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Weapons")
	TObjectPtr<UStaticMeshComponent> WeaponRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Weapons")
	TObjectPtr<UStaticMeshComponent> WeaponLeft;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	TObjectPtr<UStaticMesh> RightHandWeaponMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	TObjectPtr<UStaticMesh> LeftHandWeaponMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	FName RightHandSocket = TEXT("hand_r");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	FName LeftHandSocket = TEXT("hand_l");

	/** Weapon location/rotation/scale relative to the hand bone. Adjust here if the weapon looks wrong in the editor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	FTransform RightWeaponOffset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Weapons")
	FTransform LeftWeaponOffset;

	// ---------- Animations ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TObjectPtr<UAnimSequenceBase> IdleAnim;

	/** Plays while walking/running. Idle is used if empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TObjectPtr<UAnimSequenceBase> MoveAnim;

	/** Attack animations; one is picked at random for each attack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TArray<TObjectPtr<UAnimSequenceBase>> AttackAnims;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TArray<TObjectPtr<UAnimSequenceBase>> HitAnims;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TArray<TObjectPtr<UAnimSequenceBase>> DeathAnims;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	float AttackPlayRate = 1.0f;

	/** Natural speed of the run animation (cm/s). Animation rate is scaled to the character's speed (prevents sliding). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	float MoveAnimReferenceSpeed = 380.f;

	/** Hit spark / effect color */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|FX")
	FLinearColor HitFXColor = FLinearColor(1.f, 0.55f, 0.2f);

	/** Attack moves (animation section + hit moments). If set, these are used instead of AttackAnims. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Animation")
	TArray<FGDDAttackSegment> AttackMoves;

	// ---------- Combat ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float EnemyMaxHealth = 100.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "GDD|Combat")
	float EnemyHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float AttackDamage = 10.f;

	/** Attacks when within this distance (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float AttackRange = 170.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float AttackCooldown = 1.5f;

	/** Fraction of the attack animation at which damage is applied (0-1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float AttackHitFraction = 0.45f;

	/** Distance at which the player is noticed (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float SightRange = 3000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float ChaseSpeed = 380.f;

	/** Is the attack interrupted when taking damage? (Can be false for shielded enemies/boss) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	bool bInterruptedByHits = true;

	/** This fraction of damage is blocked by the shield (0 = no shield). Only applies to hits from the front. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float FrontalBlockFraction = 0.f;

	/** Maximum number of regular enemies that can attack at once (0 = unlimited). The boss ignores this limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	int32 MaxSimultaneousAttackers = 2;

	/** Seconds after death before the corpse is removed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	float CorpseLifeSpan = 6.f;

	/** Should the Level Director count this enemy as "must be killed"? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	bool bCountsForLevelProgress = true;

	/** Disables the BeginPlay/AnyDamage/Tick graphs of legacy Blueprints reparented to this class
	 *  (so the old chase/damage logic doesn't conflict with this system). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Combat")
	bool bDisableLegacyBlueprintEvents = true;

	UPROPERTY(BlueprintAssignable, Category = "GDD|Combat")
	FGDDEnemyDiedSignature OnEnemyDied;

	UFUNCTION(BlueprintPure, Category = "GDD|Combat")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category = "GDD|Combat")
	bool IsBusy() const { return bBusy; }

	UFUNCTION(BlueprintPure, Category = "GDD|Combat")
	float GetHealthPercent() const { return EnemyMaxHealth > 0.f ? EnemyHealth / EnemyMaxHealth : 0.f; }

	/** Called by the AI: attacks if in range and not on cooldown. */
	virtual bool TryAttack(AActor* Target);

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ProcessEvent(UFunction* Function, void* Parms) override;
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void Die(AController* Killer);
	virtual void PerformAttack(AActor* Target);

	/** Deals damage if the player (or Target) is within range + angle. */
	bool DealMeleeDamage(AActor* Target, float Damage, float Range, float MinFacingDot = 0.2f);

	/** Plays an animation "one-shot", returns its duration (seconds). */
	float PlayOneShot(UAnimSequenceBase* Anim, float PlayRate = 1.f);
	void PlayLooping(UAnimSequenceBase* Anim);

	/** Plays the segment, returns its duration. OutHitDelays: hit times in seconds from the start. */
	float PlaySegment(const FGDDAttackSegment& Segment, float RateMultiplier, TArray<float>* OutHitDelays = nullptr);
	void UpdateLocomotionAnim();
	void FaceTarget(AActor* Target, float DeltaSeconds, float InterpSpeed = 10.f);
	void ApplyWeapons();

	/** Timer helper: runs Fn after Delay seconds (cancelled on death). */
	void Schedule(float Delay, TFunction<void()>&& Fn);

	UAnimSequenceBase* PickRandom(const TArray<TObjectPtr<UAnimSequenceBase>>& Anims) const;

	AActor* GetPlayerTarget() const;

	bool bDead = false;
	bool bBusy = false;
	bool bAttacking = false;
	/** While true, doesn't turn toward the target even when busy (committed attacks). */
	bool bFacingLocked = false;
	float DeathTime = 0.f;
	virtual bool IgnoresAttackerLimit() const { return false; }
	float NextAttackTime = 0.f;
	float OneShotEndTime = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> CurrentLoopAnim;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> CurrentTarget;
};
