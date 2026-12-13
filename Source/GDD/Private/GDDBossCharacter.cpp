#include "GDDBossCharacter.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "GDDBossFX.h"
#include "GDDFX.h"
#include "GDDAssets.h"
#include "GDDHUDSubsystem.h"
#include "GDDLog.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "NiagaraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Animation/AnimSingleNodeInstance.h"

AGDDBossCharacter::AGDDBossCharacter()
{
	EnemyMaxHealth = 1000.f;
	AttackDamage = 20.f;
	AttackRange = 260.f;
	SightRange = 2600.f;
	ChaseSpeed = 330.f;
	bInterruptedByHits = false;
	CorpseLifeSpan = 0.f;
	FrontalBlockFraction = 0.25f;
	HitFXColor = FLinearColor(1.f, 0.45f, 0.1f);

	AuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GDD_AuraLight"));
	AuraLight->SetupAttachment(GetRootComponent());
	AuraLight->SetRelativeLocation(FVector(0, 0, 40));
	AuraLight->SetIntensity(2500.f);
	AuraLight->SetAttenuationRadius(450.f);
	AuraLight->SetCastShadows(false);

	WeaponLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GDD_WeaponLight"));
	WeaponLight->SetupAttachment(WeaponRight);
	WeaponLight->SetRelativeLocation(FVector(0, 0, 30)); // middle of the sword blade
	WeaponLight->SetIntensity(0.f);
	WeaponLight->SetAttenuationRadius(320.f);
	WeaponLight->SetCastShadows(false);

	AuraSmoke = CreateDefaultSubobject<UNiagaraComponent>(TEXT("GDD_AuraSmoke"));
	AuraSmoke->SetupAttachment(GetRootComponent());
	AuraSmoke->SetRelativeLocation(FVector(0, 0, -80));
	AuraSmoke->bAutoActivate = false;
}

void AGDDBossCharacter::BeginPlay()
{
	Super::BeginPlay();
	BaseChaseSpeed = ChaseSpeed;
	SightRange = IntroRange;
	AuraLight->SetLightColor(Phase1Color);
	WeaponLight->SetLightColor(Phase1Color);
	// No aura smoke: NS_SwordDarkSmoke (the player's sword effect) left white balls bursting from the ground
	AuraSmoke->SetAsset(nullptr);
}

void AGDDBossCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SpinRing) { SpinRing->Stop(0.1f); }
	Super::EndPlay(EndPlayReason);
}

APawn* AGDDBossCharacter::Player() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

FVector AGDDBossCharacter::Ground(const FVector& At) const
{
	return GDDFX::GroundAt(GetWorld(), At, this);
}

void AGDDBossCharacter::UpdateHUD()
{
	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->SetBossHealth(GetHealthPercent(), bPhase2);
	}
}

// =====================================================================================
// Animation helpers
// =====================================================================================

float AGDDBossCharacter::Swing(const FGDDAttackSegment& Seg, float RateMul, TFunction<void(int32)> OnHit)
{
	FGDDAttackSegment Use = Seg;
	if (!Use.Anim && AttackAnims.Num() > 0) { Use.Anim = AttackAnims[0]; }
	TArray<float> HitDelays;
	const float Dur = PlaySegment(Use, RateMul * Speed(), &HitDelays);
	if (OnHit)
	{
		for (int32 i = 0; i < HitDelays.Num(); ++i)
		{
			Schedule(FMath::Max(0.f, HitDelays[i] - 0.15f), [this]()
			{
				GDDAssets::PlaySFX(this, TEXT("SFX_HeavySwing"), GetActorLocation(), 0.9f, bPhase2 ? 0.9f : 1.f);
			});
			Schedule(HitDelays[i], [OnHit, i]() { OnHit(i); });
		}
	}
	return Dur;
}

float AGDDBossCharacter::HitDelayOf(const FGDDAttackSegment& Seg, float RateMul) const
{
	const float Rate = FMath::Max(Seg.PlayRate * RateMul * Speed(), 0.05f);
	return Seg.HitTimes.Num() > 0 ? FMath::Max(0.f, Seg.HitTimes[0] - Seg.StartTime) / Rate : 0.4f;
}

void AGDDBossCharacter::FreezePose(const FGDDAttackSegment& Seg, float Time)
{
	UAnimSequenceBase* Anim = Seg.Anim ? Seg.Anim.Get() : (AttackAnims.Num() > 0 ? AttackAnims[0].Get() : nullptr);
	if (!Anim || !GetMesh()) { return; }
	GetMesh()->PlayAnimation(Anim, false);
	GetMesh()->SetPosition(FMath::Clamp(Time, 0.f, Anim->GetPlayLength()), false);
	GetMesh()->SetPlayRate(0.f);
	CurrentLoopAnim = nullptr;
	OneShotEndTime = GetWorld()->GetTimeSeconds() + 1000.f; // FinishAttack releases it
}

float AGDDBossCharacter::ResumeFrom(const FGDDAttackSegment& Seg, float Time, float RateMul)
{
	FGDDAttackSegment Use = Seg;
	if (!Use.Anim && AttackAnims.Num() > 0) { Use.Anim = AttackAnims[0]; }
	Use.StartTime = Time;
	Use.HitTimes.Reset();
	return PlaySegment(Use, RateMul * Speed(), nullptr);
}

