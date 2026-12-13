#include "GDDCombat.h"
#include "GDDLog.h"
#include "GDDAbilities.h"
#include "GDDProgressSubsystem.h"
#include "Engine/GameInstance.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"

bool UGDDCombatTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE)
		&& FParse::Param(FCommandLine::Get(), TEXT("gddcombattest"));
#endif
}

TStatId UGDDCombatTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDCombatTestSubsystem, STATGROUP_Tickables);
}

void UGDDCombatTestSubsystem::Tick(float DeltaTime)
{
	struct FStep { float Time; FKey Key; const TCHAR* Shot; };
	static const FStep Steps[] = {
		{ 2.5f,  FKey(), TEXT("gdd_combat_idle") },
		{ 3.0f,  EKeys::LeftMouseButton,  nullptr }, { 3.4f,  FKey(), TEXT("gdd_combat_light1") },
		{ 4.3f,  EKeys::LeftMouseButton,  nullptr }, { 4.7f,  FKey(), TEXT("gdd_combat_light2") },
		{ 6.5f,  EKeys::RightMouseButton, nullptr }, { 7.1f,  FKey(), TEXT("gdd_combat_heavy") },
		{ 11.5f, EKeys::Q,                nullptr }, { 12.0f, FKey(), TEXT("gdd_combat_q") },
		{ 15.5f, EKeys::E,                nullptr }, { 16.3f, FKey(), TEXT("gdd_combat_e1") }, { 17.5f, FKey(), TEXT("gdd_combat_e2") },
		{ 23.0f, EKeys::R,                nullptr }, { 23.8f, FKey(), TEXT("gdd_combat_r1") }, { 25.5f, FKey(), TEXT("gdd_combat_r2") },
		{ 27.0f, EKeys::R,                nullptr }, { 28.6f, FKey(), TEXT("gdd_combat_r3") },
		{ 30.0f, EKeys::H,                nullptr }, { 30.2f, FKey(), TEXT("gdd_potion_1") },
		{ 31.5f, EKeys::H,                nullptr }, { 31.7f, FKey(), TEXT("gdd_potion_2") },
		{ 33.0f, EKeys::H,                nullptr }, { 33.2f, FKey(), TEXT("gdd_potion_3") },
		{ 35.0f, EKeys::LeftControl,      nullptr },
	};

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Char = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!Char)
	{
		return;
	}
	TestTime += DeltaTime;
	if (TestTime > 0.5f && TestTime < 2.3f)
	{
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f); // walk (footsteps)
	}

	// Q / E / R are normally unlocked by clearing levels
	if (TestStep == 0)
	{
		if (UGDDProgressSubsystem* Progress = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UGDDProgressSubsystem>() : nullptr)
		{
			for (EGDDSkill Skill : { EGDDSkill::Q_AreaAttack, EGDDSkill::E_MagicAttack, EGDDSkill::R_Ultimate })
			{
				if (!Progress->IsSkillUnlocked(Skill)) { Progress->UnlockSkill(Skill); }
			}
		}
	}
	const FObjectPropertyBase* SwordProp = FindFProperty<FObjectPropertyBase>(Char->GetClass(), TEXT("SwordRef"));
	if (UObject* Sword = SwordProp ? SwordProp->GetObjectPropertyValue_InContainer(Char) : nullptr)
	{
		for (const TCHAR* V : { TEXT("AreaAttackUnlocked"), TEXT("MagicAttackUnlocked") })
		{
			if (FBoolProperty* B = FindFProperty<FBoolProperty>(Sword->GetClass(), V)) { B->SetPropertyValue_InContainer(Sword, true); }
		}
	}

	while (TestStep < UE_ARRAY_COUNT(Steps) && TestTime >= Steps[TestStep].Time)
	{
		const FStep& S = Steps[TestStep++];
		// Hurt the player before R and the 1st/3rd potion (the 2nd potion is drunk at 90 hp)
		if (S.Key == EKeys::R || (S.Key == EKeys::H && S.Time != 31.5f))
		{
			// Hurt the player first so the ultimate's full heal is visible
			if (FDoubleProperty* Hp = FindFProperty<FDoubleProperty>(Char->GetClass(), TEXT("Health"))) { Hp->SetPropertyValue_InContainer(Char, 30.0); }
		}
		if (S.Key.IsValid())
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(S.Key, IE_Pressed, 1.f));
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(S.Key, IE_Released, 0.f));
			FString State;
			if (UObject* Sw = SwordProp ? SwordProp->GetObjectPropertyValue_InContainer(Char) : nullptr)
			{
				for (const TCHAR* V : { TEXT("IsAttacking?"), TEXT("IsLightAttacking?"), TEXT("IsEnchanting?"), TEXT("AreaAttackOnCooldown"), TEXT("MagicAttackOnCooldown"), TEXT("AreaAttackUnlocked") })
				{
					const FBoolProperty* B = FindFProperty<FBoolProperty>(Sw->GetClass(), V);
					State += FString::Printf(TEXT(" %s=%d"), V, B ? (B->GetPropertyValue_InContainer(Sw) ? 1 : 0) : -1);
				}
			}
			UE_LOG(LogGDD, Log, TEXT("COMBATTEST: pressed %s |%s"), *S.Key.ToString(), *State);
		}
		if (S.Shot)
		{
			FScreenshotRequest::RequestScreenshot(S.Shot, true, false);
			const USkeletalMeshComponent* Mesh = Char->GetMesh();
			const UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
			const UAnimMontage* M = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
			const FVector Base = Char->GetActorLocation();
			const FBoolProperty* Inv = FindFProperty<FBoolProperty>(Char->GetClass(), TEXT("IsInvincible"));
			const FDoubleProperty* Hp = FindFProperty<FDoubleProperty>(Char->GetClass(), TEXT("Health"));
			const UGDDAbilitySubsystem* Abilities = World->GetSubsystem<UGDDAbilitySubsystem>();
			UE_LOG(LogGDD, Log, TEXT("COMBATTEST: %s invincible=%d health=%.0f stamina=%.0f ultCD=%.1f"), S.Shot,
				Inv ? (Inv->GetPropertyValue_InContainer(Char) ? 1 : 0) : -1, Hp ? Hp->GetPropertyValue_InContainer(Char) : -1.0,
				Abilities ? Abilities->GetStamina() : -1.f, Abilities ? Abilities->GetUltimateCooldownRemaining() : -1.f);
			UE_LOG(LogGDD, Log, TEXT("COMBATTEST: %s montage=%s headZ=%.1f handZ=%.1f"), S.Shot,
				M ? *M->GetName() : TEXT("none"),
				Mesh ? Mesh->GetSocketLocation(TEXT("head")).Z - Base.Z : 0.f,
				Mesh ? Mesh->GetSocketLocation(TEXT("hand_r")).Z - Base.Z : 0.f);
		}
	}
}
