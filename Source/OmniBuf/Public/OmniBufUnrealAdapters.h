// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// First-class Unreal Engine 5.3+ (C++20) OmniBuf StructTraits and container/type
// adapters for FString, FName, TArray, TMap, TOptional, TUniquePtr, FVector,
// FVector2D, FVector4, FQuat, FRotator, FTransform, FColor, FLinearColor, and FGuid.

#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "CoreMinimal.h"
#include "OmniBufModule.h"
#include "omnibuf/omnibuf.hpp"

// ============================================================================
// StructTraits specializations for direct-member Unreal Engine math/core types
// ============================================================================

template <>
struct omnibuf::StructTraits<FVector> {
  static constexpr std::string_view type_name = "unreal.FVector";
  static constexpr auto fields() {
    return std::make_tuple(omnibuf::field<1, &FVector::X>("x"), omnibuf::field<2, &FVector::Y>("y"),
                           omnibuf::field<3, &FVector::Z>("z"));
  }
};

template <>
struct omnibuf::StructTraits<FVector2D> {
  static constexpr std::string_view type_name = "unreal.FVector2D";
  static constexpr auto fields() {
    return std::make_tuple(omnibuf::field<1, &FVector2D::X>("x"),
                           omnibuf::field<2, &FVector2D::Y>("y"));
  }
};

template <>
struct omnibuf::StructTraits<FVector4> {
  static constexpr std::string_view type_name = "unreal.FVector4";
  static constexpr auto fields() {
    return std::make_tuple(
        omnibuf::field<1, &FVector4::X>("x"), omnibuf::field<2, &FVector4::Y>("y"),
        omnibuf::field<3, &FVector4::Z>("z"), omnibuf::field<4, &FVector4::W>("w"));
  }
};

template <>
struct omnibuf::StructTraits<FQuat> {
  static constexpr std::string_view type_name = "unreal.FQuat";
  static constexpr auto fields() {
    return std::make_tuple(omnibuf::field<1, &FQuat::X>("x"), omnibuf::field<2, &FQuat::Y>("y"),
                           omnibuf::field<3, &FQuat::Z>("z"), omnibuf::field<4, &FQuat::W>("w"));
  }
};

template <>
struct omnibuf::StructTraits<FRotator> {
  static constexpr std::string_view type_name = "unreal.FRotator";
  static constexpr auto fields() {
    return std::make_tuple(omnibuf::field<1, &FRotator::Pitch>("pitch"),
                           omnibuf::field<2, &FRotator::Yaw>("yaw"),
                           omnibuf::field<3, &FRotator::Roll>("roll"));
  }
};

template <>
struct omnibuf::StructTraits<FLinearColor> {
  static constexpr std::string_view type_name = "unreal.FLinearColor";
  static constexpr auto fields() {
    return std::make_tuple(
        omnibuf::field<1, &FLinearColor::R>("r"), omnibuf::field<2, &FLinearColor::G>("g"),
        omnibuf::field<3, &FLinearColor::B>("b"), omnibuf::field<4, &FLinearColor::A>("a"));
  }
};

template <>
struct omnibuf::StructTraits<FGuid> {
  static constexpr std::string_view type_name = "unreal.FGuid";
  static constexpr auto fields() {
    return std::make_tuple(omnibuf::field<1, &FGuid::A, omnibuf::WireOverride::Fixed32>("a"),
                           omnibuf::field<2, &FGuid::B, omnibuf::WireOverride::Fixed32>("b"),
                           omnibuf::field<3, &FGuid::C, omnibuf::WireOverride::Fixed32>("c"),
                           omnibuf::field<4, &FGuid::D, omnibuf::WireOverride::Fixed32>("d"));
  }
};

namespace omnibuf::unreal {

// ============================================================================
// Span and Byte Array Helpers
// ============================================================================

[[nodiscard]] inline std::span<const uint8_t> ToSpan(const TArray<uint8>& Bytes) noexcept {
  return std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(Bytes.GetData()),
                                  static_cast<size_t>(Bytes.Num()));
}

[[nodiscard]] inline constexpr bool SizeFitsInt32(size_t Size) noexcept {
  return Size <= static_cast<size_t>(std::numeric_limits<int32>::max());
}

[[nodiscard]] inline constexpr bool SizeAddFitsInt32(size_t Base, size_t Delta) noexcept {
  constexpr size_t kMaxInt32 = static_cast<size_t>(std::numeric_limits<int32>::max());
  return Base <= kMaxInt32 && Delta <= kMaxInt32 - Base;
}

[[nodiscard]] inline Result<TArray<uint8>> TryToByteArray(std::span<const uint8_t> Bytes) {
  if (!SizeFitsInt32(Bytes.size())) [[unlikely]] {
    return Error{"omnibuf: byte array size exceeds INT32_MAX"};
  }
  TArray<uint8> Out;
  if (!Bytes.empty()) {
    Out.SetNumUninitialized(static_cast<int32>(Bytes.size()));
    std::memcpy(Out.GetData(), Bytes.data(), Bytes.size());
  }
  return Out;
}

[[nodiscard]] inline TArray<uint8> ToByteArray(std::span<const uint8_t> Bytes) {
  if (!SizeFitsInt32(Bytes.size())) [[unlikely]] {
#if OMNIBUF_UNREAL_ENGINE
    checkf(false, TEXT("omnibuf: byte array size exceeds INT32_MAX"));
    return TArray<uint8>{};
#else
    throw std::length_error("omnibuf: byte array size exceeds INT32_MAX");
#endif
  }
  TArray<uint8> Out;
  if (!Bytes.empty()) {
    Out.SetNumUninitialized(static_cast<int32>(Bytes.size()));
    std::memcpy(Out.GetData(), Bytes.data(), Bytes.size());
  }
  return Out;
}

// ============================================================================
// Strict UTF-8 <-> TCHAR (UTF-16 / UTF-32) Conversion for FString and FName
// ============================================================================

[[nodiscard]] inline bool AppendFStringAsUtf8(const FString& InStr, std::string& OutUtf8) {
  const int32 Len = InStr.Len();
  if (Len <= 0) {
    return true;
  }
  const TCHAR* Ptr = *InStr;
  OutUtf8.reserve(OutUtf8.size() + static_cast<size_t>(Len));

  if constexpr (sizeof(TCHAR) == 2) {
    int32 i = 0;
    while (i < Len) {
      const uint16_t Cu = static_cast<uint16_t>(Ptr[i]);
      if (Cu < 0x80u) [[likely]] {
        OutUtf8.push_back(static_cast<char>(Cu));
        ++i;
      } else if (Cu < 0x800u) {
        OutUtf8.push_back(static_cast<char>(0xC0u | (Cu >> 6)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cu & 0x3Fu)));
        ++i;
      } else if (Cu >= 0xD800u && Cu <= 0xDBFFu) {
        if (i + 1 >= Len) {
          return false;
        }
        const uint16_t Low = static_cast<uint16_t>(Ptr[i + 1]);
        if (Low < 0xDC00u || Low > 0xDFFFu) {
          return false;
        }
        const uint32_t Cp =
            0x10000u + ((static_cast<uint32_t>(Cu - 0xD800u) << 10) | (Low - 0xDC00u));
        OutUtf8.push_back(static_cast<char>(0xF0u | (Cp >> 18)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cp >> 12) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
        i += 2;
      } else if (Cu >= 0xDC00u && Cu <= 0xDFFFu) {
        return false;
      } else {
        OutUtf8.push_back(static_cast<char>(0xE0u | (Cu >> 12)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cu >> 6) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cu & 0x3Fu)));
        ++i;
      }
    }
    return true;
  } else if constexpr (sizeof(TCHAR) == 4) {
    for (int32 i = 0; i < Len; ++i) {
      const uint32_t Cp = static_cast<uint32_t>(Ptr[i]);
      if (Cp < 0x80u) [[likely]] {
        OutUtf8.push_back(static_cast<char>(Cp));
      } else if (Cp < 0x800u) {
        OutUtf8.push_back(static_cast<char>(0xC0u | (Cp >> 6)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
      } else if (Cp >= 0xD800u && Cp <= 0xDFFFu) {
        return false;
      } else if (Cp < 0x10000u) {
        OutUtf8.push_back(static_cast<char>(0xE0u | (Cp >> 12)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
      } else if (Cp <= 0x10FFFFu) {
        OutUtf8.push_back(static_cast<char>(0xF0u | (Cp >> 18)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cp >> 12) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
        OutUtf8.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
      } else {
        return false;
      }
    }
    return true;
  } else {
    const std::string_view View(reinterpret_cast<const char*>(Ptr), static_cast<size_t>(Len));
    if (!omnibuf::is_valid_utf8(View)) {
      return false;
    }
    OutUtf8.append(View.data(), View.size());
    return true;
  }
}

[[nodiscard]] inline Result<std::string> ToUtf8(const FString& InStr) {
  std::string Out;
  if (!AppendFStringAsUtf8(InStr, Out)) {
    return Error{"omnibuf: FString contains invalid UTF-16/UTF-32 surrogate code unit"};
  }
  return Out;
}

[[nodiscard]] inline bool AssignFStringFromValidUtf8(std::string_view Utf8, FString& OutStr) {
  OutStr.Reset();
  if (Utf8.empty()) {
    return true;
  }
  if (!SizeAddFitsInt32(Utf8.size(), 1u)) [[unlikely]] {
    return false;
  }
  OutStr.Reserve(static_cast<int32>(Utf8.size()));
  const auto* Bytes = reinterpret_cast<const uint8_t*>(Utf8.data());
  const size_t N = Utf8.size();

  size_t i = 0;
  if constexpr (sizeof(TCHAR) == 2) {
    while (i < N) {
      const uint8_t B0 = Bytes[i];
      if (B0 < 0x80u) [[likely]] {
        OutStr.AppendChar(static_cast<TCHAR>(B0));
        ++i;
      } else if ((B0 & 0xE0u) == 0xC0u) {
        if (i + 1 >= N)
          return false;
        const uint32_t Cp =
            (static_cast<uint32_t>(B0 & 0x1Fu) << 6) | static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu);
        OutStr.AppendChar(static_cast<TCHAR>(Cp));
        i += 2;
      } else if ((B0 & 0xF0u) == 0xE0u) {
        if (i + 2 >= N)
          return false;
        const uint32_t Cp = (static_cast<uint32_t>(B0 & 0x0Fu) << 12) |
                            (static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu) << 6) |
                            static_cast<uint32_t>(Bytes[i + 2] & 0x3Fu);
        OutStr.AppendChar(static_cast<TCHAR>(Cp));
        i += 3;
      } else if ((B0 & 0xF8u) == 0xF0u) {
        if (i + 3 >= N)
          return false;
        uint32_t Cp = (static_cast<uint32_t>(B0 & 0x07u) << 18) |
                      (static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu) << 12) |
                      (static_cast<uint32_t>(Bytes[i + 2] & 0x3Fu) << 6) |
                      static_cast<uint32_t>(Bytes[i + 3] & 0x3Fu);
        Cp -= 0x10000u;
        OutStr.AppendChar(static_cast<TCHAR>(0xD800u + (Cp >> 10)));
        OutStr.AppendChar(static_cast<TCHAR>(0xDC00u + (Cp & 0x3FFu)));
        i += 4;
      } else {
        return false;
      }
    }
    return true;
  } else if constexpr (sizeof(TCHAR) == 4) {
    while (i < N) {
      const uint8_t B0 = Bytes[i];
      if (B0 < 0x80u) [[likely]] {
        OutStr.AppendChar(static_cast<TCHAR>(B0));
        ++i;
      } else if ((B0 & 0xE0u) == 0xC0u) {
        if (i + 1 >= N)
          return false;
        const uint32_t Cp =
            (static_cast<uint32_t>(B0 & 0x1Fu) << 6) | static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu);
        OutStr.AppendChar(static_cast<TCHAR>(Cp));
        i += 2;
      } else if ((B0 & 0xF0u) == 0xE0u) {
        if (i + 2 >= N)
          return false;
        const uint32_t Cp = (static_cast<uint32_t>(B0 & 0x0Fu) << 12) |
                            (static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu) << 6) |
                            static_cast<uint32_t>(Bytes[i + 2] & 0x3Fu);
        OutStr.AppendChar(static_cast<TCHAR>(Cp));
        i += 3;
      } else if ((B0 & 0xF8u) == 0xF0u) {
        if (i + 3 >= N)
          return false;
        const uint32_t Cp = (static_cast<uint32_t>(B0 & 0x07u) << 18) |
                            (static_cast<uint32_t>(Bytes[i + 1] & 0x3Fu) << 12) |
                            (static_cast<uint32_t>(Bytes[i + 2] & 0x3Fu) << 6) |
                            static_cast<uint32_t>(Bytes[i + 3] & 0x3Fu);
        OutStr.AppendChar(static_cast<TCHAR>(Cp));
        i += 4;
      } else {
        return false;
      }
    }
    return true;
  } else {
    for (size_t k = 0; k < N; ++k) {
      OutStr.AppendChar(static_cast<TCHAR>(Bytes[k]));
    }
    return true;
  }
}

[[nodiscard]] inline Result<FString> FromUtf8(std::string_view Utf8) {
  if (!omnibuf::is_valid_utf8(Utf8)) {
    return Error{"omnibuf: invalid UTF-8 byte sequence"};
  }
  FString Out;
  if (!AssignFStringFromValidUtf8(Utf8, Out)) {
    return Error{"omnibuf: failed converting UTF-8 to FString"};
  }
  return Out;
}

// ============================================================================
// Unreal Type Traits and Codec Implementation
// ============================================================================

