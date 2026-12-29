// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// Lightweight headless Unreal Engine 5.3+ core type shims for CMake unit tests,
// sanitizers, benchmarks, and cross-language conformance without UnrealBuildTool.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

using int8 = int8_t;
using int16 = int16_t;
using int32 = int32_t;
using int64 = int64_t;
using uint8 = uint8_t;
using uint16 = uint16_t;
using uint32 = uint32_t;
using uint64 = uint64_t;

using TCHAR = char16_t;

#ifndef TEXT
#define TEXT(x) u##x
#endif

#ifndef OMNIBUF_API
#define OMNIBUF_API
#endif

#ifndef UCLASS
#define UCLASS(...)
#endif
#ifndef USTRUCT
#define USTRUCT(...)
#endif
#ifndef UENUM
#define UENUM(...)
#endif
#ifndef UPROPERTY
#define UPROPERTY(...)
#endif
#ifndef UFUNCTION
#define UFUNCTION(...)
#endif
#ifndef UMETA
#define UMETA(...)
#endif
#ifndef GENERATED_BODY
#define GENERATED_BODY(...)
#endif

#ifndef DECLARE_LOG_CATEGORY_EXTERN
#define DECLARE_LOG_CATEGORY_EXTERN(CategoryName, DefaultVerbosity, CompileTimeVerbosity) \
  struct FLogCategory##CategoryName {};                                                   \
  extern FLogCategory##CategoryName CategoryName
#endif

#ifndef DEFINE_LOG_CATEGORY
#define DEFINE_LOG_CATEGORY(CategoryName) FLogCategory##CategoryName CategoryName
#endif

#ifndef UE_LOG
#define UE_LOG(CategoryName, Verbosity, Format, ...) \
  do {                                               \
    (void)(CategoryName);                            \
  } while (false)
#endif

#ifndef UE_BUILD_SHIPPING
#define UE_BUILD_SHIPPING 0
#endif

class UObject {
 public:
  virtual ~UObject() = default;
};

// Minimal UTF-16 FString matching Unreal Engine 5's UTF-16 TCHAR storage semantics.
class FString {
 public:
  FString() = default;
  FString(const FString&) = default;
  FString(FString&&) noexcept = default;
  FString& operator=(const FString&) = default;
  FString& operator=(FString&&) noexcept = default;

  FString(const TCHAR* InStr) {  // NOLINT(google-explicit-constructor)
    if (InStr != nullptr) {
      Data_.assign(InStr);
    }
  }

  FString(int32 InLen, const TCHAR* InStr) {
    if (InStr != nullptr && InLen > 0) {
      Data_.assign(InStr, static_cast<size_t>(InLen));
    }
  }

  explicit FString(std::u16string InData) : Data_(std::move(InData)) {}

  // Convenience constructor for ASCII literals in headless tests.
  FString(const char* InAscii) {  // NOLINT(google-explicit-constructor)
    if (InAscii != nullptr) {
      for (const unsigned char* p = reinterpret_cast<const unsigned char*>(InAscii); *p != 0; ++p) {
        Data_.push_back(static_cast<char16_t>(*p));
      }
    }
  }

  [[nodiscard]] int32 Len() const noexcept { return static_cast<int32>(Data_.size()); }
  [[nodiscard]] bool IsEmpty() const noexcept { return Data_.empty(); }
  void Empty(int32 Slack = 0) {
    Data_.clear();
    if (Slack > 0) {
      Data_.reserve(static_cast<size_t>(Slack));
    }
  }
  void Reset(int32 NewSize = 0) {
    Data_.clear();
    if (NewSize > 0) {
      Data_.reserve(static_cast<size_t>(NewSize));
    }
  }
  void Reserve(int32 CharacterCount) {
    if (CharacterCount > 0) {
      Data_.reserve(static_cast<size_t>(CharacterCount));
    }
  }
  void AppendChar(TCHAR Ch) { Data_.push_back(Ch); }
  void Append(const FString& Other) { Data_.append(Other.Data_); }

  // Direct mutable buffer access for zero-intermediate-allocation decoding in headless builds.
  [[nodiscard]] TCHAR* PrepareWriteBuffer(int32 NewLen) {
    Data_.resize(static_cast<size_t>(NewLen));
    return Data_.data();
  }