void AGDDBossCharacter::ShowBody(bool bShow)
{
	GetMesh()->SetHiddenInGame(!bShow, true);
	AuraLight->SetVisibility(bShow);
	GetCapsuleComponent()->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

// =====================================================================================
// Damage helpers
// =====================================================================================

void AGDDBossCharacter::KnockPlayer(const FVector& From, float Horizontal, float Up)
{
	if (ACharacter* PC = Cast<ACharacter>(Player()))
	{
		FVector Dir = (PC->GetActorLocation() - From).GetSafeNormal2D();
		if (Dir.IsNearlyZero()) { Dir = GetActorForwardVector(); }
		PC->LaunchCharacter(Dir * Horizontal + FVector(0, 0, Up), true, true);
	}
}

bool AGDDBossCharacter::AreaDamage(const FVector& Center, float Radius, float Damage, float Knockback)
{
	APawn* P = Player();
	if (!P) { return false; }
	if (FVector::Dist2D(P->GetActorLocation(), Center) <= Radius && FMath::Abs(P->GetActorLocation().Z - Center.Z) < 400.f)
	{
		UGameplayStatics::ApplyDamage(P, Damage, GetController(), this, UDamageType::StaticClass());
		GDDFX::HitSpark(GetWorld(), P->GetActorLocation() + FVector(0, 0, 30), FXColor());
		GDDAssets::PlaySFX(this, TEXT("SFX_Hit"), P->GetActorLocation(), 1.f, 0.8f);
		if (Knockback > 0.f)
		{
			KnockPlayer(Center, Knockback, Knockback * 0.45f);
		}
		return true;
	}
	return false;
}

void AGDDBossCharacter::Impact(const FVector& GroundLoc, float Radius, float Damage, float Knockback, bool bBig)
{
	AreaDamage(GroundLoc, Radius, Damage, Knockback);
	const FLinearColor C = FXColor();
	GDDFX::Shockwave(GetWorld(), GroundLoc, Radius * 1.25f, C, 0.55f, 9.f);
	GDDFX::Burst(GetWorld(), GroundLoc + FVector(0, 0, 40), Radius * 0.6f, C, 0.35f, 30000.f);
	if (bBig)
	{
		Schedule(0.12f, [this, GroundLoc, Radius, C]()
		{
			GDDFX::Shockwave(GetWorld(), GroundLoc, Radius * 2.f, C * 0.8f, 0.8f, 5.f);
		});
		GDDFX::Spikes(GetWorld(), GroundLoc, Radius * 0.9f, 10, C);
	}
	GDDAssets::PlaySFX(this, TEXT("SFX_Impact"), GroundLoc, bBig ? 1.2f : 0.9f, bBig ? 0.85f : 1.f);
	GDDAssets::Shake(this, GroundLoc, bBig ? 1.5f : 1.f, 400.f, bBig ? 3000.f : 1800.f);
}

// =====================================================================================
// Flow: intro, decision, phase 2
// =====================================================================================

void AGDDBossCharacter::StartIntro()
{
	bIntroDone = true;
	bBusy = true;
	CurrentTarget = Player();
	FaceTarget(CurrentTarget.Get(), 0.f);
	GetCharacterMovement()->StopMovementImmediately();

	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->ShowBanner(BossDisplayName, BossTitle, 4.f, FLinearColor(1.f, 0.55f, 0.15f), false);
		HUD->ShowBossBar(BossDisplayName);
		HUD->SetObjective(FText::FromString(TEXT("Defeat Abi!")));
	}
	// Fight music: UGDDCombatMusicSubsystem (MUS_Combat_Boss) starts when HasFightStarted() turns true

	// Roar: sword raised into the air, shockwave
	FreezePose(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.2f : 2.7f);
	SetWeaponCharge(1.f);
	Schedule(0.35f, [this]()
	{
		GDDAssets::PlaySFX(this, TEXT("SFX_Roar"), GetActorLocation(), 1.3f, 0.9f, 0.f);
		const FVector G = Ground(GetActorLocation());
		GDDFX::Shockwave(GetWorld(), G, 700.f, FXColor(), 1.0f, 6.f);
		GDDFX::Pillar(GetWorld(), G, 160.f, 1200.f, FXColor(), 0.9f);
		GDDAssets::Shake(this, G, 1.f, 500.f, 3500.f);
	});
	Schedule(2.2f, [this]()
	{
		SetWeaponCharge(0.f);
		FinishAttack(-0.8f);
	});
}

