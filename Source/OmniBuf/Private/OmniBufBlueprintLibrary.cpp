// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#include "OmniBufBlueprintLibrary.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace omnibuf::unreal {

namespace {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
  using Variant = std::variant<std::monostate, bool, uint64_t, int64_t, double, std::string,
                               JsonArray, JsonObject>;
  Variant Data{};

  JsonValue() = default;
  template <typename T>
    requires(!std::same_as<std::remove_cvref_t<T>, JsonValue>)
  explicit JsonValue(T&& Val) : Data(std::forward<T>(Val)) {}
};

class StrictJsonParser {
 public:
  explicit StrictJsonParser(std::string_view Src) noexcept : Src_(Src) {}

  [[nodiscard]] Result<JsonValue> ParseRootObject() {
    if (!omnibuf::is_valid_utf8(Src_)) {
      return Error{"omnibuf: JSON input contains invalid UTF-8"};
    }
    SkipWs();
    if (Pos_ >= Src_.size() || Src_[Pos_] != '{') {
      return Error{"omnibuf: top-level JSON value must be an object"};
    }
    auto ObjRes = ParseObject(0);
    if (!ObjRes) {
      return Error{ObjRes.error()};
    }
    SkipWs();
    if (Pos_ != Src_.size()) {
      return Error{"omnibuf: trailing characters after JSON object"};
    }
    return JsonValue(std::move(ObjRes.value()));
  }

 private:
  void SkipWs() noexcept {
    while (Pos_ < Src_.size()) {
      const char C = Src_[Pos_];
      if (C == ' ' || C == '\t' || C == '\n' || C == '\r') {
        ++Pos_;
      } else {
        break;
      }
    }
  }

  static void AppendUtf8CodePoint(std::string& Out, uint32_t Cp) {
    if (Cp < 0x80u) {
      Out.push_back(static_cast<char>(Cp));
    } else if (Cp < 0x800u) {
      Out.push_back(static_cast<char>(0xC0u | (Cp >> 6)));
      Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
    } else if (Cp < 0x10000u) {
      Out.push_back(static_cast<char>(0xE0u | (Cp >> 12)));
      Out.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
      Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
    } else {
      Out.push_back(static_cast<char>(0xF0u | (Cp >> 18)));
      Out.push_back(static_cast<char>(0x80u | ((Cp >> 12) & 0x3Fu)));
      Out.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
      Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
    }
  }

  [[nodiscard]] bool ParseHex4(uint16_t& Out) noexcept {
    if (Pos_ + 4 > Src_.size()) {
      return false;
    }
    uint16_t Val = 0;
    for (int i = 0; i < 4; ++i) {
      const char C = Src_[Pos_++];
      uint16_t Digit = 0;
      if (C >= '0' && C <= '9') {
        Digit = static_cast<uint16_t>(C - '0');
      } else if (C >= 'a' && C <= 'f') {
        Digit = static_cast<uint16_t>(C - 'a' + 10);
      } else if (C >= 'A' && C <= 'F') {
        Digit = static_cast<uint16_t>(C - 'A' + 10);
      } else {
        return false;
      }
      Val = static_cast<uint16_t>((Val << 4) | Digit);
    }
    Out = Val;
    return true;
  }

