// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// Unreal Engine USaveGame wrapper and zero-decode Opaque header-hop utilities
// supporting dev-build Field #0 self-describing mode and compact release mode.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "OmniBufModule.h"
#include "OmniBufUnrealAdapters.h"

#if OMNIBUF_UNREAL_ENGINE
#include "OmniBufSaveGame.generated.h"
#endif

// Controls Field #0 SchemaMeta emission for save-game packets.
enum class EOmniBufSaveMode : uint8 {
  // Emits Field #0 metadata in non-shipping builds and compact packets in shipping builds.
  Auto = 0,
  // Always embeds Field #0 SchemaMeta for schema-less inspection and editor debugging.
  SelfDescribing = 1,
  // Omits Field #0 metadata for minimal save file size.
  Compact = 2,
};

// Envelope header stored at the top level of every OmniBuf save-game packet.
// Field #6 stores the inner serialized game-state payload so header metadata can be
// read and spliced via Opaque header-hopping without decoding the full save blob.
struct FOmniBufSaveHeader {
  uint32 SchemaVersion = 1;
  FString SlotName{};
  int64 SavedUnixSeconds = 0;
  FString BuildTag{};
  uint32 PlaytimeSeconds = 0;
  TArray<uint8> Payload{};
};

template <>
struct omnibuf::StructTraits<FOmniBufSaveHeader> {
  static constexpr std::string_view type_name = "omnibuf.unreal.SaveEnvelope";
  static constexpr auto fields() {
    using T = FOmniBufSaveHeader;
    return std::make_tuple(
        omnibuf::field<1, &T::SchemaVersion>("schema_version"),
        omnibuf::field<2, &T::SlotName>("slot_name"),
        omnibuf::field<3, &T::SavedUnixSeconds, omnibuf::WireOverride::Sint>("saved_unix_seconds"),
        omnibuf::field<4, &T::BuildTag>("build_tag"),
        omnibuf::field<5, &T::PlaytimeSeconds>("playtime_seconds"),
        omnibuf::field<6, &T::Payload>("payload"));
  }
};

// Lightweight save metadata extracted by Opaque header-hopping without decoding Payload.
struct FOmniBufSaveMetadata {
  uint32 SchemaVersion = 0;
  FString SlotName{};
  int64 SavedUnixSeconds = 0;
  FString BuildTag{};
  uint32 PlaytimeSeconds = 0;
  uint64 PayloadByteLength = 0;
  bool bHasField0Schema = false;
};

// Selective patch applied in-place via Opaque zero-decode wire splicing.
struct FOmniBufSaveMetadataPatch {
  TOptional<uint32> SchemaVersion{};
  TOptional<FString> SlotName{};
  TOptional<int64> SavedUnixSeconds{};
  TOptional<FString> BuildTag{};
  TOptional<uint32> PlaytimeSeconds{};
};

namespace omnibuf::unreal {

[[nodiscard]] inline bool ResolveSelfDescribingMode(EOmniBufSaveMode Mode) noexcept {
  if (Mode == EOmniBufSaveMode::SelfDescribing) {
    return true;
  }
  if (Mode == EOmniBufSaveMode::Compact) {
    return false;
  }
#if defined(UE_BUILD_SHIPPING) && (UE_BUILD_SHIPPING != 0)
  return false;
#else
  return true;
#endif
}

class OMNIBUF_API FOmniBufSaveHelper {
 public:
  // Reads save header metadata in O(1) per field using Opaque header-hopping without
  // decoding or copying the inner Payload field (#6).
  [[nodiscard]] static Result<FOmniBufSaveMetadata> ReadHeaderMetadataOpaque(
      std::span<const uint8_t> Packet);

  [[nodiscard]] static Result<FOmniBufSaveMetadata> ReadHeaderMetadataOpaque(
      const TArray<uint8>& Packet);

  // Updates any combination of header fields (#1..#5) via Opaque zero-decode wire splicing,
  // preserving untouched fields (including the Payload blob #6 and any Field #0 metadata) verbatim.
  [[nodiscard]] static Result<TArray<uint8>> SpliceHeaderMetadataOpaque(
      std::span<const uint8_t> Packet, const FOmniBufSaveMetadataPatch& Patch);

