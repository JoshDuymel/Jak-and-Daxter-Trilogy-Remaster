#include "Bridge/JakDuymsWaterAdapter.h"

#include "Bridge/DuymsWorldBridgeContract.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "JakBridgeModule.h"
#include "Modules/ModuleManager.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/Function.h"
#include "UObject/EnumProperty.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"

namespace
{
	TAutoConsoleVariable<int32> CVarJakDuymsEnableSurgeWater(
		TEXT("jak.Duyms.EnableSurgeWater"),
		1,
		TEXT("Enable optional SurgeWater ocean bridge when the SurgeWater plugin is loaded (0 = instant fallback to M_SandoverOcean)."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarJakDuymsSurgeWaterRipples(
		TEXT("jak.Duyms.SurgeWaterRipples"),
		1,
		TEXT("Inject rate-limited SurgeWater ripples from Jak and active Zoomer/Boat movers."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarJakDuymsSurgeWaterBathymetry(
		TEXT("jak.Duyms.SurgeWaterBathymetry"),
		1,
		TEXT("Capture SurgeWater shoreline bathymetry once streamed coastal sublevels become visible."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarJakDuymsSurgeWaterAudio(
		TEXT("jak.Duyms.SurgeWaterAudio"),
		0,
		TEXT("Allow SurgeWater auto-spawned ocean audio (0 keeps OpenGOAL 989snd ambience dominant)."),
		ECVF_Default);

	// ---------- FProperty-safe reflection helpers (zero hard plugin dependency) ----------

	bool SetFloatProp(UObject* Obj, FName PropName, float Value)
	{
		if (!Obj)
		{
			return false;
		}
		if (FFloatProperty* P = FindFProperty<FFloatProperty>(Obj->GetClass(), PropName))
		{
			P->SetPropertyValue_InContainer(Obj, Value);
			return true;
		}
		return false;
	}

	bool SetBoolProp(UObject* Obj, FName PropName, bool bValue)
	{
		if (!Obj)
		{
			return false;
		}
		if (FBoolProperty* P = FindFProperty<FBoolProperty>(Obj->GetClass(), PropName))
		{
			P->SetPropertyValue_InContainer(Obj, bValue);
			return true;
		}
		return false;
	}

	bool SetEnumByNameInContainer(UStruct* OwnerStruct, void* Container, FName PropName, const TCHAR* EnumValueName)
	{
		if (!OwnerStruct || !Container)
		{
			return false;
		}
		if (FEnumProperty* EP = FindFProperty<FEnumProperty>(OwnerStruct, PropName))
		{
			if (const UEnum* Enum = EP->GetEnum())
			{
				const int64 Val = Enum->GetValueByNameString(EnumValueName);
				if (Val != INDEX_NONE)
				{
					EP->GetUnderlyingProperty()->SetIntPropertyValue(EP->ContainerPtrToValuePtr<void>(Container), Val);
					return true;
				}
			}
		}
		else if (FByteProperty* BP = FindFProperty<FByteProperty>(OwnerStruct, PropName))
		{
			if (BP->Enum)
			{
				const int64 Val = BP->Enum->GetValueByNameString(EnumValueName);
				if (Val != INDEX_NONE)
				{
					BP->SetPropertyValue_InContainer(Container, static_cast<uint8>(Val));
					return true;
				}
			}
		}
		return false;
	}

	void SetObjectParm(UFunction* Func, void* Parms, FName ParmName, UObject* Value)
	{
		if (FObjectPropertyBase* P = FindFProperty<FObjectPropertyBase>(Func, ParmName))
		{
			P->SetObjectPropertyValue_InContainer(Parms, Value);
		}
	}

	void SetBoolParm(UFunction* Func, void* Parms, FName ParmName, bool bValue)
	{
		if (FBoolProperty* P = FindFProperty<FBoolProperty>(Func, ParmName))
		{
			P->SetPropertyValue_InContainer(Parms, bValue);
		}
	}

	void SetFloatParm(UFunction* Func, void* Parms, FName ParmName, float Value)
	{
		if (FFloatProperty* P = FindFProperty<FFloatProperty>(Func, ParmName))
		{
			P->SetPropertyValue_InContainer(Parms, Value);
		}
	}

	void SetIntParm(UFunction* Func, void* Parms, FName ParmName, int32 Value)
	{
		if (FIntProperty* P = FindFProperty<FIntProperty>(Func, ParmName))
		{
			P->SetPropertyValue_InContainer(Parms, Value);
		}
	}

	void SetVectorParm(UFunction* Func, void* Parms, FName ParmName, const FVector& Value)
	{
		if (FStructProperty* P = FindFProperty<FStructProperty>(Func, ParmName))
		{
			if (P->Struct == TBaseStructure<FVector>::Get())
			{
				*P->ContainerPtrToValuePtr<FVector>(Parms) = Value;
			}
		}
	}

	bool CallReflectedFunction(
		UObject* Target,
		FName FuncName,
		TFunctionRef<void(UFunction*, void*)> FillParms)
	{
		if (!Target)
		{
			return false;
		}
		UFunction* Func = Target->FindFunction(FuncName);
		if (!Func)
		{
			return false;
		}

		const int32 AllocSize = FMath::Max<int32>(Func->ParmsSize, 16);
		const uint32 AllocAlign = FMath::Max<uint32>(Func->GetMinAlignment(), 16u);
		void* ParmsBuf = FMemory::MallocZeroed(AllocSize, AllocAlign);

		for (TFieldIterator<FProperty> It(Func); It && (It->PropertyFlags & CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(ParmsBuf);
		}

		FillParms(Func, ParmsBuf);
		Target->ProcessEvent(Func, ParmsBuf);

		for (TFieldIterator<FProperty> It(Func); It && (It->PropertyFlags & CPF_Parm); ++It)
		{
			It->DestroyValue_InContainer(ParmsBuf);
		}
		FMemory::Free(ParmsBuf);
		return true;
	}

	bool CallReflectedNoArgs(UObject* Target, FName FuncName)
	{
		return CallReflectedFunction(Target, FuncName, [](UFunction*, void*) {});
	}
}

FJakDuymsWaterAdapter::~FJakDuymsWaterAdapter() = default;

bool FJakDuymsWaterAdapter::ResolveSurgeClasses(UWorld* World)
{
	if (!World || !FModuleManager::Get().IsModuleLoaded(TEXT("SurgeWater")))
	{
		return false;
	}

	if (!OceanActorClass.IsValid())
	{
		OceanActorClass = FindFirstObject<UClass>(TEXT("/Script/SurgeWater.SurgeOceanActor"), EFindFirstObjectOptions::NativeFirst);
	}
	if (!WaterSubsystemClass.IsValid())
	{
		WaterSubsystemClass = FindFirstObject<UClass>(TEXT("/Script/SurgeWater.SurgeWaterSubsystem"), EFindFirstObjectOptions::NativeFirst);
	}
	if (!WaterLibClass.IsValid())
	{
		WaterLibClass = FindFirstObject<UClass>(TEXT("/Script/SurgeWater.SurgeWaterBlueprintLibrary"), EFindFirstObjectOptions::NativeFirst);
	}

	if (!CachedSubsystem.IsValid() && WaterSubsystemClass.IsValid())
	{
		UClass* SubCls = WaterSubsystemClass.Get();
		if (SubCls->IsChildOf(UWorldSubsystem::StaticClass()))
		{
			CachedSubsystem = World->GetSubsystemBase(SubCls);
		}
		else if (SubCls->IsChildOf(UGameInstanceSubsystem::StaticClass()))
		{
			if (UGameInstance* GI = World->GetGameInstance())
			{
				CachedSubsystem = GI->GetSubsystemBase(SubCls);
			}
		}
	}

	const bool bReady = OceanActorClass.IsValid() && WaterLibClass.IsValid();
	if (bReady && !bLoggedDiscovery)
	{
		bLoggedDiscovery = true;
		const bool bHasBridgeProvider =
			(DuymsWorldBridge::FindProviderForWorld<IDuymsWaterSurfaceBridge>(World) != nullptr);
		UE_LOG(LogJakBridge, Log,
			TEXT("[DuymsBridge] SurgeWater detected (ABI v1 provider=%d, subsystem=%d). Use 'jak.Duyms.EnableSurgeWater 0' to revert to M_SandoverOcean."),
			bHasBridgeProvider ? 1 : 0,
			CachedSubsystem.IsValid() ? 1 : 0);
	}
	return bReady;
}

AActor* FJakDuymsWaterAdapter::EnsureOceanActor(UWorld* World, double OceanZCm)
{
	if (OceanActor.IsValid())
	{
		return OceanActor.Get();
	}
	UClass* OceanCls = OceanActorClass.Get();
	if (!World || !OceanCls)
	{
		return nullptr;
	}

	// Prefer any hand-placed ASurgeOceanActor in the persistent map first.
	for (TActorIterator<AActor> It(World, OceanCls); It; ++It)
	{
		if (AActor* Existing = *It)
		{
			OceanActor = Existing;
			bSpawnedOceanActor = false;
			UE_LOG(LogJakBridge, Log, TEXT("[DuymsBridge] Bound to level-placed SurgeOceanActor '%s'."), *Existing->GetName());
			return Existing;
		}
	}

	// Otherwise spawn a conservative, dock-safe transient ASurgeOceanActor (zero .umap edits required).
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Spawned = World->SpawnActor<AActor>(
		OceanCls,
		FVector(0.0, 0.0, OceanZCm),
		FRotator::ZeroRotator,
		SpawnParams);
	if (!Spawned)
	{
		return nullptr;
	}

	// Conservative 60 FPS defaults calibrated so swells never bury Sandover docks or fight PS2 water height.
	SetFloatProp(Spawned, TEXT("WaterLevelCm"), static_cast<float>(OceanZCm));
	SetFloatProp(Spawned, TEXT("WindSpeedMps"), 7.5f);
	SetFloatProp(Spawned, TEXT("SwellAmount"), 0.28f);
	SetFloatProp(Spawned, TEXT("Choppiness"), 0.95f);
	SetFloatProp(Spawned, TEXT("MaxWaveHeightCm"), 85.0f);
	SetFloatProp(Spawned, TEXT("WaveHeightGain"), 0.22f);
	SetBoolProp(Spawned, TEXT("bAutoCaptureBathymetryOnBeginPlay"), false);
	SetBoolProp(Spawned, TEXT("bAutoSpawnWaterAudio"), CVarJakDuymsSurgeWaterAudio.GetValueOnGameThread() != 0);
	SetBoolProp(Spawned, TEXT("bAutoUpdateUnderwaterCamera"), true);
	SetEnumByNameInContainer(OceanCls, Spawned, TEXT("QualityProfile"), TEXT("Game_60FPS"));
	SetEnumByNameInContainer(OceanCls, Spawned, TEXT("RenderLayerMode"), TEXT("SingleLayerWater_1Layer"));
	SetEnumByNameInContainer(OceanCls, Spawned, TEXT("WaveLayerCount"), TEXT("TwoLayers_SwellAndChop"));
	CallReflectedNoArgs(Spawned, TEXT("MarkSpectrumDirty"));

	OceanActor = Spawned;
	bSpawnedOceanActor = true;
	UE_LOG(LogJakBridge, Log, TEXT("[DuymsBridge] Spawned transient SurgeOceanActor at Z=%.1f cm."), OceanZCm);
	return Spawned;
}

void FJakDuymsWaterAdapter::ApplyBiomeStyle(UWorld* World, EJakGameId GameId, const FString& PrimaryBiome)
{
	if (GameId == LastStyledGame && PrimaryBiome == LastStyledBiome)
	{
		return;
	}
	LastStyledGame = GameId;
	LastStyledBiome = PrimaryBiome;

	UObject* LibCDO = WaterLibClass.IsValid() ? WaterLibClass->GetDefaultObject() : nullptr;
	if (!World || !LibCDO)
	{
		return;
	}

	const TCHAR* PresetName = TEXT("TropicalTurquoiseLagoon");
	const TCHAR* StylizedOverride = nullptr;
	float StylizedBlend = 0.20f;

	if (PrimaryBiome == TEXT("misty") || PrimaryBiome == TEXT("swamp"))
	{
		PresetName = TEXT("MythicCoastHybrid");
		StylizedOverride = TEXT("Swamp");
		StylizedBlend = 0.45f;
	}
	else if (GameId == EJakGameId::Jak2 || PrimaryBiome == TEXT("ctyport") || PrimaryBiome.StartsWith(TEXT("atoll")))
	{
		PresetName = TEXT("MythicCoastHybrid");
		StylizedBlend = 0.15f;
	}
	else if (GameId == EJakGameId::Jak3 && (PrimaryBiome.StartsWith(TEXT("wascity")) || PrimaryBiome.StartsWith(TEXT("desert"))))
	{
		PresetName = TEXT("TropicalTurquoiseLagoon");
		StylizedBlend = 0.25f;
	}

	CallReflectedFunction(LibCDO, TEXT("ApplyBuiltInWaterStylePreset"),
		[World, PresetName](UFunction* Func, void* Parms)
		{
			SetObjectParm(Func, Parms, TEXT("WorldContextObject"), World);
			SetEnumByNameInContainer(Func, Parms, TEXT("PresetKind"), PresetName);
			SetBoolParm(Func, Parms, TEXT("bUpdateGlobalSubsystem"), true);
		});

	if (StylizedOverride)
	{
		CallReflectedFunction(LibCDO, TEXT("SetStylizedWater"),
			[World, StylizedOverride](UFunction* Func, void* Parms)
			{
				SetObjectParm(Func, Parms, TEXT("WorldContextObject"), World);
				SetEnumByNameInContainer(Func, Parms, TEXT("Preset"), StylizedOverride);
				SetFloatParm(Func, Parms, TEXT("BlendSeconds"), 0.5f);
			});
	}

	CallReflectedFunction(LibCDO, TEXT("SetGlobalStylizedBlend"),
		[World, StylizedBlend](UFunction* Func, void* Parms)
		{
			SetObjectParm(Func, Parms, TEXT("WorldContextObject"), World);
			SetFloatParm(Func, Parms, TEXT("StylizedBlend"), StylizedBlend);
		});
}

void FJakDuymsWaterAdapter::ApplyPauseAndUnderwaterSafety(
	UWorld* World,
	bool bShouldPause,
	bool bHasCoastalLevel,
	double OceanZCm)
{
	if (!bHasAppliedPausedState || bShouldPause != bLastPausedState)
	{
		bHasAppliedPausedState = true;
		bLastPausedState = bShouldPause;

		if (AActor* Ocean = OceanActor.Get())
		{
			CallReflectedFunction(Ocean, TEXT("SetSimulationPaused"),
				[bShouldPause](UFunction* Func, void* Parms)
				{
					SetBoolParm(Func, Parms, TEXT("bPaused"), bShouldPause);
				});
		}
		if (UObject* Sub = CachedSubsystem.Get())
		{
			CallReflectedFunction(Sub, TEXT("SetGlobalWaterPaused"),
				[bShouldPause](UFunction* Func, void* Parms)
				{
					SetBoolParm(Func, Parms, TEXT("bPaused"), bShouldPause);
				});
		}
	}

	// Critical guard: inland/cave biomes (sunken, maincave, lavatube) must never trigger ocean underwater fog.
	if (!bHasCoastalLevel)
	{
		if (UObject* Sub = CachedSubsystem.Get())
		{
			CallReflectedFunction(Sub, TEXT("SetUnderwaterState"),
				[OceanZCm](UFunction* Func, void* Parms)
				{
					SetBoolParm(Func, Parms, TEXT("bCameraUnderwater"), false);
					SetFloatParm(Func, Parms, TEXT("SurfaceZCm"), static_cast<float>(OceanZCm));
					SetFloatParm(Func, Parms, TEXT("DepthMetres"), 0.0f);
				});
		}
	}
}

void FJakDuymsWaterAdapter::MaybeCaptureBathymetry(
	const FString& PrimaryBiome,
	bool bHasCoastalLevel,
	bool bActiveSublevelsVisible)
{
	if (!bHasCoastalLevel || !bActiveSublevelsVisible || PrimaryBiome.IsEmpty() ||
		CVarJakDuymsSurgeWaterBathymetry.GetValueOnGameThread() == 0)
	{
		return;
	}
	if (PrimaryBiome == LastBathymetryBiome)
	{
		return;
	}
	if (AActor* Ocean = OceanActor.Get())
	{
		LastBathymetryBiome = PrimaryBiome;
		CallReflectedFunction(Ocean, TEXT("CaptureBathymetryTexture"),
			[](UFunction* Func, void* Parms)
			{
				SetFloatParm(Func, Parms, TEXT("HalfExtentCm"), 25000.0f);
				SetIntParm(Func, Parms, TEXT("Resolution"), 256);
				SetFloatParm(Func, Parms, TEXT("TraceHeightCm"), 10000.0f);
			});
		UE_LOG(LogJakBridge, Log, TEXT("[DuymsBridge] Captured SurgeWater bathymetry for streamed coastal zone '%s'."), *PrimaryBiome);
	}
}

bool FJakDuymsWaterAdapter::SyncOceanForFrame(
	UWorld* World,
	EJakGameId GameId,
	const FString& PrimaryBiome,
	bool bHasCoastalLevel,
	double OceanZCm,
	const FVector& CameraLocUE,
	bool bActiveSublevelsVisible,
	bool bSimPaused)
{
	const bool bEnabled = (CVarJakDuymsEnableSurgeWater.GetValueOnGameThread() != 0);
	if (!bEnabled || !ResolveSurgeClasses(World))
	{
		if (OceanActor.IsValid())
		{
			OceanActor->SetActorHiddenInGame(true);
			ApplyPauseAndUnderwaterSafety(World, /*bShouldPause=*/true, /*bHasCoastalLevel=*/false, OceanZCm);
		}
		bActiveThisFrame = false;
		return false;
	}

	AActor* Ocean = EnsureOceanActor(World, OceanZCm);
	if (!Ocean)
	{
		bActiveThisFrame = false;
		return false;
	}

	bActiveThisFrame = true;
	if (FMath::Abs(OceanZCm - LastOceanZCm) > 1.0)
	{
		LastBathymetryBiome.Reset();
	}
	LastOceanZCm = OceanZCm;

	Ocean->SetActorHiddenInGame(!bHasCoastalLevel);
	SetBoolProp(Ocean, TEXT("bAutoUpdateUnderwaterCamera"), bHasCoastalLevel);

	const bool bShouldPause = bSimPaused || !bHasCoastalLevel;
	ApplyPauseAndUnderwaterSafety(World, bShouldPause, bHasCoastalLevel, OceanZCm);

	if (bHasCoastalLevel)
	{
		// LWC-safe coarse grid snap matching existing CachedOceanActor behavior.
		const double SnapX = FMath::GridSnap(CameraLocUE.X, 10000.0);
		const double SnapY = FMath::GridSnap(CameraLocUE.Y, 10000.0);
		Ocean->SetActorLocation(FVector(SnapX, SnapY, OceanZCm));
		SetFloatProp(Ocean, TEXT("WaterLevelCm"), static_cast<float>(OceanZCm));

		ApplyBiomeStyle(World, GameId, PrimaryBiome);
		MaybeCaptureBathymetry(PrimaryBiome, bHasCoastalLevel, bActiveSublevelsVisible);
	}

	return true;
}

void FJakDuymsWaterAdapter::NotifySunUpdated(UWorld* World)
{
	(void)World;
	if (!bActiveThisFrame || !CachedSubsystem.IsValid())
	{
		return;
	}
	CallReflectedNoArgs(CachedSubsystem.Get(), TEXT("FollowLevelSun"));
}

void FJakDuymsWaterAdapter::InjectRippleForMover(
	UWorld* World,
	const FVector& CurrPosUE,
	FVector& InOutPrevPosUE,
	bool& InOutHasPrev,
	float& InOutCooldownSec,
	float DeltaTime,
	float RadiusCm,
	float StrengthScale)
{
	InOutCooldownSec = FMath::Max(0.0f, InOutCooldownSec - DeltaTime);
	if (!InOutHasPrev)
	{
		InOutPrevPosUE = CurrPosUE;
		InOutHasPrev = true;
		return;
	}

	const FVector Delta = CurrPosUE - InOutPrevPosUE;
	InOutPrevPosUE = CurrPosUE;

	// Ignore Rift Gate / continue teleport jumps (> 4 m in a single tick).
	const double DistCm = Delta.Size();
	if (DistCm > 400.0 || DeltaTime <= KINDA_SMALL_NUMBER || InOutCooldownSec > 0.0f)
	{
		return;
	}

	// Only emit ripples when mover is near the ocean surface (wading, swimming, or skimming on Zoomer/Boat).
	if (FMath::Abs(CurrPosUE.Z - LastOceanZCm) > 160.0)
	{
		return;
	}

	const float SpeedCmPerSec = static_cast<float>(DistCm / static_cast<double>(DeltaTime));
	if (SpeedCmPerSec < 35.0f)
	{
		return;
	}

	if (UObject* LibCDO = WaterLibClass.IsValid() ? WaterLibClass->GetDefaultObject() : nullptr)
	{
		const float StrengthMps = FMath::Clamp((SpeedCmPerSec / 450.0f) * StrengthScale, 0.35f, 2.8f);
		const FVector SurfacePt(CurrPosUE.X, CurrPosUE.Y, LastOceanZCm);

		CallReflectedFunction(LibCDO, TEXT("AddWaterRippleImpulse"),
			[World, SurfacePt, RadiusCm, StrengthMps](UFunction* Func, void* Parms)
			{
				SetObjectParm(Func, Parms, TEXT("WorldContextObject"), World);
				SetVectorParm(Func, Parms, TEXT("WorldLocation"), SurfacePt);
				SetFloatParm(Func, Parms, TEXT("RadiusCm"), RadiusCm);
				SetFloatParm(Func, Parms, TEXT("StrengthMps"), StrengthMps);
			});

		InOutCooldownSec = 0.05f; // 20 Hz cap per mover
	}
}

void FJakDuymsWaterAdapter::TickRipples(
	UWorld* World,
	float DeltaTime,
	const FVector& JakLocUE,
	bool bHasRacer,
	const FVector& RacerLocUE,
	bool bBoatActive,
	bool bSimPaused)
{
	if (!bActiveThisFrame || bSimPaused || !World ||
		CVarJakDuymsSurgeWaterRipples.GetValueOnGameThread() == 0)
	{
		return;
	}

	const float JakRadiusCm = bBoatActive ? 190.0f : 110.0f;
	const float JakStrengthScale = bBoatActive ? 1.90f : 1.15f;
	InjectRippleForMover(World, JakLocUE, PrevJakLocUE, bHasPrevJakLoc, JakRippleCooldownSec, DeltaTime, JakRadiusCm, JakStrengthScale);

	if (bHasRacer)
	{
		InjectRippleForMover(World, RacerLocUE, PrevRacerLocUE, bHasPrevRacerLoc, RacerRippleCooldownSec, DeltaTime, 175.0f, 1.75f);
	}
	else
	{
		bHasPrevRacerLoc = false;
	}
}

void FJakDuymsWaterAdapter::ResetTransientStateForGameSwitch()
{
	LastStyledGame = EJakGameId::None;
	LastStyledBiome.Reset();
	LastBathymetryBiome.Reset();
	bHasPrevJakLoc = false;
	bHasPrevRacerLoc = false;
	JakRippleCooldownSec = 0.0f;
	RacerRippleCooldownSec = 0.0f;
}

void FJakDuymsWaterAdapter::Shutdown(UWorld* World)
{
	if (OceanActor.IsValid())
	{
		ApplyPauseAndUnderwaterSafety(World, /*bShouldPause=*/true, /*bHasCoastalLevel=*/false, LastOceanZCm);
		if (bSpawnedOceanActor)
		{
			OceanActor->Destroy();
		}
		else
		{
			OceanActor->SetActorHiddenInGame(true);
		}
	}

	OceanActor = nullptr;
	CachedSubsystem = nullptr;
	bSpawnedOceanActor = false;
	bActiveThisFrame = false;
	bHasAppliedPausedState = false;
	LastStyledGame = EJakGameId::None;
	LastStyledBiome.Reset();
	LastBathymetryBiome.Reset();
	bHasPrevJakLoc = false;
	bHasPrevRacerLoc = false;
	JakRippleCooldownSec = 0.0f;
	RacerRippleCooldownSec = 0.0f;
}