  [[nodiscard]] Result<std::string> ParseString() {
    SkipWs();
    if (Pos_ >= Src_.size() || Src_[Pos_] != '"') {
      return Error{"omnibuf: expected JSON string"};
    }
    ++Pos_;
    std::string Out;
    while (Pos_ < Src_.size()) {
      const unsigned char C = static_cast<unsigned char>(Src_[Pos_++]);
      if (C == '"') {
        return Out;
      }
      if (C < 0x20u) {
        return Error{"omnibuf: unescaped control character in JSON string"};
      }
      if (C != '\\') {
        Out.push_back(static_cast<char>(C));
        continue;
      }
      if (Pos_ >= Src_.size()) {
        return Error{"omnibuf: truncated escape sequence in JSON string"};
      }
      const char Esc = Src_[Pos_++];
      switch (Esc) {
        case '"':
          Out.push_back('"');
          break;
        case '\\':
          Out.push_back('\\');
          break;
        case '/':
          Out.push_back('/');
          break;
        case 'b':
          Out.push_back('\b');
          break;
        case 'f':
          Out.push_back('\f');
          break;
        case 'n':
          Out.push_back('\n');
          break;
        case 'r':
          Out.push_back('\r');
          break;
        case 't':
          Out.push_back('\t');
          break;
        case 'u': {
          uint16_t Cu = 0;
          if (!ParseHex4(Cu)) {
            return Error{"omnibuf: invalid \\uXXXX escape in JSON string"};
          }
          if (Cu >= 0xD800u && Cu <= 0xDBFFu) {
            if (Pos_ + 2 > Src_.size() || Src_[Pos_] != '\\' || Src_[Pos_ + 1] != 'u') {
              return Error{"omnibuf: unpaired high surrogate in JSON string"};
            }
            Pos_ += 2;
            uint16_t Low = 0;
            if (!ParseHex4(Low) || Low < 0xDC00u || Low > 0xDFFFu) {
              return Error{"omnibuf: invalid low surrogate in JSON string"};
            }
            const uint32_t Cp =
                0x10000u + ((static_cast<uint32_t>(Cu - 0xD800u) << 10) | (Low - 0xDC00u));
            AppendUtf8CodePoint(Out, Cp);
          } else if (Cu >= 0xDC00u && Cu <= 0xDFFFu) {
            return Error{"omnibuf: unexpected lone low surrogate in JSON string"};
          } else {
            AppendUtf8CodePoint(Out, Cu);
          }
          break;
        }
        default:
          return Error{"omnibuf: invalid escape character in JSON string"};
      }
    }
    return Error{"omnibuf: unterminated JSON string"};
  }

  [[nodiscard]] Result<JsonValue> ParseNumber() {
    SkipWs();
    const size_t Start = Pos_;
    bool IsNeg = false;
    bool IsFloat = false;

    if (Pos_ < Src_.size() && Src_[Pos_] == '-') {
      IsNeg = true;
      ++Pos_;
    }
    if (Pos_ >= Src_.size()) {
      return Error{"omnibuf: truncated JSON number"};
    }
    if (Src_[Pos_] == '0') {
      ++Pos_;
      if (Pos_ < Src_.size() && Src_[Pos_] >= '0' && Src_[Pos_] <= '9') {
        return Error{"omnibuf: leading zero in JSON number"};
      }
    } else if (Src_[Pos_] >= '1' && Src_[Pos_] <= '9') {
      while (Pos_ < Src_.size() && Src_[Pos_] >= '0' && Src_[Pos_] <= '9') {
        ++Pos_;
      }
    } else {
      return Error{"omnibuf: invalid JSON number"};
    }

    if (Pos_ < Src_.size() && Src_[Pos_] == '.') {
      IsFloat = true;
      ++Pos_;
      if (Pos_ >= Src_.size() || Src_[Pos_] < '0' || Src_[Pos_] > '9') {
        return Error{"omnibuf: invalid fractional part in JSON number"};
      }
      while (Pos_ < Src_.size() && Src_[Pos_] >= '0' && Src_[Pos_] <= '9') {
        ++Pos_;
      }
    }
    if (Pos_ < Src_.size() && (Src_[Pos_] == 'e' || Src_[Pos_] == 'E')) {
      IsFloat = true;
      ++Pos_;
      if (Pos_ < Src_.size() && (Src_[Pos_] == '+' || Src_[Pos_] == '-')) {
        ++Pos_;
      }
      if (Pos_ >= Src_.size() || Src_[Pos_] < '0' || Src_[Pos_] > '9') {
        return Error{"omnibuf: invalid exponent in JSON number"};
      }
      while (Pos_ < Src_.size() && Src_[Pos_] >= '0' && Src_[Pos_] <= '9') {
        ++Pos_;
      }
    }

    const std::string_view Token = Src_.substr(Start, Pos_ - Start);
    if (!IsFloat) {
      if (IsNeg) {
        if (Token == "-0") {
          return JsonValue(-0.0);
        }
        int64_t SignedVal = 0;
        const auto [EndPtr, Ec] =
            std::from_chars(Token.data(), Token.data() + Token.size(), SignedVal);
        if (Ec == std::errc{} && EndPtr == Token.data() + Token.size()) {
          return JsonValue(SignedVal);
        }
      } else {
        uint64_t UnsignedVal = 0;
        const auto [EndPtr, Ec] =
            std::from_chars(Token.data(), Token.data() + Token.size(), UnsignedVal);
        if (Ec == std::errc{} && EndPtr == Token.data() + Token.size()) {
          return JsonValue(UnsignedVal);
        }
      }
    }

    const std::string NullTerm(Token);
    char* EndPtr = nullptr;
    const double FloatVal = std::strtod(NullTerm.c_str(), &EndPtr);
    if (EndPtr != NullTerm.c_str() + NullTerm.size() || !std::isfinite(FloatVal)) {
      return Error{"omnibuf: out-of-range or non-finite JSON number"};
    }
    return JsonValue(FloatVal);
  }

