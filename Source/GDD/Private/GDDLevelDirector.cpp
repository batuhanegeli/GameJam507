#include "GDDLevelDirector.h"
#include "GDDEnemyCharacter.h"
#include "GDDBossFX.h"
#include "GDDBossCharacter.h"
#include "GDDHUDSubsystem.h"
#include "GDDAssets.h"
#include "GDDFX.h"
#include "GDDLog.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GDDProgressSubsystem.h"
#include "Components/BillboardComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

AGDDLevelDirector::AGDDLevelDirector()
{
	Icon = CreateDefaultSubobject<UBillboardComponent>(TEXT("Icon"));
	RootComponent = Icon;
	Icon->bIsScreenSizeScaled = true;
}

void AGDDLevelDirector::BeginPlay()
{
	Super::BeginPlay();

	if (bLockLegacyLevelTriggers)
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			// Legacy transition triggers: actors with a "LevelName" variable or whose name contains LevelTrigger
			const FString ClassName = It->GetClass()->GetName();
			const bool bHasLevelName = FindFProperty<FProperty>(It->GetClass(), TEXT("LevelName")) != nullptr;
			if (*It != this && (bHasLevelName || ClassName.Contains(TEXT("LevelTrigger"))))
			{
				LockedTriggers.Add(*It);
			}
		}
		SetLegacyTriggersEnabled(false);
	}

	for (TActorIterator<AGDDBossCharacter> It(GetWorld()); It; ++It)
	{
		bBossLevel = true;
	}
	FTimerHandle StartHandle;
	GetWorldTimerManager().SetTimer(StartHandle, this, &AGDDLevelDirector::ShowStart, 1.2f, false);

	GetWorldTimerManager().SetTimer(PollTimer, this, &AGDDLevelDirector::Poll, 0.5f, true, 0.5f);

#if !UE_BUILD_SHIPPING
	// Developer test: -gddtest teleports the player next to enemies, -gddkill kills enemies one by one
	bTestMode = FParse::Param(FCommandLine::Get(), TEXT("gddtest"));
	bTestKill = FParse::Param(FCommandLine::Get(), TEXT("gddkill"));
	if (bTestMode)
	{
		UE_LOG(LogGDD, Log, TEXT("GDD TEST MODE: %s"), *GetWorld()->GetMapName());
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, this, &AGDDLevelDirector::RunTestStep, FParse::Param(FCommandLine::Get(), TEXT("gddshot")) ? 0.6f : 1.0f, true, 2.0f);
	}
#endif
}

