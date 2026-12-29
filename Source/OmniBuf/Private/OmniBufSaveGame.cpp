// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#include "OmniBufSaveGame.h"

#include <string>
#include <vector>

namespace omnibuf::unreal {

Result<FOmniBufSaveMetadata> FOmniBufSaveHelper::ReadHeaderMetadataOpaque(
    std::span<const uint8_t> Packet) {
  DecodeState ValState{};
  auto PacketValid = validate_message_bytes(Packet, 0, ValState);
  if (!PacketValid) {
    return Error{PacketValid.error()};
  }

  FOmniBufSaveMetadata Meta;
  Meta.bHasField0Schema = read_field0_schema_meta(Packet).has_value();

  if (const auto [Ver, Ok] = read_uint(Packet, 1); Ok) {
    Meta.SchemaVersion = static_cast<uint32>(Ver);
  }
  if (const auto [SlotSv, Ok] = read_string_view(Packet, 2); Ok) {
    auto StrRes = FromUtf8(SlotSv);
    if (!StrRes) {
      return Error{StrRes.error()};
    }
    Meta.SlotName = std::move(StrRes.value());
  }
  if (const auto [SavedSec, Ok] = read_sint(Packet, 3); Ok) {
    Meta.SavedUnixSeconds = SavedSec;
  }
  if (const auto [BuildSv, Ok] = read_string_view(Packet, 4); Ok) {
    auto StrRes = FromUtf8(BuildSv);
    if (!StrRes) {
      return Error{StrRes.error()};
    }
    Meta.BuildTag = std::move(StrRes.value());
  }
  if (const auto [PlaySec, Ok] = read_uint(Packet, 5); Ok) {
    Meta.PlaytimeSeconds = static_cast<uint32>(PlaySec);
  }
  if (const auto [PayloadView, Ok] = read_bytes_view(Packet, 6); Ok) {
    Meta.PayloadByteLength = static_cast<uint64>(PayloadView.size());
  }
  return Meta;
}

Result<FOmniBufSaveMetadata> FOmniBufSaveHelper::ReadHeaderMetadataOpaque(
    const TArray<uint8>& Packet) {
  return ReadHeaderMetadataOpaque(ToSpan(Packet));
}

Result<TArray<uint8>> FOmniBufSaveHelper::SpliceHeaderMetadataOpaque(
    std::span<const uint8_t> Packet, const FOmniBufSaveMetadataPatch& Patch) {
  uint64_t DirtyMask = 0;
  std::string SlotUtf8;
  std::string BuildUtf8;

  if (Patch.SchemaVersion.IsSet()) {
    DirtyMask |= (uint64_t{1} << 1);
  }
  if (Patch.SlotName.IsSet()) {
    auto Utf8Res = ToUtf8(Patch.SlotName.GetValue());
    if (!Utf8Res) {
      return Error{Utf8Res.error()};
    }
    SlotUtf8 = std::move(Utf8Res.value());
    DirtyMask |= (uint64_t{1} << 2);
  }
  if (Patch.SavedUnixSeconds.IsSet()) {
    DirtyMask |= (uint64_t{1} << 3);
  }
  if (Patch.BuildTag.IsSet()) {
    auto Utf8Res = ToUtf8(Patch.BuildTag.GetValue());
    if (!Utf8Res) {
      return Error{Utf8Res.error()};
    }
    BuildUtf8 = std::move(Utf8Res.value());
    DirtyMask |= (uint64_t{1} << 4);
  }
  if (Patch.PlaytimeSeconds.IsSet()) {
    DirtyMask |= (uint64_t{1} << 5);
  }

  if (DirtyMask == 0) {
    DecodeState ValState{};
    auto Valid = validate_message_bytes(Packet, 0, ValState);
    if (!Valid) {
      return Error{Valid.error()};
    }
    return TryToByteArray(Packet);
  }

  auto AppendDirty = [&](std::vector<uint8_t>& Dst, uint32_t FieldNum) -> const char* {
    switch (FieldNum) {
      case 1:
        append_varint(Dst, (uint64_t{1} << 4) | WireUint);
        append_varint(Dst, static_cast<uint64_t>(Patch.SchemaVersion.GetValue()));
        return nullptr;
      case 2:
        append_varint(Dst, (uint64_t{2} << 4) | WireString);
        append_varint(Dst, SlotUtf8.size());
        Dst.insert(Dst.end(), SlotUtf8.begin(), SlotUtf8.end());
        return nullptr;
      case 3:
        append_varint(Dst, (uint64_t{3} << 4) | WireSint);
        append_varint(Dst, encode_zigzag(Patch.SavedUnixSeconds.GetValue()));
        return nullptr;
      case 4:
        append_varint(Dst, (uint64_t{4} << 4) | WireString);
        append_varint(Dst, BuildUtf8.size());
        Dst.insert(Dst.end(), BuildUtf8.begin(), BuildUtf8.end());
        return nullptr;
      case 5:
        append_varint(Dst, (uint64_t{5} << 4) | WireUint);
        append_varint(Dst, static_cast<uint64_t>(Patch.PlaytimeSeconds.GetValue()));
        return nullptr;
      default:
        return "omnibuf: unexpected dirty save header field";
    }
  };

  auto Spliced = try_splice_fields({}, Packet, DirtyMask, 5, AppendDirty);
  if (!Spliced) {
    return Error{Spliced.error()};
  }
  return TryToByteArray(Spliced.value());
}

Result<TArray<uint8>> FOmniBufSaveHelper::SpliceHeaderMetadataOpaque(
    const TArray<uint8>& Packet, const FOmniBufSaveMetadataPatch& Patch) {
  return SpliceHeaderMetadataOpaque(ToSpan(Packet), Patch);
}

std::optional<SchemaMeta> FOmniBufSaveHelper::ReadField0Metadata(std::span<const uint8_t> Packet) {
  return read_field0_schema_meta(Packet);
}

}  // namespace omnibuf::unreal

