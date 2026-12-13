#include "GDDPlayerHUDBridge.h"
#include "GDDLog.h"
#include "GDDLevelDirector.h"
#include "GDDProgressSubsystem.h"
#include "GDDHUDSubsystem.h"
#include "GDDAssets.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "UObject/UnrealType.h"
#include "UObject/StructOnScope.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "InputCoreTypes.h"

namespace
{
	// --- Access Blueprint variables by name (BP floats are doubles) ---
	double GetNum(const UObject* Obj, FName Name, double Default = 0.0)
	{
		if (!Obj) { return Default; }
		const FProperty* P = FindFProperty<FProperty>(Obj->GetClass(), Name);
		if (const FDoubleProperty* D = CastField<FDoubleProperty>(P)) { return D->GetPropertyValue_InContainer(Obj); }
		if (const FFloatProperty* F = CastField<FFloatProperty>(P)) { return F->GetPropertyValue_InContainer(Obj); }
		if (const FIntProperty* I = CastField<FIntProperty>(P)) { return I->GetPropertyValue_InContainer(Obj); }
		return Default;
	}

	void SetNum(UObject* Obj, FName Name, double Value)
	{
		if (!Obj) { return; }
		FProperty* P = FindFProperty<FProperty>(Obj->GetClass(), Name);
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) { D->SetPropertyValue_InContainer(Obj, Value); }
		else if (FFloatProperty* F = CastField<FFloatProperty>(P)) { F->SetPropertyValue_InContainer(Obj, static_cast<float>(Value)); }
		else if (FIntProperty* I = CastField<FIntProperty>(P)) { I->SetPropertyValue_InContainer(Obj, FMath::RoundToInt(Value)); }
	}

	bool GetBool(const UObject* Obj, FName Name)
	{
		const FBoolProperty* B = Obj ? FindFProperty<FBoolProperty>(Obj->GetClass(), Name) : nullptr;
		return B ? B->GetPropertyValue_InContainer(Obj) : false;
	}

	UObject* GetObj(const UObject* Obj, FName Name)
	{
		const FObjectPropertyBase* O = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name) : nullptr;
		return O ? O->GetObjectPropertyValue_InContainer(Obj) : nullptr;
	}

	/** Call a BP function with no parameters or a single numeric parameter. */
	void CallBP(UObject* Obj, FName Func, double Arg = 0.0)
	{
		UFunction* F = Obj ? Obj->FindFunction(Func) : nullptr;
		if (!F) { return; }
		FStructOnScope Params(F);
		for (TFieldIterator<FProperty> It(F); It && (It->PropertyFlags & CPF_Parm); ++It)
		{
			if (It->PropertyFlags & CPF_OutParm) { continue; }
			if (FDoubleProperty* D = CastField<FDoubleProperty>(*It)) { D->SetPropertyValue_InContainer(Params.GetStructMemory(), Arg); }
			else if (FIntProperty* I = CastField<FIntProperty>(*It)) { I->SetPropertyValue_InContainer(Params.GetStructMemory(), FMath::RoundToInt(Arg)); }
			break;
		}
		Obj->ProcessEvent(F, Params.GetStructMemory());
	}

	UGDDProgressSubsystem* Progress(const UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
	}

	/** Damage / cooldown variables on the sword (upgrade multipliers are applied to these) */
	const FName DamageVars[] = { TEXT("LightAttackDamage"), TEXT("HeavyAttackDamage"), TEXT("AreaAttackDamage"), TEXT("SlashDamage") };
	const FName CooldownVars[] = { TEXT("AreaAttackCooldown"), TEXT("MagicAttackCooldown") };
}

bool UGDDPlayerHUDBridge::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGDDPlayerHUDBridge::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bBegun = true;
}

TStatId UGDDPlayerHUDBridge::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDPlayerHUDBridge, STATGROUP_Tickables);
}

void UGDDPlayerHUDBridge::DumpClass(UClass* Cls) const
{
	for (TFieldIterator<FProperty> It(Cls, EFieldIteratorFlags::ExcludeSuper); It; ++It)
	{
		UE_LOG(LogGDD, Verbose, TEXT("HUDDUMP prop %s : %s"), *It->GetName(), *It->GetCPPType());
	}
}

