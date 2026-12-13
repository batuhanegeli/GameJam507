#include "GDDPlayerAudio.h"
#include "GDDLog.h"
#include "GDDAssets.h"
#include "GDDProgressSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace
{
	int32 GetFlag(const UObject* Obj, FName Name)
	{
		const FBoolProperty* B = Obj ? FindFProperty<FBoolProperty>(Obj->GetClass(), Name) : nullptr;
		return B ? (B->GetPropertyValue_InContainer(Obj) ? 1 : 0) : -1;
	}

	double GetNumber(const UObject* Obj, FName Name, double Default)
	{
		const FProperty* P = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (const FDoubleProperty* D = CastField<FDoubleProperty>(P)) { return D->GetPropertyValue_InContainer(Obj); }
		if (const FFloatProperty* F = CastField<FFloatProperty>(P)) { return F->GetPropertyValue_InContainer(Obj); }
		return Default;
	}

	UObject* GetObj(const UObject* Obj, FName Name)
	{
		const FObjectPropertyBase* O = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name) : nullptr;
		return O ? O->GetObjectPropertyValue_InContainer(Obj) : nullptr;
	}

	/** Name of the animation a montage plays (slot montages made by PlaySlotAnimationAsDynamicMontage included). */
	FString MontageAnimName(const UAnimMontage* M)
	{
		if (M && M->SlotAnimTracks.Num() > 0 && M->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() > 0)
		{
			if (const UAnimSequenceBase* A = M->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference())
			{
				return A->GetName();
			}
		}
		return M ? M->GetName() : FString();
	}

	bool SkillUnlocked(const UWorld* World, EGDDSkill Skill)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		const UGDDProgressSubsystem* P = GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
		return P && P->IsSkillUnlocked(Skill);
	}
}

bool UGDDPlayerAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UGDDPlayerAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDPlayerAudioSubsystem, STATGROUP_Tickables);
}

void UGDDPlayerAudioSubsystem::Deinitialize()
{
	for (UAudioComponent* C : { StepsGround.Get(), StepsCastle.Get(), EnchantLoop.Get() })
	{
		if (C) { C->Stop(); }
	}
	Super::Deinitialize();
}

void UGDDPlayerAudioSubsystem::SetLoop(TObjectPtr<UAudioComponent>& Comp, const TCHAR* SoundName, bool bOn, float Volume, float FadeTime)
{
	if (bOn)
	{
		if (!Comp)
		{
			USoundBase* Sound = GDDAssets::Sound(SoundName);
			Comp = Sound ? UGameplayStatics::CreateSound2D(GetWorld(), Sound, Volume, 1.f, 0.f, nullptr, false, false) : nullptr;
		}
		const EAudioComponentPlayState State = Comp ? Comp->GetPlayState() : EAudioComponentPlayState::Playing;
		if (State == EAudioComponentPlayState::Stopped || State == EAudioComponentPlayState::FadingOut)
		{
			Comp->FadeIn(FadeTime, Volume);
			UE_LOG(LogGDD, Verbose, TEXT("SFX loop on %s"), SoundName);
		}
	}
	else if (Comp)
	{
		const EAudioComponentPlayState State = Comp->GetPlayState();
		if (State == EAudioComponentPlayState::Playing || State == EAudioComponentPlayState::FadingIn)
		{
			Comp->FadeOut(FadeTime, 0.f);
			UE_LOG(LogGDD, Verbose, TEXT("SFX loop off %s"), SoundName);
		}
	}
}

void UGDDPlayerAudioSubsystem::BindPawn(APawn* Pawn)
{
	if (const ACharacter* Old = Cast<ACharacter>(BoundPawn.Get()))
	{
		if (UAnimInstance* Anim = Old->GetMesh() ? Old->GetMesh()->GetAnimInstance() : nullptr)
		{
			Anim->OnMontageStarted.RemoveDynamic(this, &UGDDPlayerAudioSubsystem::HandleMontageStarted);
		}
	}
	BoundPawn = Pawn;
	LastHealth = -1.0;
	LastCanDodge = LastEnchanted = LastQCooldown = LastECooldown = -1;
	if (const ACharacter* Char = Cast<ACharacter>(Pawn))
	{
		if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
		{
			Anim->OnMontageStarted.AddUniqueDynamic(this, &UGDDPlayerAudioSubsystem::HandleMontageStarted);
		}
	}
	bCastleMap = GetWorld()->GetMapName().Contains(TEXT("Lvl_Castle"));
}