  [[nodiscard]] Result<JsonArray> ParseArray(int Depth) {
    if (Depth + 1 > MAX_CONTAINER_DEPTH) {
      return Error{"omnibuf: JSON nesting depth exceeds MAX_CONTAINER_DEPTH"};
    }
    ++Pos_;  // '['
    JsonArray Arr;
    SkipWs();
    if (Pos_ < Src_.size() && Src_[Pos_] == ']') {
      ++Pos_;
      return Arr;
    }
    while (true) {
      auto Elem = ParseValue(Depth + 1);
      if (!Elem) {
        return Error{Elem.error()};
      }
      Arr.push_back(std::move(Elem.value()));
      SkipWs();
      if (Pos_ >= Src_.size()) {
        return Error{"omnibuf: unterminated JSON array"};
      }
      if (Src_[Pos_] == ']') {
        ++Pos_;
        return Arr;
      }
      if (Src_[Pos_] != ',') {
        return Error{"omnibuf: expected ',' or ']' in JSON array"};
      }
      ++Pos_;
    }
  }

  [[nodiscard]] Result<JsonObject> ParseObject(int Depth) {
    if (Depth + 1 > MAX_CONTAINER_DEPTH) {
      return Error{"omnibuf: JSON nesting depth exceeds MAX_CONTAINER_DEPTH"};
    }
    ++Pos_;  // '{'
    JsonObject Obj;
    SkipWs();
    if (Pos_ < Src_.size() && Src_[Pos_] == '}') {
      ++Pos_;
      return Obj;
    }
    while (true) {
      auto KeyRes = ParseString();
      if (!KeyRes) {
        return Error{KeyRes.error()};
      }
      SkipWs();
      if (Pos_ >= Src_.size() || Src_[Pos_] != ':') {
        return Error{"omnibuf: expected ':' after JSON object key"};
      }
      ++Pos_;
      auto ValRes = ParseValue(Depth + 1);
      if (!ValRes) {
        return Error{ValRes.error()};
      }
      Obj[std::move(KeyRes.value())] = std::move(ValRes.value());
      SkipWs();
      if (Pos_ >= Src_.size()) {
        return Error{"omnibuf: unterminated JSON object"};
      }
      if (Src_[Pos_] == '}') {
        ++Pos_;
        return Obj;
      }
      if (Src_[Pos_] != ',') {
        return Error{"omnibuf: expected ',' or '}' in JSON object"};
      }
      ++Pos_;
    }
  }

  [[nodiscard]] Result<JsonValue> ParseValue(int Depth) {
    SkipWs();
    if (Pos_ >= Src_.size()) {
      return Error{"omnibuf: unexpected end of JSON input"};
    }
    const char C = Src_[Pos_];
    if (C == '"') {
      auto S = ParseString();
      if (!S)
        return Error{S.error()};
      return JsonValue(std::move(S.value()));
    }
    if (C == '{') {
      auto O = ParseObject(Depth);
      if (!O)
        return Error{O.error()};
      return JsonValue(std::move(O.value()));
    }
    if (C == '[') {
      auto A = ParseArray(Depth);
      if (!A)
        return Error{A.error()};
      return JsonValue(std::move(A.value()));
    }
    if (C == 't' && Src_.substr(Pos_, 4) == "true") {
      Pos_ += 4;
      return JsonValue(true);
    }
    if (C == 'f' && Src_.substr(Pos_, 5) == "false") {
      Pos_ += 5;
      return JsonValue(false);
    }
    if (C == 'n' && Src_.substr(Pos_, 4) == "null") {
      Pos_ += 4;
      return JsonValue(std::monostate{});
    }
    if (C == '-' || (C >= '0' && C <= '9')) {
      return ParseNumber();
    }
    return Error{"omnibuf: unexpected token in JSON input"};
  }

  std::string_view Src_;
  size_t Pos_ = 0;
};

