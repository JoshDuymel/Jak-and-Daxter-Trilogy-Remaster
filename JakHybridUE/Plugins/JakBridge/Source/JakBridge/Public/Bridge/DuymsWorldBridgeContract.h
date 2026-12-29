// Copyright 2026 Duyms Design. All Rights Reserved.

#ifndef DUYMS_WORLD_BRIDGE_CONTRACT_V1_H
#define DUYMS_WORLD_BRIDGE_CONTRACT_V1_H

// ============================================================================
// DuymsWorldBridge v1.0 — Zero-Hard-Dependency Cross-Plugin ABI Contract
// ============================================================================
// Publisher: DUYMS DESIGN (UTR Limited, NZBN 9429053411426)
//
// Distribution rule:
//   Vendored byte-for-byte into each plugin at:
//     Source/<Plugin>/Public/Bridge/DuymsWorldBridgeContract.h
//   This header intentionally uses ONLY the classic include guard above so
//   multiple vendored copies located at distinct filesystem paths deduplicate
//   cleanly within the same translation unit.
//
// Dual-compilation contract:
//   - Inside Unreal Engine 5.9 (#ifdef __UNREAL__): minimal strict-includes
//     Core / RenderCore / RHI headers, inherits IModularFeature, uses
//     TRefCountPtr<IPooledRenderTarget> / TRefCountPtr<FRDGPooledBuffer>.
//   - Standalone C++20 (#ifndef __UNREAL__): zero Unreal headers, identical
//     16-byte aligned struct layouts, plus thread-safe in-process registry.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#ifdef __UNREAL__
#include "CoreTypes.h"
#include "UObject/NameTypes.h"
#include "Features/IModularFeature.h"
#include "Features/IModularFeatures.h"
#include "Math/Vector.h"
#include "Math/Vector2D.h"
#include "Math/IntVector.h"
#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Templates/RefCounting.h"
#include "RendererInterface.h"
#include "RenderGraphResources.h"
#else
#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>
#endif

// Forward declarations — intentionally independent of Engine and Renderer modules.
class UWorld;
class FSceneInterface;

// ============================================================================
// Dual-Compile Primitive Types (Identical LP64 Linux & LLP64 Win64 ABI)
// ============================================================================

#ifdef __UNREAL__

using DuymsUInt8            = uint8;
using DuymsInt32            = int32;
using DuymsUInt32           = uint32;
using DuymsUInt64           = uint64;
using DuymsVec2f            = FVector2f;
using DuymsVec3f            = FVector3f;
using DuymsVec3d            = FVector3d;
using DuymsIntVec3          = FIntVector;
using DuymsFeatureName      = FName;
using DuymsPooledTexturePtr = TRefCountPtr<IPooledRenderTarget>;
using DuymsPooledBufferPtr  = TRefCountPtr<FRDGPooledBuffer>;

template <typename ElementType>
using DuymsArrayView = TArrayView<ElementType>;

inline DuymsFeatureName DuymsMakeFeatureName(const char* InName)
{
    return FName(InName);
}

#else

using DuymsUInt8            = std::uint8_t;
using DuymsInt32            = std::int32_t;
using DuymsUInt32           = std::uint32_t;
using DuymsUInt64           = std::uint64_t;
using DuymsFeatureName      = const char*;
using DuymsPooledTexturePtr = void*;
using DuymsPooledBufferPtr  = void*;

struct DuymsVec2f
{
    float X = 0.0f;
    float Y = 0.0f;

    constexpr DuymsVec2f() noexcept = default;
    constexpr DuymsVec2f(float InX, float InY) noexcept : X(InX), Y(InY) {}
};

struct DuymsVec3f
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;

    constexpr DuymsVec3f() noexcept = default;
    constexpr DuymsVec3f(float InX, float InY, float InZ) noexcept : X(InX), Y(InY), Z(InZ) {}
};

struct DuymsVec3d
{
    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;

    constexpr DuymsVec3d() noexcept = default;
    constexpr DuymsVec3d(double InX, double InY, double InZ) noexcept : X(InX), Y(InY), Z(InZ) {}
};

struct DuymsIntVec3
{
    DuymsInt32 X = 0;
    DuymsInt32 Y = 0;
    DuymsInt32 Z = 0;

    constexpr DuymsIntVec3() noexcept = default;
    constexpr DuymsIntVec3(DuymsInt32 InX, DuymsInt32 InY, DuymsInt32 InZ) noexcept
        : X(InX), Y(InY), Z(InZ) {}
};

static_assert(sizeof(DuymsVec2f) == 8 && alignof(DuymsVec2f) == 4, "DuymsVec2f layout mismatch");
static_assert(sizeof(DuymsVec3f) == 12 && alignof(DuymsVec3f) == 4, "DuymsVec3f layout mismatch");
static_assert(sizeof(DuymsVec3d) == 24 && alignof(DuymsVec3d) == 8, "DuymsVec3d layout mismatch");
static_assert(sizeof(DuymsIntVec3) == 12 && alignof(DuymsIntVec3) == 4, "DuymsIntVec3 layout mismatch");