void UGDDPlayerAudioSubsystem::HandleMontageStarted(UAnimMontage* Montage)
{
	const FString Anim = MontageAnimName(Montage);
	const TCHAR* Sound = nullptr;
	TArray<float, TInlineAllocator<3>> Delays;
	if (Anim.Contains(TEXT("HeavyAttack")))
	{
		// The heavy attack swings three times; same timing as BP_Sword's trails
		// (first swing 0.4 s after the montage starts, ScheduleHeavyTrails: +0.7 s and +1.6 s)
		Sound = TEXT("SFX_SwordSwingHeavy");
		Delays = { 0.4f, 1.1f, 2.0f };
	}
	else if (Anim.Contains(TEXT("LightAttack")) || Montage->GetName().StartsWith(TEXT("AM_Light")))
	{
		Sound = TEXT("SFX_SwordSwing");
		Delays = { 0.08f };
	}
	if (!Sound)
	{
		return;
	}
	const TWeakObjectPtr<UAnimMontage> WeakMontage(Montage);
	const ACharacter* Char = Cast<ACharacter>(BoundPawn.Get());
	const TWeakObjectPtr<UAnimInstance> WeakAnim(Char && Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr);
	for (const float Delay : Delays)
	{
		FTimerHandle H;
		GetWorld()->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Sound, WeakMontage, WeakAnim]()
		{
			// Skip the remaining swings if the attack was interrupted (dodge, ultimate...)
			const UAnimInstance* AnimInst = WeakAnim.Get();
			if (AnimInst && WeakMontage.IsValid() && !AnimInst->Montage_IsPlaying(WeakMontage.Get()))
			{
				return;
			}
			GDDAssets::PlaySFX2D(this, Sound, 0.85f);
		}), Delay, false);
	}
}

bool UGDDPlayerAudioSubsystem::IsInsideCastle(APawn* Pawn) const
{
	if (!bCastleMap)
	{
		return false;
	}
	// Inside = something above the player's head (the castle's roof / ceiling)
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GDDRoofCheck), false, Pawn);
	const FVector Start = Pawn->GetActorLocation() + FVector(0, 0, 100);
	return GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + FVector(0, 0, 3000), ECC_Visibility, Params);
}

void UGDDPlayerAudioSubsystem::UpdateFootsteps(float DeltaTime, APawn* Pawn)
{
	const ACharacter* Char = Cast<ACharacter>(Pawn);
	const UCharacterMovementComponent* Move = Char ? Char->GetCharacterMovement() : nullptr;
	const float Speed = Pawn->GetVelocity().Size2D();
	// No steps while an attack / ability animation drives the character (root motion lunges)
	const UAnimInstance* Anim = Char && Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr;
	const bool bAttacking = Anim && Anim->IsAnyMontagePlaying();
	const bool bWalking = Move && Move->IsMovingOnGround() && Speed > 60.f && !bAttacking;

	RoofCheckTimer -= DeltaTime;
	if (RoofCheckTimer <= 0.f)
	{
		RoofCheckTimer = 0.4f;
		const bool bInside = IsInsideCastle(Pawn);
		if (bInside != bInsideCastle)
		{
			UE_LOG(LogGDD, Verbose, TEXT("Footsteps: %s"), bInside ? TEXT("inside the castle") : TEXT("outside"));
		}
		bInsideCastle = bInside;
	}

	SetLoop(StepsCastle, TEXT("SFX_Steps_Castle"), bWalking && bInsideCastle, 0.55f, 0.12f);
	SetLoop(StepsGround, TEXT("SFX_Steps_Ground"), bWalking && !bInsideCastle, 0.55f, 0.12f);

	// Faster steps when sprinting
	const float Pitch = Speed > 450.f ? 1.2f : 1.f;
	for (UAudioComponent* C : { StepsCastle.Get(), StepsGround.Get() })
	{
		if (C) { C->SetPitchMultiplier(Pitch); }
	}
}

void UGDDPlayerAudioSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	if (Pawn != BoundPawn.Get())
	{
		BindPawn(Pawn);
	}

	// Hurt
	const double Health = GetNumber(Pawn, TEXT("Health"), -1.0);
	const double Now = World->GetTimeSeconds();
	if (LastHealth >= 0.0 && Health < LastHealth - 0.5 && Now - LastHurtTime > 0.25)
	{
		LastHurtTime = Now;
		GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_PlayerHurt"), 0.9f);
	}
	LastHealth = Health;

	// Dodge (BP_ThirdPersonCharacter, LeftCtrl): CanDodge drops while dodging
	const int32 CanDodge = GetFlag(Pawn, TEXT("CanDodge"));
	if (LastCanDodge == 1 && CanDodge == 0)
	{
		GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_ArmorDodge"), 0.8f);
	}
	LastCanDodge = CanDodge;

	UpdateFootsteps(DeltaTime, Pawn);

	// Sword: E loop + Q/E ready
	if (UObject* Sword = GetObj(Pawn, TEXT("SwordRef")))
	{
		const int32 Enchanted = GetFlag(Sword, TEXT("IsDarkEnchanted"));
		if (Enchanted != LastEnchanted)
		{
			SetLoop(EnchantLoop, TEXT("SFX_E_Loop"), Enchanted == 1, 0.6f, 0.3f);
			LastEnchanted = Enchanted;
		}
		const int32 QCd = GetFlag(Sword, TEXT("AreaAttackOnCooldown"));
		const int32 ECd = GetFlag(Sword, TEXT("MagicAttackOnCooldown"));
		if ((LastQCooldown == 1 && QCd == 0 && SkillUnlocked(World, EGDDSkill::Q_AreaAttack))
			|| (LastECooldown == 1 && ECd == 0 && SkillUnlocked(World, EGDDSkill::E_MagicAttack)))
		{
			GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_SkillReady"), 0.8f);
		}
		LastQCooldown = QCd;
		LastECooldown = ECd;
	}
}