[[nodiscard]] bool TryParseFieldNumberKey(std::string_view Key, uint32_t& OutFieldNum) noexcept {
  if (!Key.starts_with("field_") || Key.size() <= 6) {
    return false;
  }
  const std::string_view Digits = Key.substr(6);
  if (Digits[0] == '0') {
    return false;
  }
  uint32_t Num = 0;
  const auto [EndPtr, Ec] = std::from_chars(Digits.data(), Digits.data() + Digits.size(), Num);
  if (Ec != std::errc{} || EndPtr != Digits.data() + Digits.size() || Num == 0 ||
      Num > MAX_FIELD_NUMBER) {
    return false;
  }
  OutFieldNum = Num;
  return true;
}

[[nodiscard]] uint8_t WireTypeForJsonElem(const JsonValue& Val) noexcept {
  if (std::holds_alternative<bool>(Val.Data))
    return WireBoolFalse;
  if (std::holds_alternative<uint64_t>(Val.Data))
    return WireUint;
  if (std::holds_alternative<int64_t>(Val.Data))
    return WireSint;
  if (std::holds_alternative<double>(Val.Data))
    return WireFloat64;
  if (std::holds_alternative<std::string>(Val.Data))
    return WireString;
  if (std::holds_alternative<JsonObject>(Val.Data))
    return WireSubMsg;
  if (std::holds_alternative<JsonArray>(Val.Data))
    return WireArray;
  return 0xFFu;
}

[[nodiscard]] Result<void> EncodeJsonObjectBody(FastWriter& Writer, const JsonObject& Obj,
                                                SchemaMeta* OutMeta, int Depth);

[[nodiscard]] Result<void> EncodeJsonArrayBody(FastWriter& Writer, const JsonArray& Arr,
                                               std::shared_ptr<SchemaMeta>& OutElemMeta,
                                               int Depth) {
  if (Depth > MAX_CONTAINER_DEPTH) {
    return Error{"omnibuf: JSON array nesting depth exceeds MAX_CONTAINER_DEPTH"};
  }
  if (Arr.empty()) {
    const size_t LenPos = Writer.reserve_len_2b();
    Writer.write_byte(WireUint);
    Writer.write_varint(0);
    Writer.backpatch_len(LenPos);
    return Result<void>::success();
  }

  // Promote mixed numeric arrays (uint64 + int64 -> WireSint, any + double -> WireFloat64).
  bool HasUint = false;
  bool HasSint = false;
  bool HasDouble = false;
  uint8_t ElemWt = WireTypeForJsonElem(Arr[0]);
  if (ElemWt == 0xFFu) {
    return Error{"omnibuf: null elements are not supported inside OmniBuf WireArray"};
  }
  for (const auto& Elem : Arr) {
    const uint8_t Wt = WireTypeForJsonElem(Elem);
    if (Wt == 0xFFu) {
      return Error{"omnibuf: null elements are not supported inside OmniBuf WireArray"};
    }
    if (Wt == WireUint)
      HasUint = true;
    else if (Wt == WireSint)
      HasSint = true;
    else if (Wt == WireFloat64)
      HasDouble = true;
    else if (Wt != ElemWt) {
      return Error{"omnibuf: mixed element types in JSON array cannot encode as WireArray"};
    }
  }

  const bool IsNumericArr = (ElemWt == WireUint || ElemWt == WireSint || ElemWt == WireFloat64);
  if (IsNumericArr) {
    for (const auto& Elem : Arr) {
      const uint8_t Wt = WireTypeForJsonElem(Elem);
      if (Wt != WireUint && Wt != WireSint && Wt != WireFloat64) {
        return Error{"omnibuf: mixed numeric and non-numeric JSON array elements"};
      }
    }
    if (HasDouble) {
      ElemWt = WireFloat64;
    } else if (HasSint) {
      ElemWt = WireSint;
    } else {
      ElemWt = WireUint;
    }
  } else if (HasUint || HasSint || HasDouble) {
    return Error{"omnibuf: mixed element types in JSON array cannot encode as WireArray"};
  }

  const size_t LenPos = Writer.reserve_len_2b();
  Writer.write_byte(ElemWt);
  Writer.write_varint(Arr.size());

  for (const auto& Elem : Arr) {
    switch (ElemWt) {
      case WireBoolFalse:
        Writer.write_byte(std::get<bool>(Elem.Data) ? uint8_t{1} : uint8_t{0});
        break;
      case WireUint:
        Writer.write_varint(std::get<uint64_t>(Elem.Data));
        break;
      case WireSint: {
        int64_t V = 0;
        if (std::holds_alternative<int64_t>(Elem.Data)) {
          V = std::get<int64_t>(Elem.Data);
        } else {
          const uint64_t U = std::get<uint64_t>(Elem.Data);
          if (U > static_cast<uint64_t>(INT64_MAX)) {
            return Error{"omnibuf: uint64 element exceeds int64 range in signed JSON array"};
          }
          V = static_cast<int64_t>(U);
        }
        Writer.write_varint(encode_zigzag(V));
        break;
      }
      case WireFloat64: {
        double D = 0.0;
        if (std::holds_alternative<double>(Elem.Data)) {
          D = std::get<double>(Elem.Data);
        } else if (std::holds_alternative<uint64_t>(Elem.Data)) {
          D = static_cast<double>(std::get<uint64_t>(Elem.Data));
        } else {
          D = static_cast<double>(std::get<int64_t>(Elem.Data));
        }
        Writer.write_u64_raw(float64_to_bits(D));
        break;
      }
      case WireString: {
        const auto& S = std::get<std::string>(Elem.Data);
        Writer.write_varint(S.size());
        Writer.write_bytes(S.data(), S.size());
        break;
      }
      case WireSubMsg: {
        const size_t SubLenPos = Writer.reserve_len_2b();
        auto SubMeta = std::make_shared<SchemaMeta>();
        auto SubRes =
            EncodeJsonObjectBody(Writer, std::get<JsonObject>(Elem.Data), SubMeta.get(), Depth + 1);
        if (!SubRes)
          return SubRes;
        Writer.backpatch_len(SubLenPos);
        if (!SubMeta->fields.empty()) {
          merge_schema_meta_in_place(OutElemMeta, std::move(SubMeta));
        }
        break;
      }
      case WireArray: {
        auto InnerRes =
            EncodeJsonArrayBody(Writer, std::get<JsonArray>(Elem.Data), OutElemMeta, Depth + 1);
        if (!InnerRes)
          return InnerRes;
        break;
      }
      default:
        return Error{"omnibuf: unsupported JSON array element type"};
    }
  }
  Writer.backpatch_len(LenPos);
  return Result<void>::success();
}