  [[nodiscard]] const TCHAR* operator*() const noexcept { return Data_.c_str(); }
  [[nodiscard]] const std::u16string& StdU16() const noexcept { return Data_; }
  [[nodiscard]] std::u16string& StdU16() noexcept { return Data_; }

  [[nodiscard]] bool operator==(const FString& Other) const noexcept {
    return Data_ == Other.Data_;
  }
  [[nodiscard]] bool operator!=(const FString& Other) const noexcept {
    return Data_ != Other.Data_;
  }
  // Matches UE FString UTF-16 code unit ordering (distinct from UTF-8 byte order for astral chars).
  [[nodiscard]] bool operator<(const FString& Other) const noexcept { return Data_ < Other.Data_; }

 private:
  std::u16string Data_{};
};

enum EName {
  NAME_None = 0,
};

class FName {
 public:
  FName() = default;
  FName(EName) {}                                 // NOLINT(google-explicit-constructor)
  FName(const TCHAR* InName) : Value_(InName) {}  // NOLINT(google-explicit-constructor)
  FName(const char* InName) : Value_(InName) {}   // NOLINT(google-explicit-constructor)
  explicit FName(const FString& InName) : Value_(InName) {}

  [[nodiscard]] bool IsNone() const noexcept { return Value_.IsEmpty(); }
  [[nodiscard]] FString ToString() const { return Value_; }

  [[nodiscard]] bool operator==(const FName& Other) const noexcept {
    if (Value_.Len() != Other.Value_.Len()) {
      return false;
    }
    const auto& A = Value_.StdU16();
    const auto& B = Other.Value_.StdU16();
    for (size_t i = 0; i < A.size(); ++i) {
      char16_t Ca = A[i];
      char16_t Cb = B[i];
      if (Ca >= u'A' && Ca <= u'Z')
        Ca = static_cast<char16_t>(Ca + (u'a' - u'A'));
      if (Cb >= u'A' && Cb <= u'Z')
        Cb = static_cast<char16_t>(Cb + (u'a' - u'A'));
      if (Ca != Cb)
        return false;
    }
    return true;
  }
  [[nodiscard]] bool operator!=(const FName& Other) const noexcept { return !(*this == Other); }

 private:
  FString Value_{};
};

template <typename ElementType>
class TArray {
 public:
  using ValueType = ElementType;

  TArray() = default;
  TArray(std::initializer_list<ElementType> Init) : Storage_(Init) {}

  [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Storage_.size()); }
  [[nodiscard]] int32 Max() const noexcept { return static_cast<int32>(Storage_.capacity()); }
  [[nodiscard]] bool IsEmpty() const noexcept { return Storage_.empty(); }
  [[nodiscard]] ElementType* GetData() noexcept { return Storage_.data(); }
  [[nodiscard]] const ElementType* GetData() const noexcept { return Storage_.data(); }

  void Empty(int32 Slack = 0) {
    Storage_.clear();
    if (Slack > 0) {
      Storage_.reserve(static_cast<size_t>(Slack));
    }
  }
  void Reset(int32 NewSize = 0) {
    Storage_.clear();
    if (NewSize > 0) {
      Storage_.reserve(static_cast<size_t>(NewSize));
    }
  }
  void Reserve(int32 Number) {
    if (Number > 0) {
      Storage_.reserve(static_cast<size_t>(Number));
    }
  }
  void SetNum(int32 NewNum) { Storage_.resize(static_cast<size_t>(NewNum)); }
  void SetNumUninitialized(int32 NewNum) { Storage_.resize(static_cast<size_t>(NewNum)); }

  int32 Add(const ElementType& Item) {
    Storage_.push_back(Item);
    return static_cast<int32>(Storage_.size() - 1);
  }
  int32 Add(ElementType&& Item) {
    Storage_.push_back(std::move(Item));
    return static_cast<int32>(Storage_.size() - 1);
  }
  template <typename... ArgsType>
  int32 Emplace(ArgsType&&... Args) {
    Storage_.emplace_back(std::forward<ArgsType>(Args)...);
    return static_cast<int32>(Storage_.size() - 1);
  }
  ElementType& Emplace_GetRef() { return Storage_.emplace_back(); }

  void Append(const ElementType* Ptr, int32 Count) {
    if (Ptr != nullptr && Count > 0) {
      Storage_.insert(Storage_.end(), Ptr, Ptr + Count);
    }
  }
  void Append(const TArray& Other) {
    Storage_.insert(Storage_.end(), Other.Storage_.begin(), Other.Storage_.end());
  }

  [[nodiscard]] ElementType& operator[](int32 Index) {
    return Storage_[static_cast<size_t>(Index)];
  }
  [[nodiscard]] const ElementType& operator[](int32 Index) const {
    return Storage_[static_cast<size_t>(Index)];
  }

  auto begin() noexcept { return Storage_.begin(); }
  auto end() noexcept { return Storage_.end(); }
  auto begin() const noexcept { return Storage_.begin(); }
  auto end() const noexcept { return Storage_.end(); }

  [[nodiscard]] bool operator==(const TArray& Other) const { return Storage_ == Other.Storage_; }
  [[nodiscard]] bool operator!=(const TArray& Other) const { return Storage_ != Other.Storage_; }

 private:
  std::vector<ElementType> Storage_{};
};

