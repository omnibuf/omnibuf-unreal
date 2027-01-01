// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "OmniBufBlueprintLibrary.h"
#include "OmniBufModule.h"
#include "OmniBufSaveGame.h"
#include "OmniBufUnrealAdapters.h"

namespace {

int g_tests_run = 0;
int g_tests_failed = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_tests_failed;                                                    \
      return;                                                              \
    }                                                                      \
  } while (false)

#define RUN_TEST(fn)                   \
  do {                                 \
    const int before = g_tests_failed; \
    ++g_tests_run;                     \
    fn();                              \
    if (g_tests_failed == before) {    \
      std::printf("[PASS] %s\n", #fn); \
    } else {                           \
      std::printf("[FAIL] %s\n", #fn); \
    }                                  \
  } while (false)

struct FAllUnrealTypesMsg {
  FString Title{};
  FName Tag{NAME_None};
  TArray<uint8> RawBlob{};
  TArray<int32> Scores{};
  TArray<bool> Flags{};
  TArray<FString> Labels{};
  TMap<FString, uint64> Metrics{};
  TOptional<FString> OptionalNote{};
  TOptional<FVector> OptionalTarget{};
  FVector Position{};
  FVector2D Uv{};
  FVector4 Plane{};
  FQuat Rotation{};
  FRotator Angles{};
  FTransform Transform{};
  FColor Tint{};
  FLinearColor LinearTint{};
  FGuid AssetId{};
};

struct FPlayerSaveState {
  uint32 PlayerId = 0;
  FString PlayerName{};
  FName CurrentZone{NAME_None};
  FTransform SpawnTransform{};
  TArray<FString> Inventory{};
  TMap<FString, int32> QuestProgress{};
  FGuid ProfileGuid{};
};

struct FSimdArrayTestMsg {
  FString Payload{};
  TArray<uint32> Uints{};
  TArray<int32> Sints{};
  TArray<bool> Bools{};
  TArray<float> Floats{};
  TArray<double> Doubles{};
};

struct FDepthTreeNode {
  uint32 Id = 0;
  FString Name{};
  int64 Weight = 0;
  omnibuf::Box<FDepthTreeNode> Primary{};
  TArray<FDepthTreeNode> Children{};
  TArray<omnibuf::Box<FDepthTreeNode>> Branches{};
  TMap<FString, uint64> Labels{};
};

struct FDepthChainNode {
  uint32 Id = 0;
  omnibuf::Box<FDepthChainNode> Primary{};
};

std::vector<uint8_t> DecodeHexBytes(std::string_view Hex) {
  std::vector<uint8_t> Out;
  Out.reserve(Hex.size() / 2);
  auto HexVal = [](char C) -> uint8_t {
    if (C >= '0' && C <= '9')
      return static_cast<uint8_t>(C - '0');
    if (C >= 'a' && C <= 'f')
      return static_cast<uint8_t>(C - 'a' + 10);
    if (C >= 'A' && C <= 'F')
      return static_cast<uint8_t>(C - 'A' + 10);
    return 0;
  };
  for (size_t i = 0; i + 1 < Hex.size(); i += 2) {
    Out.push_back(static_cast<uint8_t>((HexVal(Hex[i]) << 4) | HexVal(Hex[i + 1])));
  }
  return Out;
}

}  // namespace

template <>
struct omnibuf::StructTraits<FDepthTreeNode> {
  static constexpr std::string_view type_name = "omnibuf.conformance.TreeNode";
  static constexpr auto fields() {
    using T = FDepthTreeNode;
    return std::make_tuple(
        omnibuf::field<1, &T::Id>("id"), omnibuf::field<2, &T::Name>("name"),
        omnibuf::field<3, &T::Weight, omnibuf::WireOverride::Sint>("weight"),
        omnibuf::field<4, &T::Primary>("primary"), omnibuf::field<5, &T::Children>("children"),
        omnibuf::field<6, &T::Branches>("branches"), omnibuf::field<7, &T::Labels>("labels"));
  }
};

template <>
struct omnibuf::StructTraits<FDepthChainNode> {
  static constexpr std::string_view type_name = "omnibuf.conformance.DepthChainNode";
  static constexpr auto fields() {
    using T = FDepthChainNode;
    return std::make_tuple(omnibuf::field<1, &T::Id>("id"),
                           omnibuf::field<4, &T::Primary>("primary"));
  }
};

template <>
struct omnibuf::StructTraits<FSimdArrayTestMsg> {
  static constexpr std::string_view type_name = "game.SimdArrayTestMsg";
  static constexpr auto fields() {
    using T = FSimdArrayTestMsg;
    return std::make_tuple(
        omnibuf::field<1, &T::Payload>("payload"), omnibuf::field<2, &T::Uints>("uints"),
        omnibuf::field<3, &T::Sints, omnibuf::WireOverride::Sint>("sints"),
        omnibuf::field<4, &T::Bools>("bools"), omnibuf::field<5, &T::Floats>("floats"),
        omnibuf::field<6, &T::Doubles>("doubles"));
  }
};

template <>
struct omnibuf::StructTraits<FAllUnrealTypesMsg> {
  static constexpr std::string_view type_name = "game.AllUnrealTypesMsg";
  static constexpr auto fields() {
    using T = FAllUnrealTypesMsg;
    return std::make_tuple(
        omnibuf::field<1, &T::Title>("title"), omnibuf::field<2, &T::Tag>("tag"),
        omnibuf::field<3, &T::RawBlob>("raw_blob"),
        omnibuf::field<4, &T::Scores, omnibuf::WireOverride::Sint>("scores"),
        omnibuf::field<5, &T::Flags>("flags"), omnibuf::field<6, &T::Labels>("labels"),
        omnibuf::field<7, &T::Metrics>("metrics"),
        omnibuf::field<8, &T::OptionalNote>("optional_note"),
        omnibuf::field<9, &T::OptionalTarget>("optional_target"),
        omnibuf::field<10, &T::Position>("position"), omnibuf::field<11, &T::Uv>("uv"),
        omnibuf::field<12, &T::Plane>("plane"), omnibuf::field<13, &T::Rotation>("rotation"),
        omnibuf::field<14, &T::Angles>("angles"), omnibuf::field<15, &T::Transform>("transform"),
        omnibuf::field<16, &T::Tint>("tint"), omnibuf::field<17, &T::LinearTint>("linear_tint"),
        omnibuf::field<18, &T::AssetId>("asset_id"));
  }
};

template <>
struct omnibuf::StructTraits<FPlayerSaveState> {
  static constexpr std::string_view type_name = "game.PlayerSaveState";
  static constexpr auto fields() {
    using T = FPlayerSaveState;
    return std::make_tuple(
        omnibuf::field<1, &T::PlayerId>("player_id"),
        omnibuf::field<2, &T::PlayerName>("player_name"),
        omnibuf::field<3, &T::CurrentZone>("current_zone"),
        omnibuf::field<4, &T::SpawnTransform>("spawn_transform"),
        omnibuf::field<5, &T::Inventory>("inventory"),
        omnibuf::field<6, &T::QuestProgress, omnibuf::WireOverride::Sint>("quest_progress"),
        omnibuf::field<7, &T::ProfileGuid>("profile_guid"));
  }
};

namespace {

void TestAllUnrealTypesRoundTrip() {
  FAllUnrealTypesMsg In;
  auto TitleRes = omnibuf::unreal::FromUtf8("Unreal Engine 5 🚀 日本語");
  CHECK(TitleRes.ok());
  In.Title = std::move(TitleRes.value());
  In.Tag = FName(TEXT("Gameplay.Combat.Boss"));
  In.RawBlob = TArray<uint8>{0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x42};
  In.Scores = TArray<int32>{-1000, -1, 0, 42, 999999};
  In.Flags = TArray<bool>{true, false, true, true, false};
  In.Labels = TArray<FString>{FString(TEXT("alpha")), FString(TEXT("beta"))};
  In.Metrics.Add(FString(TEXT("kills")), 128);
  In.Metrics.Add(FString(TEXT("deaths")), 3);
  In.OptionalNote = FString(TEXT("Checkpoint Bravo"));
  In.OptionalTarget = FVector(10.5, -20.25, 300.75);
  In.Position = FVector(1234.5, -6789.25, 42.125);
  In.Uv = FVector2D(0.25, 0.75);
  In.Plane = FVector4(0.0, 1.0, 0.0, -12.5);
  In.Rotation = FQuat(0.0, 0.70710678118, 0.0, 0.70710678118);
  In.Angles = FRotator(15.0, 90.0, -5.5);
  In.Transform =
      FTransform(FQuat(0.1, 0.2, 0.3, 0.9), FVector(1.0, 2.0, 3.0), FVector(2.0, 2.0, 2.0));
  In.Tint = FColor(255, 128, 64, 240);
  In.LinearTint = FLinearColor(0.25f, 0.5f, 0.75f, 1.0f);
  In.AssetId = FGuid(0x11223344u, 0x55667788u, 0x99AABBCCu, 0xDDEEFF00u);

  auto Enc = omnibuf::unreal::Marshal(In, {.deterministic = true, .self_describing = true});
  CHECK(Enc.ok());

  // Decode into a stale pre-populated struct to confirm unseen fields clear cleanly.
  FAllUnrealTypesMsg Out;
  Out.Title = FString(TEXT("stale"));
  Out.Tag = FName(TEXT("Stale.Tag"));
  Out.Scores = TArray<int32>{999};
  Out.Metrics.Add(FString(TEXT("stale")), 777);

  auto Dec = omnibuf::unreal::Unmarshal(Enc.value(), Out);
  CHECK(Dec.ok());
  CHECK(Out.Title == In.Title);
  CHECK(Out.Tag == In.Tag);
  CHECK(Out.RawBlob == In.RawBlob);
  CHECK(Out.Scores == In.Scores);
  CHECK(Out.Flags == In.Flags);
  CHECK(Out.Labels == In.Labels);
  CHECK(Out.Metrics.Num() == 2);
  CHECK(Out.Metrics.Find(FString(TEXT("kills"))) != nullptr);
  CHECK(*Out.Metrics.Find(FString(TEXT("kills"))) == 128);
  CHECK(*Out.Metrics.Find(FString(TEXT("deaths"))) == 3);
  CHECK(Out.OptionalNote == In.OptionalNote);
  CHECK(Out.OptionalTarget == In.OptionalTarget);
  CHECK(Out.Position == In.Position);
  CHECK(Out.Uv == In.Uv);
  CHECK(Out.Plane == In.Plane);
  CHECK(Out.Rotation == In.Rotation);
  CHECK(Out.Angles == In.Angles);
  CHECK(Out.Transform == In.Transform);
  CHECK(Out.Tint == In.Tint);
  CHECK(Out.LinearTint == In.LinearTint);
  CHECK(Out.AssetId == In.AssetId);

  // Verify Field #0 SchemaMeta includes FTransform and FColor nested field names.
  auto MetaOpt = omnibuf::read_field0_schema_meta(omnibuf::unreal::ToSpan(Enc.value()));
  CHECK(MetaOpt.has_value());
  CHECK(MetaOpt->type_name == "AllUnrealTypesMsg");
  CHECK(MetaOpt->fields.at(15) == "transform");
  CHECK(MetaOpt->children.contains(15));
  CHECK(MetaOpt->children.at(15)->type_name == "FTransform");
  CHECK(MetaOpt->children.at(15)->fields.at(1) == "rotation");
  CHECK(MetaOpt->children.at(15)->fields.at(2) == "translation");
  CHECK(MetaOpt->children.at(15)->fields.at(3) == "scale3d");
  CHECK(MetaOpt->children.contains(16));
  CHECK(MetaOpt->children.at(16)->type_name == "FColor");
  CHECK(MetaOpt->children.at(16)->fields.at(1) == "r");
}

void TestDirectMathStructsWithCoreMarshal() {
  // Direct-member UE structs specialize omnibuf::StructTraits<T> directly and work
  // with both core omnibuf::marshal and omnibuf::unreal::Marshal.
  const FVector Vec(3.5, -4.25, 99.0);
  auto CoreEnc = omnibuf::marshal(Vec, {.self_describing = true});
  CHECK(CoreEnc.ok());
  FVector CoreOut;
  CHECK(omnibuf::unmarshal(CoreEnc.value(), CoreOut).ok());
  CHECK(CoreOut == Vec);

  const FGuid Guid(0xAABBCCDDu, 0x11223344u, 0x55667788u, 0x9900FFEEu);
  auto GuidEnc = omnibuf::marshal(Guid);
  CHECK(GuidEnc.ok());
  FGuid GuidOut;
  CHECK(omnibuf::unmarshal(GuidEnc.value(), GuidOut).ok());
  CHECK(GuidOut == Guid);
}

void TestFNameNoneAndOptionalUnset() {
  FAllUnrealTypesMsg In;
  In.Tag = NAME_None;
  In.OptionalNote.Reset();
  In.OptionalTarget.Reset();

  auto Enc = omnibuf::unreal::Marshal(In);
  CHECK(Enc.ok());

  FAllUnrealTypesMsg Out;
  Out.Tag = FName(TEXT("OldTag"));
  Out.OptionalNote = FString(TEXT("OldNote"));
  Out.OptionalTarget = FVector(1.0, 2.0, 3.0);

  CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
  CHECK(Out.Tag.IsNone());
  CHECK(!Out.OptionalNote.IsSet());
  CHECK(!Out.OptionalTarget.IsSet());
}

void TestUtf16SurrogatesAndUtf8MapSorting() {
  // U+1F680 (surrogate 0xD83D 0xDE80 in UTF-16, F0 9F 9A 80 in UTF-8) vs
  // U+FF01 (0xFF01 in UTF-16, EF BC 81 in UTF-8).
  // UTF-16 orders U+1F680 before U+FF01, while canonical UTF-8 orders U+FF01 before U+1F680.
  auto Astral = omnibuf::unreal::FromUtf8("\xF0\x9F\x9A\x80_astral");
  auto Fullwidth = omnibuf::unreal::FromUtf8("\xEF\xBC\x81_fullwidth");
  CHECK(Astral.ok() && Fullwidth.ok());
  CHECK(Astral.value() < Fullwidth.value());  // Confirm FString uses UTF-16 ordering.

  FAllUnrealTypesMsg Msg;
  Msg.Metrics.Add(Astral.value(), 2);
  Msg.Metrics.Add(Fullwidth.value(), 1);

  auto Enc = omnibuf::unreal::Marshal(Msg, {.deterministic = true});
  CHECK(Enc.ok());

  auto BlindJson = omnibuf::decode_blind_json(omnibuf::unreal::ToSpan(Enc.value()));
  CHECK(BlindJson.ok());
  const size_t PosFull = BlindJson.value().find("\xEF\xBC\x81_fullwidth");
  const size_t PosAstral = BlindJson.value().find("\xF0\x9F\x9A\x80_astral");
  CHECK(PosFull != std::string::npos);
  CHECK(PosAstral != std::string::npos);
  CHECK(PosFull < PosAstral);

  // Reject lone UTF-16 surrogates on encode.
  FAllUnrealTypesMsg Bad;
  Bad.Title = FString(std::u16string{static_cast<char16_t>(0xD800u)});
  auto BadEnc = omnibuf::unreal::Marshal(Bad);
  CHECK(!BadEnc.ok());
}

void TestSaveGameModesAndOpaqueSplicing() {
  FPlayerSaveState State;
  State.PlayerId = 4201;
  State.PlayerName = FString(TEXT("Commander Shepard"));
  State.CurrentZone = FName(TEXT("Citadel.Presidium"));
  State.SpawnTransform =
      FTransform(FQuat(0.0, 0.0, 0.0, 1.0), FVector(100.0, 200.0, 50.0), FVector(1.0, 1.0, 1.0));
  State.Inventory = TArray<FString>{FString(TEXT("OmniTool")), FString(TEXT("MediGel"))};
  State.QuestProgress.Add(FString(TEXT("main_quest")), 7);
  State.ProfileGuid = FGuid(1u, 2u, 3u, 4u);

  FOmniBufSaveHeader Header;
  Header.SchemaVersion = 3;
  Header.SlotName = FString(TEXT("Slot_01"));
  Header.SavedUnixSeconds = 1767000000;
  Header.BuildTag = FString(TEXT("dev-5.3.2"));
  Header.PlaytimeSeconds = 3600;

  UOmniBufSaveGame DevSave;
  CHECK(DevSave.SaveStruct(State, Header, EOmniBufSaveMode::SelfDescribing).ok());
  CHECK(DevSave.IsSelfDescribing());

  UOmniBufSaveGame ReleaseSave;
  CHECK(ReleaseSave.SaveStruct(State, Header, EOmniBufSaveMode::Compact).ok());
  CHECK(!ReleaseSave.IsSelfDescribing());
  CHECK(ReleaseSave.GetByteSize() < DevSave.GetByteSize());

  // Opaque header-hop metadata read without decoding inner Payload.
  auto MetaRes = DevSave.ReadMetadataOpaque();
  CHECK(MetaRes.ok());
  CHECK(MetaRes.value().SchemaVersion == 3);
  CHECK(MetaRes.value().SlotName == FString(TEXT("Slot_01")));
  CHECK(MetaRes.value().SavedUnixSeconds == 1767000000);
  CHECK(MetaRes.value().BuildTag == FString(TEXT("dev-5.3.2")));
  CHECK(MetaRes.value().PlaytimeSeconds == 3600);
  CHECK(MetaRes.value().PayloadByteLength > 0);
  CHECK(MetaRes.value().bHasField0Schema);

  const uint64 OrigPayloadLen = MetaRes.value().PayloadByteLength;

  // Opaque zero-decode wire splice updates header metadata (both growing SlotName and
  // incrementing PlaytimeSeconds) while leaving the Payload blob untouched.
  FOmniBufSaveMetadataPatch Patch;
  Patch.SlotName = FString(TEXT("Slot_01_Renamed_Autosave_Checkpoint"));
  Patch.PlaytimeSeconds = 7245;
  Patch.SavedUnixSeconds = 1767003645;
  CHECK(DevSave.PatchMetadataOpaque(Patch).ok());

  auto PatchedMeta = DevSave.ReadMetadataOpaque();
  CHECK(PatchedMeta.ok());
  CHECK(PatchedMeta.value().SlotName == FString(TEXT("Slot_01_Renamed_Autosave_Checkpoint")));
  CHECK(PatchedMeta.value().PlaytimeSeconds == 7245);
  CHECK(PatchedMeta.value().SavedUnixSeconds == 1767003645);
  CHECK(PatchedMeta.value().BuildTag == FString(TEXT("dev-5.3.2")));
  CHECK(PatchedMeta.value().PayloadByteLength == OrigPayloadLen);
  CHECK(PatchedMeta.value().bHasField0Schema);

  // Full load verifies inner game state survived splice intact.
  FPlayerSaveState LoadedState;
  FOmniBufSaveHeader LoadedHeader;
  CHECK(DevSave.LoadStruct(LoadedState, &LoadedHeader).ok());
  CHECK(LoadedHeader.SlotName == FString(TEXT("Slot_01_Renamed_Autosave_Checkpoint")));
  CHECK(LoadedHeader.PlaytimeSeconds == 7245);
  CHECK(LoadedState.PlayerId == State.PlayerId);
  CHECK(LoadedState.PlayerName == State.PlayerName);
  CHECK(LoadedState.CurrentZone == State.CurrentZone);
  CHECK(LoadedState.SpawnTransform == State.SpawnTransform);
  CHECK(LoadedState.Inventory == State.Inventory);
  CHECK(*LoadedState.QuestProgress.Find(FString(TEXT("main_quest"))) == 7);
  CHECK(LoadedState.ProfileGuid == State.ProfileGuid);

  // Blueprint JSON inspection on save game.
  FString SaveJson;
  FString SaveErr;
  CHECK(DevSave.InspectAsJson(SaveJson, SaveErr));
  CHECK(SaveErr.IsEmpty());
  auto SaveJsonUtf8 = omnibuf::unreal::ToUtf8(SaveJson);
  CHECK(SaveJsonUtf8.ok());
  CHECK(SaveJsonUtf8.value().find("\"slot_name\":\"Slot_01_Renamed_Autosave_Checkpoint\"") !=
        std::string::npos);
}

void TestBlueprintLibraryFunctions() {
  const FString InputJson(
      TEXT("{\"active\":true,\"delta\":-42,\"name\":\"UE5\",\"nested\":{\"x\":1.5},"
           "\"scores\":[10,20,30]}"));
  TArray<uint8> Packet;
  FString Err;
  CHECK(UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(InputJson, Packet, Err, true));
  CHECK(Err.IsEmpty());
  CHECK(!Packet.IsEmpty());

  // Validate packet succeeds on valid bytes and fails on truncated garbage.
  CHECK(UOmniBufBlueprintLibrary::ValidateOmniBufPacket(Packet, Err));
  CHECK(Err.IsEmpty());

  TArray<uint8> Corrupt{0x00, 0xFF, 0xAA};
  CHECK(!UOmniBufBlueprintLibrary::ValidateOmniBufPacket(Corrupt, Err));
  CHECK(!Err.IsEmpty());

  // Inspect Field #0 names.
  TMap<int32, FString> FieldNames;
  FString TypeName;
  CHECK(UOmniBufBlueprintLibrary::InspectFieldNames(Packet, FieldNames, TypeName, Err));
  CHECK(Err.IsEmpty());
  CHECK(TypeName == FString(TEXT("JsonObject")));
  CHECK(FieldNames.Num() == 5);

  // Blind decode back to canonical RFC 8259 JSON with exact field names preserved.
  FString DecodedJson;
  CHECK(UOmniBufBlueprintLibrary::DecodeBlindToJson(Packet, DecodedJson, Err));
  CHECK(Err.IsEmpty());
  auto DecodedUtf8 = omnibuf::unreal::ToUtf8(DecodedJson);
  CHECK(DecodedUtf8.ok());
  CHECK(DecodedUtf8.value() ==
        "{\"active\":true,\"delta\":-42,\"name\":\"UE5\",\"nested\":{\"x\":1.5},"
        "\"scores\":[10,20,30]}");

  // Explicit field_N keys work without Field #0.
  TArray<uint8> CompactPacket;
  CHECK(UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(
      FString(TEXT("{\"field_1\":99,\"field_2\":\"hello\"}")), CompactPacket, Err, false));
  CHECK(!UOmniBufBlueprintLibrary::InspectFieldNames(CompactPacket, FieldNames, TypeName, Err));
  CHECK(UOmniBufBlueprintLibrary::DecodeBlindToJson(CompactPacket, DecodedJson, Err));
  auto CompactUtf8 = omnibuf::unreal::ToUtf8(DecodedJson);
  CHECK(CompactUtf8.ok());
  CHECK(CompactUtf8.value() == "{\"field_1\":99,\"field_2\":\"hello\"}");

  // Reject invalid JSON inputs cleanly.
  TArray<uint8> BadPacket;
  CHECK(!UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(FString(TEXT("[1,2,3]")), BadPacket, Err));
  CHECK(!Err.IsEmpty());
  CHECK(!UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(FString(TEXT("{\"a\":[1,\"mixed\"]}")),
                                                       BadPacket, Err));
  CHECK(!Err.IsEmpty());

  // Shortest-round-trip float32 blind JSON formatting (bits 0x5a0e1bca == 1e16f must render
  // as 10000000000000000, never the fixed-format float32 expansion 10000000272564224).
  {
    std::vector<uint8_t> F32Pkt;
    omnibuf::append_tag(F32Pkt, 1, omnibuf::WireFloat32);
    uint8_t Bits[4];
    omnibuf::write_u32_le(Bits, 0x5a0e1bcau);
    F32Pkt.insert(F32Pkt.end(), Bits, Bits + 4);

    auto BlindJson = omnibuf::decode_blind_json(F32Pkt);
    CHECK(BlindJson.ok());
    CHECK(BlindJson.value() == "{\"field_1\":10000000000000000}");

    FString UeJson;
    CHECK(UOmniBufBlueprintLibrary::DecodeBlindToJson(omnibuf::unreal::ToByteArray(F32Pkt), UeJson,
                                                      Err));
    auto UeJsonUtf8 = omnibuf::unreal::ToUtf8(UeJson);
    CHECK(UeJsonUtf8.ok() && UeJsonUtf8.value() == "{\"field_1\":10000000000000000}");
  }
}

void TestSimdUtf16AsciiBoundaries() {
  const size_t Lengths[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,   9,   15,  16,  17,  31,
                            32, 33, 36, 37, 63, 64, 65, 66, 127, 128, 129, 257, 1025};
  for (size_t Len : Lengths) {
    std::string Ascii(Len, 'A');
    for (size_t i = 0; i < Len; ++i) {
      Ascii[i] = static_cast<char>(' ' + (i % 95));
    }
    FSimdArrayTestMsg In;
    auto FStr = omnibuf::unreal::FromUtf8(Ascii);
    CHECK(FStr.ok());
    In.Payload = std::move(FStr.value());

    std::vector<uint8_t> Buf;
    CHECK(omnibuf::unreal::MarshalInto(In, Buf).ok());

    auto VecEnc = omnibuf::unreal::MarshalToVector(In);
    CHECK(VecEnc.ok());
    CHECK(VecEnc.value() == Buf);

    FSimdArrayTestMsg Out;
    CHECK(omnibuf::unreal::UnmarshalFresh(Buf, Out).ok());
    CHECK(Out.Payload == In.Payload);
  }

  // Non-ASCII injected at SIMD lane boundaries (0, 3, 7, 8, 15, 16, 31, 32, 63, 64).
  const size_t Offsets[] = {0, 3, 7, 8, 15, 16, 31, 32, 63, 64};
  for (size_t Off : Offsets) {
    std::string Mixed(Off, 'x');
    Mixed += "\xC3\xA9\xE6\x97\xA5\xF0\x9F\x9A\x80";  // e-acute + CJK + rocket
    Mixed += std::string(19, 'z');

    FSimdArrayTestMsg In;
    auto FStr = omnibuf::unreal::FromUtf8(Mixed);
    CHECK(FStr.ok());
    In.Payload = std::move(FStr.value());

    auto Enc = omnibuf::unreal::Marshal(In);
    CHECK(Enc.ok());

    FSimdArrayTestMsg Out;
    CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
    CHECK(Out.Payload == In.Payload);
    auto BackUtf8 = omnibuf::unreal::ToUtf8(Out.Payload);
    CHECK(BackUtf8.ok() && BackUtf8.value() == Mixed);

    // Lone UTF-16 surrogate inside small-message stack fast path must fall back and fail.
    std::u16string BadU16(Off, u'a');
    BadU16.push_back(static_cast<char16_t>(0xD800u));
    BadU16.append(5, u'b');
    FSimdArrayTestMsg BadMsg;
    BadMsg.Payload = FString(std::move(BadU16));
    std::vector<uint8_t> BadBuf;
    CHECK(!omnibuf::unreal::MarshalInto(BadMsg, BadBuf).ok());
    CHECK(!omnibuf::unreal::MarshalToVector(BadMsg).ok());
    CHECK(!omnibuf::unreal::Marshal(BadMsg).ok());
  }
}

void TestSimdBulkArraysAndCanonicalFallback() {
  FSimdArrayTestMsg In;
  In.Payload = FString(TEXT("bulk-simd-payload-with-more-than-thirty-two-ascii-characters"));
  for (uint32 i = 0; i < 40; ++i) {
    In.Uints.Add(i);  // 1-byte varints for NEON/AVX2 bulk decode
    In.Sints.Add(static_cast<int32>(i) - 20);
    In.Bools.Add((i % 2) == 0);
    In.Floats.Add(static_cast<float>(i) * 0.25f);
    In.Doubles.Add(static_cast<double>(i) * -1.125);
  }
  // Append multi-byte varints at tail after the 1-byte SIMD prefix.
  In.Uints.Add(50000u);
  In.Uints.Add(3000000000u);
  In.Sints.Add(-1000000);
  In.Sints.Add(2000000);

  TArray<uint8> ReusableBuf;
  CHECK(omnibuf::unreal::MarshalInto(In, ReusableBuf).ok());

  FSimdArrayTestMsg Out;
  CHECK(omnibuf::unreal::UnmarshalFresh(ReusableBuf, Out).ok());
  CHECK(Out.Payload == In.Payload);
  CHECK(Out.Uints == In.Uints);
  CHECK(Out.Sints == In.Sints);
  CHECK(Out.Bools == In.Bools);
  CHECK(Out.Floats == In.Floats);
  CHECK(Out.Doubles == In.Doubles);

  // Manually craft an out-of-order wire packet (Field 3 before Field 1) to verify
  // canonical fast-path fallback preserves exact semantics and clears stale fields.
  std::vector<uint8_t> OutOfOrder;
  omnibuf::append_tag(OutOfOrder, 3, omnibuf::WireArray);
  const int32 OutOfOrderSints[2] = {-7, 13};
  omnibuf::encode_sint_arr(OutOfOrder, std::span<const int32>(OutOfOrderSints, 2));
  omnibuf::append_tag(OutOfOrder, 1, omnibuf::WireString);
  const std::string S = "out-of-order";
  omnibuf::append_varint(OutOfOrder, S.size());
  OutOfOrder.insert(OutOfOrder.end(), S.begin(), S.end());

  CHECK(omnibuf::unreal::Unmarshal(OutOfOrder, Out).ok());
  CHECK(Out.Payload == FString(TEXT("out-of-order")));
  CHECK(Out.Uints.IsEmpty());
  CHECK(Out.Sints.Num() == 2 && Out.Sints[0] == -7 && Out.Sints[1] == 13);
  CHECK(Out.Bools.IsEmpty());
  CHECK(Out.Floats.IsEmpty());
  CHECK(Out.Doubles.IsEmpty());
}

void TestBoundedReserveOnLargeInvalidContainers() {
  // 1. WireUint TArray claiming 500,000 elements inside a 500,000-byte invalid body (0x08 is a
  //    reserved varint marker, so element 0 fails immediately): capacity must stay <= 4096.
  {
    constexpr size_t kClaimed = 500000;
    std::vector<uint8_t> ArrBody;
    ArrBody.reserve(kClaimed + 16);
    ArrBody.push_back(omnibuf::WireUint);
    omnibuf::append_varint(ArrBody, kClaimed);
    ArrBody.insert(ArrBody.end(), kClaimed, 0x08u);  // reserved varint marker -> fails at index 0

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 2, omnibuf::WireArray);  // FSimdArrayTestMsg::Uints
    omnibuf::append_varint(Pkt, ArrBody.size());
    Pkt.insert(Pkt.end(), ArrBody.begin(), ArrBody.end());

    FSimdArrayTestMsg Out;
    auto Res = omnibuf::unreal::Unmarshal(Pkt, Out);
    CHECK(!Res.ok());
    CHECK(static_cast<size_t>(Out.Uints.Max()) <= omnibuf::kMaxInitialReserve);
  }

  // 2. WireSint TArray claiming 1,000,000 elements in a tiny 4-byte body: fails before allocation.
  {
    std::vector<uint8_t> ArrBody;
    ArrBody.push_back(omnibuf::WireSint);
    omnibuf::append_varint(ArrBody, 1000000);
    ArrBody.push_back(0x01u);

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 3, omnibuf::WireArray);  // FSimdArrayTestMsg::Sints
    omnibuf::append_varint(Pkt, ArrBody.size());
    Pkt.insert(Pkt.end(), ArrBody.begin(), ArrBody.end());

    FSimdArrayTestMsg Out;
    auto Res = omnibuf::unreal::Unmarshal(Pkt, Out);
    CHECK(!Res.ok());
    CHECK(Out.Sints.Max() == 0);
  }

  // 3. FString TArray (generic fallback path for count > 64) with 100,000-byte invalid body:
  //    capacity must stay capped by kMaxInitialReserve (4096).
  {
    constexpr size_t kClaimed = 100000;
    std::vector<uint8_t> ArrBody;
    ArrBody.reserve(kClaimed + 16);
    ArrBody.push_back(omnibuf::WireString);
    omnibuf::append_varint(ArrBody, kClaimed);
    ArrBody.push_back(0x03u);  // length = 1
    ArrBody.push_back(0xFFu);  // invalid UTF-8 byte -> fails on element 0
    ArrBody.insert(ArrBody.end(), kClaimed, 0x00u);

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 6, omnibuf::WireArray);  // FAllUnrealTypesMsg::Labels
    omnibuf::append_varint(Pkt, ArrBody.size());
    Pkt.insert(Pkt.end(), ArrBody.begin(), ArrBody.end());

    FAllUnrealTypesMsg Out;
    auto Res = omnibuf::unreal::Unmarshal(Pkt, Out);
    CHECK(!Res.ok());
    CHECK(static_cast<size_t>(Out.Labels.Max()) <= omnibuf::kMaxInitialReserve);
  }

  // 4. TMap<FString, uint64> with 100,000-byte invalid body: capacity must stay <= 4096.
  {
    constexpr size_t kClaimed = 100000;
    std::vector<uint8_t> MapBody;
    MapBody.reserve(kClaimed + 16);
    MapBody.push_back(omnibuf::WireString);
    MapBody.push_back(omnibuf::WireUint);
    omnibuf::append_varint(MapBody, kClaimed);
    MapBody.push_back(0x03u);  // key length = 1
    MapBody.push_back(0xFFu);  // invalid UTF-8 -> fails on entry 0
    MapBody.insert(MapBody.end(), kClaimed, 0x00u);

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 7, omnibuf::WireMap);  // FAllUnrealTypesMsg::Metrics
    omnibuf::append_varint(Pkt, MapBody.size());
    Pkt.insert(Pkt.end(), MapBody.begin(), MapBody.end());

    FAllUnrealTypesMsg Out;
    auto Res = omnibuf::unreal::Unmarshal(Pkt, Out);
    CHECK(!Res.ok());
    CHECK(static_cast<size_t>(Out.Metrics.Max()) <= omnibuf::kMaxInitialReserve);
  }

  // 5. Valid large WireUint/WireSint arrays (> kMaxInitialReserve = 4096) decode cleanly via
  // chunks.
  {
    FSimdArrayTestMsg In;
    In.Uints.Reserve(5000);
    In.Sints.Reserve(5000);
    for (uint32 i = 0; i < 5000; ++i) {
      In.Uints.Add(i);
      In.Sints.Add(static_cast<int32>(i) - 2500);
    }
    auto Enc = omnibuf::unreal::Marshal(In);
    CHECK(Enc.ok());

    FSimdArrayTestMsg Out;
    CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
    CHECK(Out.Uints == In.Uints);
    CHECK(Out.Sints == In.Sints);
  }

  // 6. SizeFitsInt32 / SizeAddFitsInt32 boundary checks.
  {
    constexpr size_t kMaxI32 = static_cast<size_t>(std::numeric_limits<int32>::max());
    CHECK(omnibuf::unreal::SizeFitsInt32(kMaxI32));
    CHECK(!omnibuf::unreal::SizeFitsInt32(kMaxI32 + 1u));
    CHECK(omnibuf::unreal::SizeAddFitsInt32(kMaxI32 - 1u, 1u));
    CHECK(!omnibuf::unreal::SizeAddFitsInt32(kMaxI32, 1u));
  }
}