  [[nodiscard]] static Result<TArray<uint8>> SpliceHeaderMetadataOpaque(
      const TArray<uint8>& Packet, const FOmniBufSaveMetadataPatch& Patch);

  [[nodiscard]] static std::optional<SchemaMeta> ReadField0Metadata(
      std::span<const uint8_t> Packet);

  template <typename T>
    requires detail::IsSubMsgLikeV<T>
  [[nodiscard]] static Result<TArray<uint8>> EncodeSavePacket(
      const FOmniBufSaveHeader& Header, const T& State,
      EOmniBufSaveMode Mode = EOmniBufSaveMode::Auto) {
    const bool bSelfDescribing = ResolveSelfDescribingMode(Mode);
    auto PayloadRes = Marshal(State, {.deterministic = true, .self_describing = bSelfDescribing});
    if (!PayloadRes) {
      return Error{PayloadRes.error()};
    }
    FOmniBufSaveHeader Envelope = Header;
    Envelope.Payload = std::move(PayloadRes.value());
    return Marshal(Envelope, {.deterministic = true, .self_describing = bSelfDescribing});
  }

  template <typename T>
    requires detail::IsSubMsgLikeV<T>
  [[nodiscard]] static Result<void> DecodeSavePacket(std::span<const uint8_t> Packet,
                                                     FOmniBufSaveHeader& OutHeader, T& OutState,
                                                     DecodeOptions Opts = {}) {
    auto EnvRes = Unmarshal(Packet, OutHeader, Opts);
    if (!EnvRes) {
      return EnvRes;
    }
    return Unmarshal(OutHeader.Payload, OutState, Opts);
  }

  template <typename T>
    requires detail::IsSubMsgLikeV<T>
  [[nodiscard]] static Result<void> DecodeSavePacket(const TArray<uint8>& Packet,
                                                     FOmniBufSaveHeader& OutHeader, T& OutState,
                                                     DecodeOptions Opts = {}) {
    return DecodeSavePacket(ToSpan(Packet), OutHeader, OutState, Opts);
  }
};

}  // namespace omnibuf::unreal

UCLASS(BlueprintType)
class OMNIBUF_API UOmniBufSaveGame : public USaveGame {
  GENERATED_BODY()

 public:
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "OmniBuf")
  TArray<uint8> OmniBufData;

  UFUNCTION(BlueprintCallable, Category = "OmniBuf|SaveGame")
  int32 GetByteSize() const;

  UFUNCTION(BlueprintCallable, Category = "OmniBuf|SaveGame")
  bool IsSelfDescribing() const;

  UFUNCTION(BlueprintCallable, Category = "OmniBuf|SaveGame")
  bool InspectAsJson(FString& OutJson, FString& OutError) const;

  template <typename T>
    requires omnibuf::unreal::detail::IsSubMsgLikeV<T>
  [[nodiscard]] omnibuf::Result<void> SaveStruct(const T& State, const FOmniBufSaveHeader& Header,
                                                 EOmniBufSaveMode Mode = EOmniBufSaveMode::Auto) {
    auto Enc = omnibuf::unreal::FOmniBufSaveHelper::EncodeSavePacket(Header, State, Mode);
    if (!Enc) {
      return omnibuf::Error{Enc.error()};
    }
    OmniBufData = std::move(Enc.value());
    return omnibuf::Result<void>::success();
  }

  template <typename T>
    requires omnibuf::unreal::detail::IsSubMsgLikeV<T>
  [[nodiscard]] omnibuf::Result<void> LoadStruct(T& OutState,
                                                 FOmniBufSaveHeader* OutHeader = nullptr,
                                                 omnibuf::DecodeOptions Opts = {}) const {
    FOmniBufSaveHeader LocalHeader;
    FOmniBufSaveHeader& TargetHeader = (OutHeader != nullptr) ? *OutHeader : LocalHeader;
    return omnibuf::unreal::FOmniBufSaveHelper::DecodeSavePacket(OmniBufData, TargetHeader,
                                                                 OutState, Opts);
  }

  [[nodiscard]] omnibuf::Result<FOmniBufSaveMetadata> ReadMetadataOpaque() const;

  [[nodiscard]] omnibuf::Result<void> PatchMetadataOpaque(const FOmniBufSaveMetadataPatch& Patch);
};