bool UGDDPlayerHUDBridge::TryCreate()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !FindFProperty<FProperty>(Pawn->GetClass(), TEXT("Health")))
	{
		return false;
	}
	UClass* Cls = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/HUD/WBP_PlayerHUD.WBP_PlayerHUD_C"));
	if (!Cls)
	{
		return false;
	}
	// The character (BP_ThirdPersonCharacter) creates the HUD itself and keeps it in HudRef: use that one
	UUserWidget* Existing = Cast<UUserWidget>(GetObj(Pawn, TEXT("HudRef")));
	HUD = (Existing && Existing->IsA(Cls)) ? Existing : CreateWidget<UUserWidget>(PC, Cls);
	if (!HUD)
	{
		return false;
	}
	if (!HUD->IsInViewport())
	{
		HUD->AddToViewport(0);
	}
	if (FObjectPropertyBase* Ref = FindFProperty<FObjectPropertyBase>(Pawn->GetClass(), TEXT("HudRef")))
	{
		Ref->SetObjectPropertyValue_InContainer(Pawn, HUD);
	}
	PlayerPawn = Pawn;

	// Restore upgrades carried over from previous maps
	if (UGDDProgressSubsystem* P = Progress(World))
	{
		SetNum(HUD, TEXT("Level"), P->PowerLevel);
		SetNum(HUD, TEXT("DamageMultiplier"), P->DamageMultiplier);
		SetNum(HUD, TEXT("CooldownMultiplier"), P->CooldownMultiplier);
		SetNum(HUD, TEXT("AttackSpeedMultiplier"), P->AttackSpeedMultiplier);
		if (P->MaxHealth > 0.0)
		{
			SetNum(Pawn, TEXT("MaxHealth"), P->MaxHealth);
			SetNum(Pawn, TEXT("Health"), P->MaxHealth);
		}
	}
	LastPushedMaxHealth = GetNum(Pawn, TEXT("MaxHealth"), 100.0);
	SetNum(HUD, TEXT("MaxHealth"), LastPushedMaxHealth);
	SetNum(HUD, TEXT("Health"), GetNum(Pawn, TEXT("Health"), 100.0));
	SetNum(HUD, TEXT("Exp"), 0.0);
	UE_LOG(LogGDD, Log, TEXT("WBP_PlayerHUD %s (level %d)"), HUD == Existing ? TEXT("taken from the character (HudRef)") : TEXT("created"), FMath::RoundToInt(GetNum(HUD, TEXT("Level"))));
	return true;
}

void UGDDPlayerHUDBridge::SyncHealth()
{
	APawn* Pawn = PlayerPawn.Get();
	if (!Pawn) { return; }
	// If a card increased max health (HUD MaxHealth grew), apply it to the character and heal
	const double HudMax = GetNum(HUD, TEXT("MaxHealth"), LastPushedMaxHealth);
	if (HudMax > LastPushedMaxHealth + 0.5)
	{
		SetNum(Pawn, TEXT("MaxHealth"), HudMax);
		SetNum(Pawn, TEXT("Health"), HudMax);
		UE_LOG(LogGDD, Log, TEXT("Upgrade: max health %.0f"), HudMax);
	}
	LastPushedMaxHealth = GetNum(Pawn, TEXT("MaxHealth"), 100.0);
	SetNum(HUD, TEXT("MaxHealth"), LastPushedMaxHealth);
	SetNum(HUD, TEXT("Health"), FMath::Max(0.0, GetNum(Pawn, TEXT("Health"), 0.0)));
}