namespace detail {

template <typename T>
struct IsTArray : std::false_type {};
template <typename Elem>
struct IsTArray<TArray<Elem>> : std::true_type {};

template <typename T>
struct IsTByteArray : std::false_type {};
template <>
struct IsTByteArray<TArray<uint8>> : std::true_type {};

template <typename T>
inline constexpr bool IsUnrealArrayV = IsTArray<T>::value && !IsTByteArray<T>::value;

template <typename T>
struct IsTMap : std::false_type {};
template <typename K, typename V>
struct IsTMap<TMap<K, V>> : std::true_type {};

template <typename T>
struct IsTOptional : std::false_type {};
template <typename Elem>
struct IsTOptional<TOptional<Elem>> : std::true_type {};

template <typename T>
struct IsTUniquePtr : std::false_type {};
template <typename Elem>
struct IsTUniquePtr<TUniquePtr<Elem>> : std::true_type {};

template <typename T>
inline constexpr bool IsUnrealStringV = std::is_same_v<T, FString> || std::is_same_v<T, FName>;

template <typename T>
inline constexpr bool IsAnyStringV = IsUnrealStringV<T> || omnibuf::detail::IsStringLikeV<T>;

template <typename T>
inline constexpr bool IsAnyBytesV = IsTByteArray<T>::value || omnibuf::detail::IsBytesLikeV<T>;

template <typename T>
inline constexpr bool IsAnySequenceV = IsUnrealArrayV<T> || omnibuf::detail::IsArrayVectorV<T>;

template <typename T>
inline constexpr bool IsAnyMapContainerV = IsTMap<T>::value || omnibuf::detail::IsAnyMapV<T>;

template <typename T>
inline constexpr bool IsCustomSubMsgV = std::is_same_v<T, FTransform> || std::is_same_v<T, FColor>;

template <typename T>
inline constexpr bool IsSubMsgLikeV = RegisteredStruct<T> || IsCustomSubMsgV<T>;

template <typename T>
inline constexpr bool IsOptionalLikeV =
    IsTOptional<T>::value || omnibuf::detail::IsStdOptional<T>::value;

template <typename T>
inline constexpr bool IsSmartPtrLikeV =
    IsTUniquePtr<T>::value || omnibuf::detail::IsUniquePtr<T>::value ||
    omnibuf::detail::IsBox<T>::value;

template <typename T>
struct UnrealPointee {
  using type = void;
};
template <typename T>
struct UnrealPointee<TOptional<T>> {
  using type = T;
};
template <typename T>
struct UnrealPointee<std::optional<T>> {
  using type = T;
};
template <typename T>
struct UnrealPointee<TUniquePtr<T>> {
  using type = T;
};
template <typename T, typename D>
struct UnrealPointee<std::unique_ptr<T, D>> {
  using type = T;
};
template <typename T>
struct UnrealPointee<omnibuf::Box<T>> {
  using type = T;
};

template <typename T>
struct SequenceElem {
  using type = void;
};
template <typename Elem>
struct SequenceElem<TArray<Elem>> {
  using type = Elem;
};
template <typename Elem, typename Alloc>
struct SequenceElem<std::vector<Elem, Alloc>> {
  using type = Elem;
};

template <typename T>
struct MapTypes {
  using key_type = void;
  using mapped_type = void;
};
template <typename K, typename V>
struct MapTypes<TMap<K, V>> {
  using key_type = K;
  using mapped_type = V;
};
template <typename K, typename V, typename C, typename A>
struct MapTypes<std::map<K, V, C, A>> {
  using key_type = K;
  using mapped_type = V;
};
template <typename K, typename V, typename H, typename E, typename A>
struct MapTypes<std::unordered_map<K, V, H, E, A>> {
  using key_type = K;
  using mapped_type = V;
};

template <typename T, WireOverride Override>
consteval uint8_t ue_scalar_wire_type() {
  if constexpr (Override == WireOverride::Uint) {
    return WireUint;
  } else if constexpr (Override == WireOverride::Sint) {
    return WireSint;
  } else if constexpr (Override == WireOverride::Fixed32) {
    return omnibuf::detail::IsSignedScalarV<T> ? WireSfixed32 : WireFixed32;
  } else if constexpr (Override == WireOverride::Fixed64) {
    return omnibuf::detail::IsSignedScalarV<T> ? WireSfixed64 : WireFixed64;
  } else if constexpr (Override == WireOverride::Sfixed32) {
    return WireSfixed32;
  } else if constexpr (Override == WireOverride::Sfixed64) {
    return WireSfixed64;
  } else if constexpr (std::is_same_v<T, bool>) {
    return WireBoolFalse;
  } else if constexpr (std::is_same_v<T, float>) {
    return WireFloat32;
  } else if constexpr (std::is_same_v<T, double>) {
    return WireFloat64;
  } else if constexpr (IsAnyStringV<T>) {
    return WireString;
  } else if constexpr (IsAnyBytesV<T>) {
    return WireBytes;
  } else if constexpr (std::integral<T> && std::is_unsigned_v<T>) {
    return WireUint;
  } else if constexpr (std::integral<T> && std::is_signed_v<T>) {
    return WireSint;
  } else if constexpr (std::is_enum_v<T>) {
    return WireSint;
  } else {
    static_assert(sizeof(T) == 0, "Unsupported scalar type for OmniBuf Unreal adapter");
    return 0;
  }
}

template <typename T, WireOverride Override>
consteval uint8_t ue_container_value_wire_type() {
  if constexpr (IsSubMsgLikeV<T>) {
    return WireSubMsg;
  } else if constexpr (IsSmartPtrLikeV<T>) {
    using Inner = typename UnrealPointee<T>::type;
    static_assert(IsSubMsgLikeV<Inner>,
                  "Smart-pointer element must point to RegisteredStruct or UE submessage type");
    return WireSubMsg;
  } else if constexpr (IsAnySequenceV<T>) {
    return WireArray;
  } else if constexpr (IsAnyMapContainerV<T>) {
    return WireMap;
  } else {
    return ue_scalar_wire_type<T, Override>();
  }
}

// ============================================================================
// SchemaMeta Builders (Field #0 Self-Describing Support)
// ============================================================================

template <typename T>
inline std::shared_ptr<SchemaMeta> build_ue_type_schema_meta(int schema_depth,
                                                             std::set<const void*>& active,
                                                             bool* cyclic);

template <typename T>
inline std::shared_ptr<SchemaMeta> build_ue_value_schema_meta(const T& val, int schema_depth);

inline std::shared_ptr<SchemaMeta> build_fcolor_schema_meta(int schema_depth) {
  if (schema_depth + 1 > MAX_CONTAINER_DEPTH)
    return nullptr;
  auto meta = std::make_shared<SchemaMeta>();
  meta->type_name = "FColor";
  meta->fields[1] = "r";
  meta->fields[2] = "g";
  meta->fields[3] = "b";
  meta->fields[4] = "a";
  return meta;
}

inline std::shared_ptr<SchemaMeta> build_ftransform_schema_meta(int schema_depth,
                                                                std::set<const void*>& active,
                                                                bool* cyclic) {
  if (schema_depth + 1 > MAX_CONTAINER_DEPTH)
    return nullptr;
  auto meta = std::make_shared<SchemaMeta>();
  meta->type_name = "FTransform";
  meta->fields[1] = "rotation";
  meta->fields[2] = "translation";
  meta->fields[3] = "scale3d";
  if (schema_depth + 3 <= MAX_CONTAINER_DEPTH) {
    if (auto q = build_ue_type_schema_meta<FQuat>(schema_depth + 2, active, cyclic)) {
      meta->children[1] = std::move(q);
    }
    if (auto t = build_ue_type_schema_meta<FVector>(schema_depth + 2, active, cyclic)) {
      meta->children[2] = std::move(t);
    }
    if (auto s = build_ue_type_schema_meta<FVector>(schema_depth + 2, active, cyclic)) {
      meta->children[3] = std::move(s);
    }
  }
  return meta;
}

template <typename T, typename FD>
inline void populate_ue_schema_field(SchemaMeta& meta, int schema_depth,
                                     std::set<const void*>& active, bool* cyclic, const FD& fd) {
  using MemberType = std::remove_cvref_t<decltype(std::declval<T>().*(FD::member))>;
  meta.fields[FD::number] = std::string(fd.name);
  if (schema_depth + 3 <= MAX_CONTAINER_DEPTH) {
    if (auto c = build_ue_type_schema_meta<MemberType>(schema_depth + 2, active, cyclic)) {
      meta.children[FD::number] = std::move(c);
    }
  }
}

template <typename T>
inline std::shared_ptr<SchemaMeta> build_ue_type_schema_meta(int schema_depth,
                                                             std::set<const void*>& active,
                                                             bool* cyclic) {
  if constexpr (std::is_same_v<T, FColor>) {
    return build_fcolor_schema_meta(schema_depth);
  } else if constexpr (std::is_same_v<T, FTransform>) {
    return build_ftransform_schema_meta(schema_depth, active, cyclic);
  } else if constexpr (RegisteredStruct<T>) {
    static_assert(omnibuf::detail::validate_struct_fields<T>(),
                  "StructTraits<T>::fields() has out-of-range or duplicate field numbers");
    if (schema_depth + 1 > MAX_CONTAINER_DEPTH)
      return nullptr;
    const void* tok = omnibuf::detail::struct_type_token<T>();
    if (active.contains(tok)) {
      if (cyclic != nullptr)
        *cyclic = true;
      return nullptr;
    }
    active.insert(tok);
    auto meta = std::make_shared<SchemaMeta>();
    const std::string_view full = StructTraits<T>::type_name;
    const size_t dot = full.rfind('.');
    meta->type_name = std::string(dot == std::string_view::npos ? full : full.substr(dot + 1));

    const auto fields = StructTraits<T>::fields();
    std::apply(
        [&](const auto&... fd) {
          (populate_ue_schema_field<T>(*meta, schema_depth, active, cyclic, fd), ...);
        },
        fields);
    active.erase(tok);
    return meta;
  } else if constexpr (IsOptionalLikeV<T> || IsSmartPtrLikeV<T>) {
    using Inner = typename UnrealPointee<T>::type;
    return build_ue_type_schema_meta<Inner>(schema_depth, active, cyclic);
  } else if constexpr (IsAnySequenceV<T>) {
    using Elem = typename SequenceElem<T>::type;
    return build_ue_type_schema_meta<Elem>(schema_depth, active, cyclic);
  } else if constexpr (IsAnyMapContainerV<T>) {
    using Val = typename MapTypes<T>::mapped_type;
    return build_ue_type_schema_meta<Val>(schema_depth, active, cyclic);
  } else {
    return nullptr;
  }
}

template <typename T, typename FD>
inline void populate_ue_value_schema_field(SchemaMeta& meta, const T& msg, int schema_depth,
                                           const FD& fd) {
  meta.fields[FD::number] = std::string(fd.name);
  if (schema_depth + 3 <= MAX_CONTAINER_DEPTH) {
    if (auto c = build_ue_value_schema_meta(msg.*(FD::member), schema_depth + 2)) {
      meta.children[FD::number] = std::move(c);
    }
  }
}

template <typename T>
inline std::shared_ptr<SchemaMeta> build_ue_value_schema_meta(const T& val, int schema_depth) {
  if constexpr (std::is_same_v<T, FColor>) {
    return build_fcolor_schema_meta(schema_depth);
  } else if constexpr (std::is_same_v<T, FTransform>) {
    std::set<const void*> active;
    return build_ftransform_schema_meta(schema_depth, active, nullptr);
  } else if constexpr (RegisteredStruct<T>) {
    if (schema_depth + 1 > MAX_CONTAINER_DEPTH)
      return nullptr;
    auto meta = std::make_shared<SchemaMeta>();
    const std::string_view full = StructTraits<T>::type_name;
    const size_t dot = full.rfind('.');
    meta->type_name = std::string(dot == std::string_view::npos ? full : full.substr(dot + 1));

    const auto fields = StructTraits<T>::fields();
    std::apply(
        [&](const auto&... fd) {
          (populate_ue_value_schema_field(*meta, val, schema_depth, fd), ...);
        },
        fields);
    return meta;
  } else if constexpr (IsOptionalLikeV<T>) {
    if (!static_cast<bool>(val))
      return nullptr;
    return build_ue_value_schema_meta(*val, schema_depth);
  } else if constexpr (IsSmartPtrLikeV<T>) {
    if (!static_cast<bool>(val))
      return nullptr;
    return build_ue_value_schema_meta(*val, schema_depth);
  } else if constexpr (IsAnySequenceV<T>) {
    std::shared_ptr<SchemaMeta> merged;
    for (const auto& elem : val) {
      merged = merge_schema_meta(merged, build_ue_value_schema_meta(elem, schema_depth));
    }
    return merged;
  } else if constexpr (IsTMap<T>::value) {
    std::shared_ptr<SchemaMeta> merged;
    for (const auto& pair : val) {
      merged = merge_schema_meta(merged, build_ue_value_schema_meta(pair.Value, schema_depth));
    }
    return merged;
  } else if constexpr (omnibuf::detail::IsAnyMapV<T>) {
    std::shared_ptr<SchemaMeta> merged;
    for (const auto& [_, v] : val) {
      merged = merge_schema_meta(merged, build_ue_value_schema_meta(v, schema_depth));
    }
    return merged;
  } else {
    return nullptr;
  }
}

// ============================================================================
// Wire Size Hints (prevents 2B -> 4B container backpatch shifts on >16 KiB)
// ============================================================================

template <typename T>
[[nodiscard]] inline size_t ue_len(const T& c) noexcept {
  if constexpr (IsTArray<T>::value || IsTMap<T>::value) {
    return static_cast<size_t>(c.Num());
  } else {
    return c.size();
  }
}

template <typename T>
[[nodiscard]] inline auto ue_data(const T& c) noexcept {
  if constexpr (IsTArray<T>::value) {
    return c.GetData();
  } else {
    return c.data();
  }
}

template <typename T>
[[nodiscard]] inline size_t ue_submsg_size_hint(const T& msg, int hint_depth = 0) noexcept;

template <WireOverride Override, WireOverride KeyOverride, typename ValT>
[[nodiscard]] inline size_t ue_elem_size_hint(const ValT& val, int hint_depth) noexcept {
  if (hint_depth >= 2)
    return 0;
  if constexpr (IsSubMsgLikeV<ValT>) {
    const size_t sub = ue_submsg_size_hint(val, hint_depth);
    return (sub > 16383u ? 4u : 2u) + sub;
  } else if constexpr (IsSmartPtrLikeV<ValT>) {
    if (!static_cast<bool>(val))
      return 2;
    const size_t sub = ue_submsg_size_hint(*val, hint_depth);
    return (sub > 16383u ? 4u : 2u) + sub;
  } else if constexpr (IsAnySequenceV<ValT>) {
    const size_t count = ue_len(val);
    size_t body = 1 + varint_size(count);
    for (const auto& e : val) {
      body += ue_elem_size_hint<Override, KeyOverride>(e, hint_depth + 1);
    }
    return (body > 16383u ? 4u : 2u) + body;
  } else if constexpr (IsTMap<ValT>::value) {
    return 4 + static_cast<size_t>(val.Num()) * 2;
  } else if constexpr (omnibuf::detail::IsAnyMapV<ValT>) {
    return 4 + val.size() * 2;
  } else if constexpr (std::is_same_v<ValT, FString>) {
    return 1 + static_cast<size_t>(val.Len());
  } else if constexpr (std::is_same_v<ValT, FName>) {
    return 16;
  } else if constexpr (IsTByteArray<ValT>::value) {
    return 1 + static_cast<size_t>(val.Num());
  } else if constexpr (omnibuf::detail::IsStringLikeV<ValT> ||
                       omnibuf::detail::IsBytesLikeV<ValT>) {
    return 1 + val.size();
  } else {
    constexpr uint8_t wt = ue_scalar_wire_type<ValT, Override>();
    if constexpr (wt == WireFixed32 || wt == WireSfixed32 || wt == WireFloat32)
      return 4;
    if constexpr (wt == WireFixed64 || wt == WireSfixed64 || wt == WireFloat64)
      return 8;
    return 1;
  }
}

template <uint32_t FieldNum, WireOverride Override, WireOverride KeyOverride, typename FieldT>
[[nodiscard]] inline size_t ue_field_size_hint(const FieldT& value, int hint_depth) noexcept {
  constexpr size_t tag_sz = varint_size((static_cast<uint64_t>(FieldNum) << 4) | 0x0Fu);
  if constexpr (IsSubMsgLikeV<FieldT>) {
    const size_t sub = ue_submsg_size_hint(value, hint_depth + 1);
    return tag_sz + (sub > 16383u ? 4u : 2u) + sub;
  } else if constexpr (IsOptionalLikeV<FieldT> || IsSmartPtrLikeV<FieldT>) {
    if (!static_cast<bool>(value))
      return 0;
    using Inner = typename UnrealPointee<FieldT>::type;
    if constexpr (IsSubMsgLikeV<Inner>) {
      const size_t sub = ue_submsg_size_hint(*value, hint_depth + 1);
      return tag_sz + (sub > 16383u ? 4u : 2u) + sub;
    } else {
      return ue_field_size_hint<FieldNum, Override, KeyOverride>(*value, hint_depth);
    }
  } else if constexpr (IsAnySequenceV<FieldT>) {
    using Elem = typename SequenceElem<FieldT>::type;
    const size_t count = ue_len(value);
    size_t body = 1 + varint_size(count);
    if constexpr (std::is_same_v<Elem, bool>) {
      body += count;
    } else if constexpr (!IsSubMsgLikeV<Elem> && !IsSmartPtrLikeV<Elem> && !IsAnySequenceV<Elem> &&
                         !IsAnyMapContainerV<Elem> && !IsAnyStringV<Elem> && !IsAnyBytesV<Elem>) {
      constexpr uint8_t ewt = ue_scalar_wire_type<Elem, Override>();
      if constexpr (ewt == WireFixed32 || ewt == WireSfixed32 || ewt == WireFloat32) {
        body += count * 4;
      } else if constexpr (ewt == WireFixed64 || ewt == WireSfixed64 || ewt == WireFloat64) {
        body += count * 8;
      } else {
        body += count;
      }
    } else {
      for (const auto& elem : value) {
        body += ue_elem_size_hint<Override, KeyOverride>(elem, hint_depth + 1);
      }
    }
    return tag_sz + (body > 16383u ? 4u : 2u) + body;
  } else if constexpr (IsTMap<FieldT>::value) {
    size_t body = 2 + varint_size(static_cast<size_t>(value.Num()));
    for (const auto& pair : value) {
      body += ue_elem_size_hint<KeyOverride, KeyOverride>(pair.Key, hint_depth + 1);
      body += ue_elem_size_hint<Override, KeyOverride>(pair.Value, hint_depth + 1);
    }
    return tag_sz + (body > 16383u ? 4u : 2u) + body;
  } else if constexpr (omnibuf::detail::IsAnyMapV<FieldT>) {
    size_t body = 2 + varint_size(value.size());
    for (const auto& [k, v] : value) {
      body += ue_elem_size_hint<KeyOverride, KeyOverride>(k, hint_depth + 1);
      body += ue_elem_size_hint<Override, KeyOverride>(v, hint_depth + 1);
    }
    return tag_sz + (body > 16383u ? 4u : 2u) + body;
  } else if constexpr (std::is_same_v<FieldT, bool>) {
    return tag_sz;
  } else {
    return tag_sz + ue_elem_size_hint<Override, KeyOverride>(value, hint_depth);
  }
}

template <typename T>
[[nodiscard]] inline size_t ue_submsg_size_hint(const T& msg, int hint_depth) noexcept {
  if (hint_depth >= 2)
    return 0;
  if constexpr (std::is_same_v<T, FColor>) {
    return 16;
  } else if constexpr (std::is_same_v<T, FTransform>) {
    return 112;
  } else {
    const auto fields = StructTraits<T>::fields();
    size_t total = 0;
    std::apply(
        [&](const auto&... fd) {
          ((total += ue_field_size_hint<std::remove_cvref_t<decltype(fd)>::number,
                                        std::remove_cvref_t<decltype(fd)>::wire_override,
                                        std::remove_cvref_t<decltype(fd)>::key_wire_override>(
                msg.*(fd.member), hint_depth)),
           ...);
        },
        fields);
    return total;
  }
}

// ============================================================================
// SIMD UTF-16 <-> UTF-8 ASCII Fast Paths (ARM64 NEON, x86_64 SSE2/AVX2, SWAR)
// ============================================================================

[[nodiscard]] inline TCHAR* prepare_fstring_write_buffer(FString& OutStr, size_t Len) {
  if (!SizeAddFitsInt32(Len, 1u)) [[unlikely]] {
    return nullptr;
  }
#if OMNIBUF_UNREAL_ENGINE
  auto& CharArr = OutStr.GetCharArray();
  CharArr.SetNumUninitialized(static_cast<int32>(Len + 1));
  TCHAR* Dst = CharArr.GetData();
  Dst[Len] = TEXT('\0');
  return Dst;
#else
  return OutStr.PrepareWriteBuffer(static_cast<int32>(Len));
#endif
}

[[nodiscard]] inline bool narrow_utf16_ascii_swar(const uint8_t* SrcBytes, uint8_t* Dst,
                                                  size_t Count) noexcept {
  size_t i = 0;
  while (i + 4 <= Count) {
    const uint64_t W = read_u64_le(SrcBytes + i * 2);
    if ((W & 0xFF80FF80FF80FF80ULL) != 0) [[unlikely]] {
      return false;
    }
    Dst[i + 0] = static_cast<uint8_t>(W);
    Dst[i + 1] = static_cast<uint8_t>(W >> 16);
    Dst[i + 2] = static_cast<uint8_t>(W >> 32);
    Dst[i + 3] = static_cast<uint8_t>(W >> 48);
    i += 4;
  }
  while (i < Count) {
    const uint16_t Cu = read_u16_le(SrcBytes + i * 2);
    if (Cu >= 0x80u) [[unlikely]] {
      return false;
    }
    Dst[i] = static_cast<uint8_t>(Cu);
    ++i;
  }
  return true;
}

[[nodiscard]] inline bool widen_ascii_utf16_swar(const uint8_t* Src, uint8_t* DstBytes,
                                                 size_t Count) noexcept {
  size_t i = 0;
  while (i + 8 <= Count) {
    const uint64_t W = read_u64_le(Src + i);
    if ((W & 0x8080808080808080ULL) != 0) [[unlikely]] {
      return false;
    }
    const uint64_t Lo = (W & 0x00000000000000FFULL) | ((W & 0x000000000000FF00ULL) << 8) |
                        ((W & 0x0000000000FF0000ULL) << 16) | ((W & 0x00000000FF000000ULL) << 24);
    const uint64_t Hi =
        ((W >> 32) & 0x00000000000000FFULL) | (((W >> 32) & 0x000000000000FF00ULL) << 8) |
        (((W >> 32) & 0x0000000000FF0000ULL) << 16) | (((W >> 32) & 0x00000000FF000000ULL) << 24);
    write_u64_le(DstBytes + i * 2, Lo);
    write_u64_le(DstBytes + i * 2 + 8, Hi);
    i += 8;
  }
  while (i < Count) {
    const uint8_t B = Src[i];
    if (B >= 0x80u) [[unlikely]] {
      return false;
    }
    write_u16_le(DstBytes + i * 2, static_cast<uint16_t>(B));
    ++i;
  }
  return true;
}

#if (defined(__aarch64__) || defined(_M_ARM64)) && defined(__ARM_NEON)

[[nodiscard]] inline bool narrow_utf16_ascii_simd(const uint8_t* SrcBytes, uint8_t* Dst,
                                                  size_t Count) noexcept {
  size_t i = 0;
  while (i + 64 <= Count) {
    const uint8_t* Q = SrcBytes + i * 2;
    const uint16x8_t V0 = vreinterpretq_u16_u8(vld1q_u8(Q));
    const uint16x8_t V1 = vreinterpretq_u16_u8(vld1q_u8(Q + 16));
    const uint16x8_t V2 = vreinterpretq_u16_u8(vld1q_u8(Q + 32));
    const uint16x8_t V3 = vreinterpretq_u16_u8(vld1q_u8(Q + 48));
    const uint16x8_t V4 = vreinterpretq_u16_u8(vld1q_u8(Q + 64));
    const uint16x8_t V5 = vreinterpretq_u16_u8(vld1q_u8(Q + 80));
    const uint16x8_t V6 = vreinterpretq_u16_u8(vld1q_u8(Q + 96));
    const uint16x8_t V7 = vreinterpretq_u16_u8(vld1q_u8(Q + 112));
    const uint16x8_t Ored0 = vorrq_u16(vorrq_u16(V0, V1), vorrq_u16(V2, V3));
    const uint16x8_t Ored1 = vorrq_u16(vorrq_u16(V4, V5), vorrq_u16(V6, V7));
    if (vmaxvq_u16(vorrq_u16(Ored0, Ored1)) >= 0x80u) [[unlikely]] {
      return false;
    }
    vst1q_u8(Dst + i, vcombine_u8(vmovn_u16(V0), vmovn_u16(V1)));
    vst1q_u8(Dst + i + 16, vcombine_u8(vmovn_u16(V2), vmovn_u16(V3)));
    vst1q_u8(Dst + i + 32, vcombine_u8(vmovn_u16(V4), vmovn_u16(V5)));
    vst1q_u8(Dst + i + 48, vcombine_u8(vmovn_u16(V6), vmovn_u16(V7)));
    i += 64;
  }
  while (i + 32 <= Count) {
    const uint8_t* Q = SrcBytes + i * 2;
    const uint16x8_t V0 = vreinterpretq_u16_u8(vld1q_u8(Q));
    const uint16x8_t V1 = vreinterpretq_u16_u8(vld1q_u8(Q + 16));
    const uint16x8_t V2 = vreinterpretq_u16_u8(vld1q_u8(Q + 32));
    const uint16x8_t V3 = vreinterpretq_u16_u8(vld1q_u8(Q + 48));
    const uint16x8_t Ored = vorrq_u16(vorrq_u16(V0, V1), vorrq_u16(V2, V3));
    if (vmaxvq_u16(Ored) >= 0x80u) [[unlikely]] {
      return false;
    }
    vst1q_u8(Dst + i, vcombine_u8(vmovn_u16(V0), vmovn_u16(V1)));
    vst1q_u8(Dst + i + 16, vcombine_u8(vmovn_u16(V2), vmovn_u16(V3)));
    i += 32;
  }
  while (i + 16 <= Count) {
    const uint8_t* Q = SrcBytes + i * 2;
    const uint16x8_t V0 = vreinterpretq_u16_u8(vld1q_u8(Q));
    const uint16x8_t V1 = vreinterpretq_u16_u8(vld1q_u8(Q + 16));
    if (vmaxvq_u16(vorrq_u16(V0, V1)) >= 0x80u) [[unlikely]] {
      return false;
    }
    vst1q_u8(Dst + i, vcombine_u8(vmovn_u16(V0), vmovn_u16(V1)));
    i += 16;
  }
  if (i + 8 <= Count) {
    const uint16x8_t V0 = vreinterpretq_u16_u8(vld1q_u8(SrcBytes + i * 2));
    if (vmaxvq_u16(V0) >= 0x80u) [[unlikely]] {
      return false;
    }
    vst1_u8(Dst + i, vmovn_u16(V0));
    i += 8;
  }
  return narrow_utf16_ascii_swar(SrcBytes + i * 2, Dst + i, Count - i);
}

[[nodiscard]] inline bool widen_ascii_utf16_simd(const uint8_t* Src, uint8_t* DstBytes,
                                                 size_t Count) noexcept {
  size_t i = 0;
  while (i + 64 <= Count) {
    const uint8x16_t V0 = vld1q_u8(Src + i);
    const uint8x16_t V1 = vld1q_u8(Src + i + 16);
    const uint8x16_t V2 = vld1q_u8(Src + i + 32);
    const uint8x16_t V3 = vld1q_u8(Src + i + 48);
    if (vmaxvq_u8(vorrq_u8(vorrq_u8(V0, V1), vorrq_u8(V2, V3))) >= 0x80u) [[unlikely]] {
      return false;
    }
    uint8_t* Out = DstBytes + i * 2;
    vst1q_u8(Out, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V0))));
    vst1q_u8(Out + 16, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V0))));
    vst1q_u8(Out + 32, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V1))));
    vst1q_u8(Out + 48, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V1))));
    vst1q_u8(Out + 64, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V2))));
    vst1q_u8(Out + 80, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V2))));
    vst1q_u8(Out + 96, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V3))));
    vst1q_u8(Out + 112, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V3))));
    i += 64;
  }
  while (i + 32 <= Count) {
    const uint8x16_t V0 = vld1q_u8(Src + i);
    const uint8x16_t V1 = vld1q_u8(Src + i + 16);
    if (vmaxvq_u8(vorrq_u8(V0, V1)) >= 0x80u) [[unlikely]] {
      return false;
    }
    uint8_t* Out = DstBytes + i * 2;
    vst1q_u8(Out, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V0))));
    vst1q_u8(Out + 16, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V0))));
    vst1q_u8(Out + 32, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V1))));
    vst1q_u8(Out + 48, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V1))));
    i += 32;
  }
  while (i + 16 <= Count) {
    const uint8x16_t V0 = vld1q_u8(Src + i);
    if (vmaxvq_u8(V0) >= 0x80u) [[unlikely]] {
      return false;
    }
    uint8_t* Out = DstBytes + i * 2;
    vst1q_u8(Out, vreinterpretq_u8_u16(vmovl_u8(vget_low_u8(V0))));
    vst1q_u8(Out + 16, vreinterpretq_u8_u16(vmovl_u8(vget_high_u8(V0))));
    i += 16;
  }
  if (i + 8 <= Count) {
    const uint8x8_t V0 = vld1_u8(Src + i);
    if (vmaxv_u8(V0) >= 0x80u) [[unlikely]] {
      return false;
    }
    vst1q_u8(DstBytes + i * 2, vreinterpretq_u8_u16(vmovl_u8(V0)));
    i += 8;
  }
  return widen_ascii_utf16_swar(Src + i, DstBytes + i * 2, Count - i);
}

