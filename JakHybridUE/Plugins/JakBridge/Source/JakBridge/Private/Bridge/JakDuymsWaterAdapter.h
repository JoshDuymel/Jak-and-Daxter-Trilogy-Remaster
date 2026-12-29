#pragma once

#include "CoreMinimal.h"
#include "JakBridgeSubsystem.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UClass;
class UObject;
class UWorld;

/**
 * Zero-hard-dependency Step 1 adapter bridging AJakBridgeWorldManager to SurgeWater v5.0+.
 * Uses DuymsWorldBridge v1.0 for ABI/surface discovery and FProperty-safe reflection for
 * actor/subsystem control. Falls back cleanly to native M_SandoverOcean when SurgeWater is
 * absent or jak.Duyms.EnableSurgeWater == 0.
 */
class FJakDuymsWaterAdapter
{
public:
	FJakDuymsWaterAdapter() = default;
	~FJakDuymsWaterAdapter();

	/** Returns true if SurgeWater is loaded, enabled via CVar, and actively replacing CachedOceanActor. */
	bool IsActive() const { return bActiveThisFrame; }

	/**
	 * Call once per frame from AJakBridgeWorldManager::UpdateBiomeAtmosphere().
	 * Returns true if SurgeWater owns the ocean visual this frame (caller should hide CachedOceanActor).
	 */
	bool SyncOceanForFrame(
		UWorld* World,
		EJakGameId GameId,
		const FString& PrimaryBiome,
		bool bHasCoastalLevel,
		double OceanZCm,
		const FVector& CameraLocUE,
		bool bActiveSublevelsVisible,
		bool bSimPaused);

	/** Call from AJakBridgeWorldManager::UpdateSunFromTimeOfDay() after rotating CachedSunLight. */
	void NotifySunUpdated(UWorld* World);

	/** Call from AJakBridgeWorldManager::Tick() to inject rate-limited ripples from Jak / Zoomer / Boat. */
	void TickRipples(
		UWorld* World,
		float DeltaTime,
		const FVector& JakLocUE,
		bool bHasRacer,
		const FVector& RacerLocUE,
		bool bBoatActive,
		bool bSimPaused);

	/** Lightweight reset for instant lobby swaps; keeps any spawned ocean actor warm to avoid hitches. */
	void ResetTransientStateForGameSwitch();

	/** Call on non-lobby ResetForGameSwitch() and EndPlay(). Destroys only adapter-spawned transient actors. */
	void Shutdown(UWorld* World);

private:
	bool ResolveSurgeClasses(UWorld* World);
	AActor* EnsureOceanActor(UWorld* World, double OceanZCm);
	void ApplyBiomeStyle(UWorld* World, EJakGameId GameId, const FString& PrimaryBiome);
	void ApplyPauseAndUnderwaterSafety(UWorld* World, bool bShouldPause, bool bHasCoastalLevel, double OceanZCm);
	void MaybeCaptureBathymetry(const FString& PrimaryBiome, bool bHasCoastalLevel, bool bActiveSublevelsVisible);
	void InjectRippleForMover(
		UWorld* World,
		const FVector& CurrPosUE,
		FVector& InOutPrevPosUE,
		bool& InOutHasPrev,
		float& InOutCooldownSec,
		float DeltaTime,
		float RadiusCm,
		float StrengthScale);

	TWeakObjectPtr<UClass> OceanActorClass;
	TWeakObjectPtr<UClass> WaterSubsystemClass;
	TWeakObjectPtr<UClass> WaterLibClass;
	TWeakObjectPtr<UObject> CachedSubsystem;
	TWeakObjectPtr<AActor> OceanActor;

	bool bSpawnedOceanActor = false;
	bool bLoggedDiscovery = false;
	bool bActiveThisFrame = false;
	bool bLastPausedState = false;
	bool bHasAppliedPausedState = false;

	EJakGameId LastStyledGame = EJakGameId::None;
	FString LastStyledBiome;
	FString LastBathymetryBiome;
	double LastOceanZCm = -10.0;

	FVector PrevJakLocUE = FVector::ZeroVector;
	bool bHasPrevJakLoc = false;
	float JakRippleCooldownSec = 0.0f;

	FVector PrevRacerLocUE = FVector::ZeroVector;
	bool bHasPrevRacerLoc = false;
	float RacerRippleCooldownSec = 0.0f;
};
