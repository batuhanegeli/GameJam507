#include "GDDHUDSubsystem.h"
#include "GDDAssets.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	double HudNow()
	{
		return FPlatformTime::Seconds();
	}

	/** Flat-colored (no outline) health bar style */
	const FProgressBarStyle* FlatBarStyle()
	{
		static FProgressBarStyle Style = []()
		{
			FProgressBarStyle St = FCoreStyle::Get().GetWidgetStyle<FProgressBarStyle>("ProgressBar");
			St.SetBackgroundImage(*FCoreStyle::Get().GetBrush("NoBrush"));
			St.SetFillImage(*FCoreStyle::Get().GetBrush("WhiteBrush"));
			St.SetMarqueeImage(*FCoreStyle::Get().GetBrush("WhiteBrush"));
			return St;
		}();
		return &Style;
	}

	FSlateFontInfo Font(const char* Style, int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle(Style, Size);
	}

	/** Simple HUD built entirely in code. */
	TSharedRef<SWidget> BuildHud(TSharedPtr<FGDDHudState> S)
	{
		auto BannerOpacity = [S]() -> float
		{
			const double T = HudNow() - S->BannerStart;
			if (T < 0.0 || T > S->BannerDuration) { return 0.f; }
			const double In = FMath::Clamp(T / 0.35, 0.0, 1.0);
			const double Out = FMath::Clamp((S->BannerDuration - T) / 0.6, 0.0, 1.0);
			return static_cast<float>(FMath::Min(In, Out));
		};
		auto BannerScale = [S]() -> float
		{
			const double T = HudNow() - S->BannerStart;
			return 1.f + 0.08f * static_cast<float>(FMath::Clamp(1.0 - T / 0.35, 0.0, 1.0));
		};

		return SNew(SOverlay)
			.Visibility(EVisibility::HitTestInvisible)

			// --- Top center: large title + subtitle
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 95.f, 0.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([S]() { return S->Title; })
					.Font(Font("Bold", 46))
					.ColorAndOpacity_Lambda([S, BannerOpacity]() { FLinearColor C = S->TitleColor; C.A = BannerOpacity(); return FSlateColor(C); })
					.ShadowOffset(FVector2D(3.f, 3.f))
					.ShadowColorAndOpacity_Lambda([BannerOpacity]() { return FLinearColor(0.f, 0.f, 0.f, 0.85f * BannerOpacity()); })
					.RenderTransformPivot(FVector2D(0.5f, 0.5f))
					.RenderTransform_Lambda([BannerScale]() { return FSlateRenderTransform(BannerScale()); })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text_Lambda([S]() { return S->Subtitle; })
					.Font(Font("Regular", 24))
					.ColorAndOpacity_Lambda([BannerOpacity]() { return FSlateColor(FLinearColor(0.95f, 0.95f, 0.95f, BannerOpacity())); })
					.ShadowOffset(FVector2D(2.f, 2.f))
					.ShadowColorAndOpacity_Lambda([BannerOpacity]() { return FLinearColor(0.f, 0.f, 0.f, 0.85f * BannerOpacity()); })
				]
			]

			// --- Top right: enemy counter + objective line
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 28.f, 40.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(STextBlock)
					.Text_Lambda([S]() { return S->Counter; })
					.Visibility_Lambda([S]() { return S->Counter.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
					.Font(Font("Bold", 22))
					.ColorAndOpacity(FLinearColor(1.f, 0.9f, 0.7f))
					.ShadowOffset(FVector2D(2.f, 2.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text_Lambda([S]() { return S->Objective; })
					.Visibility_Lambda([S]() { return S->Objective.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
					.Font(Font("Bold", 20))
					.ColorAndOpacity_Lambda([]() {
						const float P = 0.75f + 0.25f * FMath::Sin(static_cast<float>(HudNow()) * 3.f);
						return FSlateColor(FLinearColor(0.55f * P, 0.9f * P, 1.f));
					})
					.ShadowOffset(FVector2D(2.f, 2.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
				]
			]

			// --- Top center: boss health bar (Q/E abilities are at bottom center)
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 18.f, 0.f, 0.f))
			[
					SNew(SVerticalBox)
					.Visibility_Lambda([S]() { return S->bBossVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(STextBlock)
						.Text_Lambda([S]() { return S->BossName; })
						.Font(Font("Bold", 26))
						.ColorAndOpacity_Lambda([S]() { return FSlateColor(S->bBossPhase2 ? FLinearColor(1.f, 0.25f, 0.2f) : FLinearColor(1.f, 0.85f, 0.5f)); })
						.ShadowOffset(FVector2D(2.f, 2.f))
						.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox)
						.WidthOverride(820.f)
						.HeightOverride(22.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							[
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(FLinearColor(0.03f, 0.01f, 0.01f, 0.8f))
							]
							+ SOverlay::Slot()
							[
								SNew(SProgressBar)
								.Style(FlatBarStyle())
								.Percent_Lambda([S]() { return TOptional<float>(S->BossPercentLagged); })
								.FillColorAndOpacity(FLinearColor(1.f, 0.95f, 0.8f, 0.85f))
							]
							+ SOverlay::Slot()
							[
								SNew(SProgressBar)
								.Style(FlatBarStyle())
								.Percent_Lambda([S]() { return TOptional<float>(S->BossPercent); })
								.FillColorAndOpacity_Lambda([S]() { return FSlateColor(S->bBossPhase2 ? FLinearColor(0.85f, 0.05f, 0.1f) : FLinearColor(0.9f, 0.3f, 0.05f)); })
							]
						]
					]
			];
	}
}

UGDDHUDSubsystem* UGDDHUDSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UGDDHUDSubsystem>() : nullptr;
}

bool UGDDHUDSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGDDHUDSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Hide the Blueprint "Print String" debug text in the top-left corner (it still goes to the log).
	// Start the game with -gddprint to see it again while debugging.
	if (GEngine && !FParse::Param(FCommandLine::Get(), TEXT("gddprint")))
	{
		bRestoreScreenMessages = GEngine->bEnableOnScreenDebugMessages;
		GEngine->bEnableOnScreenDebugMessages = false;
		GEngine->ClearOnScreenDebugMessages();
	}

	State = MakeShared<FGDDHudState>();
	UGameViewportClient* VP = InWorld.GetGameViewport();
	if (VP && FSlateApplication::IsInitialized())
	{
		Widget = BuildHud(State);
		VP->AddViewportWidgetContent(Widget.ToSharedRef(), 50);
		Viewport = VP;
	}
}

