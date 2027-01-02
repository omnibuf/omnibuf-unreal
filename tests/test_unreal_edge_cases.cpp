// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "OmniBufBlueprintLibrary.h"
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

struct FFixedWireMsg {
  uint32 Fixed32Val = 0;
  uint64 Fixed64Val = 0;
  int32 Sfixed32Val = 0;
  int64 Sfixed64Val = 0;
  float Float32Val = 0.0f;
  double Float64Val = 0.0;
  bool FlagTrue = false;
  bool FlagFalse = false;
};

struct FUniqueAndNestedMsg {
  TUniquePtr<FVector> UniquePos{};
  TUniquePtr<FTransform> UniqueTransform{};
  TArray<TUniquePtr<FVector>> UniqueList{};
  TArray<FTransform> Transforms{};
  TArray<FColor> Colors{};
  TArray<TArray<int32>> Matrix{};
  TMap<int32, FString> IntToStr{};
  TMap<FString, FVector> StrToVec{};
};

struct FLargePayloadMsg {
  FString BigText{};
  TArray<uint8> BigBlob{};
};

}  // namespace

template <>
struct omnibuf::StructTraits<FFixedWireMsg> {
  static constexpr std::string_view type_name = "test.FixedWireMsg";
  static constexpr auto fields() {
    using T = FFixedWireMsg;
    return std::make_tuple(
        omnibuf::field<1, &T::Fixed32Val, omnibuf::WireOverride::Fixed32>("fixed32_val"),
        omnibuf::field<2, &T::Fixed64Val, omnibuf::WireOverride::Fixed64>("fixed64_val"),
        omnibuf::field<3, &T::Sfixed32Val, omnibuf::WireOverride::Sfixed32>("sfixed32_val"),
        omnibuf::field<4, &T::Sfixed64Val, omnibuf::WireOverride::Sfixed64>("sfixed64_val"),
        omnibuf::field<5, &T::Float32Val>("float32_val"),
        omnibuf::field<6, &T::Float64Val>("float64_val"),
        omnibuf::field<7, &T::FlagTrue>("flag_true"),
        omnibuf::field<8, &T::FlagFalse>("flag_false"));
  }
};

template <>
struct omnibuf::StructTraits<FUniqueAndNestedMsg> {
  static constexpr std::string_view type_name = "test.UniqueAndNestedMsg";
  static constexpr auto fields() {
    using T = FUniqueAndNestedMsg;
    return std::make_tuple(omnibuf::field<1, &T::UniquePos>("unique_pos"),
                           omnibuf::field<2, &T::UniqueTransform>("unique_transform"),
                           omnibuf::field<3, &T::UniqueList>("unique_list"),
                           omnibuf::field<4, &T::Transforms>("transforms"),
                           omnibuf::field<5, &T::Colors>("colors"),
                           omnibuf::field<6, &T::Matrix, omnibuf::WireOverride::Sint>("matrix"),
                           omnibuf::field<7, &T::IntToStr>("int_to_str"),
                           omnibuf::field<8, &T::StrToVec>("str_to_vec"));
  }
};

template <>
struct omnibuf::StructTraits<FLargePayloadMsg> {
  static constexpr std::string_view type_name = "test.LargePayloadMsg";
  static constexpr auto fields() {
    using T = FLargePayloadMsg;
    return std::make_tuple(omnibuf::field<1, &T::BigText>("big_text"),
                           omnibuf::field<2, &T::BigBlob>("big_blob"));
  }
};