#elif defined(__x86_64__) || defined(_M_X64) || defined(__SSE2__)

[[nodiscard]] inline bool narrow_utf16_ascii_simd(const uint8_t* SrcBytes, uint8_t* Dst,
                                                  size_t Count) noexcept {
  const __m128i HighMask = _mm_set1_epi16(static_cast<short>(0xFF80u));
  size_t i = 0;
  while (i + 16 <= Count) {
    const __m128i V0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(SrcBytes + i * 2));
    const __m128i V1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(SrcBytes + i * 2 + 16));
    const __m128i Ored = _mm_or_si128(V0, V1);
    if (_mm_movemask_epi8(_mm_cmpeq_epi16(_mm_and_si128(Ored, HighMask), _mm_setzero_si128())) !=
        0xFFFF) [[unlikely]] {
      return false;
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(Dst + i), _mm_packus_epi16(V0, V1));
    i += 16;
  }
  return narrow_utf16_ascii_swar(SrcBytes + i * 2, Dst + i, Count - i);
}

[[nodiscard]] inline bool widen_ascii_utf16_simd(const uint8_t* Src, uint8_t* DstBytes,
                                                 size_t Count) noexcept {
  const __m128i Zero = _mm_setzero_si128();
  size_t i = 0;
  while (i + 16 <= Count) {
    const __m128i V = _mm_loadu_si128(reinterpret_cast<const __m128i*>(Src + i));
    if (_mm_movemask_epi8(V) != 0) [[unlikely]] {
      return false;
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(DstBytes + i * 2), _mm_unpacklo_epi8(V, Zero));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(DstBytes + i * 2 + 16), _mm_unpackhi_epi8(V, Zero));
    i += 16;
  }
  return widen_ascii_utf16_swar(Src + i, DstBytes + i * 2, Count - i);
}

#else

[[nodiscard]] inline bool narrow_utf16_ascii_simd(const uint8_t* SrcBytes, uint8_t* Dst,
                                                  size_t Count) noexcept {
  return narrow_utf16_ascii_swar(SrcBytes, Dst, Count);
}

[[nodiscard]] inline bool widen_ascii_utf16_simd(const uint8_t* Src, uint8_t* DstBytes,
                                                 size_t Count) noexcept {
  return widen_ascii_utf16_swar(Src, DstBytes, Count);
}

#endif

// ============================================================================
// Fast FString Direct Wire Encoding (Single-Pass SIMD ASCII + UTF-8 Fallback)
// ============================================================================

[[nodiscard]] inline const char* write_fstring_payload(FastWriter& w, const FString& val) {
  const int32 Len = val.Len();
  if (Len <= 0) {
    w.write_byte(1u);  // varint(0) == 0x01
    return nullptr;
  }
  const TCHAR* Ptr = *val;
  if constexpr (sizeof(TCHAR) == 2) {
    const size_t ByteLen = static_cast<size_t>(Len);
    w.ensure(9 + ByteLen);
    uint8_t* StartPtr = w.raw_cur();
    uint8_t* PayloadDst = write_varint_raw(StartPtr, ByteLen);
    if (narrow_utf16_ascii_simd(reinterpret_cast<const uint8_t*>(Ptr), PayloadDst, ByteLen))
        [[likely]] {
      w.set_raw_cur(PayloadDst + ByteLen);
      return nullptr;
    }
  } else if constexpr (sizeof(TCHAR) == 4) {
    const size_t ByteLen = static_cast<size_t>(Len);
    w.ensure(9 + ByteLen);
    uint8_t* StartPtr = w.raw_cur();
    uint8_t* PayloadDst = write_varint_raw(StartPtr, ByteLen);
    bool AllAscii = true;
    for (int32 i = 0; i < Len; ++i) {
      const uint32_t Cp = static_cast<uint32_t>(Ptr[i]);
      if (Cp >= 0x80u) [[unlikely]] {
        AllAscii = false;
        break;
      }
      PayloadDst[i] = static_cast<uint8_t>(Cp);
    }
    if (AllAscii) [[likely]] {
      w.set_raw_cur(PayloadDst + ByteLen);
      return nullptr;
    }
  }
  std::string Utf8;
  if (!AppendFStringAsUtf8(val, Utf8)) [[unlikely]] {
    return "omnibuf: FString contains invalid UTF-16/UTF-32 surrogate";
  }
  w.write_varint(Utf8.size());
  w.write_bytes(Utf8.data(), Utf8.size());
  return nullptr;
}

template <uint32_t FieldNum>
[[nodiscard]] inline const char* write_tagged_fstring(FastWriter& w, const FString& val) {
  const int32 Len = val.Len();
  if constexpr (sizeof(TCHAR) == 2) {
    constexpr uint64_t kTag = (static_cast<uint64_t>(FieldNum) << 4) | WireString;
    constexpr size_t kTagLen = varint_size(kTag);
    if (Len <= 0) {
      w.ensure(kTagLen + 1);
      uint8_t* P = write_const_varint_raw<kTag>(w.raw_cur());
      *P++ = 1u;
      w.set_raw_cur(P);
      return nullptr;
    }
    const size_t ByteLen = static_cast<size_t>(Len);
    w.ensure(kTagLen + 9 + ByteLen);
    uint8_t* P = write_const_varint_raw<kTag>(w.raw_cur());
    uint8_t* PayloadDst = write_varint_raw(P, ByteLen);
    if (narrow_utf16_ascii_simd(reinterpret_cast<const uint8_t*>(*val), PayloadDst, ByteLen))
        [[likely]] {
      w.set_raw_cur(PayloadDst + ByteLen);
      return nullptr;
    }
    w.set_raw_cur(P);
    std::string Utf8;
    if (!AppendFStringAsUtf8(val, Utf8)) [[unlikely]] {
      return "omnibuf: FString contains invalid UTF-16/UTF-32 surrogate";
    }
    w.write_varint(Utf8.size());
    w.write_bytes(Utf8.data(), Utf8.size());
    return nullptr;
  } else {
    w.write_tag_const<FieldNum, WireString>();
    return write_fstring_payload(w, val);
  }
}

// Single-pass SIMD ASCII validation + UTF-8 -> UTF-16 decode straight into FString buffer.
[[nodiscard]] inline PosStep decode_fstring_slice_fast(std::span<const uint8_t> data, size_t pos,
                                                       FString& out) {
  const auto s_res = read_len_slice_fast(data, pos, 0);
  if (!s_res) [[unlikely]] {
    return {0, s_res.err};
  }
  if (s_res.len == 0) {
    out.Reset();
    return {s_res.next_pos, nullptr};
  }
  if (!SizeAddFitsInt32(s_res.len, 1u)) [[unlikely]] {
    out.Reset();
    return {0, "omnibuf: WireString length exceeds INT32_MAX"};
  }
  if constexpr (sizeof(TCHAR) == 2) {
    TCHAR* Dst = prepare_fstring_write_buffer(out, s_res.len);
    if (Dst == nullptr) [[unlikely]] {
      out.Reset();
      return {0, "omnibuf: WireString length exceeds INT32_MAX"};
    }
    if (widen_ascii_utf16_simd(s_res.ptr, reinterpret_cast<uint8_t*>(Dst), s_res.len)) [[likely]] {
      return {s_res.next_pos, nullptr};
    }
  }
  if (!is_valid_utf8(s_res.span())) [[unlikely]] {
    out.Reset();
    return {0, "omnibuf: invalid UTF-8 in WireString"};
  }
  const std::string_view sv(reinterpret_cast<const char*>(s_res.ptr), s_res.len);
  if (!AssignFStringFromValidUtf8(sv, out)) [[unlikely]] {
    return {0, "omnibuf: failed decoding UTF-8 into FString"};
  }
  return {s_res.next_pos, nullptr};
}