template <typename ElementType>
class TDuymsArrayView
{
public:
    constexpr TDuymsArrayView() noexcept = default;

    constexpr TDuymsArrayView(ElementType* InData, std::size_t InCount) noexcept
        : DataPtr(InData), ElementCount(InCount) {}

    template <std::size_t N>
    explicit constexpr TDuymsArrayView(ElementType (&InArray)[N]) noexcept
        : DataPtr(InArray), ElementCount(N) {}

    template <typename AllocType, typename NonConst = std::remove_const_t<ElementType>,
              typename std::enable_if_t<std::is_const_v<ElementType>, int> = 0>
    explicit TDuymsArrayView(const std::vector<NonConst, AllocType>& InVec) noexcept
        : DataPtr(InVec.data()), ElementCount(InVec.size()) {}

    template <typename AllocType, typename NonConst = std::remove_const_t<ElementType>>
    explicit TDuymsArrayView(std::vector<NonConst, AllocType>& InVec) noexcept
        : DataPtr(InVec.data()), ElementCount(InVec.size()) {}

    constexpr ElementType* GetData() const noexcept { return DataPtr; }
    constexpr DuymsInt32 Num() const noexcept { return static_cast<DuymsInt32>(ElementCount); }
    constexpr std::size_t Size() const noexcept { return ElementCount; }
    constexpr bool IsEmpty() const noexcept { return ElementCount == 0u; }

    constexpr ElementType& operator[](std::size_t Index) const noexcept { return DataPtr[Index]; }
    constexpr ElementType* begin() const noexcept { return DataPtr; }
    constexpr ElementType* end() const noexcept { return DataPtr + ElementCount; }

private:
    ElementType* DataPtr = nullptr;
    std::size_t ElementCount = 0u;
};

template <typename ElementType>
using DuymsArrayView = TDuymsArrayView<ElementType>;

inline constexpr DuymsFeatureName DuymsMakeFeatureName(const char* InName) noexcept
{
    return InName;
}

class IModularFeature
{
public:
    virtual ~IModularFeature() = default;
};

#endif // __UNREAL__

// ============================================================================
// ABI Version, Feature Names, Deterministic Priorities, Plugin Bits & MPC Keys
// ============================================================================

inline constexpr DuymsUInt32 DUYMS_BRIDGE_ABI_V1 = 0x00010000u;

namespace DuymsBridgeFeatureNames
{
    inline constexpr const char* WindField           = "DuymsWorldBridge.WindField.v1";
    inline constexpr const char* WaterSurface        = "DuymsWorldBridge.WaterSurface.v1";
    // Legacy wetness feature name preserved ONLY for dual-registration reference.
    // NEVER static_cast a LegacyWaterWetness provider pointer to IDuymsWaterSurfaceBridge*.
    inline constexpr const char* LegacyWaterWetness  = "RedSand.WetnessSource";
    inline constexpr const char* SurfaceDisplacement = "DuymsWorldBridge.SurfaceDisplacement.v1";
    inline constexpr const char* FoliageState        = "DuymsWorldBridge.FoliageState.v1";
    inline constexpr const char* ClothFeedback       = "DuymsWorldBridge.ClothFeedback.v1";
    inline constexpr const char* HorizonVisibility   = "DuymsWorldBridge.HorizonVisibility.v1";
    inline constexpr const char* AuditProbe          = "DuymsWorldBridge.AuditProbe.v1";
}

namespace DuymsBridgePriority
{
    inline constexpr DuymsInt32 GaleField    = 300;
    inline constexpr DuymsInt32 VerdantCut   = 250;
    inline constexpr DuymsInt32 AegisCloth   = 200;
    inline constexpr DuymsInt32 HorizonState = 150;
    inline constexpr DuymsInt32 RedSand      = 100;
    inline constexpr DuymsInt32 VantagePCG   = 50;
}

namespace DuymsBridgePluginBits
{
    inline constexpr DuymsUInt32 SurgeWater   = (1u << 0);
    inline constexpr DuymsUInt32 RedSand      = (1u << 1);
    inline constexpr DuymsUInt32 GaleField    = (1u << 2);
    inline constexpr DuymsUInt32 TitanGrip    = (1u << 3);
    inline constexpr DuymsUInt32 VerdantCut   = (1u << 4);
    inline constexpr DuymsUInt32 AegisCloth   = (1u << 5);
    inline constexpr DuymsUInt32 HorizonState = (1u << 6);
    inline constexpr DuymsUInt32 VantagePCG   = (1u << 7);
}

namespace DuymsBridgeMpc
{
    inline constexpr const char* CanonicalAssetPath        = "/Game/DuymsWorldBridge/MPC_DuymsWorldBridge.MPC_DuymsWorldBridge";
    inline constexpr const char* LegacySurgeWaterAsset     = "/SurgeWater/Materials/MPC_SurgeWater.MPC_SurgeWater";
    inline constexpr const char* LegacyRedSandWetnessAsset = "/RedSand/Materials/MPC_RedSand_Wetness.MPC_RedSand_Wetness";