void UGDDHUDSubsystem::Deinitialize()
{
	if (Widget.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	// PIE: give the editor its on-screen messages back
	if (GEngine && bRestoreScreenMessages)
	{
		GEngine->bEnableOnScreenDebugMessages = true;
		bRestoreScreenMessages = false;
	}
	Super::Deinitialize();
}

void UGDDHUDSubsystem::Tick(float DeltaTime)
{
	if (State.IsValid())
	{
		// White "lagging" health bar slowly drops to the actual health
		State->BossPercentLagged = FMath::FInterpTo(State->BossPercentLagged, State->BossPercent, DeltaTime, 2.5f);
	}
}

TStatId UGDDHUDSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGDDHUDSubsystem, STATGROUP_Tickables);
}

void UGDDHUDSubsystem::ShowBanner(const FText& Title, const FText& Subtitle, float Duration, FLinearColor Color, bool bPlaySound)
{
	if (!State.IsValid()) { return; }
	State->Title = Title;
	State->Subtitle = Subtitle;
	State->TitleColor = Color;
	State->BannerStart = HudNow();
	State->BannerDuration = Duration;
	if (bPlaySound)
	{
		GDDAssets::PlaySFX2D(this, TEXT("SFX_Objective"), 0.6f);
	}
	UE_LOG(LogTemp, Log, TEXT("GDD HUD: %s - %s"), *Title.ToString(), *Subtitle.ToString());
}

void UGDDHUDSubsystem::SetObjective(const FText& Text)
{
	if (State.IsValid()) { State->Objective = Text; }
}

void UGDDHUDSubsystem::SetCounter(const FText& Text)
{
	if (State.IsValid()) { State->Counter = Text; }
}

void UGDDHUDSubsystem::ShowBossBar(const FText& Name)
{
	if (!State.IsValid()) { return; }
	State->bBossVisible = true;
	State->BossName = Name;
	State->BossPercent = 1.f;
	State->BossPercentLagged = 1.f;
}

void UGDDHUDSubsystem::SetBossHealth(float Percent, bool bPhase2)
{
	if (!State.IsValid()) { return; }
	State->BossPercent = FMath::Clamp(Percent, 0.f, 1.f);
	State->bBossPhase2 = bPhase2;
}

void UGDDHUDSubsystem::HideBossBar()
{
	if (State.IsValid()) { State->bBossVisible = false; }
}
