#include "GDDAbilities.h"
#include "GDDLog.h"
#include "GDDAssets.h"
#include "GDDPlayerHUDBridge.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

namespace
{
	void SetNumber(UObject* Obj, FName Name, double Value)
	{
		FProperty* P = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) { D->SetPropertyValue_InContainer(Obj, Value); }
		else if (FFloatProperty* F = CastField<FFloatProperty>(P)) { F->SetPropertyValue_InContainer(Obj, static_cast<float>(Value)); }
	}

	double GetNumber(const UObject* Obj, FName Name, double Default)
	{
		const FProperty* P = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (const FDoubleProperty* D = CastField<FDoubleProperty>(P)) { return D->GetPropertyValue_InContainer(Obj); }
		if (const FFloatProperty* F = CastField<FFloatProperty>(P)) { return F->GetPropertyValue_InContainer(Obj); }
		return Default;
	}

	void SetFlag(UObject* Obj, FName Name, bool bValue)
	{
		if (FBoolProperty* B = Obj ? FindFProperty<FBoolProperty>(Obj->GetClass(), Name) : nullptr)
		{
			B->SetPropertyValue_InContainer(Obj, bValue);
		}
	}

	const TCHAR* SkillKey(EGDDSkill Skill)
	{
		return Skill == EGDDSkill::Q_AreaAttack ? TEXT("Q") : Skill == EGDDSkill::E_MagicAttack ? TEXT("E") : TEXT("R");
	}
}

UGDDAbilitySubsystem* UGDDAbilitySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UGDDAbilitySubsystem>() : nullptr;
}

bool UGDDAbilitySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UGDDAbilitySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDAbilitySubsystem, STATGROUP_Tickables);
}

APawn* UGDDAbilitySubsystem::GetPlayerPawn() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

bool UGDDAbilitySubsystem::IsUnlocked(EGDDSkill Skill) const
{
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UGDDProgressSubsystem* Progress = GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
	return Progress && Progress->IsSkillUnlocked(Skill);
}

float UGDDAbilitySubsystem::GetStaminaCost(EGDDSkill Skill) const
{
	switch (Skill)
	{
	case EGDDSkill::Q_AreaAttack:  return CostQ;
	case EGDDSkill::E_MagicAttack: return CostE;
	case EGDDSkill::R_Ultimate:    return CostR;
	default:                       return 0.f;
	}
}

float UGDDAbilitySubsystem::GetUltimateCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.f, static_cast<float>(UltReadyAt - World->GetTimeSeconds())) : 0.f;
}

bool UGDDAbilitySubsystem::CanUse(EGDDSkill Skill) const
{
	return Skill != EGDDSkill::None
		&& IsUnlocked(Skill)
		&& Stamina >= GetStaminaCost(Skill)
		&& (Skill != EGDDSkill::R_Ultimate || GetUltimateCooldownRemaining() <= 0.f);
}

bool UGDDAbilitySubsystem::TryUse(EGDDSkill Skill)
{
	UWorld* World = GetWorld();
	if (!World || !CanUse(Skill))
	{
		const FString Why = !IsUnlocked(Skill) ? TEXT("locked")
			: Stamina < GetStaminaCost(Skill) ? FString::Printf(TEXT("not enough stamina (%.0f/%.0f)"), Stamina, GetStaminaCost(Skill))
			: FString::Printf(TEXT("cooldown %.1fs"), GetUltimateCooldownRemaining());
		UE_LOG(LogGDD, Log, TEXT("Ability %s denied: %s"), SkillKey(Skill), *Why);
		if (APawn* Pawn = GetPlayerPawn())
		{
			GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_Clang"), 0.25f, 0.6f); // "can't" feedback
		}
		return false;
	}

	const double Now = World->GetTimeSeconds();
	Stamina -= GetStaminaCost(Skill);
	LastSpend = Now;

	if (Skill == EGDDSkill::Q_AreaAttack)
	{
		GDDAssets::PlaySFX2D(this, TEXT("SFX_Q_Whirlwind"), 0.9f);
	}
	else if (Skill == EGDDSkill::E_MagicAttack)
	{
		GDDAssets::PlaySFX2D(this, TEXT("SFX_E_Activate"), 0.9f);
	}

	if (Skill == EGDDSkill::R_Ultimate)
	{
		UltReadyAt = Now + UltimateCooldown;
		InvulnerableUntil = Now + UltimateInvulnerability;
		if (APawn* Pawn = GetPlayerPawn())
		{
			SetNumber(Pawn, TEXT("Health"), GetNumber(Pawn, TEXT("MaxHealth"), 100.0)); // full heal
		}
		SetInvincible(true);
		const UGDDPlayerHUDBridge* Bridge = World->GetSubsystem<UGDDPlayerHUDBridge>();
		SetNumber(Bridge ? Bridge->GetHUDWidget() : nullptr, TEXT("UltFlash"), 1.0);
	}
	UE_LOG(LogGDD, Log, TEXT("Ability %s used, stamina %.0f"), SkillKey(Skill), Stamina);
	PushToHUD();
	return true;
}