    // Canonical 12 Vector4 parameters on MPC_DuymsWorldBridge
    inline constexpr const char* Bridge_ClockAndFlags   = "Bridge_ClockAndFlags";
    inline constexpr const char* Gale_DominantWind      = "Gale_DominantWind";
    inline constexpr const char* Gale_ClipmapOriginSize = "Gale_ClipmapOriginSize";
    inline constexpr const char* Gale_FogSwirlParams    = "Gale_FogSwirlParams";
    inline constexpr const char* Water_SurfaceAndSwash  = "Water_SurfaceAndSwash";
    inline constexpr const char* Water_WeatherAndOptics = "Water_WeatherAndOptics";
    inline constexpr const char* RedSand_WetnessTuning  = "RedSand_WetnessTuning";
    inline constexpr const char* Verdant_MaskOriginSize = "Verdant_MaskOriginSize";
    inline constexpr const char* Verdant_FireAndBend    = "Verdant_FireAndBend";
    inline constexpr const char* Aegis_FabricEnv        = "Aegis_FabricEnv";
    inline constexpr const char* Horizon_BitmaskParams  = "Horizon_BitmaskParams";
    inline constexpr const char* Horizon_ImpostorAtlas  = "Horizon_ImpostorAtlas";

    // Legacy MPC_RedSand_Wetness write-through parameter names
    inline constexpr const char* Legacy_WaterAndSwashHeights = "WaterAndSwashHeights";
    inline constexpr const char* Legacy_WetnessTuning        = "WetnessTuning";
    inline constexpr const char* Legacy_PuddleOptics         = "PuddleOptics";
}

// ============================================================================
// ABI Enums
// ============================================================================

enum class EDuymsGpuResourceKind : DuymsUInt32
{
    None             = 0u,
    Texture2D        = 1u,
    Texture3D        = 2u,
    StructuredBuffer = 3u
};

enum class EDuymsWindImpulseKind : DuymsUInt32
{
    Directional    = 0u,
    RadialBlast    = 1u,
    Vortex         = 2u,
    ThermalUpdraft = 3u,
    WakeDrag       = 4u
};

enum class EDuymsDecalStampMode : DuymsUInt32
{
    Replace   = 0u,
    Add       = 1u,
    LowerOnly = 2u,
    RaiseOnly = 3u,
    Scorch    = 4u
};

enum class EDuymsFoliageImpulseKind : DuymsUInt32
{
    Flatten    = 0u,
    Cut        = 1u,
    IgniteHeat = 2u,
    Extinguish = 3u,
    BendForce  = 4u
};

enum class EDuymsHorizonState : DuymsUInt8
{
    Intact    = 0u,
    Damaged   = 1u,
    Destroyed = 2u,
    Burned    = 3u,
    Hidden    = 4u
};

// ============================================================================
// 12 Zero-Implicit-Padding alignas(16) ABI Structs
// ============================================================================

// 0. Zero-copy Render-Thread GPU resource descriptor (96 bytes).
//    SecondaryTexture carries paired render targets atomically (e.g., GaleField
//    Velocity + FogDensity, VerdantCut Mask + FuelTemperature).
struct alignas(16) FDuymsGpuResourceHandle
{
    DuymsUInt32           StructSize       = sizeof(FDuymsGpuResourceHandle);
    EDuymsGpuResourceKind ResourceKind     = EDuymsGpuResourceKind::None;
    DuymsUInt32           PixelFormat      = 0u;
    DuymsUInt32           Flags            = 0u;
    DuymsVec3d            WorldOriginCm    = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3f            DomainExtentCm   = DuymsVec3f(0.0f, 0.0f, 0.0f);
    DuymsIntVec3          Dimensions       = DuymsIntVec3(0, 0, 0);
    DuymsUInt64           FrameNumber      = 0u;
    DuymsPooledTexturePtr PooledTexture{};
    DuymsPooledBufferPtr  PooledBuffer{};
    DuymsPooledTexturePtr SecondaryTexture{};
};

using FDuymsGpuVolumeHandle  = FDuymsGpuResourceHandle;
using FDuymsGpuTextureHandle = FDuymsGpuResourceHandle;
using FDuymsGpuBufferHandle  = FDuymsGpuResourceHandle;

// 1A. Wind & swirling fog sample (48 bytes).
struct alignas(16) FDuymsWindSample
{
    DuymsUInt32 StructSize       = sizeof(FDuymsWindSample);
    DuymsVec3f  VelocityCmPerSec = DuymsVec3f(0.0f, 0.0f, 0.0f);
    float       GustAlpha        = 0.0f;
    float       Turbulence       = 0.0f;
    float       VorticityZ       = 0.0f;
    float       FogDensity       = 0.0f;
    double      SimTimeSec       = 0.0;
    DuymsUInt8  bPaused          = 0u;
    DuymsUInt8  bValid           = 0u;
    DuymsUInt8  Reserved0[2]     = { 0u, 0u };
    DuymsUInt32 Flags            = 0u;
};