void AGDDBossCharacter::EnterPhase2()
{
	bPhase2 = true;
	bInvulnerable = true;
	GetWorldTimerManager().ClearAllTimersForObject(this);
	CancelAttackState();
	bBusy = true;
	GetCharacterMovement()->StopMovementImmediately();
	ChaseSpeed = BaseChaseSpeed * 1.25f;
	OnPhase2.Broadcast();
	UE_LOG(LogGDD, Log, TEXT("ABI PHASE 2"));

	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->ShowBanner(FText::FromString(TEXT("ABI IS ENRAGED!")), FText::FromString(TEXT("Faster... stronger...")), 3.5f, FLinearColor(1.f, 0.15f, 0.1f), false);
	}

	FreezePose(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.2f : 2.7f);
	SetWeaponCharge(1.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 1.f, 0.7f, 0.f);
	GDDFX::Telegraph(GetWorld(), Ground(GetActorLocation()), 600.f, Phase2Color, 1.2f);

	Schedule(1.2f, [this]()
	{
		GDDAssets::PlaySFX(this, TEXT("SFX_Roar"), GetActorLocation(), 1.4f, 0.75f, 0.f);
		const FVector G = Ground(GetActorLocation());
		Impact(G, 600.f, 12.f, 1300.f, true);
		GDDFX::Pillar(GetWorld(), G, 260.f, 2200.f, Phase2Color, 1.2f);
		AuraLight->SetLightColor(Phase2Color);
		AuraLight->SetIntensity(3500.f);
		AuraLight->SetAttenuationRadius(700.f);
		WeaponLight->SetLightColor(Phase2Color);
		if (AuraSmoke->GetAsset()) { AuraSmoke->Activate(true); }
	});
	Schedule(2.4f, [this]()
	{
		bInvulnerable = false;
		SetWeaponCharge(0.f);
		FinishAttack(-0.5f);
	});
	UpdateHUD();
}

EGDDBossAttack AGDDBossCharacter::ChooseAttack(float Distance)
{
	TArray<EGDDBossAttack> Pool;
	auto Add = [&](EGDDBossAttack A, int32 Weight)
	{
		if (DisabledAttacks.Contains(A)) { return; }
		if (A == LastAttack) { Weight -= 3; }
		else if (A == PrevAttack) { Weight -= 1; }
		for (int32 i = 0; i < Weight; ++i) { Pool.Add(A); }
	};

	if (Distance < 420.f)
	{
		Add(EGDDBossAttack::HeavySlash, 4);
		Add(EGDDBossAttack::TripleCombo, 4);
		Add(EGDDBossAttack::Whirlwind, 2);
		Add(EGDDBossAttack::ShieldBash, 3);
	}
	else if (Distance < 1300.f)
	{
		Add(EGDDBossAttack::ChargeDash, 3);
		Add(EGDDBossAttack::LeapSlam, 3);
		Add(EGDDBossAttack::ShadowStrike, 2);
		Add(EGDDBossAttack::DarkWave, 3);
		Add(EGDDBossAttack::RuinLine, 2);
	}
	else
	{
		Add(EGDDBossAttack::DarkWave, 4);
		Add(EGDDBossAttack::LeapSlam, 3);
		Add(EGDDBossAttack::ChargeDash, 2);
		Add(EGDDBossAttack::RuinLine, 3);
		Add(EGDDBossAttack::ShadowStrike, 2);
	}
	if (GetHealthPercent() < 0.75f)
	{
		Add(EGDDBossAttack::Eruption, bPhase2 ? 4 : 2);
	}
	if (Pool.Num() == 0)
	{
		return Distance < 420.f ? EGDDBossAttack::HeavySlash : EGDDBossAttack::DarkWave;
	}
	return Pool[FMath::RandRange(0, Pool.Num() - 1)];
}

void AGDDBossCharacter::ForceAttack(EGDDBossAttack Attack)
{
	if (!bDead && !bBusy)
	{
		StartAttack(Attack);
	}
}

void AGDDBossCharacter::StartAttack(EGDDBossAttack Attack)
{
	APawn* P = Player();
	bBusy = true;
	bAttacking = true;
	bFacingLocked = false;
	bAreaHitThisAttack = false;
	CurrentTarget = P;
	PrevAttack = LastAttack;
	LastAttack = Attack;
	GetCharacterMovement()->StopMovementImmediately();
	FaceTarget(P, 0.f);
	OnBossAttack.Broadcast(Attack);
	UE_LOG(LogGDD, Log, TEXT("ABI attack: %s (distance %.0f, health %.0f%%)"), *StaticEnum<EGDDBossAttack>()->GetDisplayNameTextByValue(static_cast<int64>(Attack)).ToString(),
		P ? FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) : -1.f, GetHealthPercent() * 100.f);

	switch (Attack)
	{
	case EGDDBossAttack::HeavySlash:   Attack_HeavySlash(); break;
	case EGDDBossAttack::TripleCombo:  Attack_TripleCombo(); break;
	case EGDDBossAttack::ChargeDash:   Attack_ChargeDash(); break;
	case EGDDBossAttack::LeapSlam:     Attack_LeapSlam(); break;
	case EGDDBossAttack::Whirlwind:    Attack_Whirlwind(); break;
	case EGDDBossAttack::DarkWave:     Attack_DarkWave(); break;
	case EGDDBossAttack::ShadowStrike: Attack_ShadowStrike(); break;
	case EGDDBossAttack::Eruption:     Attack_Eruption(); break;
	case EGDDBossAttack::ShieldBash:   Attack_ShieldBash(); break;
	case EGDDBossAttack::RuinLine:     Attack_RuinLine(); break;
	default:                           FinishAttack(); break;
	}
}

void AGDDBossCharacter::CancelAttackState()
{
	bCharging = false;
	bSpinning = false;
	bLeaping = false;
	bFacingLocked = false;
	if (SpinRing) { SpinRing->Stop(0.15f); SpinRing = nullptr; }
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
	if (GetMesh()->bHiddenInGame) { ShowBody(true); }
	SetWeaponCharge(0.f);
}