// Specialization note: avoid std::vector<bool> proxy pitfalls by backing TArray<bool> with uint8
// or direct storage; Unreal Engine's TArray<bool> stores 1 byte per bool with contiguous bool*
// data.
template <>
class TArray<bool> {
 public:
  using ValueType = bool;

  TArray() = default;
  TArray(std::initializer_list<bool> Init) {
    Storage_.reserve(Init.size());
    for (bool b : Init) {
      Storage_.push_back(b ? uint8{1} : uint8{0});
    }
  }

  [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Storage_.size()); }
  [[nodiscard]] int32 Max() const noexcept { return static_cast<int32>(Storage_.capacity()); }
  [[nodiscard]] bool IsEmpty() const noexcept { return Storage_.empty(); }
  [[nodiscard]] bool* GetData() noexcept { return reinterpret_cast<bool*>(Storage_.data()); }
  [[nodiscard]] const bool* GetData() const noexcept {
    return reinterpret_cast<const bool*>(Storage_.data());
  }

  void Empty(int32 Slack = 0) {
    Storage_.clear();
    if (Slack > 0)
      Storage_.reserve(static_cast<size_t>(Slack));
  }
  void Reset(int32 NewSize = 0) {
    Storage_.clear();
    if (NewSize > 0)
      Storage_.reserve(static_cast<size_t>(NewSize));
  }
  void Reserve(int32 Number) {
    if (Number > 0)
      Storage_.reserve(static_cast<size_t>(Number));
  }
  void SetNum(int32 NewNum) { Storage_.resize(static_cast<size_t>(NewNum), 0); }
  void SetNumUninitialized(int32 NewNum) { Storage_.resize(static_cast<size_t>(NewNum)); }

  int32 Add(bool Item) {
    Storage_.push_back(Item ? uint8{1} : uint8{0});
    return static_cast<int32>(Storage_.size() - 1);
  }
  int32 Emplace(bool Item) { return Add(Item); }

  [[nodiscard]] bool& operator[](int32 Index) {
    return reinterpret_cast<bool&>(Storage_[static_cast<size_t>(Index)]);
  }
  [[nodiscard]] const bool& operator[](int32 Index) const {
    return reinterpret_cast<const bool&>(Storage_[static_cast<size_t>(Index)]);
  }

  bool* begin() noexcept { return GetData(); }
  bool* end() noexcept { return GetData() + Storage_.size(); }
  const bool* begin() const noexcept { return GetData(); }
  const bool* end() const noexcept { return GetData() + Storage_.size(); }

  [[nodiscard]] bool operator==(const TArray& Other) const { return Storage_ == Other.Storage_; }
  [[nodiscard]] bool operator!=(const TArray& Other) const { return Storage_ != Other.Storage_; }

 private:
  static_assert(sizeof(bool) == sizeof(uint8));
  std::vector<uint8> Storage_{};
};

template <typename KeyType, typename ValueType>
struct TPair {
  KeyType Key{};
  ValueType Value{};

  TPair() = default;
  TPair(const KeyType& InKey, const ValueType& InValue) : Key(InKey), Value(InValue) {}
  TPair(KeyType&& InKey, ValueType&& InValue) : Key(std::move(InKey)), Value(std::move(InValue)) {}
  TPair(const KeyType& InKey, ValueType&& InValue) : Key(InKey), Value(std::move(InValue)) {}
  TPair(KeyType&& InKey, const ValueType& InValue) : Key(std::move(InKey)), Value(InValue) {}
};

