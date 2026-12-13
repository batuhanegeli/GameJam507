#pragma once

#include "CoreMinimal.h"
#include "GDDEnemyCharacter.h"
#include "GDDBossCharacter.generated.h"

class UPointLightComponent;
class UNiagaraComponent;
class UAudioComponent;
class AGDDFXActor;

UENUM(BlueprintType)
enum class EGDDBossAttack : uint8
{
	HeavySlash     UMETA(DisplayName = "Heavy Slash"),
	TripleCombo    UMETA(DisplayName = "Triple Combo"),
	ChargeDash     UMETA(DisplayName = "Hucum"),
	LeapSlam       UMETA(DisplayName = "Leap Slam"),
	Whirlwind      UMETA(DisplayName = "Whirlwind"),
	DarkWave       UMETA(DisplayName = "Dark Wave"),
	ShadowStrike   UMETA(DisplayName = "Shadow Strike"),
	Eruption       UMETA(DisplayName = "Eruption"),
	ShieldBash     UMETA(DisplayName = "Shield Bash"),
	RuinLine       UMETA(DisplayName = "Ruin Line"),
	MAX            UMETA(Hidden)
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGDDBossAttackSignature, EGDDBossAttack, Attack);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGDDBossPhaseSignature);

/**
 * ABI (final boss). Intro sequence, 10 attacks, cinematic rage phase at 50% health.
 * Picks an attack based on distance:
 *   close  (<420)  : Heavy Slash, Triple Combo, Whirlwind, Shield Bash
 *   mid    (<1300) : Charge, Leap Slam, Shadow Strike, Dark Wave, Ruin Line
 *   far            : Dark Wave, Leap Slam, Charge, Ruin Line, Shadow Strike
 *   below 75% health: Eruption (more often in phase 2)
 */
UCLASS(Blueprintable)
class GDD_API AGDDBossCharacter : public AGDDEnemyCharacter
{
	GENERATED_BODY()

public:
	AGDDBossCharacter();

	/** Boss move segments: single swing 1/2/3 and the full combo (from the SKEL_Enemy L3 attack animation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FGDDAttackSegment SegSwing1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FGDDAttackSegment SegSwing2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FGDDAttackSegment SegSwing3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FGDDAttackSegment SegCombo;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FText BossDisplayName = FText::FromString(TEXT("ABI"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FText BossTitle = FText::FromString(TEXT("Lord of the Castle"));

	/** The intro sequence starts when the player comes within this distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	float IntroRange = 2600.f;

	/** Delay between attacks (shorter in phase 2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	float TimeBetweenAttacks = 1.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	float Phase2HealthFraction = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	float Phase2DamageMultiplier = 1.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FLinearColor Phase1Color = FLinearColor(1.f, 0.45f, 0.08f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	FLinearColor Phase2Color = FLinearColor(0.95f, 0.04f, 0.18f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Boss")
	TArray<EGDDBossAttack> DisabledAttacks;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Boss")
	TObjectPtr<UPointLightComponent> AuraLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Boss")
	TObjectPtr<UPointLightComponent> WeaponLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GDD|Boss")
	TObjectPtr<UNiagaraComponent> AuraSmoke;

	UPROPERTY(BlueprintAssignable, Category = "GDD|Boss")
	FGDDBossAttackSignature OnBossAttack;

	UPROPERTY(BlueprintAssignable, Category = "GDD|Boss")
	FGDDBossPhaseSignature OnPhase2;

	UFUNCTION(BlueprintPure, Category = "GDD|Boss")
	bool IsInPhase2() const { return bPhase2; }

	/** True once the player has triggered the intro (the fight has started). */
	UFUNCTION(BlueprintPure, Category = "GDD|Boss")
	bool HasFightStarted() const { return bIntroDone; }

	/** Debug/test: perform a specific attack immediately. */
	UFUNCTION(BlueprintCallable, Category = "GDD|Boss")
	void ForceAttack(EGDDBossAttack Attack);

	virtual bool TryAttack(AActor* Target) override { return false; } // the boss makes its own decisions
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Die(AController* Killer) override;
	virtual void PerformAttack(AActor* Target) override {}
	virtual bool IgnoresAttackerLimit() const override { return true; }

	// --- Flow
	void StartIntro();
	void EnterPhase2();
	EGDDBossAttack ChooseAttack(float Distance);
	void StartAttack(EGDDBossAttack Attack);
	void FinishAttack(float ExtraRecovery = 0.f);
	void CancelAttackState();

	// --- Attacks
	void Attack_HeavySlash();
	void Attack_TripleCombo();
	void Attack_ChargeDash();
	void Attack_LeapSlam();
	void Attack_Whirlwind();
	void Attack_DarkWave();
	void Attack_ShadowStrike();
	void Attack_Eruption();
	void Attack_ShieldBash();
	void Attack_RuinLine();
	void EndCharge();

	// --- Helpers
	float Swing(const FGDDAttackSegment& Seg, float RateMul, TFunction<void(int32)> OnHit);
	float HitDelayOf(const FGDDAttackSegment& Seg, float RateMul) const;
	void FreezePose(const FGDDAttackSegment& Seg, float Time);
	float ResumeFrom(const FGDDAttackSegment& Seg, float Time, float RateMul);
	bool AreaDamage(const FVector& Center, float Radius, float Damage, float Knockback = 0.f);
	void Impact(const FVector& GroundLoc, float Radius, float Damage, float Knockback, bool bBig);
	void KnockPlayer(const FVector& From, float Horizontal, float Up);
	void SetWeaponCharge(float Target) { WeaponChargeTarget = Target; }
	void ShowBody(bool bShow);
	APawn* Player() const;
	FVector Ground(const FVector& At) const;
	FLinearColor FXColor() const { return bPhase2 ? Phase2Color : Phase1Color; }
	float Dmg(float Base) const { return Base * (bPhase2 ? Phase2DamageMultiplier : 1.f); }
	float Speed() const { return bPhase2 ? 1.2f : 1.f; }
	void UpdateHUD();

	bool bIntroDone = false;
	bool bPhase2 = false;
	bool bInvulnerable = false;
	EGDDBossAttack LastAttack = EGDDBossAttack::MAX;
	EGDDBossAttack PrevAttack = EGDDBossAttack::MAX;

	bool bCharging = false;
	bool bChargeHit = false;
	FVector ChargeDir = FVector::ZeroVector;
	float ChargeStart = 0.f;
	float TrailTimer = 0.f;

	bool bSpinning = false;
	bool bLeaping = false;
	bool bAreaHitThisAttack = false;

	float WeaponCharge = 0.f;
	float WeaponChargeTarget = 0.f;
	float BaseChaseSpeed = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<AGDDFXActor> SpinRing;
};
