// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// Reproducible PeerUpdate benchmark suite for omnibuf-unreal.
// Emits structured results to testdata/benchmarks.json matching the OmniBuf ecosystem schema.

#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "OmniBufUnrealAdapters.h"

namespace bench_ue {

struct FLocation {
  FString Region{};
  FString Datacenter{};
  FString City{};
  uint32 Rack = 0;
  float Latitude = 0.0f;
  float Longitude = 0.0f;
};

struct FNeighbor {
  uint32 PeerAsn = 0;
  FString Router{};
  uint32 LatencyUs = 0;
  bool bEstablished = false;
};

struct FPeerUpdate {
  uint32 Asn = 0;
  FString RouterId{};
  bool bActive = false;
  uint64 UptimeSec = 0;
  int32 RssiDbm = 0;
  double CpuLoad = 0.0;
  TArray<FString> Tags{};
  TArray<uint32> Prefixes{};
  TOptional<FLocation> Location{};
  TArray<FNeighbor> Neighbors{};
  uint64 Sequence = 0;
};

}  // namespace bench_ue

template <>
struct omnibuf::StructTraits<bench_ue::FLocation> {
  static constexpr std::string_view type_name = "omnibuf.bench.Location";
  static constexpr auto fields() {
    using T = bench_ue::FLocation;
    return std::make_tuple(
        omnibuf::field<1, &T::Region>("region"), omnibuf::field<2, &T::Datacenter>("datacenter"),
        omnibuf::field<3, &T::City>("city"), omnibuf::field<4, &T::Rack>("rack"),
        omnibuf::field<5, &T::Latitude>("latitude"), omnibuf::field<6, &T::Longitude>("longitude"));
  }
};

template <>
struct omnibuf::StructTraits<bench_ue::FNeighbor> {
  static constexpr std::string_view type_name = "omnibuf.bench.Neighbor";
  static constexpr auto fields() {
    using T = bench_ue::FNeighbor;
    return std::make_tuple(omnibuf::field<1, &T::PeerAsn>("peer_asn"),
                           omnibuf::field<2, &T::Router>("router"),
                           omnibuf::field<3, &T::LatencyUs>("latency_us"),
                           omnibuf::field<4, &T::bEstablished>("established"));
  }
};

template <>
struct omnibuf::StructTraits<bench_ue::FPeerUpdate> {
  static constexpr std::string_view type_name = "omnibuf.bench.PeerUpdate";
  static constexpr auto fields() {
    using T = bench_ue::FPeerUpdate;
    return std::make_tuple(
        omnibuf::field<1, &T::Asn>("asn"), omnibuf::field<2, &T::RouterId>("router_id"),
        omnibuf::field<3, &T::bActive>("active"), omnibuf::field<4, &T::UptimeSec>("uptime_sec"),
        omnibuf::field<5, &T::RssiDbm, omnibuf::WireOverride::Sint>("rssi_dbm"),
        omnibuf::field<6, &T::CpuLoad>("cpu_load"), omnibuf::field<7, &T::Tags>("tags"),
        omnibuf::field<8, &T::Prefixes>("prefixes"), omnibuf::field<9, &T::Location>("location"),
        omnibuf::field<10, &T::Neighbors>("neighbors"),
        omnibuf::field<11, &T::Sequence>("sequence"));
  }
};