void AGDDBossCharacter::FinishAttack(float ExtraRecovery)
{
	CancelAttackState();
	bBusy = false;
	bAttacking = false;
	OneShotEndTime = 0.f; // release the frozen pose, return to walk/idle
	const float Wait = FMath::Max(0.2f, (TimeBetweenAttacks + ExtraRecovery) * (bPhase2 ? 0.65f : 1.f));
	NextAttackTime = GetWorld()->GetTimeSeconds() + Wait;
}

// =====================================================================================
// Tick
// =====================================================================================

void AGDDBossCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) { return; }

	// Sword glow
	WeaponCharge = FMath::FInterpTo(WeaponCharge, WeaponChargeTarget, DeltaSeconds, 6.f);
	WeaponLight->SetIntensity(WeaponCharge * (bPhase2 ? 6000.f : 4500.f) * (0.85f + 0.15f * FMath::Sin(GetGameTimeSinceCreation() * 20.f)));
	AuraLight->SetIntensity((bPhase2 ? 3500.f : 1200.f) * (0.8f + 0.2f * FMath::Sin(GetGameTimeSinceCreation() * 3.f)));

	APawn* P = Player();
	if (!P) { return; }
	const float Dist = FVector::Dist2D(P->GetActorLocation(), GetActorLocation());

	if (!bIntroDone)
	{
		if (Dist <= IntroRange) { StartIntro(); }
		return;
	}

	// --- Charge movement
	if (bCharging)
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - ChargeStart;
		FVector V = ChargeDir * 2100.f * Speed();
		V.Z = GetCharacterMovement()->Velocity.Z;
		GetCharacterMovement()->Velocity = V;
		TrailTimer -= DeltaSeconds;
		if (TrailTimer <= 0.f)
		{
			TrailTimer = 0.045f;
			GDDFX::Burst(GetWorld(), GetActorLocation(), 90.f, FXColor(), 0.3f, 0.f);
		}
		if (!bChargeHit && Dist < 190.f)
		{
			bChargeHit = true;
			UGameplayStatics::ApplyDamage(P, Dmg(25.f), GetController(), this, UDamageType::StaticClass());
			KnockPlayer(GetActorLocation(), 1200.f, 450.f);
			GDDFX::HitSpark(GetWorld(), P->GetActorLocation(), FXColor());
			GDDAssets::PlaySFX(this, TEXT("SFX_Hit"), P->GetActorLocation(), 1.2f, 0.7f);
			GDDAssets::Shake(this, GetActorLocation(), 1.f);
		}
		// End early if it hit a wall
		if (Elapsed > 0.15f && GetVelocity().Size2D() < 400.f)
		{
			Impact(Ground(GetActorLocation() + ChargeDir * 80.f), 220.f, Dmg(10.f), 500.f, false);
			EndCharge();
		}
	}

	// --- Leap trail
	if (bLeaping)
	{
		TrailTimer -= DeltaSeconds;
		if (TrailTimer <= 0.f)
		{
			TrailTimer = 0.05f;
			GDDFX::Burst(GetWorld(), GetActorLocation(), 110.f, FXColor(), 0.35f, 0.f);
		}
	}

	// --- Whirlwind
	if (bSpinning)
	{
		AddActorWorldRotation(FRotator(0.f, 1100.f * Speed() * DeltaSeconds, 0.f));
		AddMovementInput((P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 1.f);
	}

	// --- Decision
	if (!bBusy && GetWorld()->GetTimeSeconds() >= NextAttackTime)
	{
		// At mid range it sometimes just walks forward to apply pressure
		if (Dist > 420.f && Dist < 800.f && FMath::FRand() < 0.45f)
		{
			NextAttackTime = GetWorld()->GetTimeSeconds() + 0.6f;
		}
		else
		{
			StartAttack(ChooseAttack(Dist));
		}
	}
}

// =====================================================================================
// Attacks
// =====================================================================================

// 1) Heavy Slash: an arc-shaped area in front fills up, the sword comes down -> shockwave.
void AGDDBossCharacter::Attack_HeavySlash()
{
	bFacingLocked = true;
	const float Rate = 0.62f;
	const float HitDelay = HitDelayOf(SegSwing3, Rate);
	const FVector Fwd = GetActorForwardVector();
	const FVector Origin = Ground(GetActorLocation());
	GDDFX::TelegraphArc(GetWorld(), Origin, GetActorRotation().Yaw, 360.f, 1.7f, FXColor(), HitDelay);
	SetWeaponCharge(1.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 0.6f, 1.3f);

	const float Dur = Swing(SegSwing3, Rate, [this, Fwd](int32)
	{
		const FVector HitPos = Ground(GetActorLocation() + Fwd * 200.f);
		Impact(HitPos, 250.f, Dmg(32.f), 750.f, false);
		GDDFX::SlashArc(GetWorld(), GetActorLocation() + Fwd * 110.f + FVector(0, 0, 40), FRotator(0.f, GetActorRotation().Yaw, 90.f), 230.f, FXColor(), 0.3f);
		SetWeaponCharge(0.f);
	});
	Schedule(Dur, [this]() { FinishAttack(0.3f); });
}