void AGDDLevelDirector::RunTestStep()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		UE_LOG(LogGDD, Warning, TEXT("TEST: no player"));
		return;
	}
	if (bTestMode)
	{
		if (FBoolProperty* Inv = FindFProperty<FBoolProperty>(Player->GetClass(), TEXT("IsInvincible")))
		{
			Inv->SetPropertyValue_InContainer(Player, true);
		}
	}
	AGDDEnemyCharacter* Nearest = nullptr;
	float Best = TNumericLimits<float>::Max();
	for (TActorIterator<AGDDEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			const float D = FVector::Dist(It->GetActorLocation(), Player->GetActorLocation());
			if (D < Best) { Best = D; Nearest = *It; }
		}
	}
	if (!Nearest)
	{
		if (!Portal && bCleared && FParse::Param(FCommandLine::Get(), TEXT("gddshot")))
		{
			static int32 EndShots = 0;
			if (EndShots < 6)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_%s_end_%d"), *GetWorld()->GetMapName(), EndShots), true, false);
				++EndShots;
			}
			return;
		}
		if (Portal && FParse::Param(FCommandLine::Get(), TEXT("gddshot")))
		{
			static int32 PortalShots = 0;
			if (PortalShots < 4)
			{
				if (APlayerController* PCc = Cast<APlayerController>(Player->GetController()))
				{
					ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator);
					const FVector PL = Portal->GetActorLocation();
					const FVector CamLoc = PL + FVector(-1100.f, -800.f, 300.f);
					Cam->SetActorLocationAndRotation(CamLoc, (PL + FVector(0, 0, 250.f) - CamLoc).Rotation());
					PCc->SetViewTarget(Cam);
				}
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_%s_portal_%d"), *GetWorld()->GetMapName(), PortalShots), true, false);
				++PortalShots;
				return;
			}
		}
		// -gddendshots: screenshots of the ending (boss defeated, light at the throne) before walking in
		if (bTestKill && FParse::Param(FCommandLine::Get(), TEXT("gddendshots")))
		{
			static int32 EndStep = 0;
			APlayerController* EPC = Cast<APlayerController>(Player->GetController());
			if (!Portal)
			{
				return; // wait for the light
			}
			if (EndStep < 3)
			{
				const FVector PL = Portal->GetActorLocation();
				const FVector Stand(PL.X, PL.Y - 1300.f, PL.Z - 110.f);
				if (EndStep == 0)
				{
					Player->TeleportTo(Stand, FRotator(0.f, 90.f, 0.f));
					if (EPC) { EPC->SetControlRotation(FRotator(-8.f, 90.f, 0.f)); }
				}
				else
				{
					FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_end_%d_light_at_throne"), EndStep + 1), true, false);
				}
				++EndStep;
				return;
			}
		}
		if (Portal && bTestKill)
		{
			UE_LOG(LogGDD, Log, TEXT("TEST: walking player to the portal"));
			Player->TeleportTo(Portal->GetActorLocation(), Player->GetActorRotation());
		}
		return;
	}
	const float NowT = GetWorld()->GetTimeSeconds();
	if (FParse::Param(FCommandLine::Get(), TEXT("gddshot")))
	{
		// Visual check: place the player in front of the enemy, take a few screenshots
		static int32 ShotIndex = 0;
		static TWeakObjectPtr<AGDDEnemyCharacter> ShotTarget;
		static TWeakObjectPtr<ACameraActor> ShotCam;
		APlayerController* PC = Cast<APlayerController>(Player->GetController());
		if (Portal && PC && ShotCam.IsValid())
		{
			static int32 PortalShots = 0;
			const FVector PL = Portal->GetActorLocation();
			const FVector CamLoc = PL + FVector(-900.f, -700.f, 350.f);
			ShotCam->SetActorLocationAndRotation(CamLoc, (PL + FVector(0, 0, 300.f) - CamLoc).Rotation());
			PC->SetViewTarget(ShotCam.Get());
			if (PortalShots < 4 && NowT > 0.f)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_%s_portal_%d"), *GetWorld()->GetMapName(), PortalShots), true, false);
				++PortalShots;
			}
			return;
		}
		if (!ShotTarget.IsValid())
		{
			ShotTarget = Nearest;
			if (USkeletalMeshComponent* M = Nearest->GetMesh())
			{
				UE_LOG(LogGDD, Log, TEXT("TEST mesh=%s anim=%s visible=%d hidden=%d actor=%s meshloc=%s bounds=%s scale=%s"),
					*GetNameSafe(M->GetSkeletalMeshAsset()), *GetNameSafe(M->AnimationData.AnimToPlay), M->IsVisible(), M->bHiddenInGame,
					*Nearest->GetActorLocation().ToString(), *M->GetComponentLocation().ToString(), *M->Bounds.BoxExtent.ToString(), *M->GetComponentScale().ToString());
			}
		}
		AGDDEnemyCharacter* T = ShotTarget.Get();
		int32 MaxShots = 12;
		FParse::Value(FCommandLine::Get(), TEXT("gddshots="), MaxShots);
		if (NowT > 2.f && ShotIndex < MaxShots && T && PC)
		{
			const FVector EnemyLoc = T->GetActorLocation();
			const FVector Fwd = T->GetActorForwardVector();
			const FVector Side = FVector::CrossProduct(Fwd, FVector::UpVector);
			const float Size = T->GetSimpleCollisionHalfHeight() / 90.f;
			if (!ShotCam.IsValid())
			{
				ShotCam = GetWorld()->SpawnActor<ACameraActor>(EnemyLoc, FRotator::ZeroRotator);
			}
			{
				float CamMul = 1.f;
				FParse::Value(FCommandLine::Get(), TEXT("gddcamdist="), CamMul);
				const FVector CamLoc = EnemyLoc + (Fwd * 230.f + Side * 120.f + FVector(0, 0, 20.f)) * Size * CamMul;
				ShotCam->SetActorLocationAndRotation(CamLoc, (EnemyLoc - CamLoc).Rotation());
			}
			PC->SetViewTarget(ShotCam.Get());
			if (FParse::Param(FCommandLine::Get(), TEXT("gddrefpose")))
			{
				T->GetMesh()->SetAnimationMode(EAnimationMode::AnimationCustomMode);
			}
			// 0-3: player far away (idle), 4+: player nearby (attack)
			float PlayerDist = 170.f;
			FParse::Value(FCommandLine::Get(), TEXT("gddplayerdist="), PlayerDist);
			const FVector PlayerSpot = ShotIndex < 4 ? EnemyLoc + Fwd * FMath::Max(4000.f, T->SightRange + 2000.f) + FVector(0, 0, 300) : EnemyLoc + (Fwd * PlayerDist - Side * 60.f) * Size + FVector(0, 0, 30);
			Player->TeleportTo(PlayerSpot, Player->GetActorRotation());
			if (ShotIndex == 2 || ShotIndex >= 5)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("gdd_%s_%02d"), *GetWorld()->GetMapName(), ShotIndex), true, false);
				UE_LOG(LogGDD, Log, TEXT("TEST: screenshot %d (%s)"), ShotIndex, *T->GetName());
			}
			++ShotIndex;
		}
		if (!bTestKill)
		{
			return;
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("gddboss")))
	{
		// Boss test: drop to phase 2 at 10 s, move the player far away every 7 s (for ranged attacks)
		if (NowT > 10.f && Nearest->GetHealthPercent() > 0.45f)
		{
			UGameplayStatics::ApplyDamage(Nearest, Nearest->EnemyMaxHealth * 0.6f, Player->GetController(), Player, UDamageType::StaticClass());
			UE_LOG(LogGDD, Log, TEXT("TEST: boss health %.0f%%"), Nearest->GetHealthPercent() * 100.f);
		}
		if (FMath::Fmod(NowT, 7.f) < 1.f && Best < 900.f)
		{
			const FVector Away = Nearest->GetActorLocation() - Nearest->GetActorForwardVector() * -1300.f + FVector(0, 0, 50);
			Player->TeleportTo(Away, Player->GetActorRotation());
			UE_LOG(LogGDD, Log, TEXT("TEST: player moved far away"));
			return;
		}
	}
	if (Best > 900.f && !(FParse::Param(FCommandLine::Get(), TEXT("gddboss")) && NowT > 9.f))
	{
		const FVector Dest = Nearest->GetActorLocation() + Nearest->GetActorForwardVector() * 450.f + FVector(0, 0, 50);
		Player->TeleportTo(Dest, (Nearest->GetActorLocation() - Dest).Rotation());
		UE_LOG(LogGDD, Log, TEXT("TEST: player teleported next to %s (was %.0f cm away)"), *Nearest->GetName(), Best);
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (bTestKill && Now >= TestNextKillTime && Now > 5.f)
	{
		TestNextKillTime = Now + 1.5f;
		// Same path as the player's sword damage: ApplyDamage
		UGameplayStatics::ApplyDamage(Nearest, 20.f, Player->GetController(), Player, UDamageType::StaticClass());
		UGameplayStatics::ApplyDamage(Nearest, 100000.f, Player->GetController(), Player, UDamageType::StaticClass());
	}
}