namespace {

using bench_ue::FLocation;
using bench_ue::FNeighbor;
using bench_ue::FPeerUpdate;

template <typename T>
inline void DoNotOptimize(const T& Value) {
#if defined(__GNUC__) || defined(__clang__)
  asm volatile("" : : "r,m"(Value) : "memory");
#else
  volatile const T* Sink = &Value;
  (void)Sink;
#endif
}

inline void SinkBytes(const std::vector<uint8_t>& Out) {
  const uint8_t* Ptr = Out.data();
  const size_t Sz = Out.size();
  DoNotOptimize(Ptr);
  DoNotOptimize(Sz);
}

inline uint64_t MixU64(uint64_t H, uint64_t V) noexcept {
  H ^= V + 0x9e3779b97f4a7c15ULL + (H << 6) + (H >> 2);
  return H;
}

inline uint64_t MixFString(uint64_t H, const FString& S) noexcept {
  const int32 Len = S.Len();
  H = MixU64(H, static_cast<uint64_t>(Len));
  uint64_t Fnv = 14695981039346656037ULL;
  const TCHAR* Ptr = *S;
  for (int32 i = 0; i < Len; ++i) {
    Fnv ^= static_cast<uint64_t>(Ptr[i]);
    Fnv *= 1099511628211ULL;
  }
  return MixU64(H, Fnv);
}

uint64_t ComputePeerChecksum(const FPeerUpdate& P) noexcept {
  uint64_t H = 0xcbf29ce484222325ULL;
  H = MixU64(H, P.Asn);
  H = MixFString(H, P.RouterId);
  H = MixU64(H, P.bActive ? 1ULL : 0ULL);
  H = MixU64(H, P.UptimeSec);
  H = MixU64(H, static_cast<uint64_t>(static_cast<int64_t>(P.RssiDbm)));
  H = MixU64(H, omnibuf::float64_to_bits(P.CpuLoad));
  H = MixU64(H, static_cast<uint64_t>(P.Tags.Num()));
  for (const auto& T : P.Tags) {
    H = MixFString(H, T);
  }
  H = MixU64(H, static_cast<uint64_t>(P.Prefixes.Num()));
  for (uint32 Pref : P.Prefixes) {
    H = MixU64(H, Pref);
  }
  H = MixU64(H, P.Location.IsSet() ? 1ULL : 0ULL);
  if (P.Location.IsSet()) {
    const auto& Loc = P.Location.GetValue();
    H = MixFString(H, Loc.Region);
    H = MixFString(H, Loc.Datacenter);
    H = MixFString(H, Loc.City);
    H = MixU64(H, Loc.Rack);
    H = MixU64(H, omnibuf::float32_to_bits(Loc.Latitude));
    H = MixU64(H, omnibuf::float32_to_bits(Loc.Longitude));
  }
  H = MixU64(H, static_cast<uint64_t>(P.Neighbors.Num()));
  for (const auto& Nb : P.Neighbors) {
    H = MixU64(H, Nb.PeerAsn);
    H = MixFString(H, Nb.Router);
    H = MixU64(H, Nb.LatencyUs);
    H = MixU64(H, Nb.bEstablished ? 1ULL : 0ULL);
  }
  H = MixU64(H, P.Sequence);
  return H;
}

inline uint64_t DigestPeerLight(const FPeerUpdate& P) noexcept {
  uint64_t D = static_cast<uint64_t>(P.Asn) ^ static_cast<uint64_t>(P.RouterId.Len()) ^
               (P.bActive ? 1ULL : 0ULL) ^ P.UptimeSec ^
               static_cast<uint64_t>(static_cast<int64_t>(P.RssiDbm)) ^
               omnibuf::float64_to_bits(P.CpuLoad) ^ static_cast<uint64_t>(P.Tags.Num()) ^
               static_cast<uint64_t>(P.Prefixes.Num()) ^ static_cast<uint64_t>(P.Neighbors.Num()) ^
               P.Sequence;
  if (P.Location.IsSet()) {
    const auto& Loc = P.Location.GetValue();
    D ^= static_cast<uint64_t>(Loc.Region.Len()) ^ static_cast<uint64_t>(Loc.Datacenter.Len()) ^
         static_cast<uint64_t>(Loc.City.Len()) ^ static_cast<uint64_t>(Loc.Rack);
  }
  return D;
}

FPeerUpdate CreateSamplePeerUpdate() {
  FPeerUpdate P;
  P.Asn = 64512;
  P.RouterId = FString(TEXT("edge-rtr-fra01.core.backbone.net"));
  P.bActive = true;
  P.UptimeSec = 1849203;
  P.RssiDbm = -62;
  P.CpuLoad = 0.42875;
  P.Tags = TArray<FString>{FString(TEXT("tier1")), FString(TEXT("ebgp")),
                           FString(TEXT("eu-central")), FString(TEXT("ixp-de-cix"))};
  P.Prefixes =
      TArray<uint32>{167772160u, 172032000u, 3232235520u, 2886729728u, 134744072u, 134743040u};
  P.Location = FLocation{
      .Region = FString(TEXT("eu-central-1")),
      .Datacenter = FString(TEXT("FRA-Equinix-FR5")),
      .City = FString(TEXT("Frankfurt")),
      .Rack = 42,
      .Latitude = 50.1109f,
      .Longitude = 8.6821f,
  };
  P.Neighbors = TArray<FNeighbor>{
      FNeighbor{.PeerAsn = 3356,
                .Router = FString(TEXT("ae0.fra1.level3.net")),
                .LatencyUs = 850,
                .bEstablished = true},
      FNeighbor{.PeerAsn = 1299,
                .Router = FString(TEXT("ffm-b5-link.telia.net")),
                .LatencyUs = 920,
                .bEstablished = true},
      FNeighbor{.PeerAsn = 174,
                .Router = FString(TEXT("be2040.ccr41.fra03.atlas.cogentco.com")),
                .LatencyUs = 1120,
                .bEstablished = true},
      FNeighbor{.PeerAsn = 2914,
                .Router = FString(TEXT("ae-12.r24.frnkge08.de.bb.gin.ntt.net")),
                .LatencyUs = 980,
                .bEstablished = false},
  };
  P.Sequence = 9876543210ULL;
  return P;
}

FPeerUpdate CreatePeerUpdate32Neighbors() {
  FPeerUpdate P = CreateSamplePeerUpdate();
  const TArray<FNeighbor> Base = P.Neighbors;
  P.Neighbors.Reset(Base.Num() * 8);
  for (int Rep = 0; Rep < 8; ++Rep) {
    for (const auto& Nb : Base) {
      P.Neighbors.Add(Nb);
    }
  }
  return P;
}

FString RepeatAscii(char Ch, size_t Count) {
  std::u16string U16(Count, static_cast<char16_t>(Ch));
  return FString(std::move(U16));
}

// ============================================================================
// Protobuf LEB128 Wire Baseline over UE FPeerUpdate (341B canonical proto3)
// ============================================================================

namespace pb_leb128 {

inline void WriteLeb128(omnibuf::FastWriter& W, uint64_t V) {
  W.ensure(10);
  uint8_t* Ptr = W.raw_cur();
  while (V >= 0x80u) {
    *Ptr++ = static_cast<uint8_t>((V & 0x7Fu) | 0x80u);
    V >>= 7;
  }
  *Ptr++ = static_cast<uint8_t>(V);
  W.set_raw_cur(Ptr);
}

inline size_t Leb128Size(uint64_t V) noexcept {
  size_t N = 1;
  while (V >= 0x80u) {
    V >>= 7;
    ++N;
  }
  return N;
}

inline uint32_t Zigzag32(int32_t V) noexcept {
  return (static_cast<uint32_t>(V) << 1) ^ static_cast<uint32_t>(V >> 31);
}

inline int32_t Unzigzag32(uint32_t V) noexcept {
  return static_cast<int32_t>((V >> 1) ^ (~(V & 1u) + 1u));
}

inline size_t FStringUtf8Len(const FString& S) {
  const int32 Len = S.Len();
  const TCHAR* Ptr = *S;
  size_t Bytes = 0;
  for (int32 i = 0; i < Len; ++i) {
    const uint16_t Cu = static_cast<uint16_t>(Ptr[i]);
    if (Cu < 0x80u) [[likely]] {
      ++Bytes;
    } else {
      auto Utf8 = omnibuf::unreal::ToUtf8(S);
      return Utf8 ? Utf8.value().size() : 0;
    }
  }
  return Bytes;
}

inline void WriteFStringField(omnibuf::FastWriter& W, uint32_t Fnum, const FString& S) {
  if (S.IsEmpty())
    return;
  const int32 Len = S.Len();
  const TCHAR* Ptr = *S;
  bool AllAscii = true;
  for (int32 i = 0; i < Len; ++i) {
    if (static_cast<uint16_t>(Ptr[i]) >= 0x80u) {
      AllAscii = false;
      break;
    }
  }
  WriteLeb128(W, (static_cast<uint64_t>(Fnum) << 3) | 2u);
  if (AllAscii) [[likely]] {
    const size_t N = static_cast<size_t>(Len);
    WriteLeb128(W, N);
    W.ensure(N);
    uint8_t* Dst = W.raw_cur();
    for (int32 i = 0; i < Len; ++i) {
      Dst[i] = static_cast<uint8_t>(Ptr[i]);
    }
    W.set_raw_cur(Dst + N);
  } else {
    auto Utf8 = omnibuf::unreal::ToUtf8(S);
    if (!Utf8)
      throw std::invalid_argument("pb_leb128: invalid UTF-16");
    WriteLeb128(W, Utf8.value().size());
    W.write_bytes(Utf8.value().data(), Utf8.value().size());
  }
}

inline size_t LocationBodySize(const FLocation& Loc) {
  size_t Sz = 0;
  if (!Loc.Region.IsEmpty()) {
    const size_t N = FStringUtf8Len(Loc.Region);
    Sz += 1 + Leb128Size(N) + N;
  }
  if (!Loc.Datacenter.IsEmpty()) {
    const size_t N = FStringUtf8Len(Loc.Datacenter);
    Sz += 1 + Leb128Size(N) + N;
  }
  if (!Loc.City.IsEmpty()) {
    const size_t N = FStringUtf8Len(Loc.City);
    Sz += 1 + Leb128Size(N) + N;
  }
  if (Loc.Rack != 0)
    Sz += 1 + Leb128Size(Loc.Rack);
  if (omnibuf::float32_to_bits(Loc.Latitude) != 0)
    Sz += 1 + 4;
  if (omnibuf::float32_to_bits(Loc.Longitude) != 0)
    Sz += 1 + 4;
  return Sz;
}

inline size_t NeighborBodySize(const FNeighbor& Nb) {
  size_t Sz = 0;
  if (Nb.PeerAsn != 0)
    Sz += 1 + Leb128Size(Nb.PeerAsn);
  if (!Nb.Router.IsEmpty()) {
    const size_t N = FStringUtf8Len(Nb.Router);
    Sz += 1 + Leb128Size(N) + N;
  }
  if (Nb.LatencyUs != 0)
    Sz += 1 + Leb128Size(Nb.LatencyUs);
  if (Nb.bEstablished)
    Sz += 2;
  return Sz;
}

std::vector<uint8_t> EncodePeerUpdate(const FPeerUpdate& Msg) {
  std::vector<uint8_t> Out;
  omnibuf::FastWriter W(Out, 512);
  if (Msg.Asn != 0) {
    WriteLeb128(W, (1ULL << 3) | 0u);
    WriteLeb128(W, Msg.Asn);
  }
  WriteFStringField(W, 2, Msg.RouterId);
  if (Msg.bActive) {
    W.write_byte((3u << 3) | 0u);
    W.write_byte(1u);
  }
  if (Msg.UptimeSec != 0) {
    WriteLeb128(W, (4ULL << 3) | 0u);
    WriteLeb128(W, Msg.UptimeSec);
  }
  if (Msg.RssiDbm != 0) {
    WriteLeb128(W, (5ULL << 3) | 0u);
    WriteLeb128(W, Zigzag32(Msg.RssiDbm));
  }
  if (omnibuf::float64_to_bits(Msg.CpuLoad) != 0) {
    W.write_byte((6u << 3) | 1u);
    W.write_u64_raw(omnibuf::float64_to_bits(Msg.CpuLoad));
  }
  for (const auto& Tag : Msg.Tags) {
    WriteFStringField(W, 7, Tag);
  }
  if (!Msg.Prefixes.IsEmpty()) {
    size_t PackedLen = 0;
    for (uint32 P : Msg.Prefixes) PackedLen += Leb128Size(P);
    WriteLeb128(W, (8ULL << 3) | 2u);
    WriteLeb128(W, PackedLen);
    for (uint32 P : Msg.Prefixes) WriteLeb128(W, P);
  }
  if (Msg.Location.IsSet()) {
    const auto& Loc = Msg.Location.GetValue();
    const size_t LocSz = LocationBodySize(Loc);
    WriteLeb128(W, (9ULL << 3) | 2u);
    WriteLeb128(W, LocSz);
    WriteFStringField(W, 1, Loc.Region);
    WriteFStringField(W, 2, Loc.Datacenter);
    WriteFStringField(W, 3, Loc.City);
    if (Loc.Rack != 0) {
      WriteLeb128(W, (4ULL << 3) | 0u);
      WriteLeb128(W, Loc.Rack);
    }
    if (omnibuf::float32_to_bits(Loc.Latitude) != 0) {
      W.write_byte((5u << 3) | 5u);
      W.write_u32_raw(omnibuf::float32_to_bits(Loc.Latitude));
    }
    if (omnibuf::float32_to_bits(Loc.Longitude) != 0) {
      W.write_byte((6u << 3) | 5u);
      W.write_u32_raw(omnibuf::float32_to_bits(Loc.Longitude));
    }
  }
  for (const auto& Nb : Msg.Neighbors) {
    const size_t NbSz = NeighborBodySize(Nb);
    WriteLeb128(W, (10ULL << 3) | 2u);
    WriteLeb128(W, NbSz);
    if (Nb.PeerAsn != 0) {
      WriteLeb128(W, (1ULL << 3) | 0u);
      WriteLeb128(W, Nb.PeerAsn);
    }
    WriteFStringField(W, 2, Nb.Router);
    if (Nb.LatencyUs != 0) {
      WriteLeb128(W, (3ULL << 3) | 0u);
      WriteLeb128(W, Nb.LatencyUs);
    }
    if (Nb.bEstablished) {
      W.write_byte((4u << 3) | 0u);
      W.write_byte(1u);
    }
  }
  if (Msg.Sequence != 0) {
    WriteLeb128(W, (11ULL << 3) | 0u);
    WriteLeb128(W, Msg.Sequence);
  }
  W.finish();
  return Out;
}

inline bool ReadLeb128(std::span<const uint8_t> B, size_t& Pos, uint64_t& Out) noexcept {
  if (Pos < B.size() && (B[Pos] & 0x80u) == 0) [[likely]] {
    Out = B[Pos++];
    return true;
  }
  uint64_t Result = 0;
  uint32_t Shift = 0;
  while (Pos < B.size()) {
    if (Shift >= 64)
      return false;
    const uint8_t Byte = B[Pos++];
    Result |= static_cast<uint64_t>(Byte & 0x7Fu) << Shift;
    if ((Byte & 0x80u) == 0) {
      Out = Result;
      return true;
    }
    Shift += 7;
  }
  return false;
}

inline bool SkipPbWire(std::span<const uint8_t> B, size_t& Pos, uint32_t Wt) noexcept {
  uint64_t Tmp = 0;
  switch (Wt) {
    case 0:
      return ReadLeb128(B, Pos, Tmp);
    case 1:
      if (B.size() - Pos < 8)
        return false;
      Pos += 8;
      return true;
    case 2:
      if (!ReadLeb128(B, Pos, Tmp) || Tmp > B.size() - Pos)
        return false;
      Pos += static_cast<size_t>(Tmp);
      return true;
    case 5:
      if (B.size() - Pos < 4)
        return false;
      Pos += 4;
      return true;
    default:
      return false;
  }
}

inline bool DecodePbFString(std::span<const uint8_t> B, size_t& Pos, FString& Out) {
  uint64_t Len = 0;
  if (!ReadLeb128(B, Pos, Len) || Len > B.size() - Pos)
    return false;
  const size_t N = static_cast<size_t>(Len);
  if (!omnibuf::is_valid_utf8(B.subspan(Pos, N)))
    return false;
  const std::string_view Sv(reinterpret_cast<const char*>(B.data() + Pos), N);
  if (!omnibuf::unreal::AssignFStringFromValidUtf8(Sv, Out))
    return false;
  Pos += N;
  return true;
}

bool DecodeLocation(std::span<const uint8_t> B, FLocation& Loc) {
  size_t Pos = 0;
  while (Pos < B.size()) {
    uint64_t Tag = 0;
    if (!ReadLeb128(B, Pos, Tag))
      return false;
    const uint32_t Fnum = static_cast<uint32_t>(Tag >> 3);
    const uint32_t Wt = static_cast<uint32_t>(Tag & 7u);
    if (Fnum == 1 && Wt == 2) {
      if (!DecodePbFString(B, Pos, Loc.Region))
        return false;
    } else if (Fnum == 2 && Wt == 2) {
      if (!DecodePbFString(B, Pos, Loc.Datacenter))
        return false;
    } else if (Fnum == 3 && Wt == 2) {
      if (!DecodePbFString(B, Pos, Loc.City))
        return false;
    } else if (Fnum == 4 && Wt == 0) {
      uint64_t V = 0;
      if (!ReadLeb128(B, Pos, V))
        return false;
      Loc.Rack = static_cast<uint32>(V);
    } else if ((Fnum == 5 || Fnum == 6) && Wt == 5) {
      if (B.size() - Pos < 4)
        return false;
      const float Fv = omnibuf::bits_to_float32(omnibuf::read_u32_le(B.data() + Pos));
      if (Fnum == 5)
        Loc.Latitude = Fv;
      else
        Loc.Longitude = Fv;
      Pos += 4;
    } else if (!SkipPbWire(B, Pos, Wt)) {
      return false;
    }
  }
  return true;
}

bool DecodeNeighbor(std::span<const uint8_t> B, FNeighbor& Nb) {
  size_t Pos = 0;
  while (Pos < B.size()) {
    uint64_t Tag = 0;
    if (!ReadLeb128(B, Pos, Tag))
      return false;
    const uint32_t Fnum = static_cast<uint32_t>(Tag >> 3);
    const uint32_t Wt = static_cast<uint32_t>(Tag & 7u);
    if (Fnum == 1 && Wt == 0) {
      uint64_t V = 0;
      if (!ReadLeb128(B, Pos, V))
        return false;
      Nb.PeerAsn = static_cast<uint32>(V);
    } else if (Fnum == 2 && Wt == 2) {
      if (!DecodePbFString(B, Pos, Nb.Router))
        return false;
    } else if (Fnum == 3 && Wt == 0) {
      uint64_t V = 0;
      if (!ReadLeb128(B, Pos, V))
        return false;
      Nb.LatencyUs = static_cast<uint32>(V);
    } else if (Fnum == 4 && Wt == 0) {
      uint64_t V = 0;
      if (!ReadLeb128(B, Pos, V))
        return false;
      Nb.bEstablished = (V != 0);
    } else if (!SkipPbWire(B, Pos, Wt)) {
      return false;
    }
  }
  return true;
}

bool DecodePeerUpdate(std::span<const uint8_t> B, FPeerUpdate& Out) {
  size_t Pos = 0;
  while (Pos < B.size()) {
    uint64_t Tag = 0;
    if (!ReadLeb128(B, Pos, Tag))
      return false;
    const uint32_t Fnum = static_cast<uint32_t>(Tag >> 3);
    const uint32_t Wt = static_cast<uint32_t>(Tag & 7u);
    switch (Fnum) {
      case 1: {
        uint64_t V = 0;
        if (Wt != 0 || !ReadLeb128(B, Pos, V))
          return false;
        Out.Asn = static_cast<uint32>(V);
        break;
      }
      case 2:
        if (Wt != 2 || !DecodePbFString(B, Pos, Out.RouterId))
          return false;
        break;
      case 3: {
        uint64_t V = 0;
        if (Wt != 0 || !ReadLeb128(B, Pos, V))
          return false;
        Out.bActive = (V != 0);
        break;
      }
      case 4: {
        uint64_t V = 0;
        if (Wt != 0 || !ReadLeb128(B, Pos, V))
          return false;
        Out.UptimeSec = V;
        break;
      }
      case 5: {
        uint64_t V = 0;
        if (Wt != 0 || !ReadLeb128(B, Pos, V))
          return false;
        Out.RssiDbm = Unzigzag32(static_cast<uint32_t>(V));
        break;
      }
      case 6:
        if (Wt != 1 || B.size() - Pos < 8)
          return false;
        Out.CpuLoad = omnibuf::bits_to_float64(omnibuf::read_u64_le(B.data() + Pos));
        Pos += 8;
        break;
      case 7: {
        FString TagStr;
        if (Wt != 2 || !DecodePbFString(B, Pos, TagStr))
          return false;
        Out.Tags.Add(std::move(TagStr));
        break;
      }
      case 8: {
        if (Wt == 2) {
          uint64_t Len = 0;
          if (!ReadLeb128(B, Pos, Len) || Len > B.size() - Pos)
            return false;
          const size_t End = Pos + static_cast<size_t>(Len);
          while (Pos < End) {
            uint64_t Pv = 0;
            if (!ReadLeb128(B.subspan(0, End), Pos, Pv))
              return false;
            Out.Prefixes.Add(static_cast<uint32>(Pv));
          }
        } else if (Wt == 0) {
          uint64_t Pv = 0;
          if (!ReadLeb128(B, Pos, Pv))
            return false;
          Out.Prefixes.Add(static_cast<uint32>(Pv));
        } else {
          return false;
        }
        break;
      }
      case 9: {
        uint64_t Len = 0;
        if (Wt != 2 || !ReadLeb128(B, Pos, Len) || Len > B.size() - Pos)
          return false;
        if (!Out.Location.IsSet())
          Out.Location.Emplace();
        if (!DecodeLocation(B.subspan(Pos, static_cast<size_t>(Len)), Out.Location.GetValue())) {
          return false;
        }
        Pos += static_cast<size_t>(Len);
        break;
      }
      case 10: {
        uint64_t Len = 0;
        if (Wt != 2 || !ReadLeb128(B, Pos, Len) || Len > B.size() - Pos)
          return false;
        FNeighbor Nb;
        if (!DecodeNeighbor(B.subspan(Pos, static_cast<size_t>(Len)), Nb))
          return false;
        Out.Neighbors.Add(std::move(Nb));
        Pos += static_cast<size_t>(Len);
        break;
      }
      case 11: {
        uint64_t V = 0;
        if (Wt != 0 || !ReadLeb128(B, Pos, V))
          return false;
        Out.Sequence = V;
        break;
      }
      default:
        if (!SkipPbWire(B, Pos, Wt))
          return false;
        break;
    }
  }
  return true;
}

}  // namespace pb_leb128

// ============================================================================
// Fast RFC 8259 JSON Baseline over UE FPeerUpdate
// ============================================================================

namespace json_codec {

inline void WriteLit(omnibuf::FastWriter& W, std::string_view Lit) {
  W.write_bytes(Lit.data(), Lit.size());
}

inline void WriteU64(omnibuf::FastWriter& W, uint64_t V) {
  W.ensure(24);
  char* Cur = reinterpret_cast<char*>(W.raw_cur());
  const auto [Ptr, Ec] = std::to_chars(Cur, Cur + 24, V);
  if (Ec == std::errc{})
    W.set_raw_cur(reinterpret_cast<uint8_t*>(Ptr));
}

inline void WriteI32(omnibuf::FastWriter& W, int32_t V) {
  W.ensure(16);
  char* Cur = reinterpret_cast<char*>(W.raw_cur());
  const auto [Ptr, Ec] = std::to_chars(Cur, Cur + 16, V);
  if (Ec == std::errc{})
    W.set_raw_cur(reinterpret_cast<uint8_t*>(Ptr));
}

inline void WriteF32(omnibuf::FastWriter& W, float V) {
  W.ensure(32);
  char* Cur = reinterpret_cast<char*>(W.raw_cur());
  const auto [Ptr, Ec] = std::to_chars(Cur, Cur + 32, V);
  if (Ec == std::errc{})
    W.set_raw_cur(reinterpret_cast<uint8_t*>(Ptr));
}

inline void WriteF64(omnibuf::FastWriter& W, double V) {
  W.ensure(32);
  char* Cur = reinterpret_cast<char*>(W.raw_cur());
  const auto [Ptr, Ec] = std::to_chars(Cur, Cur + 32, V);
  if (Ec == std::errc{})
    W.set_raw_cur(reinterpret_cast<uint8_t*>(Ptr));
}

inline void WriteJsonFString(omnibuf::FastWriter& W, const FString& S) {
  const int32 Len = S.Len();
  const TCHAR* Ptr = *S;
  bool SimpleAscii = true;
  for (int32 i = 0; i < Len; ++i) {
    const uint16_t Cu = static_cast<uint16_t>(Ptr[i]);
    if (Cu < 0x20u || Cu >= 0x80u || Cu == '"' || Cu == '\\') {
      SimpleAscii = false;
      break;
    }
  }
  if (SimpleAscii) [[likely]] {
    const size_t N = static_cast<size_t>(Len);
    W.ensure(N + 2);
    uint8_t* Dst = W.raw_cur();
    *Dst++ = '"';
    for (int32 i = 0; i < Len; ++i) Dst[i] = static_cast<uint8_t>(Ptr[i]);
    Dst += N;
    *Dst++ = '"';
    W.set_raw_cur(Dst);
    return;
  }
  auto Utf8 = omnibuf::unreal::ToUtf8(S);
  if (!Utf8)
    throw std::invalid_argument("json_codec: invalid UTF-16");
  static constexpr char kHex[] = "0123456789abcdef";
  W.write_byte('"');
  for (unsigned char C : Utf8.value()) {
    switch (C) {
      case '"':
        WriteLit(W, "\\\"");
        break;
      case '\\':
        WriteLit(W, "\\\\");
        break;
      case '\b':
        WriteLit(W, "\\b");
        break;
      case '\f':
        WriteLit(W, "\\f");
        break;
      case '\n':
        WriteLit(W, "\\n");
        break;
      case '\r':
        WriteLit(W, "\\r");
        break;
      case '\t':
        WriteLit(W, "\\t");
        break;
      default:
        if (C < 0x20u) {
          char Esc[6] = {'\\', 'u', '0', '0', kHex[(C >> 4) & 0x0Fu], kHex[C & 0x0Fu]};
          W.write_bytes(Esc, 6);
        } else {
          W.write_byte(C);
        }
        break;
    }
  }
  W.write_byte('"');
}

std::vector<uint8_t> EncodePeerUpdate(const FPeerUpdate& P) {
  std::vector<uint8_t> Out;
  omnibuf::FastWriter W(Out, 512);
  WriteLit(W, "{\"asn\":");
  WriteU64(W, P.Asn);
  WriteLit(W, ",\"router_id\":");
  WriteJsonFString(W, P.RouterId);
  WriteLit(W, ",\"active\":");
  WriteLit(W, P.bActive ? "true" : "false");
  WriteLit(W, ",\"uptime_sec\":");
  WriteU64(W, P.UptimeSec);
  WriteLit(W, ",\"rssi_dbm\":");
  WriteI32(W, P.RssiDbm);
  WriteLit(W, ",\"cpu_load\":");
  WriteF64(W, P.CpuLoad);
  WriteLit(W, ",\"tags\":[");
  for (int32 i = 0; i < P.Tags.Num(); ++i) {
    if (i > 0)
      W.write_byte(',');
    WriteJsonFString(W, P.Tags[i]);
  }
  WriteLit(W, "],\"prefixes\":[");
  for (int32 i = 0; i < P.Prefixes.Num(); ++i) {
    if (i > 0)
      W.write_byte(',');
    WriteU64(W, P.Prefixes[i]);
  }
  W.write_byte(']');
  if (P.Location.IsSet()) {
    const auto& Loc = P.Location.GetValue();
    WriteLit(W, ",\"location\":{\"region\":");
    WriteJsonFString(W, Loc.Region);
    WriteLit(W, ",\"datacenter\":");
    WriteJsonFString(W, Loc.Datacenter);
    WriteLit(W, ",\"city\":");
    WriteJsonFString(W, Loc.City);
    WriteLit(W, ",\"rack\":");
    WriteU64(W, Loc.Rack);
    WriteLit(W, ",\"latitude\":");
    WriteF32(W, Loc.Latitude);
    WriteLit(W, ",\"longitude\":");
    WriteF32(W, Loc.Longitude);
    W.write_byte('}');
  }
  WriteLit(W, ",\"neighbors\":[");
  for (int32 i = 0; i < P.Neighbors.Num(); ++i) {
    if (i > 0)
      W.write_byte(',');
    const auto& Nb = P.Neighbors[i];
    WriteLit(W, "{\"peer_asn\":");
    WriteU64(W, Nb.PeerAsn);
    WriteLit(W, ",\"router\":");
    WriteJsonFString(W, Nb.Router);
    WriteLit(W, ",\"latency_us\":");
    WriteU64(W, Nb.LatencyUs);
    WriteLit(W, ",\"established\":");
    WriteLit(W, Nb.bEstablished ? "true" : "false");
    W.write_byte('}');
  }
  WriteLit(W, "],\"sequence\":");
  WriteU64(W, P.Sequence);
  W.write_byte('}');
  W.finish();
  return Out;
}

class JsonParser {
 public:
  explicit JsonParser(std::string_view Src) noexcept : Src_(Src) {}