template <typename KeyType, typename ValueType>
class TMap {
 public:
  using ElementType = TPair<KeyType, ValueType>;

  TMap() = default;
  TMap(std::initializer_list<ElementType> Init) {
    Reserve(static_cast<int32>(Init.size()));
    for (const auto& Pair : Init) {
      Add(Pair.Key, Pair.Value);
    }
  }

  [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Entries_.size()); }
  [[nodiscard]] int32 Max() const noexcept { return static_cast<int32>(Entries_.capacity()); }
  [[nodiscard]] bool IsEmpty() const noexcept { return Entries_.empty(); }

  void Empty(int32 ExpectedNumElements = 0) {
    Entries_.clear();
    if (ExpectedNumElements > 0) {
      Entries_.reserve(static_cast<size_t>(ExpectedNumElements));
    }
  }
  void Reset() { Entries_.clear(); }
  void Reserve(int32 Number) {
    if (Number > 0) {
      Entries_.reserve(static_cast<size_t>(Number));
    }
  }

  ValueType& Add(const KeyType& InKey, const ValueType& InValue) {
    if (ValueType* Existing = Find(InKey)) {
      *Existing = InValue;
      return *Existing;
    }
    Entries_.emplace_back(InKey, InValue);
    return Entries_.back().Value;
  }

  ValueType& Add(KeyType&& InKey, ValueType&& InValue) {
    if (ValueType* Existing = Find(InKey)) {
      *Existing = std::move(InValue);
      return *Existing;
    }
    Entries_.emplace_back(std::move(InKey), std::move(InValue));
    return Entries_.back().Value;
  }

  ValueType& Emplace(KeyType&& InKey, ValueType&& InValue) {
    return Add(std::move(InKey), std::move(InValue));
  }

  [[nodiscard]] ValueType* Find(const KeyType& InKey) {
    for (auto& Entry : Entries_) {
      if (Entry.Key == InKey) {
        return &Entry.Value;
      }
    }
    return nullptr;
  }

  [[nodiscard]] const ValueType* Find(const KeyType& InKey) const {
    for (const auto& Entry : Entries_) {
      if (Entry.Key == InKey) {
        return &Entry.Value;
      }
    }
    return nullptr;
  }

  [[nodiscard]] bool Contains(const KeyType& InKey) const { return Find(InKey) != nullptr; }

  ValueType& FindOrAdd(const KeyType& InKey) {
    if (ValueType* Existing = Find(InKey)) {
      return *Existing;
    }
    Entries_.emplace_back(InKey, ValueType{});
    return Entries_.back().Value;
  }

  ValueType& operator[](const KeyType& InKey) { return FindOrAdd(InKey); }

  auto begin() noexcept { return Entries_.begin(); }
  auto end() noexcept { return Entries_.end(); }
  auto begin() const noexcept { return Entries_.begin(); }
  auto end() const noexcept { return Entries_.end(); }

 private:
  std::vector<ElementType> Entries_{};
};

template <typename OptionalType>
class TOptional {
 public:
  using ElementType = OptionalType;

  TOptional() = default;
  TOptional(const OptionalType& InValue)
      : Value_(InValue) {}           // NOLINT(google-explicit-constructor)
  TOptional(OptionalType&& InValue)  // NOLINT(google-explicit-constructor)
      : Value_(std::move(InValue)) {}

  [[nodiscard]] bool IsSet() const noexcept { return Value_.has_value(); }
  [[nodiscard]] explicit operator bool() const noexcept { return Value_.has_value(); }

  [[nodiscard]] OptionalType& GetValue() & { return Value_.value(); }
  [[nodiscard]] const OptionalType& GetValue() const& { return Value_.value(); }
  [[nodiscard]] OptionalType& operator*() & { return Value_.value(); }
  [[nodiscard]] const OptionalType& operator*() const& { return Value_.value(); }
  [[nodiscard]] OptionalType* operator->() { return &Value_.value(); }
  [[nodiscard]] const OptionalType* operator->() const { return &Value_.value(); }

