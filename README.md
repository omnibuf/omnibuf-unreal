# omnibuf-unreal

[![CI](https://github.com/omnibuf/omnibuf-unreal/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/omnibuf/omnibuf-unreal/actions/workflows/ci.yml?query=branch%3Amain)
[![GitHub Release](https://img.shields.io/github/v/release/omnibuf/omnibuf-unreal?label=UE5%20plugin)](https://github.com/omnibuf/omnibuf-unreal/releases/latest)
[![OmniBuf Spec: v1 DRAFT-1](https://img.shields.io/badge/OmniBuf%20Spec-v1%20DRAFT--1-FF4F18)](https://omnibuf.com/spec)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache--2.0-blue.svg)](./LICENSE)
[![Website](https://img.shields.io/badge/website-omnibuf.com-111111?style=flat&labelColor=111111&color=D4FF33)](https://omnibuf.com)

Unreal Engine 5.3+ (C++20) runtime plugin for [OmniBuf Wire Specification v1 DRAFT-1](https://omnibuf.com/spec). Bundles the header-only C++20 OmniBuf runtime alongside native Unreal Engine type adapters, SaveGame Opaque header-hopping helpers, and Blueprint inspection nodes.

## Install

Copy or clone this repository into your Unreal project's `Plugins/OmniBuf` directory, then add `"OmniBuf"` to `PublicDependencyModuleNames` in your game module's `.Build.cs`:

```csharp
PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "OmniBuf" });
```

`OmniBuf.Build.cs` targets `CppStandardVersion.Cpp20` and adds `Source/OmniBuf/ThirdParty/omnibuf/include` to `PublicIncludePaths`.

## Supported Unreal Engine Types

`OmniBufUnrealAdapters.h` provides `omnibuf::StructTraits<T>` specializations and container codecs for native UE5 types:

- **Strings and names:** `FString` (strict UTF-16/UTF-32 <-> UTF-8 validation and surrogate pair handling) and `FName` (`NAME_None` maps cleanly to empty string).
- **Containers and wrappers:** `TArray<T>`, `TArray<uint8>` (`WireBytes`), `TMap<K, V>` (deterministic canonical UTF-8 byte-order sorting for string keys), `TOptional<T>`, and `TUniquePtr<T>`.
- **Math and core structs:** `FVector`, `FVector2D`, `FVector4`, `FQuat`, `FRotator`, `FTransform`, `FColor`, `FLinearColor`, and `FGuid`.

## Quick Usage

```cpp
#include "OmniBufUnrealAdapters.h"

struct FPlayerState {
  uint32 PlayerId = 0;
  FString DisplayName;
  FTransform SpawnTransform;
  TArray<FString> Tags;
  TMap<FString, uint64> Stats;
  TOptional<FVector> Waypoint;
};

template <>
struct omnibuf::StructTraits<FPlayerState> {
  static constexpr std::string_view type_name = "game.PlayerState";
  static constexpr auto fields() {
    using T = FPlayerState;
    return std::make_tuple(
        omnibuf::field<1, &T::PlayerId>("player_id"),
        omnibuf::field<2, &T::DisplayName>("display_name"),
        omnibuf::field<3, &T::SpawnTransform>("spawn_transform"),
        omnibuf::field<4, &T::Tags>("tags"),
        omnibuf::field<5, &T::Stats>("stats"),
        omnibuf::field<6, &T::Waypoint>("waypoint"));
  }
};

auto Encoded = omnibuf::unreal::Marshal(State, {.self_describing = true});

FPlayerState Decoded;
auto Status = omnibuf::unreal::Unmarshal(Encoded.value(), Decoded);
```

## SaveGame and Zero-Decode Metadata Splicing

`UOmniBufSaveGame` and `FOmniBufSaveHelper` (`OmniBufSaveGame.h`) wrap serialized game state in an envelope header (`schema_version`, `slot_name`, `saved_unix_seconds`, `build_tag`, `playtime_seconds`, `payload`):

- **Auto mode (`EOmniBufSaveMode::Auto`):** Embeds Field #0 `SchemaMeta` in development and editor builds (`!UE_BUILD_SHIPPING`) for zero-schema inspection, and emits compact packets in shipping builds.
- **Opaque header-hop reads:** `ReadMetadataOpaque()` scans header fields directly from the wire buffer without decoding the nested `payload` blob.
- **Opaque metadata splicing:** `PatchMetadataOpaque()` updates save metadata fields in place via `omnibuf::try_splice_fields` while copying the untouched game-state payload verbatim.

## Blueprint Library

`UOmniBufBlueprintLibrary` (`OmniBufBlueprintLibrary.h`) exposes four Blueprint-callable utilities:

- `DecodeBlindToJson`: Decodes any OmniBuf binary packet into canonical RFC 8259 JSON without a schema.
- `EncodeJsonToOmniBuf`: Parses a JSON object into an OmniBuf packet, with optional Field #0 metadata generation.
- `ValidateOmniBufPacket`: Checks wire framing, varints, UTF-8 validity, container depths, and Field #0 metadata.
- `InspectFieldNames`: Extracts the Field #0 type name and field-number map from self-describing packets.

## Headless Build, Conformance, and Benchmarks

A standalone CMake build compiles the full plugin runtime against lightweight UE5 type shims (`tests/ue_shims/`), enabling fast local testing, ASan/UBSan verification, cross-language conformance, and `PeerUpdate` benchmarks without launching UnrealBuildTool:

```bash
just test             # Release build + unit tests
just test-sanitizers  # Debug ASan/UBSan build + tests
just conformance      # Cross-language conformance suite (-tier blind,struct)
just bench            # PeerUpdate benchmark suite -> testdata/benchmarks.json
just sync-cpp         # Refresh vendored headers from ../omnibuf-cpp
just ci               # Full formatting, lint, tests, sanitizers, and conformance gate
```

## License

Apache-2.0