  bool ParsePeer(FPeerUpdate& Out) {
    if (!Consume('{'))
      return false;
    SkipWs();
    if (TryConsume('}'))
      return true;
    while (true) {
      std::string_view Key;
      if (!ParseKeyView(Key) || !Consume(':'))
        return false;
      SkipWs();
      if (Key == "asn") {
        uint64_t V = 0;
        if (!ParseU64(V))
          return false;
        Out.Asn = static_cast<uint32>(V);
      } else if (Key == "router_id") {
        if (!ParseFString(Out.RouterId))
          return false;
      } else if (Key == "active") {
        if (!ParseBool(Out.bActive))
          return false;
      } else if (Key == "uptime_sec") {
        if (!ParseU64(Out.UptimeSec))
          return false;
      } else if (Key == "rssi_dbm") {
        if (!ParseI32(Out.RssiDbm))
          return false;
      } else if (Key == "cpu_load") {
        if (!ParseF64(Out.CpuLoad))
          return false;
      } else if (Key == "tags") {
        if (!Consume('['))
          return false;
        SkipWs();
        if (!TryConsume(']')) {
          while (true) {
            FString T;
            if (!ParseFString(T))
              return false;
            Out.Tags.Add(std::move(T));
            SkipWs();
            if (TryConsume(']'))
              break;
            if (!Consume(','))
              return false;
          }
        }
      } else if (Key == "prefixes") {
        if (!Consume('['))
          return false;
        SkipWs();
        if (!TryConsume(']')) {
          while (true) {
            uint64_t Pv = 0;
            if (!ParseU64(Pv))
              return false;
            Out.Prefixes.Add(static_cast<uint32>(Pv));
            SkipWs();
            if (TryConsume(']'))
              break;
            if (!Consume(','))
              return false;
          }
        }
      } else if (Key == "location") {
        FLocation Loc;
        if (!ParseLocation(Loc))
          return false;
        Out.Location.Emplace(std::move(Loc));
      } else if (Key == "neighbors") {
        if (!Consume('['))
          return false;
        SkipWs();
        if (!TryConsume(']')) {
          while (true) {
            FNeighbor Nb;
            if (!ParseNeighbor(Nb))
              return false;
            Out.Neighbors.Add(std::move(Nb));
            SkipWs();
            if (TryConsume(']'))
              break;
            if (!Consume(','))
              return false;
          }
        }
      } else if (Key == "sequence") {
        if (!ParseU64(Out.Sequence))
          return false;
      } else {
        return false;
      }
      SkipWs();
      if (TryConsume('}'))
        return true;
      if (!Consume(','))
        return false;
    }
  }