void AGDDLevelDirector::SetLegacyTriggersEnabled(bool bEnabled)
{
	for (AActor* A : LockedTriggers)
	{
		if (A)
		{
			A->SetActorEnableCollision(bEnabled);
		}
	}
}

void AGDDLevelDirector::ShowStart()
{
	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		if (!StartTitle.IsEmpty() || !StartSubtitle.IsEmpty())
		{
			HUD->ShowBanner(StartTitle, StartSubtitle, 5.f, FLinearColor(1.f, 0.85f, 0.45f), true);
		}
		HUD->SetObjective(!ObjectiveText.IsEmpty() ? ObjectiveText : StartSubtitle);
	}
}

void AGDDLevelDirector::Poll()
{
	// Re-apply abilities unlocked in previous maps to the sword in this map
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UGDDProgressSubsystem* Progress = GI->GetSubsystem<UGDDProgressSubsystem>())
		{
			Progress->ApplyUnlocksToWorld(this);
		}
	}

	if (bCleared)
	{
		return;
	}

	int32 Alive = 0;
	for (TActorIterator<AGDDEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (It->bCountsForLevelProgress && !It->IsDead())
		{
			++Alive;
		}
	}
	MaxSeen = FMath::Max(MaxSeen, Alive);

	if (Alive != LastAlive)
	{
		UE_LOG(LogGDD, Log, TEXT("Enemies remaining: %d / %d"), Alive, MaxSeen);
	}
	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		if (!bBossLevel && MaxSeen > 0)
		{
			HUD->SetCounter(FText::FromString(FString::Printf(TEXT("Enemies: %d / %d"), Alive, MaxSeen)));
			if (Alive == 1 && LastAlive > 1 && MaxSeen > 1)
			{
				HUD->ShowBanner(FText::GetEmpty(), FText::FromString(TEXT("One enemy left!")), 2.2f, FLinearColor::White, false);
			}
		}
	}
	LastAlive = Alive;

	if (MaxSeen > 0 && Alive == 0)
	{
		CompleteLevel();
	}
}