  [[nodiscard]] const OptionalType& Get(const OptionalType& DefaultValue) const {
    return Value_.has_value() ? *Value_ : DefaultValue;
  }

  template <typename... ArgsType>
  OptionalType& Emplace(ArgsType&&... Args) {
    return Value_.emplace(std::forward<ArgsType>(Args)...);
  }

  void Reset() noexcept { Value_.reset(); }

  [[nodiscard]] bool operator==(const TOptional& Other) const { return Value_ == Other.Value_; }
  [[nodiscard]] bool operator!=(const TOptional& Other) const { return Value_ != Other.Value_; }

 private:
  std::optional<OptionalType> Value_{};
};

template <typename T>
class TUniquePtr {
 public:
  using ElementType = T;

  TUniquePtr() = default;
  explicit TUniquePtr(T* InPtr) : Ptr_(InPtr) {}
  TUniquePtr(std::nullptr_t) noexcept {}  // NOLINT(google-explicit-constructor)
  TUniquePtr(TUniquePtr&&) noexcept = default;
  TUniquePtr& operator=(TUniquePtr&&) noexcept = default;
  TUniquePtr(const TUniquePtr&) = delete;
  TUniquePtr& operator=(const TUniquePtr&) = delete;

  [[nodiscard]] bool IsValid() const noexcept { return Ptr_ != nullptr; }
  [[nodiscard]] explicit operator bool() const noexcept { return Ptr_ != nullptr; }
  [[nodiscard]] T* Get() const noexcept { return Ptr_.get(); }
  [[nodiscard]] T& operator*() const noexcept { return *Ptr_; }
  [[nodiscard]] T* operator->() const noexcept { return Ptr_.get(); }

  void Reset(T* InPtr = nullptr) noexcept { Ptr_.reset(InPtr); }
  T* Release() noexcept { return Ptr_.release(); }

 private:
  std::unique_ptr<T> Ptr_{};
};

template <typename T, typename... ArgsType>
[[nodiscard]] TUniquePtr<T> MakeUnique(ArgsType&&... Args) {
  return TUniquePtr<T>(new T(std::forward<ArgsType>(Args)...));
}

struct FVector {
  double X = 0.0;
  double Y = 0.0;
  double Z = 0.0;

  constexpr FVector() = default;
  constexpr FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}

  [[nodiscard]] bool operator==(const FVector& Other) const noexcept {
    return X == Other.X && Y == Other.Y && Z == Other.Z;
  }
  [[nodiscard]] bool operator!=(const FVector& Other) const noexcept { return !(*this == Other); }
};

struct FVector2D {
  double X = 0.0;
  double Y = 0.0;

  constexpr FVector2D() = default;
  constexpr FVector2D(double InX, double InY) : X(InX), Y(InY) {}

  [[nodiscard]] bool operator==(const FVector2D& Other) const noexcept {
    return X == Other.X && Y == Other.Y;
  }
  [[nodiscard]] bool operator!=(const FVector2D& Other) const noexcept { return !(*this == Other); }
};

struct FVector4 {
  double X = 0.0;
  double Y = 0.0;
  double Z = 0.0;
  double W = 0.0;

  constexpr FVector4() = default;
  constexpr FVector4(double InX, double InY, double InZ, double InW = 1.0)
      : X(InX), Y(InY), Z(InZ), W(InW) {}

  [[nodiscard]] bool operator==(const FVector4& Other) const noexcept {
    return X == Other.X && Y == Other.Y && Z == Other.Z && W == Other.W;
  }
  [[nodiscard]] bool operator!=(const FVector4& Other) const noexcept { return !(*this == Other); }
};

struct FQuat {
  double X = 0.0;
  double Y = 0.0;
  double Z = 0.0;
  double W = 1.0;

  constexpr FQuat() = default;
  constexpr FQuat(double InX, double InY, double InZ, double InW)
      : X(InX), Y(InY), Z(InZ), W(InW) {}

  [[nodiscard]] bool operator==(const FQuat& Other) const noexcept {
    return X == Other.X && Y == Other.Y && Z == Other.Z && W == Other.W;
  }
  [[nodiscard]] bool operator!=(const FQuat& Other) const noexcept { return !(*this == Other); }
};

struct FRotator {
  double Pitch = 0.0;
  double Yaw = 0.0;
  double Roll = 0.0;