 private:
  void SkipWs() noexcept {
    while (Pos_ < Src_.size()) {
      const char C = Src_[Pos_];
      if (C == ' ' || C == '\t' || C == '\n' || C == '\r')
        ++Pos_;
      else
        break;
    }
  }

  bool Consume(char Want) noexcept {
    SkipWs();
    if (Pos_ < Src_.size() && Src_[Pos_] == Want) {
      ++Pos_;
      return true;
    }
    return false;
  }

  bool TryConsume(char Want) noexcept {
    if (Pos_ < Src_.size() && Src_[Pos_] == Want) {
      ++Pos_;
      return true;
    }
    return false;
  }

  bool ParseKeyView(std::string_view& Key) noexcept {
    SkipWs();
    if (Pos_ >= Src_.size() || Src_[Pos_] != '"')
      return false;
    ++Pos_;
    const size_t Start = Pos_;
    while (Pos_ < Src_.size()) {
      if (Src_[Pos_] == '"') {
        Key = Src_.substr(Start, Pos_ - Start);
        ++Pos_;
        return true;
      }
      if (Src_[Pos_] == '\\')
        return false;
      ++Pos_;
    }
    return false;
  }

  bool ParseFString(FString& Out) {
    SkipWs();
    if (Pos_ >= Src_.size() || Src_[Pos_] != '"')
      return false;
    ++Pos_;
    const size_t Start = Pos_;
    while (Pos_ < Src_.size() && Src_[Pos_] != '"' && Src_[Pos_] != '\\') {
      ++Pos_;
    }
    if (Pos_ < Src_.size() && Src_[Pos_] == '"') [[likely]] {
      const std::string_view Sv = Src_.substr(Start, Pos_ - Start);
      ++Pos_;
      if (!omnibuf::is_valid_utf8(Sv))
        return false;
      return omnibuf::unreal::AssignFStringFromValidUtf8(Sv, Out);
    }
    return false;
  }