// 1B. Wind field impulse injection payload (64 bytes).
struct alignas(16) FDuymsWindImpulse
{
    DuymsUInt32           StructSize       = sizeof(FDuymsWindImpulse);
    EDuymsWindImpulseKind Kind             = EDuymsWindImpulseKind::Directional;
    float                 RadiusCm         = 100.0f;
    float                 StrengthCmPerSec = 0.0f;
    DuymsVec3d            WorldPositionCm  = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3f            Direction        = DuymsVec3f(1.0f, 0.0f, 0.0f);
    float                 Vorticity        = 0.0f;
    float                 DurationSec      = 0.0f;
    float                 HeatKelvinDelta  = 0.0f;
};

// 2. Water surface & shoreline swash sample (64 bytes).
struct alignas(16) FDuymsWaterSample
{
    DuymsUInt32 StructSize         = sizeof(FDuymsWaterSample);
    DuymsUInt32 Flags              = 0u;
    double      WaterSurfaceZ_Cm   = 0.0;
    double      SwashRunupMaxZ_Cm  = 0.0;
    double      SimTimeSec         = 0.0;
    DuymsVec3f  SurfaceVelCmPerSec = DuymsVec3f(0.0f, 0.0f, 0.0f);
    float       SwashDecayAlpha    = 0.0f;
    float       RainIntensity      = 0.0f;
    float       WaterDepthCm       = 0.0f;
    float       FoamAlpha          = 0.0f;
    DuymsUInt8  bSubmerged         = 0u;
    DuymsUInt8  bSolverPaused      = 0u;
    DuymsUInt8  bValid             = 0u;
    DuymsUInt8  Reserved0          = 0u;
};

// 3A. Surface displacement & wetness metadata sample (32 bytes).
struct alignas(16) FDuymsDisplacementSample
{
    DuymsUInt32 StructSize                = sizeof(FDuymsDisplacementSample);
    float       MaxReliefCm               = 0.0f;
    float       LocalRoughnessWetness     = 0.0f;
    float       LocalPuddleFill           = 0.0f;
    DuymsVec3f  DisplacedNormal           = DuymsVec3f(0.0f, 0.0f, 1.0f);
    DuymsUInt8  bActive                   = 0u;
    DuymsUInt8  bUsesClothShadingModelTag = 0u;
    DuymsUInt8  bValid                    = 0u;
    DuymsUInt8  Reserved0                 = 0u;
};

// 3B. Surface decal / crater / scorch stamp notification (80 bytes).
struct alignas(16) FDuymsDecalStamp
{
    DuymsUInt32          StructSize       = sizeof(FDuymsDecalStamp);
    EDuymsDecalStampMode BlendMode        = EDuymsDecalStampMode::Add;
    float                HeightDeltaCm    = 0.0f;
    float                RoughnessDelta   = 0.0f;
    DuymsVec3d           WorldPositionCm  = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3f           SurfaceNormal    = DuymsVec3f(0.0f, 0.0f, 1.0f);
    DuymsVec3f           BoxExtentCm      = DuymsVec3f(50.0f, 50.0f, 25.0f);
    float                CharIntensity    = 0.0f;
    float                WetnessIntensity = 0.0f;
    float                LifetimeSec      = 0.0f;
    DuymsUInt32          Flags            = 0u;
};

// 4A. Persistent foliage cut/burn/flatten sample (32 bytes).
struct alignas(16) FDuymsFoliageSample
{
    DuymsUInt32 StructSize    = sizeof(FDuymsFoliageSample);
    float       CutMask       = 0.0f;
    float       BurnMask      = 0.0f;
    float       CanopyDensity = 0.0f;
    DuymsVec2f  FlattenVec2   = DuymsVec2f(0.0f, 0.0f);
    float       FuelTempC     = 20.0f;
    DuymsUInt8  bIsBurning    = 0u;
    DuymsUInt8  bPaused       = 0u;
    DuymsUInt8  bValid        = 0u;
    DuymsUInt8  Reserved0     = 0u;
};

// 4B. Foliage cut/flatten/heat/bend impulse (80 bytes).
struct alignas(16) FDuymsFoliageImpulse
{
    DuymsUInt32              StructSize   = sizeof(FDuymsFoliageImpulse);
    EDuymsFoliageImpulseKind Kind         = EDuymsFoliageImpulseKind::Flatten;
    float                    RadiusCm     = 50.0f;
    float                    Strength     = 1.0f;
    DuymsVec3d               WorldStartCm = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3d               WorldEndCm   = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3f               ImpulseDir   = DuymsVec3f(0.0f, 0.0f, 0.0f);
    float                    TemperatureC = 20.0f;
};