// ============================================================================
// Recursive Encoder (UE Types + STL Types)
// ============================================================================

template <typename T, bool CheckLarge = true>
[[nodiscard]] inline const char* encode_ue_submsg_body(FastWriter& w, const T& msg,
                                                       MarshalOptions opts, int depth = 0);

template <typename ValT, WireOverride Override>
[[nodiscard]] inline const char* encode_ue_scalar_payload(FastWriter& w, const ValT& val) {
  constexpr uint8_t wt = ue_scalar_wire_type<ValT, Override>();
  if constexpr (wt == WireBoolFalse) {
    w.write_byte(val ? uint8_t{1} : uint8_t{0});
  } else if constexpr (wt == WireUint) {
    w.write_varint(static_cast<uint64_t>(val));
  } else if constexpr (wt == WireSint) {
    w.write_varint(encode_zigzag(static_cast<int64_t>(val)));
  } else if constexpr (wt == WireFixed32 || wt == WireSfixed32) {
    w.write_u32_raw(static_cast<uint32_t>(val));
  } else if constexpr (wt == WireFixed64 || wt == WireSfixed64) {
    w.write_u64_raw(static_cast<uint64_t>(val));
  } else if constexpr (wt == WireFloat32) {
    w.write_u32_raw(float32_to_bits(val));
  } else if constexpr (wt == WireFloat64) {
    w.write_u64_raw(float64_to_bits(val));
  } else if constexpr (std::is_same_v<ValT, FString>) {
    return write_fstring_payload(w, val);
  } else if constexpr (std::is_same_v<ValT, FName>) {
    if (val.IsNone()) {
      w.write_byte(1u);
      return nullptr;
    }
    return write_fstring_payload(w, val.ToString());
  } else if constexpr (omnibuf::detail::IsStringLikeV<ValT>) {
    if (!is_valid_utf8(val)) [[unlikely]] {
      return "omnibuf: string field contains invalid UTF-8";
    }
    w.write_varint(val.size());
    w.write_bytes(val.data(), val.size());
  } else if constexpr (IsTByteArray<ValT>::value) {
    const size_t N = static_cast<size_t>(val.Num());
    w.write_varint(N);
    if (N > 0) {
      w.write_bytes(val.GetData(), N);
    }
  } else if constexpr (omnibuf::detail::IsBytesLikeV<ValT>) {
    w.write_varint(val.size());
    if (!val.empty()) {
      w.write_bytes(val.data(), val.size());
    }
  }
  return nullptr;
}

template <uint32_t FieldNum, typename ValT, WireOverride Override>
[[nodiscard]] inline const char* encode_ue_tagged_scalar(FastWriter& w, const ValT& val) {
  constexpr uint8_t wt = ue_scalar_wire_type<ValT, Override>();
  if constexpr (std::is_same_v<ValT, bool>) {
    w.write_tagged_bool<FieldNum>(val);
  } else if constexpr (wt == WireUint) {
    w.write_tagged_varint<FieldNum, WireUint>(static_cast<uint64_t>(val));
  } else if constexpr (wt == WireSint) {
    w.write_tagged_varint<FieldNum, WireSint>(encode_zigzag(static_cast<int64_t>(val)));
  } else if constexpr (wt == WireFixed32 || wt == WireSfixed32) {
    w.write_tagged_u32<FieldNum, wt>(static_cast<uint32_t>(val));
  } else if constexpr (wt == WireFixed64 || wt == WireSfixed64) {
    w.write_tagged_u64<FieldNum, wt>(static_cast<uint64_t>(val));
  } else if constexpr (wt == WireFloat32) {
    w.write_tagged_u32<FieldNum, WireFloat32>(float32_to_bits(val));
  } else if constexpr (wt == WireFloat64) {
    w.write_tagged_u64<FieldNum, WireFloat64>(float64_to_bits(val));
  } else if constexpr (std::is_same_v<ValT, FString>) {
    return write_tagged_fstring<FieldNum>(w, val);
  } else if constexpr (std::is_same_v<ValT, FName>) {
    w.write_tag_const<FieldNum, WireString>();
    if (val.IsNone()) {
      w.write_byte(1u);
      return nullptr;
    }
    return write_fstring_payload(w, val.ToString());
  } else if constexpr (omnibuf::detail::IsStringLikeV<ValT>) {
    if (!is_valid_utf8(val)) [[unlikely]] {
      return "omnibuf: string field contains invalid UTF-8";
    }
    w.write_tagged_bytes<FieldNum, WireString>(val.data(), val.size());
  } else if constexpr (IsTByteArray<ValT>::value) {
    w.write_tagged_bytes<FieldNum, WireBytes>(val.GetData(), static_cast<size_t>(val.Num()));
  } else if constexpr (omnibuf::detail::IsBytesLikeV<ValT>) {
    w.write_tagged_bytes<FieldNum, WireBytes>(val.data(), val.size());
  }
  return nullptr;
}

template <WireOverride Override, WireOverride KeyOverride, bool CheckLarge, typename SeqT>
[[nodiscard]] inline const char* encode_ue_sequence_payload(FastWriter& w, const SeqT& value,
                                                            MarshalOptions opts, int depth);

template <WireOverride Override, WireOverride KeyOverride, bool CheckLarge, typename MapT>
[[nodiscard]] inline const char* encode_ue_map_payload(FastWriter& w, const MapT& value,
                                                       MarshalOptions opts, int depth);

template <WireOverride Override, WireOverride KeyOverride, bool CheckLarge, typename ValT>
[[nodiscard]] inline const char* encode_ue_container_elem(FastWriter& w, const ValT& val,
                                                          MarshalOptions opts, int depth) {
  if constexpr (IsSubMsgLikeV<ValT>) {
    if constexpr (!CheckLarge) {
      const size_t len_pos = w.reserve_len_2b();
      const char* err = encode_ue_submsg_body<ValT, false>(w, val, opts, depth + 1);
      if (err != nullptr) [[unlikely]]
        return err;
      w.backpatch_len(len_pos);
      return nullptr;
    } else {
      const size_t sub_hint = ue_submsg_size_hint(val, 1);
      const bool use_4b = sub_hint > 16383u;
      const size_t len_pos = w.reserve_len_hint(sub_hint);
      const char* err = use_4b ? encode_ue_submsg_body<ValT, true>(w, val, opts, depth + 1)
                               : encode_ue_submsg_body<ValT, false>(w, val, opts, depth + 1);
      if (err != nullptr) [[unlikely]]
        return err;
      w.backpatch_len_hint(len_pos, use_4b);
      return nullptr;
    }
  } else if constexpr (IsSmartPtrLikeV<ValT>) {
    using Inner = typename UnrealPointee<ValT>::type;
    if (depth + 1 > MAX_CONTAINER_DEPTH) [[unlikely]] {
      return "omnibuf: message nesting depth exceeds max_depth";
    }
    if constexpr (!CheckLarge) {
      const size_t len_pos = w.reserve_len_2b();
      if (static_cast<bool>(val)) {
        const char* err = encode_ue_submsg_body<Inner, false>(w, *val, opts, depth + 1);
        if (err != nullptr) [[unlikely]]
          return err;
      }
      w.backpatch_len(len_pos);
      return nullptr;
    } else {
      const size_t sub_hint = static_cast<bool>(val) ? ue_submsg_size_hint(*val, 1) : 0;
      const bool use_4b = sub_hint > 16383u;
      const size_t len_pos = w.reserve_len_hint(sub_hint);
      if (static_cast<bool>(val)) {
        const char* err = use_4b ? encode_ue_submsg_body<Inner, true>(w, *val, opts, depth + 1)
                                 : encode_ue_submsg_body<Inner, false>(w, *val, opts, depth + 1);
        if (err != nullptr) [[unlikely]]
          return err;
      }
      w.backpatch_len_hint(len_pos, use_4b);
      return nullptr;
    }
  } else if constexpr (IsAnySequenceV<ValT>) {
    return encode_ue_sequence_payload<Override, KeyOverride, CheckLarge>(w, val, opts, depth + 1);
  } else if constexpr (IsAnyMapContainerV<ValT>) {
    return encode_ue_map_payload<Override, KeyOverride, CheckLarge>(w, val, opts, depth + 1);
  } else {
    return encode_ue_scalar_payload<ValT, Override>(w, val);
  }
}

template <WireOverride Override, WireOverride KeyOverride, bool CheckLarge, typename SeqT>
[[nodiscard]] inline const char* encode_ue_sequence_payload(FastWriter& w, const SeqT& value,
                                                            MarshalOptions opts, int depth) {
  if (depth > MAX_CONTAINER_DEPTH) [[unlikely]] {
    return "omnibuf: array nesting depth exceeds max_depth";
  }
  using Elem = typename SequenceElem<SeqT>::type;
  constexpr uint8_t elem_wt = ue_container_value_wire_type<Elem, Override>();
  const size_t count = ue_len(value);

  if constexpr (!IsSubMsgLikeV<Elem> && !IsSmartPtrLikeV<Elem> && !IsAnySequenceV<Elem> &&
                !IsAnyMapContainerV<Elem> && !IsAnyStringV<Elem> && !IsAnyBytesV<Elem> &&
                !std::is_same_v<Elem, bool>) {
    const Elem* data_ptr = ue_data(value);
    const std::span<const Elem> sp(data_ptr, count);
    if constexpr (elem_wt == WireUint) {
      encode_uint_arr(w, sp);
      return nullptr;
    } else if constexpr (elem_wt == WireSint) {
      encode_sint_arr(w, sp);
      return nullptr;
    } else if constexpr (elem_wt == WireFixed32 || elem_wt == WireSfixed32) {
      encode_fixed32_arr(w, sp, elem_wt);
      return nullptr;
    } else if constexpr (elem_wt == WireFixed64 || elem_wt == WireSfixed64) {
      encode_fixed64_arr(w, sp, elem_wt);
      return nullptr;
    } else if constexpr (std::is_same_v<Elem, float> && elem_wt == WireFloat32) {
      encode_float32_arr(w, sp);
      return nullptr;
    } else if constexpr (std::is_same_v<Elem, double> && elem_wt == WireFloat64) {
      encode_float64_arr(w, sp);
      return nullptr;
    }
  }

  size_t body_hint = 0;
  if constexpr (CheckLarge) {
    body_hint = 1 + varint_size(count);
    for (const auto& elem : value) {
      body_hint += ue_elem_size_hint<Override, KeyOverride>(elem, 1);
      if (body_hint > 16383u)
        break;
    }
  }
  const bool use_4b = CheckLarge && (body_hint > 16383u);
  const size_t len_pos = use_4b ? w.reserve_len_hint(body_hint) : w.reserve_len_2b();
  w.write_byte(elem_wt);
  w.write_varint(count);
  for (const auto& elem : value) {
    const char* err =
        use_4b ? encode_ue_container_elem<Override, KeyOverride, true>(w, elem, opts, depth)
               : encode_ue_container_elem<Override, KeyOverride, false>(w, elem, opts, depth);
    if (err != nullptr) [[unlikely]]
      return err;
  }
  w.backpatch_len_hint(len_pos, use_4b);
  return nullptr;
}

template <WireOverride Override, WireOverride KeyOverride, bool CheckLarge, typename MapT>
[[nodiscard]] inline const char* encode_ue_map_payload(FastWriter& w, const MapT& value,
                                                       MarshalOptions opts, int depth) {
  if (depth > MAX_CONTAINER_DEPTH) [[unlikely]] {
    return "omnibuf: map nesting depth exceeds max_depth";
  }
  using K = typename MapTypes<MapT>::key_type;
  using V = typename MapTypes<MapT>::mapped_type;
  constexpr uint8_t key_wt = ue_scalar_wire_type<K, KeyOverride>();
  static_assert(is_valid_map_key_wire_type(key_wt), "Unsupported OmniBuf WireMap key type");
  constexpr uint8_t val_wt = ue_container_value_wire_type<V, Override>();

  const size_t count = ue_len(value);
  size_t body_hint = 0;
  if constexpr (CheckLarge) {
    body_hint = 2 + varint_size(count);
    if constexpr (IsTMap<MapT>::value) {
      for (const auto& pair : value) {
        body_hint += ue_elem_size_hint<KeyOverride, KeyOverride>(pair.Key, 1);
        body_hint += ue_elem_size_hint<Override, KeyOverride>(pair.Value, 1);
        if (body_hint > 16383u)
          break;
      }
    } else {
      for (const auto& [k, v] : value) {
        body_hint += ue_elem_size_hint<KeyOverride, KeyOverride>(k, 1);
        body_hint += ue_elem_size_hint<Override, KeyOverride>(v, 1);
        if (body_hint > 16383u)
          break;
      }
    }
  }

  const bool use_4b = CheckLarge && (body_hint > 16383u);
  const size_t len_pos = use_4b ? w.reserve_len_hint(body_hint) : w.reserve_len_2b();
  w.write_byte(key_wt);
  w.write_byte(val_wt);
  w.write_varint(count);

  // TMap and unordered_map are unsorted; FString/FName keys must be sorted in canonical
  // UTF-8 byte order (never UTF-16 code unit order) to match OmniBuf WireMap determinism.
  if constexpr (IsUnrealStringV<K>) {
    struct EncodedEntry {
      std::string utf8_key;
      const V* val_ptr;
    };
    std::vector<EncodedEntry> entries;
    entries.reserve(count);
    if constexpr (IsTMap<MapT>::value) {
      for (const auto& pair : value) {
        std::string utf8;
        if constexpr (std::is_same_v<K, FName>) {
          if (!pair.Key.IsNone() && !AppendFStringAsUtf8(pair.Key.ToString(), utf8)) {
            return "omnibuf: invalid UTF-16 surrogate in FName map key";
          }
        } else {
          if (!AppendFStringAsUtf8(pair.Key, utf8)) {
            return "omnibuf: invalid UTF-16 surrogate in FString map key";
          }
        }
        entries.push_back(EncodedEntry{std::move(utf8), &pair.Value});
      }
    } else {
      for (const auto& [k, v] : value) {
        std::string utf8;
        if constexpr (std::is_same_v<K, FName>) {
          if (!k.IsNone() && !AppendFStringAsUtf8(k.ToString(), utf8)) {
            return "omnibuf: invalid UTF-16 surrogate in FName map key";
          }
        } else {
          if (!AppendFStringAsUtf8(k, utf8)) {
            return "omnibuf: invalid UTF-16 surrogate in FString map key";
          }
        }
        entries.push_back(EncodedEntry{std::move(utf8), &v});
      }
    }
    if (opts.deterministic && entries.size() > 1) {
      std::sort(entries.begin(), entries.end(), [](const EncodedEntry& a, const EncodedEntry& b) {
        return a.utf8_key < b.utf8_key;
      });
    }
    for (const auto& e : entries) {
      w.write_varint(e.utf8_key.size());
      w.write_bytes(e.utf8_key.data(), e.utf8_key.size());
      const char* v_err =
          use_4b
              ? encode_ue_container_elem<Override, KeyOverride, true>(w, *e.val_ptr, opts, depth)
              : encode_ue_container_elem<Override, KeyOverride, false>(w, *e.val_ptr, opts, depth);
      if (v_err != nullptr) [[unlikely]]
        return v_err;
    }
    w.backpatch_len_hint(len_pos, use_4b);
    return nullptr;
  } else if constexpr (IsTMap<MapT>::value || omnibuf::detail::IsStdUnorderedMap<MapT>::value) {
    if (opts.deterministic && count > 1) {
      struct EntryPtr {
        const K* k;
        const V* v;
      };
      std::vector<EntryPtr> sorted;
      sorted.reserve(count);
      if constexpr (IsTMap<MapT>::value) {
        for (const auto& pair : value) {
          sorted.push_back(EntryPtr{&pair.Key, &pair.Value});
        }
      } else {
        for (const auto& [k, v] : value) {
          sorted.push_back(EntryPtr{&k, &v});
        }
      }
      std::sort(sorted.begin(), sorted.end(),
                [](const EntryPtr& a, const EntryPtr& b) { return *(a.k) < *(b.k); });
      for (const auto& e : sorted) {
        const char* k_err = encode_ue_scalar_payload<K, KeyOverride>(w, *e.k);
        if (k_err != nullptr) [[unlikely]]
          return k_err;
        const char* v_err =
            use_4b ? encode_ue_container_elem<Override, KeyOverride, true>(w, *e.v, opts, depth)
                   : encode_ue_container_elem<Override, KeyOverride, false>(w, *e.v, opts, depth);
        if (v_err != nullptr) [[unlikely]]
          return v_err;
      }
      w.backpatch_len_hint(len_pos, use_4b);
      return nullptr;
    }
  }

  if constexpr (IsTMap<MapT>::value) {
    for (const auto& pair : value) {
      const char* k_err = encode_ue_scalar_payload<K, KeyOverride>(w, pair.Key);
      if (k_err != nullptr) [[unlikely]]
        return k_err;
      const char* v_err =
          use_4b
              ? encode_ue_container_elem<Override, KeyOverride, true>(w, pair.Value, opts, depth)
              : encode_ue_container_elem<Override, KeyOverride, false>(w, pair.Value, opts, depth);
      if (v_err != nullptr) [[unlikely]]
        return v_err;
    }
  } else {
    for (const auto& [k, v] : value) {
      const char* k_err = encode_ue_scalar_payload<K, KeyOverride>(w, k);
      if (k_err != nullptr) [[unlikely]]
        return k_err;
      const char* v_err =
          use_4b ? encode_ue_container_elem<Override, KeyOverride, true>(w, v, opts, depth)
                 : encode_ue_container_elem<Override, KeyOverride, false>(w, v, opts, depth);
      if (v_err != nullptr) [[unlikely]]
        return v_err;
    }
  }
  w.backpatch_len_hint(len_pos, use_4b);
  return nullptr;
}

