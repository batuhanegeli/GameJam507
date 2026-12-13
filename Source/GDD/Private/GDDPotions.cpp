#include "GDDPotions.h"
#include "GDDLog.h"
#include "GDDAssets.h"
#include "GDDPlayerHUDBridge.h"
#include "GDDProgressSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* IconPath = TEXT("/Game/UI/HUD/T_HUD_Potion.T_HUD_Potion");
	const TCHAR* FontPath = TEXT("/Game/UI/MainMenu/Fonts/F_Cinzel.F_Cinzel");
	const FKey DrinkKey = EKeys::H;
	constexpr float SlotSize = 58.f;
	/** Slot position inside the player frame panel (Pnl_Frame, 458 x 120): under the start of the stamina bar */
	const FVector2D SlotPosition(84.f, 116.f);

	double GetNumber(const UObject* Obj, FName Name, double Default)
	{
		const FProperty* P = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (const FDoubleProperty* D = CastField<FDoubleProperty>(P)) { return D->GetPropertyValue_InContainer(Obj); }
		if (const FFloatProperty* F = CastField<FFloatProperty>(P)) { return F->GetPropertyValue_InContainer(Obj); }
		return Default;
	}

	void SetNumber(UObject* Obj, FName Name, double Value)
	{
		FProperty* P = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) { D->SetPropertyValue_InContainer(Obj, Value); }
		else if (FFloatProperty* F = CastField<FFloatProperty>(P)) { F->SetPropertyValue_InContainer(Obj, static_cast<float>(Value)); }
	}

	FSlateFontInfo HudFont(int32 Size)
	{
		FSlateFontInfo Font;
		if (UObject* FontObj = LoadObject<UObject>(nullptr, FontPath))
		{
			Font = FSlateFontInfo(FontObj, Size, TEXT("Bold"));
		}
		else
		{
			Font.Size = Size;
		}
		Font.OutlineSettings.OutlineSize = 2;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
		return Font;
	}
}

// ---------------------------------------------------------------------------------------------
// UGDDPotionSlotWidget
// ---------------------------------------------------------------------------------------------

void UGDDPotionSlotWidget::Build()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("Size_Potion"));
	Box->SetWidthOverride(SlotSize);
	Box->SetHeightOverride(SlotSize);
	WidgetTree->RootWidget = Box;

	UOverlay* Over = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Ovl_Potion"));
	Box->AddChild(Over);

	Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_Potion"));
	if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, IconPath))
	{
		Icon->SetBrushFromTexture(Tex);
	}
	else
	{
		Icon->SetColorAndOpacity(FLinearColor(0.7f, 0.05f, 0.05f, 0.9f));
		UE_LOG(LogGDD, Warning, TEXT("Potions: icon %s missing"), IconPath);
	}
	if (UOverlaySlot* S = Over->AddChildToOverlay(Icon))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_PotionCount"));
	CountText->SetFont(HudFont(19));
	if (UOverlaySlot* S = Over->AddChildToOverlay(CountText))
	{
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Bottom);
		S->SetPadding(FMargin(0.f, 0.f, -2.f, -4.f));
	}

	KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_PotionKey"));
	KeyText->SetFont(HudFont(12));
	KeyText->SetText(FText::FromString(DrinkKey.GetDisplayName().ToString()));
	KeyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.85f, 0.55f)));
	if (UOverlaySlot* S = Over->AddChildToOverlay(KeyText))
	{
		S->SetHorizontalAlignment(HAlign_Left);
		S->SetVerticalAlignment(VAlign_Top);
		S->SetPadding(FMargin(-1.f, -3.f, 0.f, 0.f));
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
}

void UGDDPotionSlotWidget::SetCount(int32 Count)
{
	if (!CountText)
	{
		return;
	}
	CountText->SetText(FText::FromString(FString::Printf(TEXT("x%d"), Count)));
	CountText->SetColorAndOpacity(FSlateColor(Count > 0 ? FLinearColor(1.f, 0.95f, 0.85f) : FLinearColor(0.9f, 0.25f, 0.2f)));
	Icon->SetRenderOpacity(Count > 0 ? 1.f : 0.35f);
	KeyText->SetRenderOpacity(Count > 0 ? 1.f : 0.35f);
}