// 5A. GPU crowd cloth telemetry snapshot (32 bytes).
struct alignas(16) FDuymsClothStats
{
    DuymsUInt32 StructSize          = sizeof(FDuymsClothStats);
    DuymsUInt32 ActiveGarments      = 0u;
    DuymsUInt32 SimulatedParticles  = 0u;
    DuymsUInt32 WetGarmentCount     = 0u;
    DuymsUInt32 AntiClipContacts    = 0u;
    float       GpuPassMs           = 0.0f;
    float       VramMiB             = 0.0f;
    DuymsUInt8  bPaused             = 0u;
    DuymsUInt8  bRedSandGuardActive = 0u;
    DuymsUInt8  bValid              = 0u;
    DuymsUInt8  Reserved0           = 0u;
};

// 5B. Dynamic capsule anti-clipping collider for layered cloth/equipment (80 bytes).
struct alignas(16) FDuymsCapsuleCollider
{
    DuymsUInt32 StructSize       = sizeof(FDuymsCapsuleCollider);
    DuymsUInt32 ColliderId       = 0u;
    DuymsUInt32 LayerPriority    = 0u;
    float       RadiusCm         = 15.0f;
    DuymsVec3d  PointACm         = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3d  PointBCm         = DuymsVec3d(0.0, 0.0, 0.0);
    DuymsVec3f  VelocityCmPerSec = DuymsVec3f(0.0f, 0.0f, 0.0f);
    float       Friction         = 0.35f;
};

// 6. Far-field HorizonState HLOD/impostor visibility delta (16 bytes).
struct alignas(16) FDuymsHorizonStateDelta
{
    DuymsUInt32        StructSize         = sizeof(FDuymsHorizonStateDelta);
    DuymsUInt32        StableActorStateId = 0u;
    EDuymsHorizonState NewState           = EDuymsHorizonState::Intact;
    DuymsUInt8         Flags              = 0u;
    DuymsUInt8         Reserved0[2]       = { 0u, 0u };
    float              BurnOrDamageAlpha  = 0.0f;
};

// 7. Cross-plugin audit probe snapshot (624 bytes).
//    Fixed null-terminated UTF-8 char arrays avoid cross-DLL allocator issues.
//    bHasMeasuredGpuMs strictly separates empirical hardware telemetry from estimates.
struct alignas(16) FDuymsPluginAuditSnapshot
{
    DuymsUInt32 StructSize          = sizeof(FDuymsPluginAuditSnapshot);
    DuymsUInt32 BridgePluginBit     = 0u;
    float       EstimatedGpuMs1080p = 0.0f;
    float       MeasuredGpuMs1080p  = -1.0f;
    float       VramMiB             = 0.0f;
    DuymsUInt32 DoctorErrorCount    = 0u;
    DuymsUInt32 DoctorWarningCount  = 0u;
    DuymsUInt32 ActiveActorCount    = 0u;
    DuymsUInt8  bHasMeasuredGpuMs   = 0u;
    DuymsUInt8  bSolverPaused       = 0u;
    DuymsUInt8  bValid              = 0u;
    DuymsUInt8  Reserved0           = 0u;
    DuymsUInt32 AbiVersion          = DUYMS_BRIDGE_ABI_V1;
    DuymsUInt64 FrameNumber         = 0u;
    char        PluginId[64]        = {};
    char        SummaryJson[512]    = {};
};

// ============================================================================
// Compile-Time ABI Layout & Alignment Guarantees
// ============================================================================

static_assert(sizeof(FDuymsGpuResourceHandle)   == 96  && alignof(FDuymsGpuResourceHandle)   == 16 && (sizeof(FDuymsGpuResourceHandle)   % 16) == 0, "FDuymsGpuResourceHandle ABI mismatch");
static_assert(sizeof(FDuymsWindSample)          == 48  && alignof(FDuymsWindSample)          == 16 && (sizeof(FDuymsWindSample)          % 16) == 0, "FDuymsWindSample ABI mismatch");
static_assert(sizeof(FDuymsWindImpulse)         == 64  && alignof(FDuymsWindImpulse)         == 16 && (sizeof(FDuymsWindImpulse)         % 16) == 0, "FDuymsWindImpulse ABI mismatch");
static_assert(sizeof(FDuymsWaterSample)         == 64  && alignof(FDuymsWaterSample)         == 16 && (sizeof(FDuymsWaterSample)         % 16) == 0, "FDuymsWaterSample ABI mismatch");
static_assert(sizeof(FDuymsDisplacementSample)  == 32  && alignof(FDuymsDisplacementSample)  == 16 && (sizeof(FDuymsDisplacementSample)  % 16) == 0, "FDuymsDisplacementSample ABI mismatch");
static_assert(sizeof(FDuymsDecalStamp)          == 80  && alignof(FDuymsDecalStamp)          == 16 && (sizeof(FDuymsDecalStamp)          % 16) == 0, "FDuymsDecalStamp ABI mismatch");
static_assert(sizeof(FDuymsFoliageSample)       == 32  && alignof(FDuymsFoliageSample)       == 16 && (sizeof(FDuymsFoliageSample)       % 16) == 0, "FDuymsFoliageSample ABI mismatch");
static_assert(sizeof(FDuymsFoliageImpulse)      == 80  && alignof(FDuymsFoliageImpulse)      == 16 && (sizeof(FDuymsFoliageImpulse)      % 16) == 0, "FDuymsFoliageImpulse ABI mismatch");
static_assert(sizeof(FDuymsClothStats)          == 32  && alignof(FDuymsClothStats)          == 16 && (sizeof(FDuymsClothStats)          % 16) == 0, "FDuymsClothStats ABI mismatch");
static_assert(sizeof(FDuymsCapsuleCollider)     == 80  && alignof(FDuymsCapsuleCollider)     == 16 && (sizeof(FDuymsCapsuleCollider)     % 16) == 0, "FDuymsCapsuleCollider ABI mismatch");
static_assert(sizeof(FDuymsHorizonStateDelta)   == 16  && alignof(FDuymsHorizonStateDelta)   == 16 && (sizeof(FDuymsHorizonStateDelta)   % 16) == 0, "FDuymsHorizonStateDelta ABI mismatch");
static_assert(sizeof(FDuymsPluginAuditSnapshot) == 624 && alignof(FDuymsPluginAuditSnapshot) == 16 && (sizeof(FDuymsPluginAuditSnapshot) % 16) == 0, "FDuymsPluginAuditSnapshot ABI mismatch");

