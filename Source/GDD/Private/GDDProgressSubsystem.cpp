#include "GDDProgressSubsystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GDDLog.h"
#include "Engine/GameInstance.h"

FName UGDDProgressSubsystem::GetSkillVariableName(EGDDSkill Skill)
{
	switch (Skill)
	{
	case EGDDSkill::Q_AreaAttack:  return TEXT("AreaAttackUnlocked");
	case EGDDSkill::E_MagicAttack: return TEXT("MagicAttackUnlocked");
	default:                       return NAME_None;
	}
}

void UGDDProgressSubsystem::UnlockSkill(EGDDSkill Skill)
{
	if (Skill == EGDDSkill::Q_AreaAttack) { bQUnlocked = true; }
	if (Skill == EGDDSkill::E_MagicAttack) { bEUnlocked = true; }
	if (Skill == EGDDSkill::R_Ultimate) { bRUnlocked = true; }
	// BP_StoryGameInstance keeps the same flags; BP_Sword reads them when it is equipped
	UGameInstance* GI = GetGameInstance();
	const TCHAR* StoryVar = Skill == EGDDSkill::Q_AreaAttack ? TEXT("StoryAreaUnlocked") : Skill == EGDDSkill::E_MagicAttack ? TEXT("StoryMagicUnlocked") : nullptr;
	if (FBoolProperty* Flag = (GI && StoryVar) ? FindFProperty<FBoolProperty>(GI->GetClass(), StoryVar) : nullptr)
	{
		Flag->SetPropertyValue_InContainer(GI, true);
	}
	ApplyUnlocksToWorld(GI);
}

void UGDDProgressSubsystem::ResetForNewGame()
{
	bQUnlocked = bEUnlocked = bRUnlocked = false;
	PowerLevel = 1;
	DamageMultiplier = CooldownMultiplier = AttackSpeedMultiplier = 1.0;
	MaxHealth = 0.0;
	HealthPotions = 2;
	bMainMenuShown = false; // show the main menu again in the village
	if (UGameInstance* GI = GetGameInstance())
	{
		for (const TCHAR* StoryVar : { TEXT("StoryAreaUnlocked"), TEXT("StoryMagicUnlocked") })
		{
			if (FBoolProperty* Flag = FindFProperty<FBoolProperty>(GI->GetClass(), StoryVar))
			{
				Flag->SetPropertyValue_InContainer(GI, false);
			}
		}
	}
	UE_LOG(LogGDD, Log, TEXT("Progress reset for a new game"));
}

bool UGDDProgressSubsystem::IsSkillUnlocked(EGDDSkill Skill) const
{
	switch (Skill)
	{
	case EGDDSkill::Q_AreaAttack:  return bQUnlocked;
	case EGDDSkill::E_MagicAttack: return bEUnlocked;
	case EGDDSkill::R_Ultimate:    return bRUnlocked;
	default:                       return false;
	}
}

void UGDDProgressSubsystem::ApplyUnlocksToWorld(const UObject* WorldContextObject) const
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return;
	}

	TArray<FName, TInlineAllocator<2>> Vars;
	if (bQUnlocked) { Vars.Add(GetSkillVariableName(EGDDSkill::Q_AreaAttack)); }
	if (bEUnlocked) { Vars.Add(GetSkillVariableName(EGDDSkill::E_MagicAttack)); }
	if (Vars.Num() == 0)
	{
		return;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		for (const FName& VarName : Vars)
		{
			if (FBoolProperty* Prop = FindFProperty<FBoolProperty>(Actor->GetClass(), VarName))
			{
				if (!Prop->GetPropertyValue_InContainer(Actor))
				{
					Prop->SetPropertyValue_InContainer(Actor, true);
					UE_LOG(LogGDD, Log, TEXT("Ability unlocked: %s.%s"), *Actor->GetName(), *VarName.ToString());
				}
			}
		}
	}
}