void UGDDPotionSlotWidget::Pulse(bool bSuccess)
{
	PulseTime = 0.35f;
	bPulseOk = bSuccess;
}

void UGDDPotionSlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (PulseTime <= 0.f)
	{
		return;
	}
	PulseTime = FMath::Max(0.f, PulseTime - InDeltaTime);
	const float T = PulseTime / 0.35f; // 1 -> 0
	if (bPulseOk)
	{
		SetRenderScale(FVector2D(1.f + 0.3f * FMath::Sin(T * PI)));
		SetRenderTranslation(FVector2D::ZeroVector);
	}
	else
	{
		SetRenderScale(FVector2D(1.f));
		SetRenderTranslation(FVector2D(FMath::Sin(T * 40.f) * 4.f * T, 0.f));
	}
}

// ---------------------------------------------------------------------------------------------
// UGDDPotionSubsystem
// ---------------------------------------------------------------------------------------------

bool UGDDPotionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UGDDPotionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDPotionSubsystem, STATGROUP_Tickables);
}

UGDDProgressSubsystem* UGDDPotionSubsystem::Progress() const
{
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UGDDProgressSubsystem>() : nullptr;
}

int32 UGDDPotionSubsystem::GetPotionsLeft() const
{
	const UGDDProgressSubsystem* P = Progress();
	return P ? P->HealthPotions : 0;
}

bool UGDDPotionSubsystem::TryDrink()
{
	UGDDProgressSubsystem* P = Progress();
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!P || !Pawn)
	{
		return false;
	}
	const FBoolProperty* Dead = FindFProperty<FBoolProperty>(Pawn->GetClass(), TEXT("IsDead?"));
	const double Health = GetNumber(Pawn, TEXT("Health"), 0.0);
	const double MaxHealth = GetNumber(Pawn, TEXT("MaxHealth"), 100.0);
	const bool bDead = (Dead && Dead->GetPropertyValue_InContainer(Pawn)) || Health <= 0.0;
	if (P->HealthPotions <= 0 || bDead || Health >= MaxHealth - 0.5)
	{
		UE_LOG(LogGDD, Log, TEXT("Potion: not used (left=%d health=%.0f/%.0f)"), P->HealthPotions, Health, MaxHealth);
		if (Slot) { Slot->Pulse(false); }
		GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_Clang"), 0.25f, 0.6f);
		return false;
	}

	SetNumber(Pawn, TEXT("Health"), FMath::Min(MaxHealth, Health + MaxHealth * HealFraction));
	--P->HealthPotions;
	if (Slot)
	{
		Slot->SetCount(P->HealthPotions);
		Slot->Pulse(true);
	}
	GDDAssets::PlaySFX2D(Pawn, TEXT("SFX_MagicCharge"), 0.6f, 1.5f);
	UE_LOG(LogGDD, Log, TEXT("Potion: drunk, health %.0f -> %.0f, %d left"), Health, GetNumber(Pawn, TEXT("Health"), 0.0), P->HealthPotions);
	return true;
}

void UGDDPotionSubsystem::AttachSlot()
{
	const UGDDPlayerHUDBridge* Bridge = GetWorld()->GetSubsystem<UGDDPlayerHUDBridge>();
	UUserWidget* HUD = Bridge ? Bridge->GetHUDWidget() : nullptr;
	if (!HUD || HUD == SlotHUD.Get())
	{
		return;
	}

	// Place the slot inside the player frame panel (it shakes with the frame), under the stamina bar
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(HUD->GetWidgetFromName(TEXT("Pnl_Frame")));
	if (!Canvas)
	{
		UE_LOG(LogGDD, Warning, TEXT("Potions: Pnl_Frame not found in WBP_PlayerHUD"));
		SlotHUD = HUD;
		return;
	}
	if (!Slot)
	{
		Slot = CreateWidget<UGDDPotionSlotWidget>(HUD->GetOwningPlayer(), UGDDPotionSlotWidget::StaticClass());
		Slot->Build();
	}
	if (UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Slot))
	{
		S->SetAutoSize(true);
		S->SetZOrder(10);
		S->SetPosition(SlotPosition);
	}
	Slot->SetCount(GetPotionsLeft());
	SlotHUD = HUD;
}

void UGDDPotionSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	AttachSlot();
	if (PC->WasInputKeyJustPressed(DrinkKey))
	{
		TryDrink();
	}
}