static_assert(std::is_trivially_copyable_v<FDuymsWindSample>,          "FDuymsWindSample must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsWindImpulse>,         "FDuymsWindImpulse must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsWaterSample>,         "FDuymsWaterSample must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsDisplacementSample>,  "FDuymsDisplacementSample must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsDecalStamp>,          "FDuymsDecalStamp must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsFoliageSample>,       "FDuymsFoliageSample must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsFoliageImpulse>,      "FDuymsFoliageImpulse must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsClothStats>,          "FDuymsClothStats must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsCapsuleCollider>,     "FDuymsCapsuleCollider must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsHorizonStateDelta>,   "FDuymsHorizonStateDelta must be trivially copyable");
static_assert(std::is_trivially_copyable_v<FDuymsPluginAuditSnapshot>, "FDuymsPluginAuditSnapshot must be trivially copyable");

#ifndef __UNREAL__
static_assert(std::is_trivially_copyable_v<FDuymsGpuResourceHandle>, "Standalone FDuymsGpuResourceHandle must be trivially copyable");
#endif

// ============================================================================
// Pure-Virtual Base & 7 Modular Feature Bridge Interfaces
// ============================================================================

class IDuymsBridgeFeature : public IModularFeature
{
public:
    virtual ~IDuymsBridgeFeature() override = default;

    // Vtable slot 1 immediately after IModularFeature destructor.
    // Providers MUST return DUYMS_BRIDGE_ABI_V1.
    virtual DuymsUInt32 GetBridgeAbiVersion() const = 0;

    // Higher values win when multiple providers support the same World/Scene.
    virtual DuymsInt32 GetBridgePriority() const = 0;

    // Game-thread world ownership predicate (strict PIE/Editor/Preview isolation).
    virtual bool SupportsWorld(const UWorld* World) const = 0;

    // Render-thread scene ownership predicate (never dereference UObject* on RT).
    virtual bool SupportsScene(const FSceneInterface* Scene) const = 0;
};

// 1. WindField — Producer: GaleField
class IDuymsWindFieldBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::WindField);
    }

    virtual bool QueryWindAtWorldPos(UWorld* World, const DuymsVec3d& WorldPosCm, FDuymsWindSample& OutSample) const = 0;
    virtual void InjectWindImpulse(UWorld* World, const FDuymsWindImpulse& Impulse) = 0;
    virtual bool GetVelocityClipmapGpu_RT(const FSceneInterface* Scene, FDuymsGpuVolumeHandle& OutHandle) const = 0;
};

// 2. WaterSurface — Producer: SurgeWater
class IDuymsWaterSurfaceBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::WaterSurface);
    }

    // Name constant ONLY for SurgeWater dual-registration compatibility.
    // NEVER static_cast a provider registered under this legacy name to IDuymsWaterSurfaceBridge*.
    static DuymsFeatureName GetLegacyWetnessModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::LegacyWaterWetness);
    }

    virtual bool QueryWaterAtWorldPos(UWorld* World, const DuymsVec3d& WorldPosCm, FDuymsWaterSample& OutSample) const = 0;
    virtual bool GetSurfaceHeightGpu_RT(const FSceneInterface* Scene, FDuymsGpuTextureHandle& OutHandle) const = 0;
};

// 3. SurfaceDisplacement — Producer: RedSand
class IDuymsSurfaceDisplacementBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::SurfaceDisplacement);
    }

    virtual bool QueryDisplacementMeta(UWorld* World, const DuymsVec3d& WorldPosCm, FDuymsDisplacementSample& OutSample) const = 0;
    virtual void NotifySurfaceDecalStamp(UWorld* World, const FDuymsDecalStamp& Stamp) = 0;
    virtual bool IsClothShadingModelReserved() const = 0;
};