  bool ParseBool(bool& Out) noexcept {
    SkipWs();
    if (Src_.substr(Pos_, 4) == "true") {
      Pos_ += 4;
      Out = true;
      return true;
    }
    if (Src_.substr(Pos_, 5) == "false") {
      Pos_ += 5;
      Out = false;
      return true;
    }
    return false;
  }

  bool ParseU64(uint64_t& Out) noexcept {
    SkipWs();
    const char* Begin = Src_.data() + Pos_;
    const char* End = Src_.data() + Src_.size();
    const auto [Ptr, Ec] = std::from_chars(Begin, End, Out);
    if (Ec != std::errc{})
      return false;
    Pos_ = static_cast<size_t>(Ptr - Src_.data());
    return true;
  }

  bool ParseI32(int32_t& Out) noexcept {
    SkipWs();
    const char* Begin = Src_.data() + Pos_;
    const char* End = Src_.data() + Src_.size();
    const auto [Ptr, Ec] = std::from_chars(Begin, End, Out);
    if (Ec != std::errc{})
      return false;
    Pos_ = static_cast<size_t>(Ptr - Src_.data());
    return true;
  }

  bool ParseF32(float& Out) noexcept {
    SkipWs();
    const char* Begin = Src_.data() + Pos_;
    const char* End = Src_.data() + Src_.size();
    const auto [Ptr, Ec] = std::from_chars(Begin, End, Out);
    if (Ec != std::errc{})
      return false;
    Pos_ = static_cast<size_t>(Ptr - Src_.data());
    return true;
  }

  bool ParseF64(double& Out) noexcept {
    SkipWs();
    const char* Begin = Src_.data() + Pos_;
    const char* End = Src_.data() + Src_.size();
    const auto [Ptr, Ec] = std::from_chars(Begin, End, Out);
    if (Ec != std::errc{})
      return false;
    Pos_ = static_cast<size_t>(Ptr - Src_.data());
    return true;
  }

  bool ParseLocation(FLocation& Loc) {
    if (!Consume('{'))
      return false;
    SkipWs();
    if (TryConsume('}'))
      return true;
    while (true) {
      std::string_view Key;
      if (!ParseKeyView(Key) || !Consume(':'))
        return false;
      SkipWs();
      if (Key == "region") {
        if (!ParseFString(Loc.Region))
          return false;
      } else if (Key == "datacenter") {
        if (!ParseFString(Loc.Datacenter))
          return false;
      } else if (Key == "city") {
        if (!ParseFString(Loc.City))
          return false;
      } else if (Key == "rack") {
        uint64_t V = 0;
        if (!ParseU64(V))
          return false;
        Loc.Rack = static_cast<uint32>(V);
      } else if (Key == "latitude") {
        if (!ParseF32(Loc.Latitude))
          return false;
      } else if (Key == "longitude") {
        if (!ParseF32(Loc.Longitude))
          return false;
      } else {
        return false;
      }
      SkipWs();
      if (TryConsume('}'))
        return true;
      if (!Consume(','))
        return false;
    }
  }

  bool ParseNeighbor(FNeighbor& Nb) {
    if (!Consume('{'))
      return false;
    SkipWs();
    if (TryConsume('}'))
      return true;
    while (true) {
      std::string_view Key;
      if (!ParseKeyView(Key) || !Consume(':'))
        return false;
      SkipWs();
      if (Key == "peer_asn") {
        uint64_t V = 0;
        if (!ParseU64(V))
          return false;
        Nb.PeerAsn = static_cast<uint32>(V);
      } else if (Key == "router") {
        if (!ParseFString(Nb.Router))
          return false;
      } else if (Key == "latency_us") {
        uint64_t V = 0;
        if (!ParseU64(V))
          return false;
        Nb.LatencyUs = static_cast<uint32>(V);
      } else if (Key == "established") {
        if (!ParseBool(Nb.bEstablished))
          return false;
      } else {
        return false;
      }
      SkipWs();
      if (TryConsume('}'))
        return true;
      if (!Consume(','))
        return false;
    }
  }

  std::string_view Src_;
  size_t Pos_ = 0;
};

bool DecodePeerUpdate(std::span<const uint8_t> B, FPeerUpdate& Out) {
  const std::string_view Sv(reinterpret_cast<const char*>(B.data()), B.size());
  JsonParser Parser(Sv);
  return Parser.ParsePeer(Out);
}

}  // namespace json_codec

// ============================================================================
// Benchmark Harness & JSON Serialization
// ============================================================================

struct BenchConfig {
  int Samples = 7;
  double MinSampleSec = 0.08;
  bool Smoke = false;
};

struct BenchResult {
  std::string Name;
  int64_t NsPerOp = 0;
  int64_t OpsPerSec = 0;
  std::optional<size_t> WireBytes{};
  bool Highlight = false;
  bool Baseline = false;
};

struct BenchCategory {
  std::string Id;
  std::string Title;
  std::vector<BenchResult> Results;
};

template <typename Fn>
BenchResult RunBench(const BenchConfig& Cfg, std::string Name, Fn&& Body, bool Highlight = false,
                     bool Baseline = false, std::optional<size_t> WireBytes = std::nullopt) {
  using Clock = std::chrono::steady_clock;

  // Warmup and calibrate iterations per sample.
  for (int i = 0; i < 64; ++i) {
    Body();
  }
  uint64_t Iters = Cfg.Smoke ? 64 : 1024;
  if (!Cfg.Smoke) {
    while (true) {
      const auto T0 = Clock::now();
      for (uint64_t i = 0; i < Iters; ++i) {
        Body();
      }
      const double Elapsed = std::chrono::duration<double>(Clock::now() - T0).count();
      if (Elapsed >= Cfg.MinSampleSec || Iters >= (1ULL << 26)) {
        break;
      }
      if (Elapsed <= 1e-6) {
        Iters *= 16;
      } else {
        const double Scale = std::min(16.0, std::max(2.0, (Cfg.MinSampleSec * 1.15) / Elapsed));
        Iters = static_cast<uint64_t>(static_cast<double>(Iters) * Scale);
      }
    }
  }

  const int NumSamples = Cfg.Smoke ? 1 : Cfg.Samples;
  std::vector<double> SamplesNs;
  SamplesNs.reserve(static_cast<size_t>(NumSamples));
  for (int S = 0; S < NumSamples; ++S) {
    const auto T0 = Clock::now();
    for (uint64_t i = 0; i < Iters; ++i) {
      Body();
    }
    const double Ns = std::chrono::duration<double, std::nano>(Clock::now() - T0).count();
    SamplesNs.push_back(Ns / static_cast<double>(Iters));
  }
  std::sort(SamplesNs.begin(), SamplesNs.end());
  const double MedianNs = SamplesNs[SamplesNs.size() / 2];

  BenchResult R;
  R.Name = std::move(Name);
  R.NsPerOp = static_cast<int64_t>(std::llround(MedianNs));
  R.OpsPerSec = (MedianNs > 0.0) ? static_cast<int64_t>(std::llround(1e9 / MedianNs)) : 0;
  R.WireBytes = WireBytes;
  R.Highlight = Highlight;
  R.Baseline = Baseline;
  return R;
}

void PrintCategory(const BenchCategory& Cat) {
  std::printf("\n[%s] %s\n", Cat.Id.c_str(), Cat.Title.c_str());
  for (const auto& R : Cat.Results) {
    if (R.WireBytes.has_value()) {
      std::printf("  %-30s %8lld ns/op  %10lld ops/s  (%zuB)\n", R.Name.c_str(),
                  static_cast<long long>(R.NsPerOp), static_cast<long long>(R.OpsPerSec),
                  *R.WireBytes);
    } else {
      std::printf("  %-30s %8lld ns/op  %10lld ops/s\n", R.Name.c_str(),
                  static_cast<long long>(R.NsPerOp), static_cast<long long>(R.OpsPerSec));
    }
  }
}

std::string DetectRuntime() {
#if defined(__apple_build_version__)
  return "Apple Clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) +
         "." + std::to_string(__clang_patchlevel__) + " (UE5 C++20)";
#elif defined(__clang__)
  return "Clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) + "." +
         std::to_string(__clang_patchlevel__) + " (UE5 C++20)";
#elif defined(__GNUC__)
  return "GCC " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__) + "." +
         std::to_string(__GNUC_PATCHLEVEL__) + " (UE5 C++20)";
#else
  return "C++20 (UE5)";
#endif
}