void TestTreeNodeMaxDepthAndNoExponentialBacktracking() {
  // Exact 66-byte depth-32 and 68-byte depth-33 nested TreeNode wire payloads.
  constexpr std::string_view kDepth32Hex =
      "9981997d997999759971996d996999659961995d995999559951994d99499945"
      "9941993d993999359931992d992999259921991d991999159911990d990999052103";
  constexpr std::string_view kDepth33Hex =
      "99859981997d997999759971996d996999659961995d995999559951994d9949"
      "99459941993d993999359931992d992999259921991d991999159911990d990999052103";

  const std::vector<uint8_t> Depth32Bytes = DecodeHexBytes(kDepth32Hex);
  const std::vector<uint8_t> Depth33Bytes = DecodeHexBytes(kDepth33Hex);
  CHECK(Depth32Bytes.size() == 66);
  CHECK(Depth33Bytes.size() == 68);

  // 1. Struct tier: depth 32 unmarshal succeeds, clears stale fields, and verifies leaf Id == 1.
  //    Re-marshaling FDepthTreeNode at depth 32 fails with max_depth (matching omnibuf-go) because
  //    struct encoding writes empty Children/Branches/Labels containers at depth 33, while depth 31
  //    (and container-free FDepthChainNode at depth 32) marshal and round-trip cleanly.
  {
    FDepthTreeNode Node;
    Node.Id = 888;
    Node.Name = FString(TEXT("stale-node"));
    Node.Primary = FDepthTreeNode{.Id = 444};

    auto Dec = omnibuf::unreal::Unmarshal(Depth32Bytes, Node);
    CHECK(Dec.ok());
    CHECK(Node.Id == 0);
    CHECK(Node.Name.IsEmpty());

    const FDepthTreeNode* Cur = &Node;
    for (int d = 0; d < 32; ++d) {
      CHECK(static_cast<bool>(Cur->Primary));
      Cur = Cur->Primary.get();
    }
    CHECK(Cur->Id == 1);
    CHECK(!static_cast<bool>(Cur->Primary));

    auto Enc32Tree = omnibuf::unreal::MarshalToVector(Node);
    CHECK(!Enc32Tree.ok());
    CHECK(Enc32Tree.error().find("max_depth") != std::string::npos);

    // Depth-31 FDepthTreeNode (containers at depth 32) marshals and round-trips cleanly.
    FDepthTreeNode Depth31Tree;
    FDepthTreeNode* T31 = &Depth31Tree;
    for (int d = 0; d < 31; ++d) {
      T31 = &T31->Primary.emplace();
    }
    T31->Id = 7;
    auto Enc31Tree = omnibuf::unreal::MarshalToVector(Depth31Tree);
    CHECK(Enc31Tree.ok());
    FDepthTreeNode Rt31Tree;
    CHECK(omnibuf::unreal::Unmarshal(Enc31Tree.value(), Rt31Tree).ok());
    const FDepthTreeNode* RtCur = &Rt31Tree;
    for (int d = 0; d < 31; ++d) {
      CHECK(static_cast<bool>(RtCur->Primary));
      RtCur = RtCur->Primary.get();
    }
    CHECK(RtCur->Id == 7);
    CHECK(!static_cast<bool>(RtCur->Primary));

    // Container-free chain node at depth 32 round-trips both Unmarshal and Marshal cleanly.
    FDepthChainNode Chain;
    CHECK(omnibuf::unreal::Unmarshal(Depth32Bytes, Chain).ok());
    auto EncChain = omnibuf::unreal::MarshalToVector(Chain);
    CHECK(EncChain.ok());
    FDepthChainNode RtChain;
    CHECK(omnibuf::unreal::Unmarshal(EncChain.value(), RtChain).ok());
    const FDepthChainNode* ChCur = &RtChain;
    for (int d = 0; d < 32; ++d) {
      CHECK(static_cast<bool>(ChCur->Primary));
      ChCur = ChCur->Primary.get();
    }
    CHECK(ChCur->Id == 1);
    CHECK(!static_cast<bool>(ChCur->Primary));
  }

  // 2. Struct tier: depth 33 rejects immediately with max_depth error (no 2^33 backtracking).
  {
    FDepthTreeNode Node;
    Node.Id = 888;
    Node.Name = FString(TEXT("stale-node"));
    Node.Primary = FDepthTreeNode{.Id = 444};

    const auto T0 = std::chrono::steady_clock::now();
    auto Dec = omnibuf::unreal::Unmarshal(Depth33Bytes, Node);
    const auto ElapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - T0)
            .count();
    CHECK(!Dec.ok());
    CHECK(Dec.error().find("max_depth") != std::string::npos);
    CHECK(ElapsedMs < 100);
  }

  // 3. Struct tier marshal: depth 33 tree is also rejected with max_depth error.
  {
    FDepthTreeNode Root;
    FDepthTreeNode* Cur = &Root;
    for (int d = 0; d < 33; ++d) {
      Cur = &Cur->Primary.emplace();
    }
    Cur->Id = 1;
    auto Enc = omnibuf::unreal::MarshalToVector(Root);
    CHECK(!Enc.ok());
    CHECK(Enc.error().find("max_depth") != std::string::npos);
  }

  // 4. Blind tier + Blueprint / SaveGame plugin tier: depth 32 accepted, depth 33 rejected.
  {
    CHECK(omnibuf::decode_blind(Depth32Bytes).ok());
    auto Blind33 = omnibuf::decode_blind(Depth33Bytes);
    CHECK(!Blind33.ok());
    CHECK(Blind33.error().find("max_depth") != std::string::npos);

    const TArray<uint8> Ue32 = omnibuf::unreal::ToByteArray(Depth32Bytes);
    const TArray<uint8> Ue33 = omnibuf::unreal::ToByteArray(Depth33Bytes);
    FString Json32;
    FString Err;
    CHECK(UOmniBufBlueprintLibrary::ValidateOmniBufPacket(Ue32, Err));
    CHECK(UOmniBufBlueprintLibrary::DecodeBlindToJson(Ue32, Json32, Err));
    CHECK(!Json32.IsEmpty());

    TArray<uint8> ReEncoded32;
    CHECK(UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(Json32, ReEncoded32, Err, false));
    CHECK(UOmniBufBlueprintLibrary::ValidateOmniBufPacket(ReEncoded32, Err));

    FString Json33;
    CHECK(!UOmniBufBlueprintLibrary::ValidateOmniBufPacket(Ue33, Err));
    CHECK(!Err.IsEmpty());
    CHECK(!UOmniBufBlueprintLibrary::DecodeBlindToJson(Ue33, Json33, Err));
    CHECK(!Err.IsEmpty());

    // Depth-33 JSON input must also be rejected by StrictJsonParser.
    std::string DeepJson = "{\"id\":1}";
    for (int d = 0; d < 33; ++d) {
      DeepJson = "{\"p\":" + DeepJson + "}";
    }
    auto DeepFStr = omnibuf::unreal::FromUtf8(DeepJson);
    CHECK(DeepFStr.ok());
    TArray<uint8> BadJsonPkt;
    CHECK(!UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(DeepFStr.value(), BadJsonPkt, Err, false));
    CHECK(!Err.IsEmpty());

    // SaveGame opaque validator enforces the same MaxDepth=32 boundary.
    CHECK(omnibuf::unreal::FOmniBufSaveHelper::ReadHeaderMetadataOpaque(Depth32Bytes).ok());
    CHECK(!omnibuf::unreal::FOmniBufSaveHelper::ReadHeaderMetadataOpaque(Depth33Bytes).ok());
  }

  // 5. Non-canonical valid depth-32 tree with out-of-order fields [Primary (4), Id (1)] at EVERY
  //    level must decode in linear time without canonical-to-slow backtracking blowup.
  {
    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 1, omnibuf::WireUint);
    omnibuf::append_varint(Pkt, 33);
    for (int d = 31; d >= 0; --d) {
      std::vector<uint8_t> Wrapped;
      omnibuf::append_tag(Wrapped, 4, omnibuf::WireSubMsg);
      omnibuf::append_varint(Wrapped, Pkt.size());
      Wrapped.insert(Wrapped.end(), Pkt.begin(), Pkt.end());
      omnibuf::append_tag(Wrapped, 1, omnibuf::WireUint);
      omnibuf::append_varint(Wrapped, static_cast<uint64_t>(d + 1));
      Pkt = std::move(Wrapped);
    }

    FDepthTreeNode Out;
    Out.Id = 9999;
    Out.Name = FString(TEXT("stale"));
    Out.Primary = FDepthTreeNode{.Id = 7777};

    const auto T0 = std::chrono::steady_clock::now();
    auto Dec = omnibuf::unreal::Unmarshal(Pkt, Out);
    const auto ElapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - T0)
            .count();
    CHECK(Dec.ok());
    CHECK(ElapsedMs < 100);
    CHECK(Out.Name.IsEmpty());

    const FDepthTreeNode* Cur = &Out;
    for (int d = 0; d < 32; ++d) {
      CHECK(Cur->Id == static_cast<uint32>(d + 1));
      CHECK(static_cast<bool>(Cur->Primary));
      Cur = Cur->Primary.get();
    }
    CHECK(Cur->Id == 33);
    CHECK(!static_cast<bool>(Cur->Primary));
  }

  // 6. Duplicate submessage fields across canonical->slow resumption preserve merge semantics
  //    and clear stale fields from the pre-populated destination struct.
  {
    std::vector<uint8_t> SubA;
    omnibuf::append_tag(SubA, 2, omnibuf::WireString);
    omnibuf::append_varint(SubA, 5);
    SubA.insert(SubA.end(), {'a', 'l', 'p', 'h', 'a'});

    std::vector<uint8_t> SubB;
    omnibuf::append_tag(SubB, 3, omnibuf::WireSint);
    omnibuf::append_varint(SubB, omnibuf::encode_zigzag(-42));

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 4, omnibuf::WireSubMsg);
    omnibuf::append_varint(Pkt, SubA.size());
    Pkt.insert(Pkt.end(), SubA.begin(), SubA.end());
    omnibuf::append_tag(Pkt, 4, omnibuf::WireSubMsg);
    omnibuf::append_varint(Pkt, SubB.size());
    Pkt.insert(Pkt.end(), SubB.begin(), SubB.end());

    FDepthTreeNode Out;
    Out.Id = 999;
    Out.Primary = FDepthTreeNode{.Id = 444, .Weight = 123};
    CHECK(omnibuf::unreal::Unmarshal(Pkt, Out).ok());
    CHECK(Out.Id == 0);
    CHECK(static_cast<bool>(Out.Primary));
    CHECK(Out.Primary->Id == 0);
    CHECK(Out.Primary->Name == FString(TEXT("alpha")));
    CHECK(Out.Primary->Weight == -42);
  }
}

void TestModuleLifecycle() {
  FOmniBufModule Module;
  Module.StartupModule();
  Module.ShutdownModule();
}

}  // namespace

int main() {
  RUN_TEST(TestAllUnrealTypesRoundTrip);
  RUN_TEST(TestDirectMathStructsWithCoreMarshal);
  RUN_TEST(TestFNameNoneAndOptionalUnset);
  RUN_TEST(TestUtf16SurrogatesAndUtf8MapSorting);
  RUN_TEST(TestSaveGameModesAndOpaqueSplicing);
  RUN_TEST(TestBlueprintLibraryFunctions);
  RUN_TEST(TestSimdUtf16AsciiBoundaries);
  RUN_TEST(TestSimdBulkArraysAndCanonicalFallback);
  RUN_TEST(TestBoundedReserveOnLargeInvalidContainers);
  RUN_TEST(TestTreeNodeMaxDepthAndNoExponentialBacktracking);
  RUN_TEST(TestModuleLifecycle);

  std::printf("\nRan %d tests: %d passed, %d failed\n", g_tests_run, g_tests_run - g_tests_failed,
              g_tests_failed);
  return (g_tests_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