// 2) Triple Combo: lunges forward on each swing, sword trails, the last swing hits the ground.
void AGDDBossCharacter::Attack_TripleCombo()
{
	SetWeaponCharge(0.6f);
	const float Dur = Swing(SegCombo, 1.15f, [this](int32 Index)
	{
		FaceTarget(CurrentTarget.Get(), 0.f);
		const FVector Fwd = GetActorForwardVector();
		LaunchCharacter(Fwd * 620.f, true, false);
		const float Roll = Index == 0 ? 35.f : (Index == 1 ? -35.f : 90.f);
		GDDFX::SlashArc(GetWorld(), GetActorLocation() + Fwd * 100.f + FVector(0, 0, 50), FRotator(0.f, GetActorRotation().Yaw, Roll), 200.f, FXColor(), 0.25f);
		DealMeleeDamage(CurrentTarget.Get(), Dmg(Index >= 2 ? 20.f : 12.f), AttackRange * 1.35f, 0.f);
		if (Index >= 2)
		{
			Impact(Ground(GetActorLocation() + Fwd * 160.f), 200.f, 0.f, 0.f, false);
		}
	});
	Schedule(Dur, [this]() { FinishAttack(0.5f); });
}

// 3) Charge: crouches, a path line appears, shoots forward like an arrow; knocks back on contact.
void AGDDBossCharacter::Attack_ChargeDash()
{
	const float Windup = 0.8f / Speed();
	FreezePose(SegSwing1, SegSwing1.StartTime + 0.05f);
	SetWeaponCharge(1.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 0.9f, 0.9f);

	APawn* P = Player();
	ChargeDir = P ? (P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector();
	SetActorRotation(ChargeDir.Rotation());
	bFacingLocked = true;
	const FVector Start = GetActorLocation();
	for (int32 k = 1; k <= 7; ++k)
	{
		GDDFX::Telegraph(GetWorld(), Ground(Start + ChargeDir * (200.f * k)), 110.f, FXColor(), Windup);
	}

	Schedule(Windup, [this]()
	{
		GDDAssets::PlaySFX(this, TEXT("SFX_Roar"), GetActorLocation(), 0.8f, 1.25f);
		GDDAssets::PlaySFX(this, TEXT("SFX_Whirlwind"), GetActorLocation(), 0.7f, 1.6f);
		FreezePose(SegSwing1, SegSwing1.HitTimes.Num() ? SegSwing1.HitTimes[0] : 0.95f); // sword in front
		GDDFX::Shockwave(GetWorld(), Ground(GetActorLocation()), 300.f, FXColor(), 0.4f);
		bCharging = true;
		bChargeHit = false;
		ChargeStart = GetWorld()->GetTimeSeconds();
		TrailTimer = 0.f;
		GetCharacterMovement()->MaxWalkSpeed = 2400.f;
	});
	Schedule(Windup + 0.65f, [this]() { EndCharge(); });
}

void AGDDBossCharacter::EndCharge()
{
	if (!bCharging) { return; }
	bCharging = false;
	GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetWorldTimerManager().ClearAllTimersForObject(this);
	SetWeaponCharge(0.f);
	const float D = ResumeFrom(SegSwing1, SegSwing1.HitTimes.Num() ? SegSwing1.HitTimes[0] : 0.95f, 1.f);
	Schedule(D, [this]() { FinishAttack(0.8f); });
}

// 4) Leap Slam: jumps to where the player is heading, spiked shockwave.
void AGDDBossCharacter::Attack_LeapSlam()
{
	APawn* P = Player();
	if (!P) { FinishAttack(); return; }
	const FVector Land = Ground(P->GetActorLocation() + P->GetVelocity() * 0.35f);
	const float Windup = 0.45f;
	FreezePose(SegSwing3, SegSwing3.StartTime + 0.05f);
	SetWeaponCharge(1.f);
	bFacingLocked = true;
	SetActorRotation((Land - GetActorLocation()).GetSafeNormal2D().Rotation());
	GDDFX::Telegraph(GetWorld(), Land, 380.f, FXColor(), Windup + 1.0f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 0.7f, 1.1f);

	Schedule(Windup, [this, Land]()
	{
		FVector Velocity;
		const FVector From = GetActorLocation();
		const FVector To = Land + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, From, To, GetWorld()->GetGravityZ() * GetCharacterMovement()->GravityScale, 0.62f))
		{
			Velocity = (To - From) * 1.05f + FVector(0, 0, 950.f);
		}
		bLeaping = true;
		TrailTimer = 0.f;
		FreezePose(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.15f : 2.8f); // sword in the air
		GDDAssets::PlaySFX(this, TEXT("SFX_HeavySwing"), GetActorLocation(), 1.f, 0.7f);
		GDDFX::Shockwave(GetWorld(), Ground(GetActorLocation()), 260.f, FXColor(), 0.4f);
		LaunchCharacter(Velocity, true, true);
	});
	// Safety: in case the landing never happens
	Schedule(3.5f, [this]()
	{
		if (bLeaping) { bLeaping = false; FinishAttack(); }
	});
}

void AGDDBossCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!bLeaping || bDead) { return; }
	bLeaping = false;
	GetWorldTimerManager().ClearAllTimersForObject(this);
	const FVector G = Ground(GetActorLocation());
	Impact(G, 380.f, Dmg(30.f), 950.f, true);
	SetWeaponCharge(0.f);
	const float D = ResumeFrom(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.02f : 2.95f, 1.f);
	Schedule(FMath::Max(D, 0.5f), [this]() { FinishAttack(0.6f); });
}