void AGDDLevelDirector::CompleteLevel()
{
	if (bCleared)
	{
		return;
	}
	bCleared = true;
	UE_LOG(LogGDD, Log, TEXT("LEVEL CLEARED. Skill=%d Next=%s"), static_cast<int32>(SkillToUnlock), *NextLevelName.ToString());

	if (SkillToUnlock != EGDDSkill::None)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UGDDProgressSubsystem* Progress = GI->GetSubsystem<UGDDProgressSubsystem>())
			{
				Progress->UnlockSkill(SkillToUnlock);
			}
		}
	}

	if (UGDDHUDSubsystem* HUD = UGDDHUDSubsystem::Get(this))
	{
		HUD->SetCounter(FText::GetEmpty());
		if (bBossLevel)
		{
			FTimerHandle VH;
			GetWorldTimerManager().SetTimer(VH, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (UGDDHUDSubsystem* H = UGDDHUDSubsystem::Get(this))
				{
					H->ShowBanner(!ClearTitle.IsEmpty() ? ClearTitle : FText::FromString(TEXT("ABI DEFEATED")),
						!ClearSubtitle.IsEmpty() ? ClearSubtitle : FText::FromString(TEXT("Congratulations, you beat the game!")), 9.f, FLinearColor(1.f, 0.8f, 0.3f), false);
					H->SetObjective(FText::GetEmpty());
				}
				GDDAssets::PlaySFX2D(this, TEXT("SFX_Victory"), 0.9f);
			}), 1.2f, false);
		}
		else
		{
			HUD->ShowBanner(!ClearTitle.IsEmpty() ? ClearTitle : FText::FromString(TEXT("AREA CLEARED")),
				!ClearSubtitle.IsEmpty() ? ClearSubtitle : FText::FromString(TEXT("Go to the light!")), 5.f, FLinearColor(0.6f, 1.f, 0.7f), true);
			HUD->SetObjective(FText::FromString(TEXT("► Go to the light")));
		}

		if (SkillToUnlock != EGDDSkill::None)
		{
			const FText SkillText = FText::FromString(
				SkillToUnlock == EGDDSkill::Q_AreaAttack ? TEXT("[Q] Spin Attack unlocked! (30 stamina)")
				: SkillToUnlock == EGDDSkill::E_MagicAttack ? TEXT("[E] Sword Ignite unlocked! (50 stamina)")
				: TEXT("[R] Ultimate unlocked! (80 stamina)"));
			FTimerHandle SH;
			GetWorldTimerManager().SetTimer(SH, FTimerDelegate::CreateWeakLambda(this, [this, SkillText]()
			{
				if (UGDDHUDSubsystem* H = UGDDHUDSubsystem::Get(this))
				{
					H->ShowBanner(FText::FromString(TEXT("NEW ABILITY")), SkillText, 4.5f, FLinearColor(0.45f, 0.85f, 1.f), false);
				}
				GDDAssets::PlaySFX2D(this, TEXT("SFX_PortalOpen"), 0.6f, 1.25f);
			}), 5.5f, false);
		}
	}

	if (bReenableLegacyTriggersOnClear)
	{
		SetLegacyTriggersEnabled(true);
	}

	// Boss level (end of the game): the light leads back to the main menu (Lvl_StylizedVillage shows it)
	const bool bToMainMenu = bBossLevel && NextLevelName.IsNone();
	const FName Destination = bToMainMenu ? FName(TEXT("Lvl_StylizedVillage")) : NextLevelName;
	if (Destination.IsNone())
	{
		return;
	}

	FVector Where = ExitLocation;
	if (Where.IsNearlyZero())
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Where = Player->GetActorLocation() + Player->GetActorForwardVector() * 500.f;
		}
	}

	// Rest the base of the light pillar on the ground (trigger half-height 220)
	{
		FHitResult Hit;
		FCollisionQueryParams QP(SCENE_QUERY_STAT(GDDPortalGround), false, this);
		if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) { QP.AddIgnoredActor(P); }
		// Trace down from just above the point (so it doesn't land on a roof/treetop)
		if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0, 0, 60), Where - FVector(0, 0, 2000), ECC_Visibility, QP))
		{
			Where = Hit.ImpactPoint;
		}
		Where += FVector(0, 0, 218.f);
	}

	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Where, Destination, bToMainMenu]()
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Portal = GetWorld()->SpawnActor<AGDDExitPortal>(AGDDExitPortal::StaticClass(), Where, FRotator::ZeroRotator, P);
		if (Portal)
		{
			Portal->NextLevelName = Destination;
			Portal->bReturnToMainMenu = bToMainMenu;
			Portal->MovieFile = ExitMovie;
			Portal->SetPortalActive(true);
			UE_LOG(LogGDD, Log, TEXT("Portal opened: %s -> %s%s"), *Portal->GetActorLocation().ToString(), *Destination.ToString(), bToMainMenu ? TEXT(" (main menu)") : TEXT(""));
			if (bToMainMenu)
			{
				if (UGDDHUDSubsystem* H = UGDDHUDSubsystem::Get(this))
				{
					H->SetObjective(FText::FromString(TEXT("► Go to the light at the throne")));
				}
			}
		}
	}), FMath::Max(PortalDelay, 0.01f), false);
}