template <uint32_t FieldNum, WireOverride Override, WireOverride KeyOverride, bool CheckLarge,
          typename FieldT>
[[nodiscard]] inline const char* encode_ue_struct_field(FastWriter& w, const FieldT& value,
                                                        MarshalOptions opts, int depth) {
  if constexpr (IsSubMsgLikeV<FieldT>) {
    w.write_tag_const<FieldNum, WireSubMsg>();
    if constexpr (!CheckLarge) {
      const size_t len_pos = w.reserve_len_2b();
      const char* err = encode_ue_submsg_body<FieldT, false>(w, value, opts, depth + 1);
      if (err != nullptr) [[unlikely]]
        return err;
      w.backpatch_len(len_pos);
      return nullptr;
    } else {
      const size_t sub_hint = ue_submsg_size_hint(value, 1);
      const bool use_4b = sub_hint > 16383u;
      const size_t len_pos = w.reserve_len_hint(sub_hint);
      const char* err = use_4b ? encode_ue_submsg_body<FieldT, true>(w, value, opts, depth + 1)
                               : encode_ue_submsg_body<FieldT, false>(w, value, opts, depth + 1);
      if (err != nullptr) [[unlikely]]
        return err;
      w.backpatch_len_hint(len_pos, use_4b);
      return nullptr;
    }
  } else if constexpr (IsOptionalLikeV<FieldT> || IsSmartPtrLikeV<FieldT>) {
    if (!static_cast<bool>(value)) {
      return nullptr;
    }
    using Inner = typename UnrealPointee<FieldT>::type;
    if constexpr (IsSubMsgLikeV<Inner>) {
      w.write_tag_const<FieldNum, WireSubMsg>();
      if constexpr (!CheckLarge) {
        const size_t len_pos = w.reserve_len_2b();
        const char* err = encode_ue_submsg_body<Inner, false>(w, *value, opts, depth + 1);
        if (err != nullptr) [[unlikely]]
          return err;
        w.backpatch_len(len_pos);
        return nullptr;
      } else {
        const size_t sub_hint = ue_submsg_size_hint(*value, 1);
        const bool use_4b = sub_hint > 16383u;
        const size_t len_pos = w.reserve_len_hint(sub_hint);
        const char* err = use_4b ? encode_ue_submsg_body<Inner, true>(w, *value, opts, depth + 1)
                                 : encode_ue_submsg_body<Inner, false>(w, *value, opts, depth + 1);
        if (err != nullptr) [[unlikely]]
          return err;
        w.backpatch_len_hint(len_pos, use_4b);
        return nullptr;
      }
    } else {
      return encode_ue_struct_field<FieldNum, Override, KeyOverride, CheckLarge>(w, *value, opts,
                                                                                 depth);
    }
  } else if constexpr (IsAnySequenceV<FieldT>) {
    w.write_tag_const<FieldNum, WireArray>();
    return encode_ue_sequence_payload<Override, KeyOverride, CheckLarge>(w, value, opts, depth + 1);
  } else if constexpr (IsAnyMapContainerV<FieldT>) {
    w.write_tag_const<FieldNum, WireMap>();
    return encode_ue_map_payload<Override, KeyOverride, CheckLarge>(w, value, opts, depth + 1);
  } else {
    return encode_ue_tagged_scalar<FieldNum, FieldT, Override>(w, value);
  }
}

template <bool CheckLarge, typename T, typename FD>
inline void encode_one_ue_descriptor(FastWriter& w, const T& msg, MarshalOptions opts, int depth,
                                     const char*& err, const FD&) {
  if (err != nullptr)
    return;
  err = encode_ue_struct_field<FD::number, FD::wire_override, FD::key_wire_override, CheckLarge>(
      w, msg.*(FD::member), opts, depth);
}

template <typename T, bool CheckLarge>
[[nodiscard]] inline const char* encode_ue_submsg_body(FastWriter& w, const T& msg,
                                                       MarshalOptions opts, int depth) {
  if (depth > MAX_CONTAINER_DEPTH) [[unlikely]] {
    return "omnibuf: message nesting depth exceeds max_depth";
  }
  if constexpr (std::is_same_v<T, FColor>) {
    w.write_tagged_varint<1, WireUint>(static_cast<uint64_t>(msg.R));
    w.write_tagged_varint<2, WireUint>(static_cast<uint64_t>(msg.G));
    w.write_tagged_varint<3, WireUint>(static_cast<uint64_t>(msg.B));
    w.write_tagged_varint<4, WireUint>(static_cast<uint64_t>(msg.A));
    return nullptr;
  } else if constexpr (std::is_same_v<T, FTransform>) {
    const FQuat Rot = msg.GetRotation();
    const FVector Trans = msg.GetTranslation();
    const FVector Scale = msg.GetScale3D();
    const char* err =
        encode_ue_struct_field<1, WireOverride::Default, WireOverride::Default, CheckLarge>(
            w, Rot, opts, depth);
    if (err != nullptr)
      return err;
    err = encode_ue_struct_field<2, WireOverride::Default, WireOverride::Default, CheckLarge>(
        w, Trans, opts, depth);
    if (err != nullptr)
      return err;
    return encode_ue_struct_field<3, WireOverride::Default, WireOverride::Default, CheckLarge>(
        w, Scale, opts, depth);
  } else {
    static_assert(omnibuf::detail::validate_struct_fields<T>(),
                  "StructTraits<T>::fields() has out-of-range or duplicate field numbers");
    const auto fields = StructTraits<T>::fields();
    const char* err = nullptr;
    std::apply(
        [&](const auto&... fd) {
          (encode_one_ue_descriptor<CheckLarge>(w, msg, opts, depth, err, fd), ...);
        },
        fields);
    return err;
  }
}

// ============================================================================
// Recursive Decoder (UE Types + STL Types)
// ============================================================================

template <typename T>
[[nodiscard]] inline const char* decode_ue_submsg_body(std::span<const uint8_t> data, T& msg,
                                                       int depth, bool merge, DecodeState& state,
                                                       bool is_fresh = false);

template <typename FieldT>
inline void clear_ue_member(FieldT& field_ref) {
  if constexpr (std::is_same_v<FieldT, FColor>) {
    field_ref = FColor(0, 0, 0, 0);
  } else if constexpr (std::is_same_v<FieldT, FTransform>) {
    field_ref = FTransform();
  } else if constexpr (RegisteredStruct<FieldT>) {
    const auto fields = StructTraits<FieldT>::fields();
    std::apply([&](const auto&... fd) { (clear_ue_member(field_ref.*(fd.member)), ...); }, fields);
  } else if constexpr (IsTOptional<FieldT>::value || IsTUniquePtr<FieldT>::value) {
    field_ref.Reset();
  } else if constexpr (omnibuf::detail::IsStdOptional<FieldT>::value ||
                       omnibuf::detail::IsUniquePtr<FieldT>::value ||
                       omnibuf::detail::IsBox<FieldT>::value) {
    field_ref.reset();
  } else if constexpr (IsTArray<FieldT>::value || IsTMap<FieldT>::value) {
    field_ref.Reset();
  } else if constexpr (std::is_same_v<FieldT, FString>) {
    field_ref.Reset();
  } else if constexpr (std::is_same_v<FieldT, FName>) {
    field_ref = NAME_None;
  } else if constexpr (omnibuf::detail::IsStdVector<FieldT>::value ||
                       omnibuf::detail::IsAnyMapV<FieldT> ||
                       omnibuf::detail::IsBasicString<FieldT>::value) {
    field_ref.clear();
  } else {
    field_ref = FieldT{};
  }
}

template <typename ValT, WireOverride Override>
[[nodiscard]] inline PosStep decode_ue_scalar_payload(std::span<const uint8_t> data, size_t pos,
                                                      ValT& out) {
  constexpr uint8_t wt = ue_scalar_wire_type<ValT, Override>();
  if constexpr (wt == WireBoolFalse) {
    if (pos >= data.size() || data[pos] > 1u) [[unlikely]] {
      return {0, "omnibuf: invalid bool byte"};
    }
    out = (data[pos] == 1u);
    return {pos + 1, nullptr};
  } else if constexpr (wt == WireUint) {
    uint64_t v = 0;
    if (!read_varint_fast(data.data(), data.size(), pos, v)) [[unlikely]] {
      return {0, "omnibuf: truncated WireUint"};
    }
    out = static_cast<ValT>(v);
    return {pos, nullptr};
  } else if constexpr (wt == WireSint) {
    uint64_t v = 0;
    if (!read_varint_fast(data.data(), data.size(), pos, v)) [[unlikely]] {
      return {0, "omnibuf: truncated WireSint"};
    }
    if constexpr (std::is_enum_v<ValT>) {
      out = static_cast<ValT>(static_cast<std::underlying_type_t<ValT>>(decode_zigzag(v)));
    } else {
      out = static_cast<ValT>(decode_zigzag(v));
    }
    return {pos, nullptr};
  } else if constexpr (wt == WireFixed32 || wt == WireSfixed32) {
    if (data.size() - pos < 4) [[unlikely]]
      return {0, "omnibuf: truncated 32-bit fixed"};
    const uint32_t bits = read_u32_le(data.data() + pos);
    if constexpr (omnibuf::detail::IsSignedScalarV<ValT>) {
      out = static_cast<ValT>(static_cast<int32_t>(bits));
    } else {
      out = static_cast<ValT>(bits);
    }
    return {pos + 4, nullptr};
  } else if constexpr (wt == WireFixed64 || wt == WireSfixed64) {
    if (data.size() - pos < 8) [[unlikely]]
      return {0, "omnibuf: truncated 64-bit fixed"};
    const uint64_t bits = read_u64_le(data.data() + pos);
    if constexpr (omnibuf::detail::IsSignedScalarV<ValT>) {
      out = static_cast<ValT>(static_cast<int64_t>(bits));
    } else {
      out = static_cast<ValT>(bits);
    }
    return {pos + 8, nullptr};
  } else if constexpr (wt == WireFloat32) {
    if (data.size() - pos < 4) [[unlikely]]
      return {0, "omnibuf: truncated float32"};
    out = bits_to_float32(read_u32_le(data.data() + pos));
    return {pos + 4, nullptr};
  } else if constexpr (wt == WireFloat64) {
    if (data.size() - pos < 8) [[unlikely]]
      return {0, "omnibuf: truncated float64"};
    out = bits_to_float64(read_u64_le(data.data() + pos));
    return {pos + 8, nullptr};
  } else if constexpr (std::is_same_v<ValT, FString>) {
    return decode_fstring_slice_fast(data, pos, out);
  } else if constexpr (std::is_same_v<ValT, FName>) {
    FString tmp;
    const auto f_res = decode_fstring_slice_fast(data, pos, tmp);
    if (!f_res) [[unlikely]] {
      return f_res;
    }
    out = tmp.IsEmpty() ? FName(NAME_None) : FName(*tmp);
    return f_res;
  } else if constexpr (omnibuf::detail::IsStringLikeV<ValT>) {
    const auto s_res = read_str_slice_fast(data, pos);
    if (!s_res) [[unlikely]]
      return {0, s_res.err};
    if constexpr (std::is_same_v<ValT, std::string_view>) {
      out = std::string_view(reinterpret_cast<const char*>(s_res.ptr), s_res.len);
    } else {
      out.assign(reinterpret_cast<const char*>(s_res.ptr), s_res.len);
    }
    return {s_res.next_pos, nullptr};
  } else if constexpr (IsTByteArray<ValT>::value) {
    const auto b_res = read_len_slice_fast(data, pos, 0);
    if (!b_res) [[unlikely]]
      return {0, b_res.err};
    if (!SizeFitsInt32(b_res.len)) [[unlikely]]
      return {0, "omnibuf: WireBytes length exceeds INT32_MAX"};
    out.SetNumUninitialized(static_cast<int32>(b_res.len));
    if (b_res.len > 0) {
      std::memcpy(out.GetData(), b_res.ptr, b_res.len);
    }
    return {b_res.next_pos, nullptr};
  } else if constexpr (omnibuf::detail::IsBytesLikeV<ValT>) {
    const auto b_res = read_len_slice_fast(data, pos, 0);
    if (!b_res) [[unlikely]]
      return {0, b_res.err};
    if constexpr (std::is_same_v<ValT, std::span<const uint8_t>>) {
      out = std::span<const uint8_t>(b_res.ptr, b_res.len);
    } else {
      out.assign(b_res.ptr, b_res.ptr + b_res.len);
    }
    return {b_res.next_pos, nullptr};
  }
}

template <WireOverride Override, WireOverride KeyOverride, typename SeqT>
[[nodiscard]] inline const char* decode_ue_sequence_body(std::span<const uint8_t> body,
                                                         SeqT& field_ref, int depth,
                                                         DecodeState& state);

template <WireOverride Override, WireOverride KeyOverride, typename MapT>
[[nodiscard]] inline const char* decode_ue_map_body(std::span<const uint8_t> body, MapT& field_ref,
                                                    int depth, DecodeState& state);

template <WireOverride Override, WireOverride KeyOverride, typename ValT>
[[nodiscard]] inline PosStep decode_ue_container_elem(std::span<const uint8_t> body, size_t p,
                                                      ValT& out, int depth, DecodeState& state) {
  if constexpr (IsSubMsgLikeV<ValT>) {
    const auto elem_slice = read_len_slice_fast(body, p, 0);
    if (!elem_slice) [[unlikely]]
      return {0, elem_slice.err};
    const char* err = decode_ue_submsg_body(elem_slice.span(), out, depth + 1, false, state, true);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {elem_slice.next_pos, nullptr};
  } else if constexpr (IsTUniquePtr<ValT>::value) {
    using Inner = typename UnrealPointee<ValT>::type;
    const auto elem_slice = read_len_slice_fast(body, p, 0);
    if (!elem_slice) [[unlikely]]
      return {0, elem_slice.err};
    out = MakeUnique<Inner>();
    const char* err = decode_ue_submsg_body(elem_slice.span(), *out, depth + 1, false, state, true);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {elem_slice.next_pos, nullptr};
  } else if constexpr (omnibuf::detail::IsUniquePtr<ValT>::value) {
    using Inner = typename UnrealPointee<ValT>::type;
    const auto elem_slice = read_len_slice_fast(body, p, 0);
    if (!elem_slice) [[unlikely]]
      return {0, elem_slice.err};
    out = std::make_unique<Inner>();
    const char* err = decode_ue_submsg_body(elem_slice.span(), *out, depth + 1, false, state, true);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {elem_slice.next_pos, nullptr};
  } else if constexpr (omnibuf::detail::IsBox<ValT>::value) {
    const auto elem_slice = read_len_slice_fast(body, p, 0);
    if (!elem_slice) [[unlikely]]
      return {0, elem_slice.err};
    auto& inner = out.emplace();
    const char* err =
        decode_ue_submsg_body(elem_slice.span(), inner, depth + 1, false, state, true);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {elem_slice.next_pos, nullptr};
  } else if constexpr (IsAnySequenceV<ValT>) {
    if (depth + 1 > state.opts.max_depth) [[unlikely]] {
      return {0, "omnibuf: nested array depth exceeds max_depth"};
    }
    const auto arr_slice = read_len_slice_fast(body, p, 2);
    if (!arr_slice) [[unlikely]]
      return {0, arr_slice.err};
    const char* err =
        decode_ue_sequence_body<Override, KeyOverride>(arr_slice.span(), out, depth + 1, state);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {arr_slice.next_pos, nullptr};
  } else if constexpr (IsAnyMapContainerV<ValT>) {
    if (depth + 1 > state.opts.max_depth) [[unlikely]] {
      return {0, "omnibuf: nested map depth exceeds max_depth"};
    }
    const auto map_slice = read_len_slice_fast(body, p, 3);
    if (!map_slice) [[unlikely]]
      return {0, map_slice.err};
    const char* err =
        decode_ue_map_body<Override, KeyOverride>(map_slice.span(), out, depth + 1, state);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {map_slice.next_pos, nullptr};
  } else {
    return decode_ue_scalar_payload<ValT, Override>(body, p, out);
  }
}