// 5) Whirlwind: spins with arms open, ring of light around it; dazed at the end (chance to hit).
void AGDDBossCharacter::Attack_Whirlwind()
{
	SetWeaponCharge(1.f);
	GDDFX::Telegraph(GetWorld(), Ground(GetActorLocation()), 300.f, FXColor(), 0.5f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 0.6f, 1.4f);
	FreezePose(SegSwing2, SegSwing2.StartTime + 0.1f);

	Schedule(0.5f, [this]()
	{
		const float Duration = 2.4f;
		bSpinning = true;
		bFacingLocked = true;
		GetCharacterMovement()->bOrientRotationToMovement = false;
		GetCharacterMovement()->MaxWalkSpeed = 230.f * Speed();
		FreezePose(SegSwing2, SegSwing2.HitTimes.Num() ? SegSwing2.HitTimes[0] : 1.96f); // arm open
		GDDAssets::PlaySFX(this, TEXT("SFX_Whirlwind"), GetActorLocation(), 1.f);

		FGDDFXParams RP;
		RP.Shape = EGDDFXShape::Ring;
		RP.Color = FXColor();
		RP.Lifetime = 0.f;
		RP.SizeStart = RP.SizeEnd = 290.f;
		RP.IntensityStart = RP.IntensityEnd = 2.5f;
		RP.RingRadius = 0.85f;
		RP.RingWidth = 0.15f;
		RP.Arc = 4.f;
		RP.SpinDegPerSec = -900.f;
		RP.LightIntensity = 2500.f;
		RP.LightRadius = 600.f;
		SpinRing = GDDFX::Spawn(GetWorld(), GetActorLocation(), FRotator::ZeroRotator, RP);
		if (SpinRing) { SpinRing->FollowActor(this, FVector(0, 0, -30)); }

		for (float t = 0.3f; t < Duration; t += 0.3f)
		{
			Schedule(t, [this]() { AreaDamage(GetActorLocation(), 290.f, Dmg(6.f), 350.f); });
		}
		Schedule(Duration, [this]()
		{
			bSpinning = false;
			GetCharacterMovement()->bOrientRotationToMovement = true;
			GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
			if (SpinRing) { SpinRing->Stop(0.3f); SpinRing = nullptr; }
			SetWeaponCharge(0.f);
			// Daze: opening for the player to hit
			const float D = PlayOneShot(HitAnims.Num() > 0 ? HitAnims[0].Get() : IdleAnim.Get(), 0.6f);
			Schedule(FMath::Max(D, 0.8f), [this]() { FinishAttack(0.6f); });
		});
	});
}