[[nodiscard]] Result<void> EncodeJsonObjectBody(FastWriter& Writer, const JsonObject& Obj,
                                                SchemaMeta* OutMeta, int Depth) {
  if (Depth > MAX_CONTAINER_DEPTH) {
    return Error{"omnibuf: JSON object nesting depth exceeds MAX_CONTAINER_DEPTH"};
  }

  std::map<uint32_t, const std::pair<const std::string, JsonValue>*> Assigned;
  std::vector<const std::pair<const std::string, JsonValue>*> NamedEntries;
  NamedEntries.reserve(Obj.size());

  for (const auto& Entry : Obj) {
    uint32_t ExplicitNum = 0;
    if (TryParseFieldNumberKey(Entry.first, ExplicitNum)) {
      Assigned[ExplicitNum] = &Entry;
    } else {
      NamedEntries.push_back(&Entry);
    }
  }

  uint32_t NextAuto = 1;
  for (const auto* Entry : NamedEntries) {
    while (Assigned.contains(NextAuto)) {
      ++NextAuto;
    }
    if (NextAuto > MAX_FIELD_NUMBER) {
      return Error{"omnibuf: JSON object exceeds MAX_FIELD_NUMBER"};
    }
    Assigned[NextAuto] = Entry;
    ++NextAuto;
  }

  for (const auto& [FieldNum, Entry] : Assigned) {
    const std::string& Key = Entry->first;
    const JsonValue& Val = Entry->second;

    if (std::holds_alternative<std::monostate>(Val.Data)) {
      continue;
    }

    uint32_t Dummy = 0;
    const bool IsExplicitFieldKey = TryParseFieldNumberKey(Key, Dummy);
    if (OutMeta != nullptr && !IsExplicitFieldKey) {
      OutMeta->fields[FieldNum] = Key;
    }

    if (std::holds_alternative<bool>(Val.Data)) {
      const uint8_t Wt = std::get<bool>(Val.Data) ? WireBoolTrue : WireBoolFalse;
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | Wt);
    } else if (std::holds_alternative<uint64_t>(Val.Data)) {
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireUint);
      Writer.write_varint(std::get<uint64_t>(Val.Data));
    } else if (std::holds_alternative<int64_t>(Val.Data)) {
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireSint);
      Writer.write_varint(encode_zigzag(std::get<int64_t>(Val.Data)));
    } else if (std::holds_alternative<double>(Val.Data)) {
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireFloat64);
      Writer.write_u64_raw(float64_to_bits(std::get<double>(Val.Data)));
    } else if (std::holds_alternative<std::string>(Val.Data)) {
      const auto& S = std::get<std::string>(Val.Data);
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireString);
      Writer.write_varint(S.size());
      Writer.write_bytes(S.data(), S.size());
    } else if (std::holds_alternative<JsonObject>(Val.Data)) {
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireSubMsg);
      const size_t LenPos = Writer.reserve_len_2b();
      auto ChildMeta = std::make_shared<SchemaMeta>();
      auto SubRes = EncodeJsonObjectBody(Writer, std::get<JsonObject>(Val.Data),
                                         OutMeta != nullptr ? ChildMeta.get() : nullptr, Depth + 1);
      if (!SubRes)
        return SubRes;
      Writer.backpatch_len(LenPos);
      if (OutMeta != nullptr && !ChildMeta->fields.empty()) {
        OutMeta->children[FieldNum] = std::move(ChildMeta);
      }
    } else if (std::holds_alternative<JsonArray>(Val.Data)) {
      Writer.write_varint((static_cast<uint64_t>(FieldNum) << 4) | WireArray);
      std::shared_ptr<SchemaMeta> ElemMeta;
      auto ArrRes = EncodeJsonArrayBody(Writer, std::get<JsonArray>(Val.Data), ElemMeta, Depth + 1);
      if (!ArrRes)
        return ArrRes;
      if (OutMeta != nullptr && ElemMeta && !ElemMeta->fields.empty()) {
        OutMeta->children[FieldNum] = std::move(ElemMeta);
      }
    }
  }
  return Result<void>::success();
}

}  // namespace