void UGDDAbilitySubsystem::SetInvincible(bool bOn)
{
	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}
	if (bOn || bWeSetInvincible)
	{
		SetFlag(Pawn, TEXT("IsInvincible"), bOn);
		bWeSetInvincible = bOn;
	}
}

void UGDDAbilitySubsystem::Tick(float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	if (Now - LastSpend >= RegenDelay)
	{
		Stamina = FMath::Min(MaxStamina, Stamina + StaminaRegen * DeltaTime);
	}

	// Ultimate invulnerability: keep it on for the whole window (a dodge would otherwise switch it off)
	if (Now < InvulnerableUntil)
	{
		SetInvincible(true);
	}
	else if (bWeSetInvincible)
	{
		SetInvincible(false);
		UE_LOG(LogGDD, Log, TEXT("Ultimate: invulnerability ended"));
	}

	PushToHUD();
	AttachUltimateSlot();
	UpdateUltimateSlot(DeltaTime);
}

void UGDDAbilitySubsystem::AttachUltimateSlot()
{
	const UGDDPlayerHUDBridge* Bridge = GetWorld()->GetSubsystem<UGDDPlayerHUDBridge>();
	UUserWidget* HUD = Bridge ? Bridge->GetHUDWidget() : nullptr;
	if (!HUD || HUD == SlotHUD.Get())
	{
		return;
	}
	SlotHUD = HUD;

	// Copy everything from the Q slot so R looks the same
	UOverlay* OvlQ = Cast<UOverlay>(HUD->GetWidgetFromName(TEXT("Ovl_Q")));
	UOverlay* OvlE = Cast<UOverlay>(HUD->GetWidgetFromName(TEXT("Ovl_E")));
	UImage* ImgQ = Cast<UImage>(HUD->GetWidgetFromName(TEXT("Img_Q")));
	UImage* ImgQCD = Cast<UImage>(HUD->GetWidgetFromName(TEXT("Img_QCD")));
	UTextBlock* TxtQCD = Cast<UTextBlock>(HUD->GetWidgetFromName(TEXT("Txt_QCD")));
	UCanvasPanel* Canvas = OvlQ ? Cast<UCanvasPanel>(OvlQ->GetParent()) : nullptr;
	UCanvasPanelSlot* QSlot = OvlQ ? Cast<UCanvasPanelSlot>(OvlQ->Slot) : nullptr;
	UCanvasPanelSlot* ESlot = OvlE ? Cast<UCanvasPanelSlot>(OvlE->Slot) : nullptr;
	UTexture2D* RTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/HUD/T_HUD_Skill_R.T_HUD_Skill_R"));
	if (!Canvas || !QSlot || !ESlot || !ImgQ || !ImgQCD || !TxtQCD || !RTex || !HUD->WidgetTree)
	{
		UE_LOG(LogGDD, Warning, TEXT("Ultimate slot: WBP_PlayerHUD layout or T_HUD_Skill_R not found"));
		return;
	}

	// Q, E, R centred under the screen
	const float Spacing = ESlot->GetPosition().X - QSlot->GetPosition().X;
	QSlot->SetPosition(QSlot->GetPosition() - FVector2D(Spacing * 0.5f, 0.f));
	ESlot->SetPosition(ESlot->GetPosition() - FVector2D(Spacing * 0.5f, 0.f));

	UOverlay* Ovl = HUD->WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Ovl_R"));
	UCanvasPanelSlot* RSlot = Canvas->AddChildToCanvas(Ovl);
	RSlot->SetAnchors(ESlot->GetAnchors());
	RSlot->SetAlignment(ESlot->GetAlignment());
	RSlot->SetSize(ESlot->GetSize());
	RSlot->SetAutoSize(ESlot->GetAutoSize());
	RSlot->SetZOrder(ESlot->GetZOrder());
	RSlot->SetPosition(ESlot->GetPosition() + FVector2D(Spacing, 0.f));
	Ovl->SetVisibility(ESlateVisibility::HitTestInvisible);
	Ovl->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

	auto CopySlot = [](UWidget* From, UWidget* To)
	{
		const UOverlaySlot* A = Cast<UOverlaySlot>(From->Slot);
		UOverlaySlot* B = Cast<UOverlaySlot>(To->Slot);
		if (A && B)
		{
			B->SetPadding(A->GetPadding());
			B->SetHorizontalAlignment(A->GetHorizontalAlignment());
			B->SetVerticalAlignment(A->GetVerticalAlignment());
		}
	};

	// Icon
	UImage* ImgR = HUD->WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_R"));
	FSlateBrush IconBrush = ImgQ->GetBrush();
	IconBrush.SetResourceObject(RTex);
	ImgR->SetBrush(IconBrush);
	ImgR->SetColorAndOpacity(ImgQ->GetColorAndOpacity());
	Ovl->AddChild(ImgR);
	CopySlot(ImgQ, ImgR);

	// Cooldown sweep: same material as Q's, with the R icon where Q's texture was used
	FSlateBrush CdBrush = ImgQCD->GetBrush();
	UMaterialInterface* CdMat = Cast<UMaterialInterface>(CdBrush.GetResourceObject());
	if (UMaterialInstanceDynamic* QMid = Cast<UMaterialInstanceDynamic>(CdMat))
	{
		CdMat = QMid->Parent;
	}
	UImage* ImgRCD = HUD->WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_RCD"));
	if (CdMat)
	{
		UltMID = UMaterialInstanceDynamic::Create(CdMat, HUD);
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		CdMat->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UTexture* Value = nullptr;
			if (CdMat->GetTextureParameterValue(Info, Value) && Value == IconBrush.GetResourceObject())
			{
				UltMID->SetTextureParameterValue(Info.Name, RTex);
			}
			else if (Value && Value == ImgQ->GetBrush().GetResourceObject())
			{
				UltMID->SetTextureParameterValue(Info.Name, RTex);
			}
		}
		CdBrush.SetResourceObject(UltMID);
	}
	ImgRCD->SetBrush(CdBrush);
	ImgRCD->SetColorAndOpacity(ImgQCD->GetColorAndOpacity());
	Ovl->AddChild(ImgRCD);
	CopySlot(ImgQCD, ImgRCD);

	// Seconds left
	UTextBlock* TxtR = HUD->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_RCD"));
	TxtR->SetFont(TxtQCD->GetFont());
	TxtR->SetColorAndOpacity(TxtQCD->GetColorAndOpacity());
	TxtR->SetShadowOffset(TxtQCD->GetShadowOffset());
	TxtR->SetShadowColorAndOpacity(TxtQCD->GetShadowColorAndOpacity());
	TxtR->SetJustification(ETextJustify::Center);
	Ovl->AddChild(TxtR);
	CopySlot(TxtQCD, TxtR);

	UltOverlay = Ovl;
	UltText = TxtR;
	UE_LOG(LogGDD, Log, TEXT("Ultimate slot added next to Q / E"));
}