  constexpr FRotator() = default;
  constexpr FRotator(double InPitch, double InYaw, double InRoll)
      : Pitch(InPitch), Yaw(InYaw), Roll(InRoll) {}

  [[nodiscard]] bool operator==(const FRotator& Other) const noexcept {
    return Pitch == Other.Pitch && Yaw == Other.Yaw && Roll == Other.Roll;
  }
  [[nodiscard]] bool operator!=(const FRotator& Other) const noexcept { return !(*this == Other); }
};

// Keeps Rotation/Translation/Scale3D private to match UE5's vectorized FTransform API.
struct FTransform {
 public:
  constexpr FTransform() = default;
  constexpr FTransform(const FQuat& InRotation, const FVector& InTranslation,
                       const FVector& InScale3D = FVector(1.0, 1.0, 1.0))
      : Rotation_(InRotation), Translation_(InTranslation), Scale3D_(InScale3D) {}

  [[nodiscard]] FQuat GetRotation() const noexcept { return Rotation_; }
  [[nodiscard]] FVector GetTranslation() const noexcept { return Translation_; }
  [[nodiscard]] FVector GetScale3D() const noexcept { return Scale3D_; }

  void SetRotation(const FQuat& InRotation) noexcept { Rotation_ = InRotation; }
  void SetTranslation(const FVector& InTranslation) noexcept { Translation_ = InTranslation; }
  void SetScale3D(const FVector& InScale3D) noexcept { Scale3D_ = InScale3D; }

  [[nodiscard]] bool operator==(const FTransform& Other) const noexcept {
    return Rotation_ == Other.Rotation_ && Translation_ == Other.Translation_ &&
           Scale3D_ == Other.Scale3D_;
  }
  [[nodiscard]] bool operator!=(const FTransform& Other) const noexcept {
    return !(*this == Other);
  }

 private:
  FQuat Rotation_{0.0, 0.0, 0.0, 1.0};
  FVector Translation_{0.0, 0.0, 0.0};
  FVector Scale3D_{1.0, 1.0, 1.0};
};

struct FColor {
  uint8 B = 0;
  uint8 G = 0;
  uint8 R = 0;
  uint8 A = 0;

  constexpr FColor() = default;
  constexpr FColor(uint8 InR, uint8 InG, uint8 InB, uint8 InA = 255)
      : B(InB), G(InG), R(InR), A(InA) {}

  [[nodiscard]] constexpr uint32 DWColor() const noexcept {
    return (static_cast<uint32>(A) << 24) | (static_cast<uint32>(R) << 16) |
           (static_cast<uint32>(G) << 8) | static_cast<uint32>(B);
  }

  [[nodiscard]] bool operator==(const FColor& Other) const noexcept {
    return R == Other.R && G == Other.G && B == Other.B && A == Other.A;
  }
  [[nodiscard]] bool operator!=(const FColor& Other) const noexcept { return !(*this == Other); }
};

struct FLinearColor {
  float R = 0.0f;
  float G = 0.0f;
  float B = 0.0f;
  float A = 1.0f;

  constexpr FLinearColor() = default;
  constexpr FLinearColor(float InR, float InG, float InB, float InA = 1.0f)
      : R(InR), G(InG), B(InB), A(InA) {}

  [[nodiscard]] bool operator==(const FLinearColor& Other) const noexcept {
    return R == Other.R && G == Other.G && B == Other.B && A == Other.A;
  }
  [[nodiscard]] bool operator!=(const FLinearColor& Other) const noexcept {
    return !(*this == Other);
  }
};

struct FGuid {
  uint32 A = 0;
  uint32 B = 0;
  uint32 C = 0;
  uint32 D = 0;

  constexpr FGuid() = default;
  constexpr FGuid(uint32 InA, uint32 InB, uint32 InC, uint32 InD)
      : A(InA), B(InB), C(InC), D(InD) {}

  [[nodiscard]] bool IsValid() const noexcept { return (A | B | C | D) != 0; }
  [[nodiscard]] bool operator==(const FGuid& Other) const noexcept {
    return A == Other.A && B == Other.B && C == Other.C && D == Other.D;
  }
  [[nodiscard]] bool operator!=(const FGuid& Other) const noexcept { return !(*this == Other); }
};