Result<std::string> FBlueprintCodecCore::DecodeBlindToUtf8Json(std::span<const uint8_t> Packet,
                                                               DecodeOptions Opts) {
  return decode_blind_json(Packet, Opts);
}

Result<std::vector<uint8_t>> FBlueprintCodecCore::EncodeUtf8JsonToOmniBuf(std::string_view JsonUtf8,
                                                                          bool bSelfDescribing) {
  StrictJsonParser Parser(JsonUtf8);
  auto RootRes = Parser.ParseRootObject();
  if (!RootRes) {
    return Error{RootRes.error()};
  }
  const auto& RootObj = std::get<JsonObject>(RootRes.value().Data);

  std::vector<uint8_t> Body;
  SchemaMeta Meta;
  Meta.type_name = "JsonObject";
  {
    FastWriter Writer(Body, 256);
    auto EncRes = EncodeJsonObjectBody(Writer, RootObj, bSelfDescribing ? &Meta : nullptr, 0);
    if (!EncRes) {
      return Error{EncRes.error()};
    }
    Writer.finish();
  }

  if (!bSelfDescribing || (Meta.fields.empty() && Meta.children.empty())) {
    return Body;
  }

  std::vector<uint8_t> Out;
  Out.reserve(Body.size() + 128);
  auto F0Res = try_append_field0_schema_meta(Out, Meta);
  if (!F0Res) {
    return Error{F0Res.error()};
  }
  Out.insert(Out.end(), Body.begin(), Body.end());
  return Out;
}

Result<void> FBlueprintCodecCore::ValidatePacket(std::span<const uint8_t> Packet,
                                                 DecodeOptions Opts) {
  auto BlindRes = decode_blind(Packet, Opts);
  if (!BlindRes) {
    return Error{BlindRes.error()};
  }
  return Result<void>::success();
}

Result<SchemaMeta> FBlueprintCodecCore::InspectSchemaMeta(std::span<const uint8_t> Packet,
                                                          DecodeOptions Opts) {
  auto Valid = ValidatePacket(Packet, Opts);
  if (!Valid) {
    return Error{Valid.error()};
  }
  auto Meta = read_field0_schema_meta(Packet, Opts);
  if (!Meta.has_value()) {
    return Error{"omnibuf: packet does not contain Field #0 SchemaMeta"};
  }
  return std::move(Meta.value());
}

}  // namespace omnibuf::unreal

