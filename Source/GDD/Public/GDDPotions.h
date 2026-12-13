#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/WorldSubsystem.h"
#include "GDDPotions.generated.h"

class UImage;
class UTextBlock;

/** The potion slot drawn under the stamina bar: icon, potions left and the key to press. */
UCLASS()
class GDD_API UGDDPotionSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Build();
	void SetCount(int32 Count);
	/** Short "pop" when a potion is drunk, red shake when there is none. */
	void Pulse(bool bSuccess);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UImage> Icon;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CountText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> KeyText;

	float PulseTime = 0.f;
	bool bPulseOk = true;
};

/**
 * Health potions: 2 for the whole game (UGDDProgressSubsystem::HealthPotions).
 * [H] drinks one: heals HealFraction of max health. Not used at full health.
 * Adds the potion slot to WBP_PlayerHUD under the stamina bar.
 */
UCLASS()
class GDD_API UGDDPotionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "GDD|Potions")
	bool TryDrink();

	UFUNCTION(BlueprintPure, Category = "GDD|Potions")
	int32 GetPotionsLeft() const;

	/** Part of max health restored by one potion */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GDD|Potions")
	float HealFraction = 0.5f;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void AttachSlot();
	class UGDDProgressSubsystem* Progress() const;

	UPROPERTY(Transient)
	TObjectPtr<UGDDPotionSlotWidget> Slot;

	TWeakObjectPtr<UUserWidget> SlotHUD;
};