template <WireOverride Override, WireOverride KeyOverride, typename SeqT>
[[nodiscard]] inline const char* decode_ue_sequence_body(std::span<const uint8_t> body,
                                                         SeqT& field_ref, int depth,
                                                         DecodeState& state) {
  using Elem = typename SequenceElem<SeqT>::type;
  constexpr uint8_t exp_elem_wt = ue_container_value_wire_type<Elem, Override>();
  const auto hdr = parse_array_header(body);
  if (!hdr.ok || hdr.elem_wt != exp_elem_wt) [[unlikely]] {
    return "omnibuf: WireArray element type mismatch";
  }
  if (!state.charge_elements(hdr.count)) [[unlikely]] {
    return "omnibuf: WireArray exceeds max_total_elements";
  }
  const size_t body_len = body.size();
  const uint8_t* base = body.data();
  size_t p = hdr.pos;

  // SIMD / bulk fast paths for contiguous TArray<T> element types.
  if constexpr (IsUnrealArrayV<SeqT>) {
    const int32 old_num = field_ref.Num();
    const size_t old_sz = static_cast<size_t>(old_num);
    if constexpr (std::is_same_v<Elem, bool>) {
      if (body_len - p != hdr.count) [[unlikely]] {
        return "omnibuf: WireArray bool length mismatch";
      }
      if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
        return "omnibuf: TArray size exceeds INT32_MAX";
      }
      if (!omnibuf::detail::all_valid_bool_bytes(base + p, hdr.count)) [[unlikely]] {
        return "omnibuf: invalid bool byte in WireArray";
      }
      field_ref.SetNumUninitialized(static_cast<int32>(old_sz + hdr.count));
      if (hdr.count > 0) {
        std::memcpy(field_ref.GetData() + old_sz, base + p, hdr.count);
      }
      return nullptr;
    } else if constexpr (exp_elem_wt == WireUint && (std::integral<Elem> || std::is_enum_v<Elem>) &&
                         !std::is_same_v<Elem, bool>) {
      if (hdr.count > body_len - p) [[unlikely]] {
        return "omnibuf: truncated WireUint in WireArray";
      }
      if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
        return "omnibuf: TArray size exceeds INT32_MAX";
      }
      size_t decoded = 0;
      while (decoded < hdr.count) {
        const size_t chunk = std::min<size_t>(hdr.count - decoded, kMaxInitialReserve);
        const size_t chunk_start = old_sz + decoded;
        field_ref.SetNumUninitialized(static_cast<int32>(chunk_start + chunk));
        Elem* out = field_ref.GetData() + chunk_start;
        size_t i = 0;
        if constexpr (std::is_same_v<Elem, uint32_t>) {
          const size_t simd_limit = std::min(chunk, body_len - p);
          const size_t n1 = omnibuf::detail::decode_1b_varints_u32(base + p, out, simd_limit);
          i = n1;
          p += n1;
        }
        for (; i < chunk; ++i) {
          if (p >= body_len) [[unlikely]] {
            field_ref.SetNum(old_num);
            return "omnibuf: truncated WireUint in WireArray";
          }
          const uint8_t b0 = base[p];
          if ((b0 & 1u) != 0) [[likely]] {
            out[i] = static_cast<Elem>(b0 >> 1);
            ++p;
          } else if ((b0 & 2u) != 0 && p + 2 <= body_len) {
            out[i] = static_cast<Elem>(read_u16_le(base + p) >> 2);
            p += 2;
          } else if ((b0 & 4u) != 0 && p + 4 <= body_len) {
            out[i] = static_cast<Elem>(read_u32_le(base + p) >> 3);
            p += 4;
          } else if (b0 == 0 && p + 9 <= body_len) {
            out[i] = static_cast<Elem>(read_u64_le(base + p + 1));
            p += 9;
          } else {
            field_ref.SetNum(old_num);
            return "omnibuf: invalid WireUint in WireArray";
          }
        }
        decoded += chunk;
      }
      if (p != body_len) [[unlikely]] {
        field_ref.SetNum(old_num);
        return "omnibuf: WireArray trailing bytes";
      }
      return nullptr;
    } else if constexpr (exp_elem_wt == WireSint && (std::integral<Elem> || std::is_enum_v<Elem>) &&
                         !std::is_same_v<Elem, bool>) {
      if (hdr.count > body_len - p) [[unlikely]] {
        return "omnibuf: truncated WireSint in WireArray";
      }
      if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
        return "omnibuf: TArray size exceeds INT32_MAX";
      }
      size_t decoded = 0;
      while (decoded < hdr.count) {
        const size_t chunk = std::min<size_t>(hdr.count - decoded, kMaxInitialReserve);
        const size_t chunk_start = old_sz + decoded;
        field_ref.SetNumUninitialized(static_cast<int32>(chunk_start + chunk));
        Elem* out = field_ref.GetData() + chunk_start;
        size_t i = 0;
        if constexpr (std::is_same_v<Elem, int32_t>) {
          const size_t simd_limit = std::min(chunk, body_len - p);
          const size_t n1 = omnibuf::detail::decode_1b_varints_i32(base + p, out, simd_limit);
          i = n1;
          p += n1;
        }
        for (; i < chunk; ++i) {
          uint64_t v = 0;
          if (!read_varint_fast(base, body_len, p, v)) [[unlikely]] {
            field_ref.SetNum(old_num);
            return "omnibuf: truncated WireSint in WireArray";
          }
          if constexpr (std::is_enum_v<Elem>) {
            out[i] = static_cast<Elem>(static_cast<std::underlying_type_t<Elem>>(decode_zigzag(v)));
          } else {
            out[i] = static_cast<Elem>(decode_zigzag(v));
          }
        }
        decoded += chunk;
      }
      if (p != body_len) [[unlikely]] {
        field_ref.SetNum(old_num);
        return "omnibuf: WireArray trailing bytes";
      }
      return nullptr;
    } else if constexpr (!IsSubMsgLikeV<Elem> && !IsSmartPtrLikeV<Elem> && !IsAnySequenceV<Elem> &&
                         !IsAnyMapContainerV<Elem> && !IsAnyStringV<Elem> && !IsAnyBytesV<Elem> &&
                         (exp_elem_wt == WireFixed32 || exp_elem_wt == WireSfixed32 ||
                          exp_elem_wt == WireFloat32)) {
      if (hdr.count > (body_len - p) / 4 || body_len - p != hdr.count * 4) [[unlikely]] {
        return "omnibuf: invalid 32-bit WireArray length";
      }
      if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
        return "omnibuf: TArray size exceeds INT32_MAX";
      }
      field_ref.SetNumUninitialized(static_cast<int32>(old_sz + hdr.count));
      if constexpr (std::endian::native == std::endian::little && sizeof(Elem) == 4) {
        if (hdr.count > 0) {
          std::memcpy(field_ref.GetData() + old_sz, base + p, hdr.count * 4);
        }
      } else {
        Elem* out = field_ref.GetData() + old_sz;
        for (size_t i = 0; i < hdr.count; ++i) {
          const uint32_t bits = read_u32_le(base + p + i * 4);
          if constexpr (std::is_same_v<Elem, float>) {
            out[i] = bits_to_float32(bits);
          } else if constexpr (omnibuf::detail::IsSignedScalarV<Elem>) {
            out[i] = static_cast<Elem>(static_cast<int32_t>(bits));
          } else {
            out[i] = static_cast<Elem>(bits);
          }
        }
      }
      return nullptr;
    } else if constexpr (!IsSubMsgLikeV<Elem> && !IsSmartPtrLikeV<Elem> && !IsAnySequenceV<Elem> &&
                         !IsAnyMapContainerV<Elem> && !IsAnyStringV<Elem> && !IsAnyBytesV<Elem> &&
                         (exp_elem_wt == WireFixed64 || exp_elem_wt == WireSfixed64 ||
                          exp_elem_wt == WireFloat64)) {
      if (hdr.count > (body_len - p) / 8 || body_len - p != hdr.count * 8) [[unlikely]] {
        return "omnibuf: invalid 64-bit WireArray length";
      }
      if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
        return "omnibuf: TArray size exceeds INT32_MAX";
      }
      field_ref.SetNumUninitialized(static_cast<int32>(old_sz + hdr.count));
      if constexpr (std::endian::native == std::endian::little && sizeof(Elem) == 8) {
        if (hdr.count > 0) {
          std::memcpy(field_ref.GetData() + old_sz, base + p, hdr.count * 8);
        }
      } else {
        Elem* out = field_ref.GetData() + old_sz;
        for (size_t i = 0; i < hdr.count; ++i) {
          const uint64_t bits = read_u64_le(base + p + i * 8);
          if constexpr (std::is_same_v<Elem, double>) {
            out[i] = bits_to_float64(bits);
          } else if constexpr (omnibuf::detail::IsSignedScalarV<Elem>) {
            out[i] = static_cast<Elem>(static_cast<int64_t>(bits));
          } else {
            out[i] = static_cast<Elem>(bits);
          }
        }
      }
      return nullptr;
    } else if constexpr (std::is_same_v<Elem, FString>) {
      if (hdr.count <= 64u) [[likely]] {
        if (hdr.count > body_len - p) [[unlikely]] {
          return "omnibuf: truncated FString in WireArray";
        }
        if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
          return "omnibuf: TArray size exceeds INT32_MAX";
        }
        field_ref.SetNum(static_cast<int32>(old_sz + hdr.count));
        FString* out = field_ref.GetData() + old_sz;
        for (size_t i = 0; i < hdr.count; ++i) {
          const auto step = decode_fstring_slice_fast(body, p, out[i]);
          if (!step) [[unlikely]] {
            field_ref.SetNum(old_num);
            return step.err;
          }
          p = step.pos;
        }
        if (p != body_len) [[unlikely]] {
          field_ref.SetNum(old_num);
          return "omnibuf: WireArray trailing bytes";
        }
        return nullptr;
      }
    } else if constexpr (IsSubMsgLikeV<Elem>) {
      if (hdr.count <= 64u) [[likely]] {
        if (hdr.count > body_len - p) [[unlikely]] {
          return "omnibuf: truncated submessage in WireArray";
        }
        if (!SizeAddFitsInt32(old_sz, hdr.count)) [[unlikely]] {
          return "omnibuf: TArray size exceeds INT32_MAX";
        }
        field_ref.SetNum(static_cast<int32>(old_sz + hdr.count));
        Elem* out = field_ref.GetData() + old_sz;
        for (size_t i = 0; i < hdr.count; ++i) {
          const auto elem_slice = read_len_slice_fast(body, p, 0);
          if (!elem_slice) [[unlikely]] {
            field_ref.SetNum(old_num);
            return elem_slice.err;
          }
          const char* err =
              decode_ue_submsg_body(elem_slice.span(), out[i], depth + 1, false, state, true);
          if (err != nullptr) [[unlikely]] {
            field_ref.SetNum(old_num);
            return err;
          }
          p = elem_slice.next_pos;
        }
        if (p != body_len) [[unlikely]] {
          field_ref.SetNum(old_num);
          return "omnibuf: WireArray trailing bytes";
        }
        return nullptr;
      }
    }
  }

  const size_t remaining_bytes = body_len - p;
  if constexpr (IsUnrealArrayV<SeqT>) {
    const size_t cur_sz = static_cast<size_t>(field_ref.Num());
    if (!SizeAddFitsInt32(cur_sz, hdr.count)) [[unlikely]] {
      return "omnibuf: TArray size exceeds INT32_MAX";
    }
    const size_t target = omnibuf::bounded_reserve_target(
        static_cast<size_t>(field_ref.Max()), cur_sz, std::min<size_t>(hdr.count, remaining_bytes),
        kMaxInitialReserve);
    const size_t capped =
        std::min<size_t>(target, static_cast<size_t>(std::numeric_limits<int32>::max()));
    field_ref.Reserve(static_cast<int32>(capped));
  } else {
    const size_t target = omnibuf::bounded_reserve_target(
        field_ref.capacity(), field_ref.size(), std::min<size_t>(hdr.count, remaining_bytes),
        kMaxInitialReserve);
    field_ref.reserve(target);
  }

  for (size_t i = 0; i < hdr.count; ++i) {
    if constexpr (IsUnrealArrayV<SeqT>) {
      if constexpr (IsSubMsgLikeV<Elem>) {
        const auto elem_slice = read_len_slice_fast(body, p, 0);
        if (!elem_slice) [[unlikely]]
          return elem_slice.err;
        Elem& item = field_ref.Emplace_GetRef();
        const char* err =
            decode_ue_submsg_body(elem_slice.span(), item, depth + 1, false, state, true);
        if (err != nullptr) [[unlikely]]
          return err;
        p = elem_slice.next_pos;
      } else {
        Elem item{};
        const auto item_res =
            decode_ue_container_elem<Override, KeyOverride>(body, p, item, depth, state);
        if (!item_res) [[unlikely]]
          return item_res.err;
        field_ref.Add(std::move(item));
        p = item_res.pos;
      }
    } else {
      Elem item{};
      const auto item_res =
          decode_ue_container_elem<Override, KeyOverride>(body, p, item, depth, state);
      if (!item_res) [[unlikely]]
        return item_res.err;
      field_ref.push_back(std::move(item));
      p = item_res.pos;
    }
  }
  if (p != body_len) [[unlikely]]
    return "omnibuf: WireArray trailing bytes";
  return nullptr;
}

template <WireOverride Override, WireOverride KeyOverride, typename MapT>
[[nodiscard]] inline const char* decode_ue_map_body(std::span<const uint8_t> body, MapT& field_ref,
                                                    int depth, DecodeState& state) {
  const auto hdr = parse_map_header(body);
  if (!hdr.ok) [[unlikely]]
    return "omnibuf: invalid WireMap header";

  using K = typename MapTypes<MapT>::key_type;
  using V = typename MapTypes<MapT>::mapped_type;
  constexpr uint8_t exp_key_wt = ue_scalar_wire_type<K, KeyOverride>();
  constexpr uint8_t exp_val_wt = ue_container_value_wire_type<V, Override>();
  if (hdr.key_wt != exp_key_wt || hdr.val_wt != exp_val_wt) [[unlikely]] {
    return "omnibuf: WireMap key/value wire type mismatch";
  }
  if (!state.charge_elements(hdr.count)) [[unlikely]] {
    return "omnibuf: WireMap exceeds max_total_elements";
  }
  const size_t remaining_bytes = body.size() - hdr.pos;
  if constexpr (IsTMap<MapT>::value) {
    const size_t cur_sz = static_cast<size_t>(field_ref.Num());
    if (!SizeAddFitsInt32(cur_sz, hdr.count)) [[unlikely]] {
      return "omnibuf: TMap size exceeds INT32_MAX";
    }
    const size_t target = omnibuf::bounded_reserve_target(
        cur_sz, cur_sz, std::min<size_t>(hdr.count, remaining_bytes), kMaxInitialReserve);
    const size_t capped =
        std::min<size_t>(target, static_cast<size_t>(std::numeric_limits<int32>::max()));
    field_ref.Reserve(static_cast<int32>(capped));
  }

  size_t p = hdr.pos;
  for (size_t i = 0; i < hdr.count; ++i) {
    K key{};
    const auto k_res = decode_ue_scalar_payload<K, KeyOverride>(body, p, key);
    if (!k_res) [[unlikely]]
      return k_res.err;
    p = k_res.pos;
    V val{};
    const auto v_res = decode_ue_container_elem<Override, KeyOverride>(body, p, val, depth, state);
    if (!v_res) [[unlikely]]
      return v_res.err;
    if constexpr (IsTMap<MapT>::value) {
      field_ref.Add(std::move(key), std::move(val));
    } else {
      field_ref[std::move(key)] = std::move(val);
    }
    p = v_res.pos;
  }
  if (p != body.size()) [[unlikely]]
    return "omnibuf: WireMap trailing bytes";
  return nullptr;
}