int32 UOmniBufSaveGame::GetByteSize() const {
  return OmniBufData.Num();
}

bool UOmniBufSaveGame::IsSelfDescribing() const {
  return omnibuf::unreal::FOmniBufSaveHelper::ReadField0Metadata(
             omnibuf::unreal::ToSpan(OmniBufData))
      .has_value();
}

bool UOmniBufSaveGame::InspectAsJson(FString& OutJson, FString& OutError) const {
  OutJson.Reset();
  OutError.Reset();
  auto JsonRes = omnibuf::decode_blind_json(omnibuf::unreal::ToSpan(OmniBufData));
  if (!JsonRes) {
    auto ErrStr = omnibuf::unreal::FromUtf8(JsonRes.error());
    OutError = ErrStr ? std::move(ErrStr.value()) : FString(TEXT("Failed to decode OmniBuf JSON"));
    return false;
  }
  auto FStr = omnibuf::unreal::FromUtf8(JsonRes.value());
  if (!FStr) {
    OutError = FString(TEXT("Decoded JSON contained invalid UTF-8"));
    return false;
  }
  OutJson = std::move(FStr.value());
  return true;
}

omnibuf::Result<FOmniBufSaveMetadata> UOmniBufSaveGame::ReadMetadataOpaque() const {
  return omnibuf::unreal::FOmniBufSaveHelper::ReadHeaderMetadataOpaque(OmniBufData);
}

omnibuf::Result<void> UOmniBufSaveGame::PatchMetadataOpaque(
    const FOmniBufSaveMetadataPatch& Patch) {
  auto Spliced =
      omnibuf::unreal::FOmniBufSaveHelper::SpliceHeaderMetadataOpaque(OmniBufData, Patch);
  if (!Spliced) {
    return omnibuf::Error{Spliced.error()};
  }
  OmniBufData = std::move(Spliced.value());
  return omnibuf::Result<void>::success();
}