// 4. FoliageState — Producer: VerdantCut
class IDuymsFoliageStateBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::FoliageState);
    }

    virtual bool QueryFoliageStateAtPos(UWorld* World, const DuymsVec3d& WorldPosCm, FDuymsFoliageSample& OutSample) const = 0;
    virtual void ApplyFoliageImpulseOrHeat(UWorld* World, const FDuymsFoliageImpulse& Impulse) = 0;
    virtual bool GetFoliageMaskGpu_RT(const FSceneInterface* Scene, FDuymsGpuTextureHandle& OutHandle) const = 0;
};

// 5. ClothFeedback — Producer: AegisCloth
class IDuymsClothFeedbackBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::ClothFeedback);
    }

    virtual bool QueryClothTelemetry(UWorld* World, FDuymsClothStats& OutStats) const = 0;
    virtual void RegisterDynamicColliderBatch(UWorld* World, DuymsArrayView<const FDuymsCapsuleCollider> Colliders) = 0;
};

// 6. HorizonVisibility — Producer: HorizonState
class IDuymsHorizonVisibilityBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::HorizonVisibility);
    }

    virtual void SetActorHorizonState(UWorld* World, DuymsUInt32 StableActorStateId, EDuymsHorizonState NewState) = 0;
    virtual void BatchCommitStateChanges(UWorld* World, DuymsArrayView<const FDuymsHorizonStateDelta> Deltas) = 0;
    virtual bool GetVisibilityBitmaskGpu_RT(const FSceneInterface* Scene, FDuymsGpuBufferHandle& OutHandle) const = 0;
};

// 7. AuditProbe — Multi-Producer: All DUYMS Plugins; Consumer: VantagePCG
class IDuymsAuditProbeBridge : public IDuymsBridgeFeature
{
public:
    static DuymsFeatureName GetModularFeatureName()
    {
        return DuymsMakeFeatureName(DuymsBridgeFeatureNames::AuditProbe);
    }

    virtual bool CollectPluginAuditMetrics(UWorld* World, FDuymsPluginAuditSnapshot& OutSnapshot) const = 0;
};

// ============================================================================
// Inline Validation & Fixed-Buffer Helpers
// ============================================================================

template <typename BridgeStructType>
inline constexpr bool DuymsIsValidBridgeStruct(const BridgeStructType& Value) noexcept
{
    return Value.StructSize == static_cast<DuymsUInt32>(sizeof(BridgeStructType));
}

template <std::size_t BufferSize>
inline void DuymsCopyFixedString(char (&Dest)[BufferSize], const char* Src) noexcept
{
    static_assert(BufferSize > 0u, "Destination char buffer must be non-empty");
    if (Src == nullptr)
    {
        Dest[0] = '\0';
        return;
    }

    std::size_t Index = 0u;
    while (Index + 1u < BufferSize && Src[Index] != '\0')
    {
        Dest[Index] = Src[Index];
        ++Index;
    }
    Dest[Index] = '\0';
}

// ============================================================================
// Standalone Thread-Safe Registry (#ifndef __UNREAL__)
// ============================================================================

#ifndef __UNREAL__

class FDuymsStandaloneBridgeRegistry
{
public:
    static FDuymsStandaloneBridgeRegistry& Get()
    {
        static FDuymsStandaloneBridgeRegistry Instance;
        return Instance;
    }

    void RegisterFeature(const char* FeatureName, IModularFeature* Feature)
    {
        if (FeatureName == nullptr || Feature == nullptr)
        {
            return;
        }
        std::lock_guard<std::mutex> Lock(Mutex);
        const bool bAlreadyRegistered = std::any_of(
            Entries.begin(),
            Entries.end(),
            [FeatureName, Feature](const FEntry& Entry)
            {
                return Entry.Feature == Feature && std::strcmp(Entry.Name, FeatureName) == 0;
            });
        if (!bAlreadyRegistered)
        {
            Entries.push_back(FEntry{ FeatureName, Feature });
        }
    }

    void UnregisterFeature(const char* FeatureName, IModularFeature* Feature)
    {
        if (FeatureName == nullptr || Feature == nullptr)
        {
            return;
        }
        std::lock_guard<std::mutex> Lock(Mutex);
        Entries.erase(
            std::remove_if(
                Entries.begin(),
                Entries.end(),
                [FeatureName, Feature](const FEntry& Entry)
                {
                    return Entry.Feature == Feature && std::strcmp(Entry.Name, FeatureName) == 0;
                }),
            Entries.end());
    }

    void ClearAll()
    {
        std::lock_guard<std::mutex> Lock(Mutex);
        Entries.clear();
    }