template <WireOverride Override, WireOverride KeyOverride, typename FieldT>
[[nodiscard]] inline PosStep decode_matched_ue_field(std::span<const uint8_t> data, size_t pos,
                                                     uint8_t wt, FieldT& field_ref, int depth,
                                                     bool already_seen, bool& mark_seen,
                                                     DecodeState& state) {
  if constexpr (IsSubMsgLikeV<FieldT>) {
    if (wt != WireSubMsg) [[unlikely]] {
      return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    const auto sub_res = read_len_slice_fast(data, pos, 0);
    if (!sub_res) [[unlikely]]
      return {0, sub_res.err};
    mark_seen = true;
    const char* err =
        decode_ue_submsg_body(sub_res.span(), field_ref, depth + 1, already_seen, state);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {sub_res.next_pos, nullptr};
  } else if constexpr (IsOptionalLikeV<FieldT>) {
    using Inner = typename UnrealPointee<FieldT>::type;
    if constexpr (IsSubMsgLikeV<Inner>) {
      if (wt != WireSubMsg) [[unlikely]] {
        return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
      }
      const auto sub_res = read_len_slice_fast(data, pos, 0);
      if (!sub_res) [[unlikely]]
        return {0, sub_res.err};
      mark_seen = true;
      bool fresh = false;
      if (!static_cast<bool>(field_ref)) {
        if constexpr (IsTOptional<FieldT>::value) {
          field_ref.Emplace();
        } else {
          field_ref.emplace();
        }
        fresh = true;
      }
      const char* err =
          decode_ue_submsg_body(sub_res.span(), *field_ref, depth + 1, already_seen, state, fresh);
      if (err != nullptr) [[unlikely]]
        return {0, err};
      return {sub_res.next_pos, nullptr};
    } else if constexpr (IsAnySequenceV<Inner> || IsAnyMapContainerV<Inner>) {
      constexpr uint8_t exp_wt = IsAnySequenceV<Inner> ? WireArray : WireMap;
      if (wt != exp_wt) [[unlikely]] {
        return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
      }
      if (!static_cast<bool>(field_ref)) {
        if constexpr (IsTOptional<FieldT>::value) {
          field_ref.Emplace();
        } else {
          field_ref.emplace();
        }
      }
      return decode_matched_ue_field<Override, KeyOverride>(data, pos, wt, *field_ref, depth,
                                                            already_seen, mark_seen, state);
    } else {
      Inner tmp{};
      bool inner_seen = false;
      const auto res = decode_matched_ue_field<Override, KeyOverride>(
          data, pos, wt, tmp, depth, already_seen, inner_seen, state);
      if (!res) [[unlikely]]
        return res;
      if (inner_seen) {
        mark_seen = true;
        if constexpr (IsTOptional<FieldT>::value) {
          field_ref.Emplace(std::move(tmp));
        } else {
          field_ref = std::move(tmp);
        }
      }
      return res;
    }
  } else if constexpr (IsSmartPtrLikeV<FieldT>) {
    using Inner = typename UnrealPointee<FieldT>::type;
    static_assert(IsSubMsgLikeV<Inner>,
                  "Smart pointer field must point to RegisteredStruct or UE submessage type");
    if (wt != WireSubMsg) [[unlikely]] {
      return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    const auto sub_res = read_len_slice_fast(data, pos, 0);
    if (!sub_res) [[unlikely]]
      return {0, sub_res.err};
    mark_seen = true;
    bool fresh = false;
    if (!static_cast<bool>(field_ref)) {
      if constexpr (IsTUniquePtr<FieldT>::value) {
        field_ref = MakeUnique<Inner>();
      } else if constexpr (omnibuf::detail::IsUniquePtr<FieldT>::value) {
        field_ref = std::make_unique<Inner>();
      } else {
        field_ref.emplace();
      }
      fresh = true;
    }
    const char* err =
        decode_ue_submsg_body(sub_res.span(), *field_ref, depth + 1, already_seen, state, fresh);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {sub_res.next_pos, nullptr};
  } else if constexpr (IsAnySequenceV<FieldT>) {
    if (wt != WireArray) [[unlikely]] {
      return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    if (depth + 1 > state.opts.max_depth) [[unlikely]] {
      return {0, "omnibuf: array nesting depth exceeds max_depth"};
    }
    const auto body_res = read_len_slice_fast(data, pos, 2);
    if (!body_res) [[unlikely]]
      return {0, body_res.err};
    mark_seen = true;
    if (!already_seen) {
      if constexpr (IsUnrealArrayV<FieldT>) {
        field_ref.Reset();
      } else {
        field_ref.clear();
      }
    }
    const char* err = decode_ue_sequence_body<Override, KeyOverride>(body_res.span(), field_ref,
                                                                     depth + 1, state);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {body_res.next_pos, nullptr};
  } else if constexpr (IsAnyMapContainerV<FieldT>) {
    if (wt != WireMap) [[unlikely]] {
      return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    if (depth + 1 > state.opts.max_depth) [[unlikely]] {
      return {0, "omnibuf: map nesting depth exceeds max_depth"};
    }
    const auto body_res = read_len_slice_fast(data, pos, 3);
    if (!body_res) [[unlikely]]
      return {0, body_res.err};
    mark_seen = true;
    if (!already_seen) {
      if constexpr (IsTMap<FieldT>::value) {
        field_ref.Reset();
      } else {
        field_ref.clear();
      }
    }
    const char* err =
        decode_ue_map_body<Override, KeyOverride>(body_res.span(), field_ref, depth + 1, state);
    if (err != nullptr) [[unlikely]]
      return {0, err};
    return {body_res.next_pos, nullptr};
  } else if constexpr (std::is_same_v<FieldT, bool>) {
    if (wt == WireBoolTrue) {
      mark_seen = true;
      field_ref = true;
      return {pos, nullptr};
    }
    if (wt == WireBoolFalse) {
      mark_seen = true;
      field_ref = false;
      return {pos, nullptr};
    }
    return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
  } else {
    constexpr uint8_t exp_wt = ue_scalar_wire_type<FieldT, Override>();
    if (wt != exp_wt) [[unlikely]] {
      return omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    mark_seen = true;
    return decode_ue_scalar_payload<FieldT, Override>(data, pos, field_ref);
  }
}

template <size_t Idx, typename Tuple, typename T, size_t SeenWords>
inline bool decode_ue_matched_case(uint8_t wt, std::span<const uint8_t> data, size_t pos, T& msg,
                                   int depth, std::array<uint64_t, SeenWords>& seen_words,
                                   DecodeState& state, PosStep& step_res) {
  if constexpr (Idx < std::tuple_size_v<Tuple>) {
    using FD = std::remove_cvref_t<std::tuple_element_t<Idx, Tuple>>;
    constexpr size_t word_idx = Idx / 64;
    constexpr uint64_t bit = uint64_t{1} << (Idx % 64);
    const bool was_seen = (seen_words[word_idx] & bit) != 0;
    bool mark_seen = false;
    step_res = decode_matched_ue_field<FD::wire_override, FD::key_wire_override>(
        data, pos, wt, msg.*(FD::member), depth, was_seen, mark_seen, state);
    if (mark_seen) {
      seen_words[word_idx] |= bit;
    }
    return true;
  } else {
    (void)wt;
    (void)data;
    (void)pos;
    (void)msg;
    (void)depth;
    (void)seen_words;
    (void)state;
    (void)step_res;
    return false;
  }
}

template <size_t Base, typename Tuple, typename T, size_t SeenWords>
inline bool dispatch_ue_fields_switch(uint32_t fnum, uint8_t wt, std::span<const uint8_t> data,
                                      size_t pos, T& msg, int depth,
                                      std::array<uint64_t, SeenWords>& seen_words,
                                      DecodeState& state, PosStep& step_res) {
  constexpr size_t kTotal = std::tuple_size_v<Tuple>;
  if constexpr (Base >= kTotal) {
    (void)fnum;
    (void)wt;
    (void)data;
    (void)pos;
    (void)msg;
    (void)depth;
    (void)seen_words;
    (void)state;
    (void)step_res;
    return false;
  } else {
    switch (fnum) {
      case omnibuf::detail::switch_case_field_num<Base + 0, Tuple>():
        return decode_ue_matched_case<Base + 0, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 1, Tuple>():
        return decode_ue_matched_case<Base + 1, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 2, Tuple>():
        return decode_ue_matched_case<Base + 2, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 3, Tuple>():
        return decode_ue_matched_case<Base + 3, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 4, Tuple>():
        return decode_ue_matched_case<Base + 4, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 5, Tuple>():
        return decode_ue_matched_case<Base + 5, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 6, Tuple>():
        return decode_ue_matched_case<Base + 6, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 7, Tuple>():
        return decode_ue_matched_case<Base + 7, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 8, Tuple>():
        return decode_ue_matched_case<Base + 8, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 9, Tuple>():
        return decode_ue_matched_case<Base + 9, Tuple>(wt, data, pos, msg, depth, seen_words, state,
                                                       step_res);
      case omnibuf::detail::switch_case_field_num<Base + 10, Tuple>():
        return decode_ue_matched_case<Base + 10, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      case omnibuf::detail::switch_case_field_num<Base + 11, Tuple>():
        return decode_ue_matched_case<Base + 11, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      case omnibuf::detail::switch_case_field_num<Base + 12, Tuple>():
        return decode_ue_matched_case<Base + 12, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      case omnibuf::detail::switch_case_field_num<Base + 13, Tuple>():
        return decode_ue_matched_case<Base + 13, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      case omnibuf::detail::switch_case_field_num<Base + 14, Tuple>():
        return decode_ue_matched_case<Base + 14, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      case omnibuf::detail::switch_case_field_num<Base + 15, Tuple>():
        return decode_ue_matched_case<Base + 15, Tuple>(wt, data, pos, msg, depth, seen_words,
                                                        state, step_res);
      default:
        return dispatch_ue_fields_switch<Base + 16, Tuple>(fnum, wt, data, pos, msg, depth,
                                                           seen_words, state, step_res);
    }
  }
}

template <size_t Idx, size_t SeenWords, typename FieldT>
inline void clear_ue_member_if_unseen(FieldT& field_ref,
                                      const std::array<uint64_t, SeenWords>& seen_words) {
  constexpr size_t word_idx = Idx / 64;
  constexpr uint64_t bit = uint64_t{1} << (Idx % 64);
  if ((seen_words[word_idx] & bit) != 0)
    return;
  clear_ue_member(field_ref);
}

template <typename Tuple, typename T, size_t SeenWords, size_t... Is>
inline void clear_unseen_ue_fields(const Tuple& fields, T& msg,
                                   const std::array<uint64_t, SeenWords>& seen_words,
                                   std::index_sequence<Is...>) {
  (void)fields;
  constexpr size_t kNumFields = sizeof...(Is);
  if constexpr (kNumFields > 0 && kNumFields <= 64) {
    constexpr uint64_t kAllMask =
        (kNumFields == 64) ? ~uint64_t{0} : ((uint64_t{1} << kNumFields) - 1u);
    if ((seen_words[0] & kAllMask) == kAllMask) [[likely]] {
      return;
    }
  }
  (clear_ue_member_if_unseen<Is>(
       msg.*(std::remove_cvref_t<std::tuple_element_t<Is, Tuple>>::member), seen_words),
   ...);
}

[[nodiscard]] inline const char* decode_fcolor_body(std::span<const uint8_t> data, FColor& msg,
                                                    int depth, bool merge, DecodeState& state) {
  uint8_t seen = merge ? 0x0Fu : 0u;
  size_t pos = 0;
  const size_t n = data.size();
  while (pos < n) {
    const auto [tag, tn] = decode_varint(data.subspan(pos));
    if (tn == 0 || (tag >> 4) > MAX_FIELD_NUMBER)
      return "omnibuf: invalid or truncated tag";
    pos += tn;
    const uint32_t fnum = static_cast<uint32_t>(tag >> 4);
    const uint8_t wt = static_cast<uint8_t>(tag & 0x0Fu);
    if (fnum == 0) {
      auto f0 = validate_field0(data, pos, wt, depth, state);
      if (!f0)
        return "omnibuf: invalid Field #0";
      pos = f0.value();
      continue;
    }
    if (fnum >= 1 && fnum <= 4 && wt == WireUint) {
      uint64_t v = 0;
      if (!read_varint_fast(data.data(), n, pos, v))
        return "omnibuf: truncated WireUint";
      if (fnum == 1)
        msg.R = static_cast<uint8>(v);
      else if (fnum == 2)
        msg.G = static_cast<uint8>(v);
      else if (fnum == 3)
        msg.B = static_cast<uint8>(v);
      else
        msg.A = static_cast<uint8>(v);
      seen |= static_cast<uint8_t>(1u << (fnum - 1));
    } else {
      auto step = omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
      if (!step)
        return step.err;
      pos = step.pos;
    }
  }
  if ((seen & 1u) == 0)
    msg.R = 0;
  if ((seen & 2u) == 0)
    msg.G = 0;
  if ((seen & 4u) == 0)
    msg.B = 0;
  if ((seen & 8u) == 0)
    msg.A = 0;
  return nullptr;
}

[[nodiscard]] inline const char* decode_ftransform_body(std::span<const uint8_t> data,
                                                        FTransform& msg, int depth, bool merge,
                                                        DecodeState& state) {
  FQuat Rot = merge ? msg.GetRotation() : FQuat(0.0, 0.0, 0.0, 1.0);
  FVector Trans = merge ? msg.GetTranslation() : FVector(0.0, 0.0, 0.0);
  FVector Scale = merge ? msg.GetScale3D() : FVector(1.0, 1.0, 1.0);
  uint8_t seen = merge ? 0x07u : 0u;

  size_t pos = 0;
  const size_t n = data.size();
  while (pos < n) {
    const auto [tag, tn] = decode_varint(data.subspan(pos));
    if (tn == 0 || (tag >> 4) > MAX_FIELD_NUMBER)
      return "omnibuf: invalid or truncated tag";
    pos += tn;
    const uint32_t fnum = static_cast<uint32_t>(tag >> 4);
    const uint8_t wt = static_cast<uint8_t>(tag & 0x0Fu);
    if (fnum == 0) {
      auto f0 = validate_field0(data, pos, wt, depth, state);
      if (!f0)
        return "omnibuf: invalid Field #0";
      pos = f0.value();
      continue;
    }
    if (fnum >= 1 && fnum <= 3 && wt == WireSubMsg) {
      const auto sub_res = read_len_slice_fast(data, pos, 0);
      if (!sub_res)
        return sub_res.err;
      const bool already = (seen & static_cast<uint8_t>(1u << (fnum - 1))) != 0;
      const char* err = nullptr;
      if (fnum == 1) {
        err = decode_ue_submsg_body(sub_res.span(), Rot, depth + 1, already, state);
      } else if (fnum == 2) {
        err = decode_ue_submsg_body(sub_res.span(), Trans, depth + 1, already, state);
      } else {
        err = decode_ue_submsg_body(sub_res.span(), Scale, depth + 1, already, state);
      }
      if (err != nullptr)
        return err;
      seen |= static_cast<uint8_t>(1u << (fnum - 1));
      pos = sub_res.next_pos;
    } else {
      auto step = omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
      if (!step)
        return step.err;
      pos = step.pos;
    }
  }
  msg.SetRotation(Rot);
  msg.SetTranslation(Trans);
  msg.SetScale3D(Scale);
  return nullptr;
}

// ============================================================================
// Compile-Time Canonical Ascending-Order Fast Path Decoder
// ============================================================================

template <typename Tuple, size_t... Is>
consteval bool ue_fields_strictly_ascending(std::index_sequence<Is...>) {
  constexpr size_t N = sizeof...(Is);
  if constexpr (N <= 1) {
    return true;
  } else {
    const uint32_t nums[N] = {std::remove_cvref_t<std::tuple_element_t<Is, Tuple>>::number...};
    for (size_t i = 1; i < N; ++i) {
      if (nums[i] <= nums[i - 1])
        return false;
    }
    return true;
  }
}

template <typename FieldT, WireOverride Override>
consteval uint8_t ue_field_canonical_wire_type() {
  if constexpr (IsSubMsgLikeV<FieldT>) {
    return WireSubMsg;
  } else if constexpr (IsOptionalLikeV<FieldT> || IsSmartPtrLikeV<FieldT>) {
    using Inner = typename UnrealPointee<FieldT>::type;
    return ue_field_canonical_wire_type<Inner, Override>();
  } else if constexpr (IsAnySequenceV<FieldT>) {
    return WireArray;
  } else if constexpr (IsAnyMapContainerV<FieldT>) {
    return WireMap;
  } else {
    return ue_scalar_wire_type<FieldT, Override>();
  }
}

template <uint32_t FieldNum, uint8_t Wt>
[[nodiscard]] inline bool match_canonical_tag(const uint8_t* base, size_t n, size_t& pos) noexcept {
  constexpr uint64_t kTag = (static_cast<uint64_t>(FieldNum) << 4) | static_cast<uint64_t>(Wt);
  constexpr size_t kTagLen = varint_size(kTag);
  if constexpr (kTagLen == 1) {
    constexpr uint8_t kB0 = static_cast<uint8_t>((kTag << 1) | 1u);
    if (pos < n && base[pos] == kB0) [[likely]] {
      ++pos;
      return true;
    }
    return false;
  } else if constexpr (kTagLen == 2) {
    constexpr uint16_t kU16 = static_cast<uint16_t>((kTag << 2) | 2u);
    if (pos + 2 <= n && read_u16_le(base + pos) == kU16) [[likely]] {
      pos += 2;
      return true;
    }
    return false;
  } else if constexpr (kTagLen == 4) {
    constexpr uint32_t kU32 = static_cast<uint32_t>((kTag << 3) | 4u);
    if (pos + 4 <= n && read_u32_le(base + pos) == kU32) {
      pos += 4;
      return true;
    }
    return false;
  } else {
    return false;
  }
}

template <uint32_t FieldNum>
[[nodiscard]] inline bool match_canonical_bool_tag(const uint8_t* base, size_t n, size_t& pos,
                                                   bool& out_val) noexcept {
  constexpr uint64_t kTagFalse = (static_cast<uint64_t>(FieldNum) << 4) | WireBoolFalse;
  constexpr size_t kTagLen = varint_size(kTagFalse);
  if constexpr (kTagLen == 1) {
    constexpr uint8_t kFalseB0 = static_cast<uint8_t>((kTagFalse << 1) | 1u);
    if (pos < n && (base[pos] & static_cast<uint8_t>(~uint8_t{2u})) == kFalseB0) [[likely]] {
      out_val = (base[pos] & uint8_t{2u}) != 0;
      ++pos;
      return true;
    }
    return false;
  } else if constexpr (kTagLen == 2) {
    constexpr uint16_t kFalseU16 = static_cast<uint16_t>((kTagFalse << 2) | 2u);
    if (pos + 2 <= n) {
      const uint16_t u = read_u16_le(base + pos);
      if ((u & static_cast<uint16_t>(~uint16_t{4u})) == kFalseU16) [[likely]] {
        out_val = (u & uint16_t{4u}) != 0;
        pos += 2;
        return true;
      }
    }
    return false;
  } else {
    return false;
  }
}

template <typename FD, typename T>
[[nodiscard]] inline bool step_canonical_ue_field(std::span<const uint8_t> data, size_t& pos,
                                                  T& msg, int depth, DecodeState& state,
                                                  bool is_fresh) {
  using FieldT = std::remove_cvref_t<decltype(msg.*(FD::member))>;
  constexpr uint32_t kFnum = FD::number;
  constexpr WireOverride kOv = FD::wire_override;
  constexpr WireOverride kKeyOv = FD::key_wire_override;
  FieldT& field_ref = msg.*(FD::member);
  const uint8_t* base = data.data();
  const size_t n = data.size();

  if constexpr (std::is_same_v<FieldT, bool>) {
    bool val = false;
    if (match_canonical_bool_tag<kFnum>(base, n, pos, val)) {
      field_ref = val;
      return true;
    }
    if (!is_fresh)
      field_ref = false;
    return true;
  } else {
    constexpr uint8_t kWt = ue_field_canonical_wire_type<FieldT, kOv>();
    if constexpr (IsOptionalLikeV<FieldT> &&
                  std::is_same_v<typename UnrealPointee<FieldT>::type, bool>) {
      bool val = false;
      if (match_canonical_bool_tag<kFnum>(base, n, pos, val)) {
        if constexpr (IsTOptional<FieldT>::value) {
          field_ref.Emplace(val);
        } else {
          field_ref = val;
        }
        return true;
      }
      if (!is_fresh)
        clear_ue_member(field_ref);
      return true;
    } else if (!match_canonical_tag<kFnum, kWt>(base, n, pos)) {
      if (!is_fresh)
        clear_ue_member(field_ref);
      return true;
    }

    if constexpr (IsSubMsgLikeV<FieldT>) {
      const auto sub_res = read_len_slice_fast(data, pos, 0);
      if (!sub_res) [[unlikely]]
        return false;
      const char* err =
          decode_ue_submsg_body(sub_res.span(), field_ref, depth + 1, false, state, is_fresh);
      if (err != nullptr) [[unlikely]]
        return false;
      pos = sub_res.next_pos;
      return true;
    } else if constexpr (IsOptionalLikeV<FieldT>) {
      using Inner = typename UnrealPointee<FieldT>::type;
      if constexpr (IsSubMsgLikeV<Inner>) {
        const auto sub_res = read_len_slice_fast(data, pos, 0);
        if (!sub_res) [[unlikely]]
          return false;
        bool fresh_sub = false;
        if (!static_cast<bool>(field_ref)) {
          if constexpr (IsTOptional<FieldT>::value) {
            field_ref.Emplace();
          } else {
            field_ref.emplace();
          }
          fresh_sub = true;
        }
        const char* err =
            decode_ue_submsg_body(sub_res.span(), *field_ref, depth + 1, false, state, fresh_sub);
        if (err != nullptr) [[unlikely]]
          return false;
        pos = sub_res.next_pos;
        return true;
      } else if constexpr (IsAnySequenceV<Inner>) {
        if (depth + 1 > state.opts.max_depth) [[unlikely]]
          return false;
        const auto body_res = read_len_slice_fast(data, pos, 2);
        if (!body_res) [[unlikely]]
          return false;
        if (!static_cast<bool>(field_ref)) {
          if constexpr (IsTOptional<FieldT>::value) {
            field_ref.Emplace();
          } else {
            field_ref.emplace();
          }
        } else {
          clear_ue_member(*field_ref);
        }
        const char* err =
            decode_ue_sequence_body<kOv, kKeyOv>(body_res.span(), *field_ref, depth + 1, state);
        if (err != nullptr) [[unlikely]]
          return false;
        pos = body_res.next_pos;
        return true;
      } else if constexpr (IsAnyMapContainerV<Inner>) {
        if (depth + 1 > state.opts.max_depth) [[unlikely]]
          return false;
        const auto body_res = read_len_slice_fast(data, pos, 3);
        if (!body_res) [[unlikely]]
          return false;
        if (!static_cast<bool>(field_ref)) {
          if constexpr (IsTOptional<FieldT>::value) {
            field_ref.Emplace();
          } else {
            field_ref.emplace();
          }
        } else {
          clear_ue_member(*field_ref);
        }
        const char* err =
            decode_ue_map_body<kOv, kKeyOv>(body_res.span(), *field_ref, depth + 1, state);
        if (err != nullptr) [[unlikely]]
          return false;
        pos = body_res.next_pos;
        return true;
      } else {
        Inner tmp{};
        const auto res = decode_ue_scalar_payload<Inner, kOv>(data, pos, tmp);
        if (!res) [[unlikely]]
          return false;
        if constexpr (IsTOptional<FieldT>::value) {
          field_ref.Emplace(std::move(tmp));
        } else {
          field_ref = std::move(tmp);
        }
        pos = res.pos;
        return true;
      }
    } else if constexpr (IsSmartPtrLikeV<FieldT>) {
      using Inner = typename UnrealPointee<FieldT>::type;
      const auto sub_res = read_len_slice_fast(data, pos, 0);
      if (!sub_res) [[unlikely]]
        return false;
      bool fresh_sub = false;
      if (!static_cast<bool>(field_ref)) {
        if constexpr (IsTUniquePtr<FieldT>::value) {
          field_ref = MakeUnique<Inner>();
        } else if constexpr (omnibuf::detail::IsUniquePtr<FieldT>::value) {
          field_ref = std::make_unique<Inner>();
        } else {
          field_ref.emplace();
        }
        fresh_sub = true;
      }
      const char* err =
          decode_ue_submsg_body(sub_res.span(), *field_ref, depth + 1, false, state, fresh_sub);
      if (err != nullptr) [[unlikely]]
        return false;
      pos = sub_res.next_pos;
      return true;
    } else if constexpr (IsAnySequenceV<FieldT>) {
      if (depth + 1 > state.opts.max_depth) [[unlikely]]
        return false;
      const auto body_res = read_len_slice_fast(data, pos, 2);
      if (!body_res) [[unlikely]]
        return false;
      if (!is_fresh)
        clear_ue_member(field_ref);
      const char* err =
          decode_ue_sequence_body<kOv, kKeyOv>(body_res.span(), field_ref, depth + 1, state);
      if (err != nullptr) [[unlikely]]
        return false;
      pos = body_res.next_pos;
      return true;
    } else if constexpr (IsAnyMapContainerV<FieldT>) {
      if (depth + 1 > state.opts.max_depth) [[unlikely]]
        return false;
      const auto body_res = read_len_slice_fast(data, pos, 3);
      if (!body_res) [[unlikely]]
        return false;
      if (!is_fresh)
        clear_ue_member(field_ref);
      const char* err =
          decode_ue_map_body<kOv, kKeyOv>(body_res.span(), field_ref, depth + 1, state);
      if (err != nullptr) [[unlikely]]
        return false;
      pos = body_res.next_pos;
      return true;
    } else {
      const auto res = decode_ue_scalar_payload<FieldT, kOv>(data, pos, field_ref);
      if (!res) [[unlikely]]
        return false;
      pos = res.pos;
      return true;
    }
  }
}

template <typename Tuple, typename T, size_t... Is>
[[nodiscard]] inline bool try_decode_ue_canonical_fast_impl(std::span<const uint8_t> data, T& msg,
                                                            int depth, DecodeState& state,
                                                            bool is_fresh,
                                                            std::index_sequence<Is...>) {
  size_t pos = 0;
  const bool ok = (step_canonical_ue_field<std::remove_cvref_t<std::tuple_element_t<Is, Tuple>>>(
                       data, pos, msg, depth, state, is_fresh) &&
                   ...);
  return ok && pos == data.size();
}

template <typename T>
[[nodiscard]] inline const char* decode_ue_submsg_body_slow(std::span<const uint8_t> data, T& msg,
                                                            int depth, bool merge,
                                                            DecodeState& state, bool is_fresh) {
  const auto fields = StructTraits<T>::fields();
  using Tuple = std::remove_cvref_t<decltype(fields)>;
  constexpr size_t num_fields = std::tuple_size_v<Tuple>;
  constexpr size_t kSeenWords = (num_fields == 0) ? 1 : ((num_fields + 63) / 64);
  std::array<uint64_t, kSeenWords> seen_words{};
  if (merge) {
    seen_words.fill(~uint64_t{0});
  }

  size_t pos = 0;
  const size_t n = data.size();
  const uint8_t* base = data.data();
  while (pos < n) {
    uint32_t fnum = 0;
    uint8_t wt = 0;
    const uint8_t b0 = base[pos];
    if ((b0 & 1u) != 0) [[likely]] {
      fnum = static_cast<uint32_t>(b0 >> 5);
      wt = static_cast<uint8_t>((b0 >> 1) & 0x0Fu);
      ++pos;
    } else if ((b0 & 2u) != 0 && pos + 2 <= n) {
      const uint16_t u = static_cast<uint16_t>(read_u16_le(base + pos) >> 2);
      fnum = static_cast<uint32_t>(u >> 4);
      wt = static_cast<uint8_t>(u & 0x0Fu);
      pos += 2;
    } else {
      const auto [tag, tn] = decode_varint(data.subspan(pos));
      if (tn == 0 || (tag >> 4) > MAX_FIELD_NUMBER) [[unlikely]] {
        return "omnibuf: invalid or truncated tag";
      }
      pos += tn;
      fnum = static_cast<uint32_t>(tag >> 4);
      wt = static_cast<uint8_t>(tag & 0x0Fu);
    }

    if (fnum == 0) [[unlikely]] {
      auto f0_res = validate_field0(data, pos, wt, depth, state);
      if (!f0_res)
        return "omnibuf: invalid Field #0";
      pos = f0_res.value();
      continue;
    }

    PosStep step_res{pos, nullptr};
    const bool matched = dispatch_ue_fields_switch<0, Tuple>(fnum, wt, data, pos, msg, depth,
                                                             seen_words, state, step_res);
    if (!matched) [[unlikely]] {
      step_res = omnibuf::detail::validate_value_step(data, pos, wt, depth, state);
    }
    if (!step_res) [[unlikely]] {
      return step_res.err;
    }
    pos = step_res.pos;
  }

  if (!merge && !is_fresh) {
    clear_unseen_ue_fields(fields, msg, seen_words, std::make_index_sequence<num_fields>{});
  }
  return nullptr;
}

template <typename T>
[[nodiscard]] inline const char* decode_ue_submsg_body(std::span<const uint8_t> data, T& msg,
                                                       int depth, bool merge, DecodeState& state,
                                                       bool is_fresh) {
  if (depth > state.opts.max_depth) [[unlikely]] {
    return "omnibuf: message nesting depth exceeds max_depth";
  }
  if (data.size() > state.opts.max_message_bytes) [[unlikely]] {
    return "omnibuf: message exceeds max_message_bytes";
  }
  if constexpr (std::is_same_v<T, FColor>) {
    return decode_fcolor_body(data, msg, depth, merge, state);
  } else if constexpr (std::is_same_v<T, FTransform>) {
    return decode_ftransform_body(data, msg, depth, merge, state);
  } else {
    static_assert(omnibuf::detail::validate_struct_fields<T>(),
                  "StructTraits<T>::fields() has out-of-range or duplicate field numbers");
    using Tuple = std::remove_cvref_t<decltype(StructTraits<T>::fields())>;
    constexpr size_t num_fields = std::tuple_size_v<Tuple>;
    if constexpr (num_fields > 0 &&
                  ue_fields_strictly_ascending<Tuple>(std::make_index_sequence<num_fields>{})) {
      if (!merge) [[likely]] {
        const size_t saved_elements = state.total_elements;
        if (try_decode_ue_canonical_fast_impl<Tuple>(data, msg, depth, state, is_fresh,
                                                     std::make_index_sequence<num_fields>{}))
            [[likely]] {
          return nullptr;
        }
        state.total_elements = saved_elements;
        return decode_ue_submsg_body_slow(data, msg, depth, false, state, false);
      }
    }
    return decode_ue_submsg_body_slow(data, msg, depth, merge, state, is_fresh);
  }
}

}  // namespace detail

// ============================================================================
// Public Unreal Engine OmniBuf Entry Points
// ============================================================================

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline SchemaMeta BuildSchemaMeta() {
  std::set<const void*> active;
  auto ptr = detail::build_ue_type_schema_meta<T>(1, active, nullptr);
  return ptr ? *ptr : SchemaMeta{};
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> MarshalInto(const T& Msg, std::vector<uint8_t>& Dst,
                                              MarshalOptions Opts = {}) {
  Dst.clear();
  if (Opts.self_describing) {
    if (Dst.capacity() < 512) {
      Dst.reserve(512);
    }
    std::set<const void*> active;
    bool cyclic = false;
    auto meta = detail::build_ue_type_schema_meta<T>(1, active, &cyclic);
    if (cyclic) {
      meta = detail::build_ue_value_schema_meta(Msg, 1);
    }
    if (meta) {
      auto f0_res = try_append_field0_schema_meta(Dst, *meta);
      if (!f0_res)
        return Error{f0_res.error()};
    }
  }
  MarshalOptions BodyOpts = Opts;
  BodyOpts.self_describing = false;
  const size_t RootHint = detail::ue_submsg_size_hint(Msg, 0);
  if (RootHint <= 14000u) [[likely]] {
    FastWriter w(Dst, 0);
    const char* err = detail::encode_ue_submsg_body<T, false>(w, Msg, BodyOpts, 0);
    if (err != nullptr) [[unlikely]]
      return Error{err};
    w.finish();
    return Result<void>::success();
  }
  const size_t Pad = (RootHint <= SIZE_MAX - 512u) ? (RootHint + 512u) : RootHint;
  FastWriter w(Dst, Pad);
  const char* err = detail::encode_ue_submsg_body<T, true>(w, Msg, BodyOpts, 0);
  if (err != nullptr) [[unlikely]]
    return Error{err};
  w.finish();
  return Result<void>::success();
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> MarshalInto(const T& Msg, TArray<uint8>& OutBytes,
                                              MarshalOptions Opts = {}) {
  std::vector<uint8_t> Scratch;
  auto Res = MarshalInto(Msg, Scratch, Opts);
  if (!Res) {
    return Res;
  }
  if (!SizeFitsInt32(Scratch.size())) [[unlikely]] {
    return Error{"omnibuf: encoded packet exceeds INT32_MAX"};
  }
  OutBytes.SetNumUninitialized(static_cast<int32>(Scratch.size()));
  if (!Scratch.empty()) {
    std::memcpy(OutBytes.GetData(), Scratch.data(), Scratch.size());
  }
  return Result<void>::success();
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<std::vector<uint8_t>> MarshalToVector(const T& Msg,
                                                                  MarshalOptions Opts = {}) {
  std::vector<uint8_t> Dst;
  auto Res = MarshalInto(Msg, Dst, Opts);
  if (!Res) {
    return Error{Res.error()};
  }
  return Dst;
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<TArray<uint8>> Marshal(const T& Msg, MarshalOptions Opts = {}) {
  TArray<uint8> Out;
  auto Res = MarshalInto(Msg, Out, Opts);
  if (!Res) {
    return Error{Res.error()};
  }
  return Out;
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> Unmarshal(std::span<const uint8_t> Data, T& OutMsg,
                                            DecodeOptions Opts = {}) {
  DecodeState State{Opts, 0};
  const char* Err = detail::decode_ue_submsg_body(Data, OutMsg, 0, false, State, false);
  if (Err != nullptr) [[unlikely]] {
    return Error{Err};
  }
  return Result<void>::success();
}

// Fast-path unmarshal into a freshly default-constructed struct (skips unseen-field resets).
template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> UnmarshalFresh(std::span<const uint8_t> Data, T& OutMsg,
                                                 DecodeOptions Opts = {}) {
  DecodeState State{Opts, 0};
  const char* Err = detail::decode_ue_submsg_body(Data, OutMsg, 0, false, State, true);
  if (Err != nullptr) [[unlikely]] {
    return Error{Err};
  }
  return Result<void>::success();
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> Unmarshal(const TArray<uint8>& Data, T& OutMsg,
                                            DecodeOptions Opts = {}) {
  return Unmarshal(ToSpan(Data), OutMsg, Opts);
}

template <typename T>
  requires detail::IsSubMsgLikeV<T>
[[nodiscard]] inline Result<void> UnmarshalFresh(const TArray<uint8>& Data, T& OutMsg,
                                                 DecodeOptions Opts = {}) {
  return UnmarshalFresh(ToSpan(Data), OutMsg, Opts);
}

}  // namespace omnibuf::unreal