std::string DetectPlatform() {
#if defined(__APPLE__)
  return "darwin";
#elif defined(__linux__)
  return "linux";
#elif defined(_WIN32)
  return "windows";
#else
  return "unknown";
#endif
}

std::string DetectArch() {
#if defined(__aarch64__) || defined(_M_ARM64)
  return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
  return "amd64";
#else
  return "unknown";
#endif
}

std::string DetectCpuModel() {
#ifdef __APPLE__
  char Buf[256] = {};
  size_t Len = sizeof(Buf);
  if (sysctlbyname("machdep.cpu.brand_string", Buf, &Len, nullptr, 0) == 0 && Len > 0) {
    return std::string(Buf);
  }
#elif defined(__linux__)
  std::ifstream In("/proc/cpuinfo");
  std::string Line;
  while (std::getline(In, Line)) {
    if (Line.starts_with("model name")) {
      const size_t Colon = Line.find(':');
      if (Colon != std::string::npos) {
        std::string Val = Line.substr(Colon + 1);
        while (!Val.empty() && (Val.front() == ' ' || Val.front() == '\t')) Val.erase(Val.begin());
        if (!Val.empty())
          return Val;
      }
    }
  }
#endif
  return "Unknown CPU";
}

std::string JsonEscape(std::string_view S) {
  std::string Out;
  Out.reserve(S.size() + 2);
  Out.push_back('"');
  for (char C : S) {
    if (C == '"' || C == '\\')
      Out.push_back('\\');
    Out.push_back(C);
  }
  Out.push_back('"');
  return Out;
}

std::string SerializeBenchmarksJson(std::string_view Runtime, std::string_view Platform,
                                    std::string_view Arch, std::string_view Cpu,
                                    const std::vector<BenchCategory>& Categories) {
  std::ostringstream Os;
  Os << "{\n";
  Os << "  \"language\": \"unreal\",\n";
  Os << "  \"runtime\": " << JsonEscape(Runtime) << ",\n";
  Os << "  \"platform\": " << JsonEscape(Platform) << ",\n";
  Os << "  \"arch\": " << JsonEscape(Arch) << ",\n";
  Os << "  \"cpu\": " << JsonEscape(Cpu) << ",\n";
  Os << "  \"workload\": \"PeerUpdate\",\n";
  Os << "  \"categories\": [\n";
  for (size_t c = 0; c < Categories.size(); ++c) {
    const auto& Cat = Categories[c];
    Os << "    {\n";
    Os << "      \"id\": " << JsonEscape(Cat.Id) << ",\n";
    Os << "      \"title\": " << JsonEscape(Cat.Title) << ",\n";
    Os << "      \"unit\": \"ns\",\n";
    Os << "      \"results\": [\n";
    for (size_t r = 0; r < Cat.Results.size(); ++r) {
      const auto& Res = Cat.Results[r];
      Os << "        {\n";
      Os << "          \"name\": " << JsonEscape(Res.Name) << ",\n";
      Os << "          \"nsPerOp\": " << Res.NsPerOp << ",\n";
      Os << "          \"opsPerSec\": " << Res.OpsPerSec;
      if (Res.WireBytes.has_value()) {
        Os << ",\n          \"wireBytes\": " << *Res.WireBytes;
      }
      if (Res.Highlight) {
        Os << ",\n          \"highlight\": true";
      }
      if (Res.Baseline) {
        Os << ",\n          \"baseline\": true";
      }
      Os << "\n        }" << (r + 1 < Cat.Results.size() ? "," : "") << "\n";
    }
    Os << "      ]\n";
    Os << "    }" << (c + 1 < Categories.size() ? "," : "") << "\n";
  }
  Os << "  ]\n";
  Os << "}\n";
  return Os.str();
}

// Helper for Opaque lookup of location.city (field 9 -> field 3) without full decode.
[[nodiscard]] inline std::string_view OpaqueLookupCityView(std::span<const uint8_t> Packet) {
  const auto [LocSlice, HasLoc] = omnibuf::locate_last_submsg_slice(Packet, 9);
  if (!HasLoc)
    return {};
  const auto [City, HasCity] = omnibuf::read_string_view(LocSlice, 3);
  return HasCity ? City : std::string_view{};
}

// Helper for Opaque selective sequence mutation (check city == "Frankfurt", splice field 11 += 1).
[[nodiscard]] inline std::vector<uint8_t> OpaqueMutateSequence(std::span<const uint8_t> Packet) {
  if (OpaqueLookupCityView(Packet) != "Frankfurt")
    std::abort();
  const auto [Seq, HasSeq] = omnibuf::read_uint(Packet, 11);
  if (!HasSeq)
    std::abort();
  const uint64_t NextSeq = Seq + 1ULL;
  return omnibuf::splice_fields(
      {}, Packet, uint64_t{1} << 11, 11, [NextSeq](std::vector<uint8_t>& Dst, uint16_t) {
        omnibuf::append_varint(Dst, (uint64_t{11} << 4) | omnibuf::WireUint);
        omnibuf::append_varint(Dst, NextSeq);
      });
}

// Helper for Opaque embedded growth (read field 9 Location fields, grow datacenter to 20 KiB,
// splice field 9 while skipping 32 trailing neighbors verbatim).
[[nodiscard]] inline std::vector<uint8_t> OpaqueMutateEmbeddedGrow(std::span<const uint8_t> Packet,
                                                                   std::string_view GrownDcUtf8) {
  const auto [LocSlice, HasLoc] = omnibuf::locate_last_submsg_slice(Packet, 9);
  if (!HasLoc)
    std::abort();

  const auto [RegionSv, HasRegion] = omnibuf::read_string_view(LocSlice, 1);
  const auto [CitySv, HasCity] = omnibuf::read_string_view(LocSlice, 3);
  const auto [RackVal, HasRack] = omnibuf::read_uint(LocSlice, 4);
  const auto [LatVal, HasLat] = omnibuf::read_float32(LocSlice, 5);
  const auto [LonVal, HasLon] = omnibuf::read_float32(LocSlice, 6);
  if (!HasRegion || !HasCity || !HasRack || !HasLat || !HasLon)
    std::abort();

  return omnibuf::splice_fields(
      {}, Packet, uint64_t{1} << 9, 9, [&](std::vector<uint8_t>& Dst, uint16_t) {
        const size_t BodyHint = RegionSv.size() + GrownDcUtf8.size() + CitySv.size() + 64;
        omnibuf::FastWriter W(Dst, BodyHint + 16);
        W.write_tag_const<9, omnibuf::WireSubMsg>();
        const bool Use4B = BodyHint > 16383u;
        const size_t LenPos = W.reserve_len_hint(BodyHint);
        W.write_tagged_bytes<1, omnibuf::WireString>(RegionSv.data(), RegionSv.size());
        W.write_tagged_bytes<2, omnibuf::WireString>(GrownDcUtf8.data(), GrownDcUtf8.size());
        W.write_tagged_bytes<3, omnibuf::WireString>(CitySv.data(), CitySv.size());
        W.write_tagged_varint<4, omnibuf::WireUint>(RackVal);
        W.write_tagged_u32<5, omnibuf::WireFloat32>(omnibuf::float32_to_bits(LatVal));
        W.write_tagged_u32<6, omnibuf::WireFloat32>(omnibuf::float32_to_bits(LonVal));
        W.backpatch_len_hint(LenPos, Use4B);
        W.finish();
      });
}

}  // namespace