    template <typename BridgeInterfaceType>
    std::vector<BridgeInterfaceType*> GetImplementations(const char* FeatureName) const
    {
        std::vector<BridgeInterfaceType*> Result;
        if (FeatureName == nullptr)
        {
            return Result;
        }
        std::lock_guard<std::mutex> Lock(Mutex);
        for (const FEntry& Entry : Entries)
        {
            if (Entry.Name != nullptr && std::strcmp(Entry.Name, FeatureName) == 0)
            {
                Result.push_back(static_cast<BridgeInterfaceType*>(Entry.Feature));
            }
        }
        return Result;
    }

private:
    struct FEntry
    {
        const char*      Name    = nullptr;
        IModularFeature* Feature = nullptr;
    };

    mutable std::mutex Mutex;
    std::vector<FEntry> Entries;
};

#endif // !__UNREAL__

// ============================================================================
// ABI-Safe World/Scene Provider Lookup Helpers
// ============================================================================

namespace DuymsWorldBridge
{
    template <typename BridgeInterfaceType>
    inline BridgeInterfaceType* FindProviderForWorld(const UWorld* World)
    {
        static_assert(std::is_base_of_v<IDuymsBridgeFeature, BridgeInterfaceType>,
            "BridgeInterfaceType must derive from IDuymsBridgeFeature");

        if (World == nullptr)
        {
            return nullptr;
        }

#ifdef __UNREAL__
        const TArray<BridgeInterfaceType*> Providers =
            IModularFeatures::Get().GetModularFeatureImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#else
        const std::vector<BridgeInterfaceType*> Providers =
            FDuymsStandaloneBridgeRegistry::Get().GetImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#endif

        BridgeInterfaceType* BestProvider = nullptr;
        DuymsInt32 BestPriority = std::numeric_limits<DuymsInt32>::min();

        for (BridgeInterfaceType* Provider : Providers)
        {
            if (Provider == nullptr)
            {
                continue;
            }
            if (Provider->GetBridgeAbiVersion() != DUYMS_BRIDGE_ABI_V1)
            {
                continue;
            }
            if (!Provider->SupportsWorld(World))
            {
                continue;
            }
            const DuymsInt32 Priority = Provider->GetBridgePriority();
            if (BestProvider == nullptr || Priority > BestPriority)
            {
                BestProvider = Provider;
                BestPriority = Priority;
            }
        }

        return BestProvider;
    }

    template <typename BridgeInterfaceType>
    inline BridgeInterfaceType* FindProviderForScene(const FSceneInterface* Scene)
    {
        static_assert(std::is_base_of_v<IDuymsBridgeFeature, BridgeInterfaceType>,
            "BridgeInterfaceType must derive from IDuymsBridgeFeature");

        if (Scene == nullptr)
        {
            return nullptr;
        }

#ifdef __UNREAL__
        const TArray<BridgeInterfaceType*> Providers =
            IModularFeatures::Get().GetModularFeatureImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#else
        const std::vector<BridgeInterfaceType*> Providers =
            FDuymsStandaloneBridgeRegistry::Get().GetImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#endif

        BridgeInterfaceType* BestProvider = nullptr;
        DuymsInt32 BestPriority = std::numeric_limits<DuymsInt32>::min();

        for (BridgeInterfaceType* Provider : Providers)
        {
            if (Provider == nullptr)
            {
                continue;
            }
            if (Provider->GetBridgeAbiVersion() != DUYMS_BRIDGE_ABI_V1)
            {
                continue;
            }
            if (!Provider->SupportsScene(Scene))
            {
                continue;
            }
            const DuymsInt32 Priority = Provider->GetBridgePriority();
            if (BestProvider == nullptr || Priority > BestPriority)
            {
                BestProvider = Provider;
                BestPriority = Priority;
            }
        }

        return BestProvider;
    }

    template <typename BridgeInterfaceType, typename FuncType>
    inline void ForEachProviderForWorld(const UWorld* World, FuncType&& Callback)
    {
        static_assert(std::is_base_of_v<IDuymsBridgeFeature, BridgeInterfaceType>,
            "BridgeInterfaceType must derive from IDuymsBridgeFeature");

        if (World == nullptr)
        {
            return;
        }

#ifdef __UNREAL__
        const TArray<BridgeInterfaceType*> Providers =
            IModularFeatures::Get().GetModularFeatureImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#else
        const std::vector<BridgeInterfaceType*> Providers =
            FDuymsStandaloneBridgeRegistry::Get().GetImplementations<BridgeInterfaceType>(
                BridgeInterfaceType::GetModularFeatureName());
#endif

        for (BridgeInterfaceType* Provider : Providers)
        {
            if (Provider == nullptr)
            {
                continue;
            }
            if (Provider->GetBridgeAbiVersion() != DUYMS_BRIDGE_ABI_V1)
            {
                continue;
            }
            if (!Provider->SupportsWorld(World))
            {
                continue;
            }
            Callback(*Provider);
        }
    }
} // namespace DuymsWorldBridge

#endif // DUYMS_WORLD_BRIDGE_CONTRACT_V1_H