void UGDDPlayerHUDBridge::SyncSkills(float DeltaTime)
{
	UObject* Sword = GetObj(PlayerPawn.Get(), TEXT("SwordRef"));
	if (!Sword)
	{
		// Sword not picked up yet (village): abilities dimmed
		for (const TCHAR* Ovl : { TEXT("Ovl_Q"), TEXT("Ovl_E") })
		{
			if (UWidget* W = Cast<UWidget>(GetObj(HUD, Ovl))) { W->SetRenderOpacity(0.3f); }
		}
		return;
	}

	// Apply upgrade multipliers to the sword (base values are cached on first sight)
	if (Sword != LastSword.Get())
	{
		LastSword = Sword;
		SwordBase.Reset();
		for (const FName& N : DamageVars) { if (FindFProperty<FProperty>(Sword->GetClass(), N)) { SwordBase.Add(N, GetNum(Sword, N)); } }
		for (const FName& N : CooldownVars) { if (FindFProperty<FProperty>(Sword->GetClass(), N)) { SwordBase.Add(N, GetNum(Sword, N)); } }
		QStart = EStart = -1.0;
	}
	const double DmgMul = GetNum(HUD, TEXT("DamageMultiplier"), 1.0);
	const double CdMul = GetNum(HUD, TEXT("CooldownMultiplier"), 1.0);
	for (const FName& N : DamageVars) { if (const double* B = SwordBase.Find(N)) { SetNum(Sword, N, *B * DmgMul); } }
	for (const FName& N : CooldownVars) { if (const double* B = SwordBase.Find(N)) { SetNum(Sword, N, *B * CdMul); } }

	// Attack speed: the character's animation rate
	if (ACharacter* C = Cast<ACharacter>(PlayerPawn.Get()))
	{
		C->GetMesh()->GlobalAnimRateScale = static_cast<float>(GetNum(HUD, TEXT("AttackSpeedMultiplier"), 1.0));
	}

	// Q / E cooldowns: from the actual "OnCooldown" state on the sword
	const double Now = GetWorld()->GetRealTimeSeconds();
	auto Skill = [&](const TCHAR* OnCdVar, const TCHAR* CdVar, const TCHAR* UnlockVar, double& Start, const TCHAR* Remaining, const TCHAR* Dur, const TCHAR* Ovl)
	{
		const bool bOnCd = GetBool(Sword, OnCdVar);
		const double Cd = FMath::Max(0.1, GetNum(Sword, CdVar, 5.0));
		if (bOnCd && Start < 0.0) { Start = Now; }
		if (!bOnCd) { Start = -1.0; }
		const double Left = bOnCd ? FMath::Max(0.0, Cd - (Now - Start)) : 0.0;
		SetNum(HUD, Dur, Cd);
		SetNum(HUD, Remaining, Left);
		if (UWidget* W = Cast<UWidget>(GetObj(HUD, Ovl)))
		{
			W->SetRenderOpacity(GetBool(Sword, UnlockVar) ? 1.f : 0.3f);
		}
	};
	Skill(TEXT("AreaAttackOnCooldown"), TEXT("AreaAttackCooldown"), TEXT("AreaAttackUnlocked"), QStart, TEXT("QRemaining"), TEXT("QDur"), TEXT("Ovl_Q"));
	Skill(TEXT("MagicAttackOnCooldown"), TEXT("MagicAttackCooldown"), TEXT("MagicAttackUnlocked"), EStart, TEXT("ERemaining"), TEXT("EDur"), TEXT("Ovl_E"));
	SetNum(HUD, TEXT("QCooldown"), GetNum(HUD, TEXT("QDur")));
	SetNum(HUD, TEXT("ECooldown"), GetNum(HUD, TEXT("EDur")));
}

void UGDDPlayerHUDBridge::SyncTrust(float DeltaTime)
{
	AGDDLevelDirector* Director = nullptr;
	for (TActorIterator<AGDDLevelDirector> It(GetWorld()); It; ++It) { Director = *It; break; }

	// Trust bar: each killed enemy calls the HUD's own AddExp. The bar fills on the last enemy,
	// the HUD levels up with its own logic and opens the upgrade cards. (Not given in the boss level.)
	if (Director && Director->GetTotalEnemies() > 0 && !Director->IsBossLevel())
	{
		const int32 Total = Director->GetTotalEnemies();
		if (ExpPerKill <= 0.0)
		{
			const double Need = FMath::Max(1.0, GetNum(HUD, TEXT("MaxExp"), 100.0) - GetNum(HUD, TEXT("Exp"), 0.0));
			ExpPerKill = Need / Total;
		}
		const int32 Killed = Director->IsLevelCleared() ? Total : Total - FMath::Max(0, Director->GetRemainingEnemies());
		while (KilledApplied < Killed)
		{
			++KilledApplied;
			// Give everything remaining on the last kill (avoid rounding errors)
			const double Amount = KilledApplied == Total ? FMath::Max(ExpPerKill, GetNum(HUD, TEXT("MaxExp"), 100.0) - GetNum(HUD, TEXT("Exp"), 0.0)) : ExpPerKill;
			CallBP(HUD, TEXT("AddExp"), Amount);
			UE_LOG(LogGDD, Log, TEXT("Trust bar +%.1f (%d/%d) Exp=%.1f/%.1f Level=%d Pending=%d Cards=%d"), Amount, KilledApplied, Total,
				GetNum(HUD, TEXT("Exp")), GetNum(HUD, TEXT("MaxExp")), FMath::RoundToInt(GetNum(HUD, TEXT("Level"))), FMath::RoundToInt(GetNum(HUD, TEXT("PendingLevelUps"))), GetBool(HUD, TEXT("CardsOpen")));
		}
	}

	if (bKeepTrustFull && !GetBool(HUD, TEXT("CardsOpen")))
	{
		SetNum(HUD, TEXT("Exp"), GetNum(HUD, TEXT("MaxExp"), 100.0) * 0.999);
	}

	const bool bOpen = GetBool(HUD, TEXT("CardsOpen"));
	if (bOpen && !bCardsWereOpen)
	{
		bCardsWereOpen = true;
		GDDAssets::PlayUISound(this, TEXT("SFX_CardReveal"), 0.9f);
		TestCardTime = 0.f;
		bTestShot = false;
		// Keep the level text at the top from cluttering while the cards are open
		if (UGDDHUDSubsystem* Slate = UGDDHUDSubsystem::Get(GetWorld()))
		{
			Slate->ShowBanner(FText::GetEmpty(), FText::GetEmpty(), 0.01f, FLinearColor::White, false);
		}
		UE_LOG(LogGDD, Log, TEXT("Upgrade cards opened (level %d)"), FMath::RoundToInt(GetNum(HUD, TEXT("Level"))));
	}
#if !UE_BUILD_SHIPPING
	// Developer test: take a screenshot while the cards are open and pick the first card
	if (bCardsWereOpen && GetBool(HUD, TEXT("CardsOpen")) && FParse::Param(FCommandLine::Get(), TEXT("gddtest")))
	{
		TestCardTime += DeltaTime;
		if (TestCardTime > 1.0f && !bTestShot)
		{
			bTestShot = true;
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_cards_%s"), *GetWorld()->GetMapName()), true, false);
		}
		if (TestCardTime > 2.0f)
		{
			if (UObject* Cards = GetObj(HUD, TEXT("CardsWidget")))
			{
				CallBP(Cards, TEXT("SelectCard"), 0);
			}
		}
	}
#endif
	// Card picked -> store the result persistently
	if (bCardsWereOpen && !GetBool(HUD, TEXT("CardsOpen")))
	{
		bCardsWereOpen = false;
		GDDAssets::PlayUISound(this, TEXT("SFX_CardSelect"), 0.9f);
		if (UGDDProgressSubsystem* P = Progress(GetWorld()))
		{
			P->PowerLevel = FMath::RoundToInt(GetNum(HUD, TEXT("Level"), 1.0));
			P->DamageMultiplier = GetNum(HUD, TEXT("DamageMultiplier"), 1.0);
			P->CooldownMultiplier = GetNum(HUD, TEXT("CooldownMultiplier"), 1.0);
			P->AttackSpeedMultiplier = GetNum(HUD, TEXT("AttackSpeedMultiplier"), 1.0);
			P->MaxHealth = GetNum(HUD, TEXT("MaxHealth"), 0.0);
			UE_LOG(LogGDD, Log, TEXT("Upgrade saved: damage x%.2f cooldown x%.2f speed x%.2f health %.0f"), P->DamageMultiplier, P->CooldownMultiplier, P->AttackSpeedMultiplier, P->MaxHealth);
		}
		bKeepTrustFull = true; // trust bar is full: keep it full until the map changes
	}
}