int main(int argc, char** argv) {
  BenchConfig Cfg;
  std::optional<std::filesystem::path> ExplicitOutPath;
  for (int i = 1; i < argc; ++i) {
    const std::string_view Arg(argv[i]);
    if (Arg == "--smoke") {
      Cfg.Smoke = true;
    } else if (Arg == "--out" && i + 1 < argc) {
      ExplicitOutPath = argv[++i];
    }
  }

  const FPeerUpdate Sample = CreateSamplePeerUpdate();
  const uint64_t ExpectedChecksum = ComputePeerChecksum(Sample);

  const auto OmniRes = omnibuf::unreal::MarshalToVector(Sample);
  if (!OmniRes) {
    std::fprintf(stderr, "bench_unreal: failed encoding PeerUpdate: %s\n", OmniRes.error().c_str());
    return EXIT_FAILURE;
  }
  const std::vector<uint8_t> OmniBytes = OmniRes.value();
  const std::vector<uint8_t> ProtobufBytes = pb_leb128::EncodePeerUpdate(Sample);
  const std::vector<uint8_t> JsonBytes = json_codec::EncodePeerUpdate(Sample);

  // Verify round-trip parity across all three codecs before timing.
  {
    FPeerUpdate D1, D2, D3;
    if (!omnibuf::unreal::Unmarshal(OmniBytes, D1).ok() ||
        ComputePeerChecksum(D1) != ExpectedChecksum ||
        !pb_leb128::DecodePeerUpdate(ProtobufBytes, D2) ||
        ComputePeerChecksum(D2) != ExpectedChecksum ||
        !json_codec::DecodePeerUpdate(JsonBytes, D3) ||
        ComputePeerChecksum(D3) != ExpectedChecksum) {
      std::fprintf(stderr, "bench_unreal: round-trip checksum verification failed\n");
      return EXIT_FAILURE;
    }
  }

  // Verify Opaque mutate_sequence parity.
  {
    FPeerUpdate Want = Sample;
    Want.Sequence += 1ULL;
    const auto Spliced = OpaqueMutateSequence(OmniBytes);
    FPeerUpdate Got;
    if (!omnibuf::unreal::Unmarshal(Spliced, Got).ok() ||
        ComputePeerChecksum(Got) != ComputePeerChecksum(Want)) {
      std::fprintf(stderr, "bench_unreal: Opaque mutate_sequence verification failed\n");
      return EXIT_FAILURE;
    }
  }

  // Stress workload 5: Large Embedded Message Encode (>16 KiB length shifts).
  FPeerUpdate ShiftedSample = Sample;
  ShiftedSample.Location.GetValue().Datacenter = RepeatAscii('d', 20480);
  ShiftedSample.Neighbors[0].Router = RepeatAscii('n', 18432);
  const uint64_t ExpectedShiftedChecksum = ComputePeerChecksum(ShiftedSample);

  const auto ShiftedOmniRes = omnibuf::unreal::MarshalToVector(ShiftedSample);
  if (!ShiftedOmniRes)
    return EXIT_FAILURE;
  const std::vector<uint8_t> ShiftedOmni = ShiftedOmniRes.value();
  const std::vector<uint8_t> ShiftedPb = pb_leb128::EncodePeerUpdate(ShiftedSample);
  const std::vector<uint8_t> ShiftedJson = json_codec::EncodePeerUpdate(ShiftedSample);
  {
    FPeerUpdate S1, S2, S3;
    if (!omnibuf::unreal::Unmarshal(ShiftedOmni, S1).ok() ||
        ComputePeerChecksum(S1) != ExpectedShiftedChecksum ||
        !pb_leb128::DecodePeerUpdate(ShiftedPb, S2) ||
        ComputePeerChecksum(S2) != ExpectedShiftedChecksum ||
        !json_codec::DecodePeerUpdate(ShiftedJson, S3) ||
        ComputePeerChecksum(S3) != ExpectedShiftedChecksum) {
      std::fprintf(stderr, "bench_unreal: shifted round-trip checksum verification failed\n");
      return EXIT_FAILURE;
    }
  }

  // Stress workload 6: Embedded Message Growth (32 trailing neighbors, location grows to >16 KiB).
  const FPeerUpdate Routing32 = CreatePeerUpdate32Neighbors();
  const FString GrownDcFStr = RepeatAscii('d', 20480);
  const std::string GrownDcUtf8(20480, 'd');
  const auto Routing32OmniRes = omnibuf::unreal::MarshalToVector(Routing32);
  if (!Routing32OmniRes)
    return EXIT_FAILURE;
  const std::vector<uint8_t> Routing32Omni = Routing32OmniRes.value();
  const std::vector<uint8_t> Routing32Pb = pb_leb128::EncodePeerUpdate(Routing32);
  const std::vector<uint8_t> Routing32Json = json_codec::EncodePeerUpdate(Routing32);

  FPeerUpdate ExpectedGrown32 = Routing32;
  ExpectedGrown32.Location.GetValue().Datacenter = GrownDcFStr;
  const uint64_t ExpectedGrownChecksum = ComputePeerChecksum(ExpectedGrown32);

  const auto GrownOmniSample = OpaqueMutateEmbeddedGrow(Routing32Omni, GrownDcUtf8);
  const auto GrownPbSample = [&] {
    FPeerUpdate Gp;
    if (!pb_leb128::DecodePeerUpdate(Routing32Pb, Gp) || !Gp.Location.IsSet())
      std::abort();
    Gp.Location.GetValue().Datacenter = GrownDcFStr;
    return pb_leb128::EncodePeerUpdate(Gp);
  }();
  const auto GrownJsonSample = [&] {
    FPeerUpdate Gj;
    if (!json_codec::DecodePeerUpdate(Routing32Json, Gj) || !Gj.Location.IsSet())
      std::abort();
    Gj.Location.GetValue().Datacenter = GrownDcFStr;
    return json_codec::EncodePeerUpdate(Gj);
  }();
  {
    FPeerUpdate G1, G2, G3;
    if (!omnibuf::unreal::Unmarshal(GrownOmniSample, G1).ok() ||
        ComputePeerChecksum(G1) != ExpectedGrownChecksum ||
        !pb_leb128::DecodePeerUpdate(GrownPbSample, G2) ||
        ComputePeerChecksum(G2) != ExpectedGrownChecksum ||
        !json_codec::DecodePeerUpdate(GrownJsonSample, G3) ||
        ComputePeerChecksum(G3) != ExpectedGrownChecksum) {
      std::fprintf(stderr, "bench_unreal: mutate_embedded_grow verification failed\n");
      return EXIT_FAILURE;
    }
  }

  const std::string Runtime = DetectRuntime();
  const std::string Platform = DetectPlatform();
  const std::string Arch = DetectArch();
  const std::string Cpu = DetectCpuModel();
  std::printf("============================================================================\n");
  std::printf("OmniBuf-Unreal Benchmark Suite (%s / %s-%s / %s)\n", Runtime.c_str(),
              Platform.c_str(), Arch.c_str(), Cpu.c_str());
  std::printf("Workload: SamplePeerUpdate (OmniBuf = %zuB, Protobuf = %zuB, JSON = %zuB)\n",
              OmniBytes.size(), ProtobufBytes.size(), JsonBytes.size());
  std::printf("============================================================================\n");

  std::vector<BenchCategory> Categories;

  // 1. Full Message Encode Speed
  BenchCategory EncodeCat{
      .Id = "encode",
      .Title = "Full Message Encode Speed",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    DoNotOptimize(Sample);
                    auto Out = omnibuf::unreal::MarshalToVector(Sample);
                    if (!Out)
                      std::abort();
                    SinkBytes(Out.value());
                  },
                  true, true, OmniBytes.size()),
              RunBench(
                  Cfg, "Protobuf (LEB128 Wire)",
                  [&] {
                    DoNotOptimize(Sample);
                    auto Out = pb_leb128::EncodePeerUpdate(Sample);
                    SinkBytes(Out);
                  },
                  false, false, ProtobufBytes.size()),
              RunBench(
                  Cfg, "JSON",
                  [&] {
                    DoNotOptimize(Sample);
                    auto Out = json_codec::EncodePeerUpdate(Sample);
                    SinkBytes(Out);
                  },
                  false, false, JsonBytes.size()),
          },
  };
  PrintCategory(EncodeCat);
  Categories.push_back(std::move(EncodeCat));

  // 2. Full Message Decode Speed
  BenchCategory DecodeCat{
      .Id = "decode",
      .Title = "Full Message Decode Speed",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    std::span<const uint8_t> Sp(OmniBytes);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!omnibuf::unreal::Unmarshal(Sp, Msg).ok())
                      std::abort();
                    const uint64_t D = DigestPeerLight(Msg);
                    DoNotOptimize(D);
                  },
                  true, true),
              RunBench(Cfg, "Protobuf (LEB128 Wire)",
                       [&] {
                         std::span<const uint8_t> Sp(ProtobufBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!pb_leb128::DecodePeerUpdate(Sp, Msg))
                           std::abort();
                         const uint64_t D = DigestPeerLight(Msg);
                         DoNotOptimize(D);
                       }),
              RunBench(Cfg, "JSON",
                       [&] {
                         std::span<const uint8_t> Sp(JsonBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!json_codec::DecodePeerUpdate(Sp, Msg))
                           std::abort();
                         const uint64_t D = DigestPeerLight(Msg);
                         DoNotOptimize(D);
                       }),
          },
  };
  PrintCategory(DecodeCat);
  Categories.push_back(std::move(DecodeCat));

  // 3. Read a Single Nested Field (location.city == "Frankfurt")
  BenchCategory LookupCat{
      .Id = "lookup_city",
      .Title = "Read a Single Nested Field",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Opaque)",
                  [&] {
                    std::span<const uint8_t> Sp(OmniBytes);
                    DoNotOptimize(Sp);
                    const std::string_view City = OpaqueLookupCityView(Sp);
                    if (City != "Frankfurt")
                      std::abort();
                    const char* P = City.data();
                    const size_t N = City.size();
                    DoNotOptimize(P);
                    DoNotOptimize(N);
                  },
                  true, true),
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    std::span<const uint8_t> Sp(OmniBytes);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!omnibuf::unreal::Unmarshal(Sp, Msg).ok() || !Msg.Location.IsSet() ||
                        Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                      std::abort();
                    }
                    const int32 Len = Msg.Location.GetValue().City.Len();
                    DoNotOptimize(Len);
                  },
                  true, false),
              RunBench(Cfg, "Protobuf (LEB128 Wire)",
                       [&] {
                         std::span<const uint8_t> Sp(ProtobufBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!pb_leb128::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet() ||
                             Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                           std::abort();
                         }
                         const int32 Len = Msg.Location.GetValue().City.Len();
                         DoNotOptimize(Len);
                       }),
              RunBench(Cfg, "JSON",
                       [&] {
                         std::span<const uint8_t> Sp(JsonBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!json_codec::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet() ||
                             Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                           std::abort();
                         }
                         const int32 Len = Msg.Location.GetValue().City.Len();
                         DoNotOptimize(Len);
                       }),
          },
  };
  PrintCategory(LookupCat);
  Categories.push_back(std::move(LookupCat));

  // 4. Selective Single-Field Mutation (verify city == "Frankfurt", increment sequence + 1)
  BenchCategory MutateCat{
      .Id = "mutate_sequence",
      .Title = "Selective Single-Field Mutation",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Opaque)",
                  [&] {
                    std::span<const uint8_t> Sp(OmniBytes);
                    DoNotOptimize(Sp);
                    auto Out = OpaqueMutateSequence(Sp);
                    SinkBytes(Out);
                  },
                  true, true),
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    std::span<const uint8_t> Sp(OmniBytes);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!omnibuf::unreal::Unmarshal(Sp, Msg).ok() || !Msg.Location.IsSet() ||
                        Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                      std::abort();
                    }
                    Msg.Sequence += 1ULL;
                    auto Out = omnibuf::unreal::MarshalToVector(Msg);
                    if (!Out)
                      std::abort();
                    SinkBytes(Out.value());
                  },
                  true, false),
              RunBench(Cfg, "Protobuf (LEB128 Wire)",
                       [&] {
                         std::span<const uint8_t> Sp(ProtobufBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!pb_leb128::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet() ||
                             Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                           std::abort();
                         }
                         Msg.Sequence += 1ULL;
                         auto Out = pb_leb128::EncodePeerUpdate(Msg);
                         SinkBytes(Out);
                       }),
              RunBench(Cfg, "JSON",
                       [&] {
                         std::span<const uint8_t> Sp(JsonBytes);
                         DoNotOptimize(Sp);
                         FPeerUpdate Msg;
                         if (!json_codec::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet() ||
                             Msg.Location.GetValue().City != FString(TEXT("Frankfurt"))) {
                           std::abort();
                         }
                         Msg.Sequence += 1ULL;
                         auto Out = json_codec::EncodePeerUpdate(Msg);
                         SinkBytes(Out);
                       }),
          },
  };
  PrintCategory(MutateCat);
  Categories.push_back(std::move(MutateCat));

  // 5. Large Embedded Message Encode (>16 KiB length shifts)
  BenchCategory ShiftEncodeCat{
      .Id = "encode_nested_shift",
      .Title = "Large Embedded Message Encode",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    DoNotOptimize(ShiftedSample);
                    auto Out = omnibuf::unreal::MarshalToVector(ShiftedSample);
                    if (!Out)
                      std::abort();
                    SinkBytes(Out.value());
                  },
                  true, true, ShiftedOmni.size()),
              RunBench(
                  Cfg, "Protobuf (LEB128 Wire)",
                  [&] {
                    DoNotOptimize(ShiftedSample);
                    auto Out = pb_leb128::EncodePeerUpdate(ShiftedSample);
                    SinkBytes(Out);
                  },
                  false, false, ShiftedPb.size()),
              RunBench(
                  Cfg, "JSON",
                  [&] {
                    DoNotOptimize(ShiftedSample);
                    auto Out = json_codec::EncodePeerUpdate(ShiftedSample);
                    SinkBytes(Out);
                  },
                  false, false, ShiftedJson.size()),
          },
  };
  PrintCategory(ShiftEncodeCat);
  Categories.push_back(std::move(ShiftEncodeCat));

  // 6. Embedded Message Growth (32 trailing neighbors, location grows to >16 KiB)
  BenchCategory GrowMutateCat{
      .Id = "mutate_embedded_grow",
      .Title = "Embedded Message Growth",
      .Results =
          {
              RunBench(
                  Cfg, "OmniBuf (Opaque)",
                  [&] {
                    std::span<const uint8_t> Sp(Routing32Omni);
                    DoNotOptimize(Sp);
                    auto Out = OpaqueMutateEmbeddedGrow(Sp, GrownDcUtf8);
                    SinkBytes(Out);
                  },
                  true, true, GrownOmniSample.size()),
              RunBench(
                  Cfg, "OmniBuf (Unreal C++20 Struct)",
                  [&] {
                    std::span<const uint8_t> Sp(Routing32Omni);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!omnibuf::unreal::Unmarshal(Sp, Msg).ok() || !Msg.Location.IsSet()) {
                      std::abort();
                    }
                    Msg.Location.GetValue().Datacenter = GrownDcFStr;
                    auto Out = omnibuf::unreal::MarshalToVector(Msg);
                    if (!Out)
                      std::abort();
                    SinkBytes(Out.value());
                  },
                  true, false, GrownOmniSample.size()),
              RunBench(
                  Cfg, "Protobuf (LEB128 Wire)",
                  [&] {
                    std::span<const uint8_t> Sp(Routing32Pb);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!pb_leb128::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet()) {
                      std::abort();
                    }
                    Msg.Location.GetValue().Datacenter = GrownDcFStr;
                    auto Out = pb_leb128::EncodePeerUpdate(Msg);
                    SinkBytes(Out);
                  },
                  false, false, GrownPbSample.size()),
              RunBench(
                  Cfg, "JSON",
                  [&] {
                    std::span<const uint8_t> Sp(Routing32Json);
                    DoNotOptimize(Sp);
                    FPeerUpdate Msg;
                    if (!json_codec::DecodePeerUpdate(Sp, Msg) || !Msg.Location.IsSet()) {
                      std::abort();
                    }
                    Msg.Location.GetValue().Datacenter = GrownDcFStr;
                    auto Out = json_codec::EncodePeerUpdate(Msg);
                    SinkBytes(Out);
                  },
                  false, false, GrownJsonSample.size()),
          },
  };
  PrintCategory(GrowMutateCat);
  Categories.push_back(std::move(GrowMutateCat));

  if (Cfg.Smoke && !ExplicitOutPath.has_value()) {
    std::printf("\nSmoke verification passed across all 6 categories (JSON file unchanged).\n");
    return EXIT_SUCCESS;
  }

  std::filesystem::path OutPath = "testdata/benchmarks.json";
  if (ExplicitOutPath.has_value()) {
    OutPath = *ExplicitOutPath;
  } else {
#ifdef OMNIBUF_BENCH_JSON_PATH
    OutPath = OMNIBUF_BENCH_JSON_PATH;
#endif
  }

  if (OutPath.has_parent_path()) {
    std::filesystem::create_directories(OutPath.parent_path());
  }
  std::ofstream OutFile(OutPath, std::ios::binary);
  if (!OutFile) {
    std::fprintf(stderr, "bench_unreal: failed to write %s\n", OutPath.string().c_str());
    return EXIT_FAILURE;
  }
  OutFile << SerializeBenchmarksJson(Runtime, Platform, Arch, Cpu, Categories);
  OutFile.close();

  std::printf("\nWrote structured benchmark results to %s\n", OutPath.string().c_str());
  return EXIT_SUCCESS;
}