// 6) Dark Wave: gathers energy in hand, fires glowing orbs in a fan pattern.
void AGDDBossCharacter::Attack_DarkWave()
{
	SetWeaponCharge(1.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_MagicCharge"), GetActorLocation(), 0.9f, 1.f);
	const FVector Hand = GetActorLocation() + GetActorForwardVector() * 70.f + FVector(0, 0, 40);
	FGDDFXParams Orb;
	Orb.Shape = EGDDFXShape::Sphere;
	Orb.Color = FXColor();
	Orb.Lifetime = 0.9f;
	Orb.SizeStart = 10.f;
	Orb.SizeEnd = 55.f;
	Orb.IntensityStart = 1.f;
	Orb.IntensityEnd = 2.5f;
	Orb.Sharpness = 2.f;
	Orb.bEaseOut = false;
	Orb.LightIntensity = 4000.f;
	Orb.LightRadius = 500.f;
	if (AGDDFXActor* O = GDDFX::Spawn(GetWorld(), Hand, FRotator::ZeroRotator, Orb))
	{
		O->FollowActor(this, Hand - GetActorLocation());
	}

	const float Dur = Swing(SegSwing2, 0.85f, [this](int32 Index)
	{
		if (Index > 0) { return; }
		FaceTarget(CurrentTarget.Get(), 0.f);
		SetWeaponCharge(0.f);
		const int32 Count = bPhase2 ? 5 : 3;
		const float Spread = bPhase2 ? 16.f : 20.f;
		const FVector Origin = GetActorLocation() + GetActorForwardVector() * 120.f - FVector(0, 0, 20.f);
		GDDFX::Burst(GetWorld(), Origin, 160.f, FXColor(), 0.3f, 25000.f);
		GDDAssets::PlaySFX(this, TEXT("SFX_MagicShot"), Origin, 1.f);
		for (int32 i = 0; i < Count; ++i)
		{
			const float Yaw = (i - (Count - 1) * 0.5f) * Spread;
			const FTransform T(GetActorRotation() + FRotator(0.f, Yaw, 0.f), Origin);
			if (AGDDBossProjectile* Proj = GetWorld()->SpawnActorDeferred<AGDDBossProjectile>(AGDDBossProjectile::StaticClass(), T, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Proj->Damage = Dmg(14.f);
				Proj->Color = FXColor();
				Proj->FinishSpawning(T);
			}
		}
	});
	Schedule(Dur, [this]() { FinishAttack(0.2f); });
}

// 7) Shadow Strike: turns into smoke and vanishes, reappears behind the player and strikes.
void AGDDBossCharacter::Attack_ShadowStrike()
{
	APawn* P = Player();
	if (!P) { FinishAttack(); return; }
	const FLinearColor Shadow(0.45f, 0.05f, 0.9f);
	GDDFX::Burst(GetWorld(), GetActorLocation(), 220.f, Shadow, 0.4f, 20000.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Teleport"), GetActorLocation(), 1.f);
	ShowBody(false);

	Schedule(0.45f / Speed(), [this, Shadow]()
	{
		APawn* P2 = Player();
		if (!P2) { ShowBody(true); FinishAttack(); return; }
		const FVector Behind = P2->GetActorLocation() - P2->GetActorForwardVector() * 200.f;
		GDDFX::Telegraph(GetWorld(), Ground(Behind), 170.f, Shadow, 0.35f);
		Schedule(0.35f, [this, Behind, Shadow]()
		{
			APawn* P3 = Player();
			SetActorLocation(FVector(Behind.X, Behind.Y, (P3 ? P3->GetActorLocation().Z : Behind.Z) + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			if (P3) { FaceTarget(P3, 0.f); }
			ShowBody(true);
			GDDFX::Burst(GetWorld(), GetActorLocation(), 200.f, Shadow, 0.35f, 20000.f);
			GDDAssets::PlaySFX(this, TEXT("SFX_Teleport"), GetActorLocation(), 1.f, 0.8f);
			SetWeaponCharge(1.f);
			const float D = Swing(SegSwing1, 1.25f, [this, Shadow](int32)
			{
				const FVector Fwd = GetActorForwardVector();
				GDDFX::SlashArc(GetWorld(), GetActorLocation() + Fwd * 100.f + FVector(0, 0, 50), FRotator(0.f, GetActorRotation().Yaw, 20.f), 210.f, Shadow, 0.3f);
				DealMeleeDamage(CurrentTarget.Get(), Dmg(22.f), AttackRange * 1.35f, 0.f);
				SetWeaponCharge(0.f);
			});
			Schedule(D, [this]() { FinishAttack(0.5f); });
		});
	});
}

// 8) Eruption: raises the sword to the sky; circles fill under the player's feet and explode in pillars of light.
void AGDDBossCharacter::Attack_Eruption()
{
	const int32 Count = bPhase2 ? 7 : 5;
	const float Interval = 0.42f;
	FreezePose(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.2f : 2.75f);
	SetWeaponCharge(1.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Roar"), GetActorLocation(), 0.9f, 1.1f);
	GDDFX::Pillar(GetWorld(), Ground(GetActorLocation()), 90.f, 1500.f, FXColor(), 0.8f);
	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->ShowBanner(FText::GetEmpty(), FText::FromString(TEXT("The ground is shaking! Get out of the circles!")), 2.f, FLinearColor::White, false);
	}

	for (int32 i = 0; i < Count; ++i)
	{
		Schedule(0.35f + i * Interval, [this]()
		{
			APawn* P = Player();
			if (!P) { return; }
			const FVector G = Ground(P->GetActorLocation() + P->GetVelocity() * 0.45f);
			GDDFX::Telegraph(GetWorld(), G, 210.f, FXColor(), 1.0f);
			Schedule(1.0f, [this, G]()
			{
				AreaDamage(G, 220.f, Dmg(18.f), 500.f);
				GDDFX::Pillar(GetWorld(), G, 130.f, 900.f, FXColor(), 0.6f);
				GDDFX::Shockwave(GetWorld(), G, 280.f, FXColor(), 0.45f);
				GDDAssets::PlaySFX(this, TEXT("SFX_Explosion"), G, 0.8f);
				GDDAssets::Shake(this, G, 0.6f, 300.f, 1500.f);
			});
		});
	}
	const float Total = 0.35f + Count * Interval + 1.0f;
	Schedule(Total, [this]()
	{
		SetWeaponCharge(0.f);
		const float D = ResumeFrom(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] - 0.05f : 2.9f, 1.f);
		Schedule(D, [this]() { FinishAttack(0.5f); });
	});
}

// 9) Shield Bash: short lunge, hits with the shield and knocks the player far away.
void AGDDBossCharacter::Attack_ShieldBash()
{
	bFacingLocked = true;
	const float Windup = 0.4f / Speed();
	FreezePose(SegSwing1, SegSwing1.StartTime + 0.05f);
	GDDFX::TelegraphArc(GetWorld(), Ground(GetActorLocation()), GetActorRotation().Yaw, 300.f, 1.2f, FXColor(), Windup + 0.15f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Clang"), GetActorLocation(), 0.5f, 0.7f);

	Schedule(Windup, [this]()
	{
		LaunchCharacter(GetActorForwardVector() * 1300.f, true, false);
		GDDAssets::PlaySFX(this, TEXT("SFX_HeavySwing"), GetActorLocation(), 0.9f, 1.2f);
		Schedule(0.15f, [this]()
		{
			APawn* P = Player();
			if (P)
			{
				const FVector To = P->GetActorLocation() - GetActorLocation();
				if (To.Size2D() < 260.f && FVector::DotProduct(GetActorForwardVector(), To.GetSafeNormal2D()) > 0.2f)
				{
					UGameplayStatics::ApplyDamage(P, Dmg(10.f), GetController(), this, UDamageType::StaticClass());
					KnockPlayer(GetActorLocation(), 1500.f, 500.f);
					GDDAssets::PlaySFX(this, TEXT("SFX_Clang"), P->GetActorLocation(), 1.2f, 0.8f);
					GDDFX::HitSpark(GetWorld(), P->GetActorLocation(), FLinearColor(1.f, 0.85f, 0.4f));
					GDDAssets::Shake(this, GetActorLocation(), 1.f);
				}
			}
			GDDFX::Shockwave(GetWorld(), Ground(GetActorLocation() + GetActorForwardVector() * 120.f), 200.f, FLinearColor(1.f, 0.85f, 0.4f), 0.35f);
			const float D = ResumeFrom(SegSwing1, SegSwing1.HitTimes.Num() ? SegSwing1.HitTimes[0] : 0.95f, 1.1f);
			Schedule(D, [this]() { FinishAttack(0.4f); });
		});
	});
}

// 10) Ruin Line: plunges the sword into the ground, a chain of explosions travels toward the player.
void AGDDBossCharacter::Attack_RuinLine()
{
	bFacingLocked = true;
	SetWeaponCharge(1.f);
	const float Rate = 0.8f;
	const float HitDelay = HitDelayOf(SegSwing3, Rate);
	APawn* P = Player();
	const FVector Dir = P ? (P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector();
	SetActorRotation(Dir.Rotation());

	Swing(SegSwing3, Rate, [this](int32) {});
	Schedule(HitDelay, [this, Dir]()
	{
		FreezePose(SegSwing3, SegSwing3.HitTimes.Num() ? SegSwing3.HitTimes[0] + 0.05f : 3.0f); // sword on the ground
		const FVector Start = GetActorLocation();
		Impact(Ground(Start + Dir * 150.f), 180.f, 0.f, 0.f, false);
		const int32 Steps = bPhase2 ? 12 : 9;
		for (int32 k = 1; k <= Steps; ++k)
		{
			const FVector G = Ground(Start + Dir * (150.f + 170.f * k));
			Schedule(0.09f * k, [this, G]()
			{
				GDDFX::Telegraph(GetWorld(), G, 140.f, FXColor(), 0.28f);
			});
			Schedule(0.09f * k + 0.28f, [this, G]()
			{
				if (!bAreaHitThisAttack)
				{
					bAreaHitThisAttack = AreaDamage(G, 160.f, Dmg(16.f), 650.f);
				}
				GDDFX::Pillar(GetWorld(), G, 100.f, 700.f, FXColor(), 0.5f);
				GDDFX::Shockwave(GetWorld(), G, 200.f, FXColor(), 0.35f, 6.f);
				GDDAssets::PlaySFX(this, TEXT("SFX_Explosion"), G, 0.45f, 1.2f);
			});
		}
		Schedule(0.09f * Steps + 0.6f, [this]()
		{
			SetWeaponCharge(0.f);
			FinishAttack(0.4f);
		});
	});
}

// =====================================================================================
// Damage / death
// =====================================================================================

float AGDDBossCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead) { return 0.f; }
	if (bInvulnerable || GetMesh()->bHiddenInGame)
	{
		GDDAssets::PlaySFX(this, TEXT("SFX_Clang"), GetActorLocation(), 0.5f, 1.3f);
		return 0.f;
	}
	if (!bIntroDone)
	{
		StartIntro();
	}
	const float Result = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	UpdateHUD();
	if (!bDead && !bPhase2 && GetHealthPercent() <= Phase2HealthFraction)
	{
		EnterPhase2();
	}
	return Result;
}

void AGDDBossCharacter::Die(AController* Killer)
{
	CancelAttackState();
	ShowBody(true);
	Super::Die(Killer);

	const FVector G = Ground(GetActorLocation());
	GDDFX::Burst(GetWorld(), GetActorLocation(), 500.f, FLinearColor(1.f, 0.9f, 0.7f), 0.8f, 80000.f);
	GDDFX::Pillar(GetWorld(), G, 130.f, 3500.f, FLinearColor(1.f, 0.6f, 0.2f), 1.6f);
	GDDFX::Shockwave(GetWorld(), G, 1200.f, FXColor(), 1.5f, 8.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Explosion"), G, 1.3f, 0.7f, 0.f);
	GDDAssets::PlaySFX(this, TEXT("SFX_Roar"), G, 1.2f, 0.6f, 0.f);
	GDDAssets::Shake(this, G, 2.f, 600.f, 5000.f);

	AuraLight->SetVisibility(false);
	WeaponLight->SetVisibility(false);
	AuraSmoke->Deactivate();

	// Slow-motion finale
	UWorld* W = GetWorld();
	UGameplayStatics::SetGlobalTimeDilation(W, 0.3f);
	FTimerHandle H;
	W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(W, [W]()
	{
		UGameplayStatics::SetGlobalTimeDilation(W, 1.f);
	}), 0.6f, false);

	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->SetBossHealth(0.f, bPhase2);
		FTimerHandle H2;
		W->GetTimerManager().SetTimer(H2, FTimerDelegate::CreateWeakLambda(HUD, [HUD]() { HUD->HideBossBar(); }), 0.8f, false);
	}
}