void UGDDPlayerHUDBridge::Tick(float DeltaTime)
{
	if (!bBegun)
	{
		return;
	}
	if (!HUD)
	{
		TryCreate();
		return;
	}
	// The character created its own HUD after ours: keep only one
	if (UUserWidget* Ref = Cast<UUserWidget>(GetObj(PlayerPawn.Get(), TEXT("HudRef"))))
	{
		if (Ref != HUD && Ref->IsA(HUD->GetClass()))
		{
			HUD->RemoveFromParent();
			HUD = nullptr;
			TryCreate();
			return;
		}
	}
	if (!PlayerPawn.IsValid())
	{
		// If the player respawned
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PlayerPawn = PC->GetPawn(); }
		if (!PlayerPawn.IsValid()) { return; }
	}
	SyncHealth();
	SyncSkills(DeltaTime);
	SyncTrust(DeltaTime);

#if !UE_BUILD_SHIPPING
	// Developer test: -gddskilltest -> press Q and E at 3 s, capture the cooldown indicator
	if (FParse::Param(FCommandLine::Get(), TEXT("gddskilltest")))
	{
		SkillTestTime += DeltaTime;
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && SkillTestStep == 0 && SkillTestTime > 3.f)
		{
			SkillTestStep = 1;
			if (UObject* Sw = GetObj(PlayerPawn.Get(), TEXT("SwordRef")))
			{
				for (const TCHAR* V : { TEXT("AreaAttackUnlocked"), TEXT("MagicAttackUnlocked") })
				{
					if (FBoolProperty* B = FindFProperty<FBoolProperty>(Sw->GetClass(), V)) { B->SetPropertyValue_InContainer(Sw, true); }
				}
			}
			for (const FKey& K : { EKeys::Q, EKeys::E })
			{
				PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Pressed, 1.f));
				PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Released, 0.f));
			}
			UE_LOG(LogGDD, Log, TEXT("TEST: Q and E pressed"));
		}
		if (SkillTestStep == 1 && SkillTestTime > 4.5f)
		{
			SkillTestStep = 2;
			FScreenshotRequest::RequestScreenshot(TEXT("gdd_skills"), true, false);
			UE_LOG(LogGDD, Log, TEXT("TEST: QRemaining=%.1f/%.1f ERemaining=%.1f/%.1f"), GetNum(HUD, TEXT("QRemaining")), GetNum(HUD, TEXT("QDur")), GetNum(HUD, TEXT("ERemaining")), GetNum(HUD, TEXT("EDur")));
		}
	}
#endif
}