namespace {

void TestUniquePtrAndNestedContainers() {
  FUniqueAndNestedMsg In;
  In.UniquePos = MakeUnique<FVector>(1.5, -2.5, 3.5);
  In.UniqueTransform = MakeUnique<FTransform>(FQuat(0.0, 0.0, 0.0, 1.0), FVector(10.0, 20.0, 30.0),
                                              FVector(2.0, 3.0, 4.0));
  In.UniqueList.Add(MakeUnique<FVector>(4.0, 5.0, 6.0));
  In.UniqueList.Add(MakeUnique<FVector>(-7.0, 8.0, -9.0));
  In.Transforms.Add(
      FTransform(FQuat(0.1, 0.2, 0.3, 0.9), FVector(1.0, 2.0, 3.0), FVector(1.0, 1.0, 1.0)));
  In.Colors.Add(FColor(10, 20, 30, 255));
  In.Colors.Add(FColor(200, 150, 100, 50));
  In.Matrix.Add(TArray<int32>{-10, 0, 10});
  In.Matrix.Add(TArray<int32>{42, -99});
  In.IntToStr.Add(-5, FString(TEXT("neg_five")));
  In.IntToStr.Add(0, FString(TEXT("zero")));
  In.IntToStr.Add(42, FString(TEXT("forty_two")));
  In.StrToVec.Add(FString(TEXT("origin")), FVector(0.0, 0.0, 0.0));
  In.StrToVec.Add(FString(TEXT("target")), FVector(100.0, -50.0, 25.0));

  auto Enc = omnibuf::unreal::Marshal(In, {.deterministic = true, .self_describing = true});
  CHECK(Enc.ok());

  FUniqueAndNestedMsg Out;
  Out.UniquePos = MakeUnique<FVector>(999.0, 999.0, 999.0);
  CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
  CHECK(Out.UniquePos.IsValid() && *Out.UniquePos == *In.UniquePos);
  CHECK(Out.UniqueTransform.IsValid() && *Out.UniqueTransform == *In.UniqueTransform);
  CHECK(Out.UniqueList.Num() == 2);
  CHECK(Out.UniqueList[0].IsValid() && *Out.UniqueList[0] == FVector(4.0, 5.0, 6.0));
  CHECK(Out.UniqueList[1].IsValid() && *Out.UniqueList[1] == FVector(-7.0, 8.0, -9.0));
  CHECK(Out.Transforms == In.Transforms);
  CHECK(Out.Colors == In.Colors);
  CHECK(Out.Matrix == In.Matrix);
  CHECK(Out.IntToStr.Num() == 3);
  CHECK(*Out.IntToStr.Find(-5) == FString(TEXT("neg_five")));
  CHECK(*Out.IntToStr.Find(0) == FString(TEXT("zero")));
  CHECK(*Out.IntToStr.Find(42) == FString(TEXT("forty_two")));
  CHECK(Out.StrToVec.Num() == 2);
  CHECK(*Out.StrToVec.Find(FString(TEXT("target"))) == FVector(100.0, -50.0, 25.0));

  // Unset TUniquePtr clears stale destination pointer on Unmarshal.
  FUniqueAndNestedMsg EmptyIn;
  auto EmptyEnc = omnibuf::unreal::Marshal(EmptyIn);
  CHECK(EmptyEnc.ok());
  CHECK(omnibuf::unreal::Unmarshal(EmptyEnc.value(), Out).ok());
  CHECK(!Out.UniquePos.IsValid());
  CHECK(!Out.UniqueTransform.IsValid());
  CHECK(Out.UniqueList.IsEmpty());
  CHECK(Out.Matrix.IsEmpty());
  CHECK(Out.IntToStr.IsEmpty());
  CHECK(Out.StrToVec.IsEmpty());
}

void TestUtf16WideningAndInvalidUtf8EdgeCases() {
  // Exact UTF-8 codepoint boundaries:
  // U+007F (1B), U+0080 (2B), U+07FF (2B), U+0800 (3B), U+FFFF (3B), U+10000 (4B), U+10FFFF (4B).
  const std::string BoundaryUtf8 = std::string("\x7F") + "\xC2\x80" + "\xDF\xBF" + "\xE0\xA0\x80" +
                                   "\xEF\xBF\xBF" + "\xF0\x90\x80\x80" + "\xF4\x8F\xBF\xBF";
  auto FStrRes = omnibuf::unreal::FromUtf8(BoundaryUtf8);
  CHECK(FStrRes.ok());
  auto RoundTripUtf8 = omnibuf::unreal::ToUtf8(FStrRes.value());
  CHECK(RoundTripUtf8.ok());
  CHECK(RoundTripUtf8.value() == BoundaryUtf8);

  // Empty string round-trip.
  auto EmptyRes = omnibuf::unreal::FromUtf8("");
  CHECK(EmptyRes.ok() && EmptyRes.value().IsEmpty());
  auto EmptyBack = omnibuf::unreal::ToUtf8(EmptyRes.value());
  CHECK(EmptyBack.ok() && EmptyBack.value().empty());

  // Invalid UTF-8 sequences rejected by FromUtf8.
  const std::string_view BadUtf8Cases[] = {
      std::string_view("\x80", 1),              // lone continuation
      std::string_view("\xC0\xAF", 2),          // overlong 2-byte
      std::string_view("\xE0\x80\xAF", 3),      // overlong 3-byte
      std::string_view("\xED\xA0\x80", 3),      // high surrogate
      std::string_view("\xED\xBF\xBF", 3),      // low surrogate
      std::string_view("\xF4\x90\x80\x80", 4),  // above U+10FFFF
      std::string_view("\xC2", 1),              // truncated 2-byte
      std::string_view("\xE2\x82", 2),          // truncated 3-byte
      std::string_view("\xF0\x9F\x9A", 3),      // truncated 4-byte
  };
  for (std::string_view Bad : BadUtf8Cases) {
    CHECK(!omnibuf::unreal::FromUtf8(Bad).ok());
  }

  // Invalid UTF-16 sequences rejected by ToUtf8.
  {
    // High surrogate at end of string.
    const FString LoneHighEnd(std::u16string{static_cast<char16_t>(0xD83Du)});
    CHECK(!omnibuf::unreal::ToUtf8(LoneHighEnd).ok());

    // High surrogate followed by ASCII instead of low surrogate.
    const FString HighFollowedByAscii(
        std::u16string{static_cast<char16_t>(0xD83Du), static_cast<char16_t>('A')});
    CHECK(!omnibuf::unreal::ToUtf8(HighFollowedByAscii).ok());

    // Lone low surrogate.
    const FString LoneLow(std::u16string{static_cast<char16_t>(0xDC00u)});
    CHECK(!omnibuf::unreal::ToUtf8(LoneLow).ok());
  }
}

void TestOpaqueReadersAndFixedWireTypes() {
  FFixedWireMsg In;
  In.Fixed32Val = 0xCAFEBABEu;
  In.Fixed64Val = 0x0123456789ABCDEFull;
  In.Sfixed32Val = -123456789;
  In.Sfixed64Val = -9876543210123456LL;
  In.Float32Val = -3.25f;
  In.Float64Val = 123456.7890123;
  In.FlagTrue = true;
  In.FlagFalse = false;

  auto Enc = omnibuf::unreal::Marshal(In, {.deterministic = true});
  CHECK(Enc.ok());

  FFixedWireMsg Out;
  CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
  CHECK(Out.Fixed32Val == In.Fixed32Val);
  CHECK(Out.Fixed64Val == In.Fixed64Val);
  CHECK(Out.Sfixed32Val == In.Sfixed32Val);
  CHECK(Out.Sfixed64Val == In.Sfixed64Val);
  CHECK(Out.Float32Val == In.Float32Val);
  CHECK(Out.Float64Val == In.Float64Val);
  CHECK(Out.FlagTrue == true);
  CHECK(Out.FlagFalse == false);

  // Exercise core omnibuf opaque readers directly against the encoded bytes.
  const auto Span = omnibuf::unreal::ToSpan(Enc.value());
  {
    const auto [V, Ok] = omnibuf::read_fixed32(Span, 1);
    CHECK(Ok && V == In.Fixed32Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_fixed64(Span, 2);
    CHECK(Ok && V == In.Fixed64Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_sfixed32(Span, 3);
    CHECK(Ok && V == In.Sfixed32Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_sfixed64(Span, 4);
    CHECK(Ok && V == In.Sfixed64Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_float32(Span, 5);
    CHECK(Ok && V == In.Float32Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_float64(Span, 6);
    CHECK(Ok && V == In.Float64Val);
  }
  {
    const auto [V, Ok] = omnibuf::read_bool(Span, 7);
    CHECK(Ok && V == true);
  }
  {
    const auto [V, Ok] = omnibuf::read_bool(Span, 8);
    CHECK(Ok && V == false);
  }
  // Missing field and wrong wire type return Ok == false.
  CHECK(!omnibuf::read_uint(Span, 99).second);
  CHECK(!omnibuf::read_string_view(Span, 1).second);
  CHECK(!omnibuf::read_fixed64(Span, 1).second);
}

void TestMalformedWirePathsAndUnknownFields() {
  // 1. Truncated fixed32 / fixed64 / string / bytes.
  {
    std::vector<uint8_t> TruncFixed32;
    omnibuf::append_tag(TruncFixed32, 1, omnibuf::WireFixed32);
    TruncFixed32.push_back(0xAA);
    TruncFixed32.push_back(0xBB);
    FFixedWireMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(TruncFixed32, Out).ok());
  }
  {
    std::vector<uint8_t> TruncFixed64;
    omnibuf::append_tag(TruncFixed64, 2, omnibuf::WireFixed64);
    TruncFixed64.insert(TruncFixed64.end(), {1, 2, 3, 4});
    FFixedWireMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(TruncFixed64, Out).ok());
  }
  {
    std::vector<uint8_t> TruncString;
    omnibuf::append_tag(TruncString, 1, omnibuf::WireString);
    omnibuf::append_varint(TruncString, 10);
    TruncString.insert(TruncString.end(), {'a', 'b', 'c'});
    FLargePayloadMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(TruncString, Out).ok());
  }

  // 2. Wire type mismatch on a known field skips the field cleanly (schema evolution semantics).
  {
    std::vector<uint8_t> WrongWt;
    omnibuf::append_tag(WrongWt, 1, omnibuf::WireUint);
    omnibuf::append_varint(WrongWt, 42);
    FLargePayloadMsg Out;
    Out.BigText = FString(TEXT("stale"));
    CHECK(omnibuf::unreal::Unmarshal(WrongWt, Out).ok());
    CHECK(Out.BigText.IsEmpty());
  }
  {
    std::vector<uint8_t> WrongWt;
    omnibuf::append_tag(WrongWt, 1, omnibuf::WireString);
    omnibuf::append_varint(WrongWt, 2);
    WrongWt.insert(WrongWt.end(), {'h', 'i'});
    FFixedWireMsg Out;
    Out.Fixed32Val = 777;
    CHECK(omnibuf::unreal::Unmarshal(WrongWt, Out).ok());
    CHECK(Out.Fixed32Val == 0);
  }

  // 2b. Reserved wire type (0x0E / 0x0F) and reserved varint marker (0x08) are rejected.
  {
    std::vector<uint8_t> ReservedWt{static_cast<uint8_t>((1u << 4) | 0x0Fu)};
    FFixedWireMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(ReservedWt, Out).ok());
  }
  {
    std::vector<uint8_t> BadVarint{static_cast<uint8_t>((1u << 4) | omnibuf::WireString), 0x08u};
    FLargePayloadMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(BadVarint, Out).ok());
  }

  // 3. Invalid UTF-8 inside WireString rejected on Unmarshal.
  {
    std::vector<uint8_t> BadStrPkt;
    omnibuf::append_tag(BadStrPkt, 1, omnibuf::WireString);
    omnibuf::append_varint(BadStrPkt, 2);
    BadStrPkt.push_back(0xC0);
    BadStrPkt.push_back(0xAF);
    FLargePayloadMsg Out;
    CHECK(!omnibuf::unreal::Unmarshal(BadStrPkt, Out).ok());
  }

  // 4. Unknown fields (scalar, string, submsg) are skipped cleanly while known fields decode.
  {
    std::vector<uint8_t> Sub;
    omnibuf::append_tag(Sub, 1, omnibuf::WireBoolTrue);
    omnibuf::append_tag(Sub, 2, omnibuf::WireBoolFalse);

    std::vector<uint8_t> Pkt;
    omnibuf::append_tag(Pkt, 50, omnibuf::WireUint);
    omnibuf::append_varint(Pkt, 12345);
    omnibuf::append_tag(Pkt, 1, omnibuf::WireString);
    omnibuf::append_varint(Pkt, 5);
    Pkt.insert(Pkt.end(), {'h', 'e', 'l', 'l', 'o'});
    omnibuf::append_tag(Pkt, 51, omnibuf::WireSubMsg);
    omnibuf::append_varint(Pkt, Sub.size());
    Pkt.insert(Pkt.end(), Sub.begin(), Sub.end());

    FLargePayloadMsg Out;
    CHECK(omnibuf::unreal::Unmarshal(Pkt, Out).ok());
    CHECK(Out.BigText == FString(TEXT("hello")));
  }

  // 5. Large container > 16 KiB exercises 2B -> 4B container length backpatch path.
  {
    FLargePayloadMsg In;
    In.BigText = omnibuf::unreal::FromUtf8(std::string(20000, 'K')).value();
    In.BigBlob.SetNumUninitialized(20000);
    for (int32 i = 0; i < 20000; ++i) {
      In.BigBlob[i] = static_cast<uint8>(i & 0xFF);
    }
    auto Enc = omnibuf::unreal::Marshal(In);
    CHECK(Enc.ok());
    FLargePayloadMsg Out;
    CHECK(omnibuf::unreal::Unmarshal(Enc.value(), Out).ok());
    CHECK(Out.BigText == In.BigText);
    CHECK(Out.BigBlob == In.BigBlob);
  }
}

void TestSaveGameEdgeCases() {
  FOmniBufSaveHeader Header;
  Header.SchemaVersion = 1;
  Header.SlotName = FString(TEXT("Autosave"));
  Header.SavedUnixSeconds = -100;
  Header.BuildTag = FString(TEXT("v1.0"));
  Header.PlaytimeSeconds = 42;

  FVector State(1.0, 2.0, 3.0);
  UOmniBufSaveGame Save;
  CHECK(Save.SaveStruct(State, Header, EOmniBufSaveMode::Auto).ok());
  CHECK(Save.GetByteSize() > 0);

  // LoadStruct with OutHeader == nullptr.
  FVector Loaded;
  CHECK(Save.LoadStruct(Loaded).ok());
  CHECK(Loaded == State);

  // Empty patch (DirtyMask == 0) returns identical valid packet.
  FOmniBufSaveMetadataPatch EmptyPatch;
  auto NoOpRes =
      omnibuf::unreal::FOmniBufSaveHelper::SpliceHeaderMetadataOpaque(Save.OmniBufData, EmptyPatch);
  CHECK(NoOpRes.ok());
  CHECK(NoOpRes.value() == Save.OmniBufData);

  // Patch all 5 header fields including SchemaVersion and BuildTag.
  FOmniBufSaveMetadataPatch FullPatch;
  FullPatch.SchemaVersion = 9;
  FullPatch.SlotName = FString(TEXT("ManualSlot"));
  FullPatch.SavedUnixSeconds = -5000;
  FullPatch.BuildTag = FString(TEXT("v2.0-rc1"));
  FullPatch.PlaytimeSeconds = 99999;
  CHECK(Save.PatchMetadataOpaque(FullPatch).ok());

  auto Meta = Save.ReadMetadataOpaque();
  CHECK(Meta.ok());
  CHECK(Meta.value().SchemaVersion == 9);
  CHECK(Meta.value().SlotName == FString(TEXT("ManualSlot")));
  CHECK(Meta.value().SavedUnixSeconds == -5000);
  CHECK(Meta.value().BuildTag == FString(TEXT("v2.0-rc1")));
  CHECK(Meta.value().PlaytimeSeconds == 99999);

  // Invalid UTF-16 surrogate in patch SlotName or BuildTag fails cleanly.
  FOmniBufSaveMetadataPatch BadSlotPatch;
  BadSlotPatch.SlotName = FString(std::u16string{static_cast<char16_t>(0xD800u)});
  CHECK(!Save.PatchMetadataOpaque(BadSlotPatch).ok());

  FOmniBufSaveMetadataPatch BadBuildPatch;
  BadBuildPatch.BuildTag = FString(std::u16string{static_cast<char16_t>(0xDC00u)});
  CHECK(!Save.PatchMetadataOpaque(BadBuildPatch).ok());

  // Corrupt SaveGame data fails ReadMetadataOpaque, PatchMetadataOpaque, and InspectAsJson.
  UOmniBufSaveGame CorruptSave;
  CorruptSave.OmniBufData = TArray<uint8>{0x00, 0xFF, 0xAA};
  CHECK(!CorruptSave.ReadMetadataOpaque().ok());
  CHECK(!CorruptSave.PatchMetadataOpaque(EmptyPatch).ok());
  CHECK(!CorruptSave.PatchMetadataOpaque(FullPatch).ok());
  FString OutJson;
  FString OutErr;
  CHECK(!CorruptSave.InspectAsJson(OutJson, OutErr));
  CHECK(!OutErr.IsEmpty());
}

void TestBlueprintJsonParserEdgeCases() {
  TArray<uint8> Packet;
  FString JsonOut;
  FString Err;

  // Escapes, surrogate pairs, empty array, nested arrays, mixed numeric promotion, null field skip.
  const FString RichJson(
      TEXT("{\"esc\":\"a\\nb\\tc\\\"d\\\\e\\/f\\bg\\fh\\ri\\u0041\\uD83D\\uDE80\","
           "\"empty_arr\":[],"
           "\"nested_arr\":[[1,2],[3,4]],"
           "\"mixed_int\":[1,-2,3],"
           "\"mixed_float\":[1,-2,3.5],"
           "\"neg_zero\":-0,"
           "\"sci\":1.5e2,"
           "\"ignored\":null}"));
  CHECK(UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(RichJson, Packet, Err, true));
  CHECK(Err.IsEmpty());
  CHECK(UOmniBufBlueprintLibrary::ValidateOmniBufPacket(Packet, Err));
  CHECK(UOmniBufBlueprintLibrary::DecodeBlindToJson(Packet, JsonOut, Err));
  auto Utf8Out = omnibuf::unreal::ToUtf8(JsonOut);
  CHECK(Utf8Out.ok());
  CHECK(Utf8Out.value().find("\"ignored\"") == std::string::npos);
  CHECK(Utf8Out.value().find("\"empty_arr\":[]") != std::string::npos);
  CHECK(Utf8Out.value().find("\"mixed_int\":[1,-2,3]") != std::string::npos);
  CHECK(Utf8Out.value().find("\"mixed_float\":[1,-2,3.5]") != std::string::npos);

  // Invalid JSON inputs must all fail with non-empty OutError.
  const char* InvalidJsonInputs[] = {
      "",
      "{\"a\":1} trailing",
      "{\"a\":01}",
      "{\"a\":1.}",
      "{\"a\":1e}",
      "{\"a\":1e500}",
      "{\"a\":\"unterminated}",
      "{\"a\":\"\\x\"}",
      "{\"a\":\"\\u123G\"}",
      "{\"a\":\"\\uD800\"}",
      "{\"a\":\"\\uDC00\"}",
      "{\"a\":[null]}",
      "{\"a\":[18446744073709551615,-1]}",
      "{\"a\":tru}",
      "{123:1}",
      "{\"a\" 1}",
  };
  for (const char* Bad : InvalidJsonInputs) {
    auto FStr = omnibuf::unreal::FromUtf8(Bad);
    CHECK(FStr.ok());
    CHECK(!UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(FStr.value(), Packet, Err, false));
    CHECK(!Err.IsEmpty());
  }

  // Invalid UTF-16 in JsonText rejected before JSON parsing.
  const FString BadU16Json(std::u16string{u'{', static_cast<char16_t>(0xD800u), u'}'});
  CHECK(!UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(BadU16Json, Packet, Err, false));
  CHECK(!Err.IsEmpty());

  // Corrupt packet fails DecodeBlindToJson and InspectFieldNames.
  TArray<uint8> Corrupt{0x00, 0xFF, 0xAA};
  CHECK(!UOmniBufBlueprintLibrary::DecodeBlindToJson(Corrupt, JsonOut, Err));
  CHECK(!Err.IsEmpty());
  TMap<int32, FString> FieldNames;
  FString TypeName;
  CHECK(!UOmniBufBlueprintLibrary::InspectFieldNames(Corrupt, FieldNames, TypeName, Err));
  CHECK(!Err.IsEmpty());
}

}  // namespace

int main() {
  RUN_TEST(TestUniquePtrAndNestedContainers);
  RUN_TEST(TestUtf16WideningAndInvalidUtf8EdgeCases);
  RUN_TEST(TestOpaqueReadersAndFixedWireTypes);
  RUN_TEST(TestMalformedWirePathsAndUnknownFields);
  RUN_TEST(TestSaveGameEdgeCases);
  RUN_TEST(TestBlueprintJsonParserEdgeCases);

  std::printf("\nRan %d tests: %d passed, %d failed\n", g_tests_run, g_tests_run - g_tests_failed,
              g_tests_failed);
  return (g_tests_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