void UGDDAbilitySubsystem::UpdateUltimateSlot(float DeltaTime)
{
	UWidget* Ovl = UltOverlay.Get();
	if (!Ovl)
	{
		return;
	}
	const float Remaining = GetUltimateCooldownRemaining();
	const bool bUnlocked = IsUnlocked(EGDDSkill::R_Ultimate);

	// Ready again: sound + the same little "pop" the HUD does for Q / E
	if (LastUltRemaining > 0.f && Remaining <= 0.f && bUnlocked)
	{
		UltFlash = 0.25f;
		GDDAssets::PlaySFX2D(this, TEXT("SFX_SkillReady"), 0.8f);
	}
	LastUltRemaining = Remaining;

	if (UltMID)
	{
		UltMID->SetScalarParameterValue(TEXT("Remaining"), UltimateCooldown > 0.f ? Remaining / UltimateCooldown : 0.f);
	}
	if (UTextBlock* Txt = UltText.Get())
	{
		Txt->SetText(FText::AsNumber(FMath::CeilToInt(Remaining)));
		Txt->SetRenderOpacity(Remaining > 0.f ? 1.f : 0.f);
	}
	Ovl->SetRenderOpacity(bUnlocked ? 1.f : 0.3f);
	UltFlash = FMath::Max(0.f, UltFlash - DeltaTime);
	const float Pop = 1.f + 0.12f * FMath::Sin((0.25f - UltFlash) * 12.566f) * (UltFlash > 0.f ? 1.f : 0.f);
	Ovl->SetRenderScale(FVector2D(Pop));
}

void UGDDAbilitySubsystem::PushToHUD() const
{
	const UGDDPlayerHUDBridge* Bridge = GetWorld() ? GetWorld()->GetSubsystem<UGDDPlayerHUDBridge>() : nullptr;
	UUserWidget* HUD = Bridge ? Bridge->GetHUDWidget() : nullptr;
	if (!HUD)
	{
		return;
	}
	// The HUD's second bar (formerly "soul") is the stamina bar
	SetNumber(HUD, TEXT("MaxSoul"), MaxStamina);
	SetNumber(HUD, TEXT("Soul"), Stamina);
	SetFlag(HUD, TEXT("SoulFull"), CanUse(EGDDSkill::R_Ultimate));
}

// ---------------------------------------------------------------------------------------------

bool UGDDAbilityLibrary::TryUseQ(AActor* Sword)
{
	UGDDAbilitySubsystem* S = UGDDAbilitySubsystem::Get(Sword);
	return S && S->TryUse(EGDDSkill::Q_AreaAttack);
}

bool UGDDAbilityLibrary::TryUseE(AActor* Sword)
{
	UGDDAbilitySubsystem* S = UGDDAbilitySubsystem::Get(Sword);
	return S && S->TryUse(EGDDSkill::E_MagicAttack);
}

bool UGDDAbilityLibrary::TryUseUltimate(AActor* Sword)
{
	UGDDAbilitySubsystem* S = UGDDAbilitySubsystem::Get(Sword);
	return S && S->TryUse(EGDDSkill::R_Ultimate);
}