bool UOmniBufBlueprintLibrary::DecodeBlindToJson(const TArray<uint8>& Packet, FString& OutJson,
                                                 FString& OutError) {
  OutJson.Reset();
  OutError.Reset();
  auto Res =
      omnibuf::unreal::FBlueprintCodecCore::DecodeBlindToUtf8Json(omnibuf::unreal::ToSpan(Packet));
  if (!Res) {
    auto Err = omnibuf::unreal::FromUtf8(Res.error());
    OutError = Err ? std::move(Err.value()) : FString(TEXT("OmniBuf blind decode failed"));
    return false;
  }
  auto JsonStr = omnibuf::unreal::FromUtf8(Res.value());
  if (!JsonStr) {
    OutError = FString(TEXT("Failed converting OmniBuf JSON to FString"));
    return false;
  }
  OutJson = std::move(JsonStr.value());
  return true;
}

bool UOmniBufBlueprintLibrary::EncodeJsonToOmniBuf(const FString& JsonText,
                                                   TArray<uint8>& OutPacket, FString& OutError,
                                                   bool bSelfDescribing) {
  OutPacket.Reset();
  OutError.Reset();
  auto Utf8Res = omnibuf::unreal::ToUtf8(JsonText);
  if (!Utf8Res) {
    auto Err = omnibuf::unreal::FromUtf8(Utf8Res.error());
    OutError = Err ? std::move(Err.value()) : FString(TEXT("Invalid UTF-16 in JSON input"));
    return false;
  }
  auto EncRes = omnibuf::unreal::FBlueprintCodecCore::EncodeUtf8JsonToOmniBuf(Utf8Res.value(),
                                                                              bSelfDescribing);
  if (!EncRes) {
    auto Err = omnibuf::unreal::FromUtf8(EncRes.error());
    OutError = Err ? std::move(Err.value()) : FString(TEXT("Failed encoding JSON to OmniBuf"));
    return false;
  }
  auto ArrRes = omnibuf::unreal::TryToByteArray(EncRes.value());
  if (!ArrRes) {
    auto Err = omnibuf::unreal::FromUtf8(ArrRes.error());
    OutError =
        Err ? std::move(Err.value()) : FString(TEXT("Encoded OmniBuf packet exceeds INT32_MAX"));
    return false;
  }
  OutPacket = std::move(ArrRes.value());
  return true;
}

bool UOmniBufBlueprintLibrary::ValidateOmniBufPacket(const TArray<uint8>& Packet,
                                                     FString& OutError) {
  OutError.Reset();
  auto Res = omnibuf::unreal::FBlueprintCodecCore::ValidatePacket(omnibuf::unreal::ToSpan(Packet));
  if (!Res) {
    auto Err = omnibuf::unreal::FromUtf8(Res.error());
    OutError = Err ? std::move(Err.value()) : FString(TEXT("OmniBuf packet validation failed"));
    return false;
  }
  return true;
}

bool UOmniBufBlueprintLibrary::InspectFieldNames(const TArray<uint8>& Packet,
                                                 TMap<int32, FString>& OutFieldNames,
                                                 FString& OutTypeName, FString& OutError) {
  OutFieldNames.Reset();
  OutTypeName.Reset();
  OutError.Reset();
  auto MetaRes =
      omnibuf::unreal::FBlueprintCodecCore::InspectSchemaMeta(omnibuf::unreal::ToSpan(Packet));
  if (!MetaRes) {
    auto Err = omnibuf::unreal::FromUtf8(MetaRes.error());
    OutError = Err ? std::move(Err.value()) : FString(TEXT("Missing or invalid Field #0 metadata"));
    return false;
  }
  const auto& Meta = MetaRes.value();
  auto TypeRes = omnibuf::unreal::FromUtf8(Meta.type_name);
  if (TypeRes) {
    OutTypeName = std::move(TypeRes.value());
  }
  for (const auto& [FieldNum, FieldName] : Meta.fields) {
    auto NameRes = omnibuf::unreal::FromUtf8(FieldName);
    if (!NameRes) {
      OutError = FString(TEXT("Field #0 metadata contained invalid UTF-8 field name"));
      return false;
    }
    OutFieldNames.Add(static_cast<int32>(FieldNum), std::move(NameRes.value()));
  }
  return true;
}
