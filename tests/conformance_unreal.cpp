// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// Cross-language OmniBuf conformance adapter for omnibuf-unreal.
// Exercises Unreal-adapted structs (FString, TArray, TMap, TOptional, TUniquePtr, Box)
// for TIER_ANNOTATED_STRUCT and schema-less blind decoding for TIER_BLIND.

#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "OmniBufUnrealAdapters.h"

namespace ipc {

constexpr uint32_t kWireFormatJson = 2;

constexpr uint32_t kTierAnnotatedStruct = 3;
constexpr uint32_t kTierBlind = 4;

constexpr uint32_t kMaxFrameBytes = 16u * 1024u * 1024u;

struct ConformanceRequest {
  std::string test_name{};
  std::string message_type{};
  uint32_t tier = 0;
  uint32_t requested_output_format = 0;
  std::vector<uint8_t> omnibuf_payload{};
  std::string json_payload{};
  bool self_describing = false;
  bool test_opaque_splice = false;
  bool test_opaque_splice_shrink = false;
};

struct ConformanceResponse {
  std::string parse_error{};
  std::string serialize_error{};
  std::string runtime_error{};
  std::string skipped{};
  std::vector<uint8_t> omnibuf_payload{};
  std::string json_payload{};
};

}  // namespace ipc

namespace unreal_conformance {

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

struct FAllTypesSubMsg {
  uint32 Id = 0;
  FString Label{};
  bool bFlag = false;
  int64 Score = 0;
};

struct FTestAllTypes {
  uint32 F1Uint32 = 0;
  uint64 F2Uint64 = 0;
  int32 F3Sint32 = 0;
  int64 F4Sint64 = 0;
  bool F5Bool = false;
  FString F6String{};
  TArray<uint8> F7Bytes{};
  TUniquePtr<FAllTypesSubMsg> F8SubMsg{};
  TArray<FString> F9StringArr{};
  TArray<uint32> F10Uint32Arr{};
  TArray<FAllTypesSubMsg> F11SubMsgArr{};
  TMap<FString, uint64> F12MapStrUint{};
  float F13Float32 = 0.0f;
  double F14Float64 = 0.0;
  uint32 F15Fixed32 = 0;
  uint64 F16Fixed64 = 0;
  FString F20OverflowStr{};
};

struct FTreeNode {
  uint32 Id = 0;
  FString Name{};
  int64 Weight = 0;
  omnibuf::Box<FTreeNode> Primary{};
  TArray<FTreeNode> Children{};
  TArray<omnibuf::Box<FTreeNode>> Branches{};
  TMap<FString, uint64> Labels{};
};

struct FNestedNic {
  uint32 IfIndex = 0;
  FString Mac{};
  TArray<uint32> Ips{};
};

struct FNestedServer {
  uint32 ServerId = 0;
  FString Hostname{};
  TArray<FNestedNic> Nics{};
};

struct FNestedRack {
  uint32 RackId = 0;
  FString Zone{};
  TArray<FNestedServer> Servers{};
};

struct FNestedCluster {
  FString ClusterName{};
  TArray<FNestedRack> Racks{};
  uint64 Epoch = 0;
};

}  // namespace unreal_conformance

template <>
struct omnibuf::StructTraits<ipc::ConformanceRequest> {
  static constexpr std::string_view type_name = "omnibuf.conformance.ConformanceRequest";
  static constexpr auto fields() {
    using T = ipc::ConformanceRequest;
    return std::make_tuple(
        omnibuf::field<1, &T::test_name>("test_name"),
        omnibuf::field<2, &T::message_type>("message_type"), omnibuf::field<3, &T::tier>("tier"),
        omnibuf::field<4, &T::requested_output_format>("requested_output_format"),
        omnibuf::field<5, &T::omnibuf_payload>("omnibuf_payload"),
        omnibuf::field<6, &T::json_payload>("json_payload"),
        omnibuf::field<7, &T::self_describing>("self_describing"),
        omnibuf::field<8, &T::test_opaque_splice>("test_opaque_splice"),
        omnibuf::field<9, &T::test_opaque_splice_shrink>("test_opaque_splice_shrink"));
  }
};

template <>
struct omnibuf::StructTraits<ipc::ConformanceResponse> {
  static constexpr std::string_view type_name = "omnibuf.conformance.ConformanceResponse";
  static constexpr auto fields() {
    using T = ipc::ConformanceResponse;
    return std::make_tuple(omnibuf::field<1, &T::parse_error>("parse_error"),
                           omnibuf::field<2, &T::serialize_error>("serialize_error"),
                           omnibuf::field<3, &T::runtime_error>("runtime_error"),
                           omnibuf::field<4, &T::skipped>("skipped"),
                           omnibuf::field<5, &T::omnibuf_payload>("omnibuf_payload"),
                           omnibuf::field<6, &T::json_payload>("json_payload"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FLocation> {
  static constexpr std::string_view type_name = "omnibuf.bench.Location";
  static constexpr auto fields() {
    using T = unreal_conformance::FLocation;
    return std::make_tuple(
        omnibuf::field<1, &T::Region>("region"), omnibuf::field<2, &T::Datacenter>("datacenter"),
        omnibuf::field<3, &T::City>("city"), omnibuf::field<4, &T::Rack>("rack"),
        omnibuf::field<5, &T::Latitude>("latitude"), omnibuf::field<6, &T::Longitude>("longitude"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FNeighbor> {
  static constexpr std::string_view type_name = "omnibuf.bench.Neighbor";
  static constexpr auto fields() {
    using T = unreal_conformance::FNeighbor;
    return std::make_tuple(omnibuf::field<1, &T::PeerAsn>("peer_asn"),
                           omnibuf::field<2, &T::Router>("router"),
                           omnibuf::field<3, &T::LatencyUs>("latency_us"),
                           omnibuf::field<4, &T::bEstablished>("established"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FPeerUpdate> {
  static constexpr std::string_view type_name = "omnibuf.bench.PeerUpdate";
  static constexpr auto fields() {
    using T = unreal_conformance::FPeerUpdate;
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

template <>
struct omnibuf::StructTraits<unreal_conformance::FAllTypesSubMsg> {
  static constexpr std::string_view type_name = "omnibuf.conformance.AllTypesSubMsg";
  static constexpr auto fields() {
    using T = unreal_conformance::FAllTypesSubMsg;
    return std::make_tuple(omnibuf::field<1, &T::Id>("id"), omnibuf::field<2, &T::Label>("label"),
                           omnibuf::field<3, &T::bFlag>("flag"),
                           omnibuf::field<4, &T::Score, omnibuf::WireOverride::Sint>("score"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FTestAllTypes> {
  static constexpr std::string_view type_name = "omnibuf.conformance.TestAllTypes";
  static constexpr auto fields() {
    using T = unreal_conformance::FTestAllTypes;
    return std::make_tuple(
        omnibuf::field<1, &T::F1Uint32>("f1_uint32"), omnibuf::field<2, &T::F2Uint64>("f2_uint64"),
        omnibuf::field<3, &T::F3Sint32, omnibuf::WireOverride::Sint>("f3_sint32"),
        omnibuf::field<4, &T::F4Sint64, omnibuf::WireOverride::Sint>("f4_sint64"),
        omnibuf::field<5, &T::F5Bool>("f5_bool"), omnibuf::field<6, &T::F6String>("f6_string"),
        omnibuf::field<7, &T::F7Bytes>("f7_bytes"), omnibuf::field<8, &T::F8SubMsg>("f8_sub_msg"),
        omnibuf::field<9, &T::F9StringArr>("f9_string_arr"),
        omnibuf::field<10, &T::F10Uint32Arr>("f10_uint32_arr"),
        omnibuf::field<11, &T::F11SubMsgArr>("f11_sub_msg_arr"),
        omnibuf::field<12, &T::F12MapStrUint>("f12_map_str_uint"),
        omnibuf::field<13, &T::F13Float32>("f13_float32"),
        omnibuf::field<14, &T::F14Float64>("f14_float64"),
        omnibuf::field<15, &T::F15Fixed32, omnibuf::WireOverride::Fixed32>("f15_fixed32"),
        omnibuf::field<16, &T::F16Fixed64, omnibuf::WireOverride::Fixed64>("f16_fixed64"),
        omnibuf::field<20, &T::F20OverflowStr>("f20_overflow_str"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FTreeNode> {
  static constexpr std::string_view type_name = "omnibuf.conformance.TreeNode";
  static constexpr auto fields() {
    using T = unreal_conformance::FTreeNode;
    return std::make_tuple(
        omnibuf::field<1, &T::Id>("id"), omnibuf::field<2, &T::Name>("name"),
        omnibuf::field<3, &T::Weight, omnibuf::WireOverride::Sint>("weight"),
        omnibuf::field<4, &T::Primary>("primary"), omnibuf::field<5, &T::Children>("children"),
        omnibuf::field<6, &T::Branches>("branches"), omnibuf::field<7, &T::Labels>("labels"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FNestedNic> {
  static constexpr std::string_view type_name = "omnibuf.conformance.NestedNIC";
  static constexpr auto fields() {
    using T = unreal_conformance::FNestedNic;
    return std::make_tuple(omnibuf::field<1, &T::IfIndex>("if_index"),
                           omnibuf::field<2, &T::Mac>("mac"), omnibuf::field<3, &T::Ips>("ips"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FNestedServer> {
  static constexpr std::string_view type_name = "omnibuf.conformance.NestedServer";
  static constexpr auto fields() {
    using T = unreal_conformance::FNestedServer;
    return std::make_tuple(omnibuf::field<1, &T::ServerId>("server_id"),
                           omnibuf::field<2, &T::Hostname>("hostname"),
                           omnibuf::field<3, &T::Nics>("nics"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FNestedRack> {
  static constexpr std::string_view type_name = "omnibuf.conformance.NestedRack";
  static constexpr auto fields() {
    using T = unreal_conformance::FNestedRack;
    return std::make_tuple(omnibuf::field<1, &T::RackId>("rack_id"),
                           omnibuf::field<2, &T::Zone>("zone"),
                           omnibuf::field<3, &T::Servers>("servers"));
  }
};

template <>
struct omnibuf::StructTraits<unreal_conformance::FNestedCluster> {
  static constexpr std::string_view type_name = "omnibuf.conformance.NestedCluster";
  static constexpr auto fields() {
    using T = unreal_conformance::FNestedCluster;
    return std::make_tuple(omnibuf::field<1, &T::ClusterName>("cluster_name"),
                           omnibuf::field<2, &T::Racks>("racks"),
                           omnibuf::field<3, &T::Epoch>("epoch"));
  }
};

namespace {

ipc::ConformanceResponse HandleBlind(const ipc::ConformanceRequest& Req) {
  ipc::ConformanceResponse Resp;
  auto BlindRes = omnibuf::decode_blind(Req.omnibuf_payload);
  if (!BlindRes) {
    Resp.parse_error = BlindRes.error();
    return Resp;
  }
  if (Req.requested_output_format == ipc::kWireFormatJson) {
    auto JsRes = omnibuf::stringify_blind_json(BlindRes.value());
    if (!JsRes) {
      Resp.json_payload = "{}";
    } else {
      Resp.json_payload = std::move(JsRes.value());
    }
  }
  return Resp;
}

template <typename T>
ipc::ConformanceResponse RoundTripUnrealStruct(const ipc::ConformanceRequest& Req, T&& StaleInit) {
  ipc::ConformanceResponse Resp;
  T Msg = std::move(StaleInit);
  auto Dec = omnibuf::unreal::Unmarshal(Req.omnibuf_payload, Msg);
  if (!Dec) {
    Resp.parse_error = Dec.error();
    return Resp;
  }
  auto Enc = omnibuf::unreal::MarshalToVector(
      Msg, {.deterministic = true, .self_describing = Req.self_describing});
  if (!Enc) {
    Resp.serialize_error = Enc.error();
    return Resp;
  }
  Resp.omnibuf_payload = std::move(Enc.value());
  return Resp;
}

ipc::ConformanceResponse HandleAnnotatedStructTier(const ipc::ConformanceRequest& Req) {
  if (Req.message_type == "omnibuf.bench.PeerUpdate") {
    unreal_conformance::FPeerUpdate Stale;
    Stale.Asn = 777777;
    Stale.RouterId = FString(TEXT("stale"));
    Stale.Location = unreal_conformance::FLocation{
        .Region = FString(TEXT("stale")),
        .Datacenter = FString(),
        .City = FString(TEXT("stale-city")),
        .Rack = 999,
        .Latitude = 0.0f,
        .Longitude = 0.0f,
    };
    return RoundTripUnrealStruct(Req, std::move(Stale));
  }
  if (Req.message_type == "omnibuf.conformance.TreeNode") {
    unreal_conformance::FTreeNode Stale;
    Stale.Id = 888;
    Stale.Name = FString(TEXT("stale-node"));
    Stale.Primary = unreal_conformance::FTreeNode{.Id = 444};
    return RoundTripUnrealStruct(Req, std::move(Stale));
  }
  if (Req.message_type == "omnibuf.conformance.NestedCluster") {
    unreal_conformance::FNestedCluster Stale;
    Stale.ClusterName = FString(TEXT("stale-cluster"));
    Stale.Epoch = 999;
    return RoundTripUnrealStruct(Req, std::move(Stale));
  }
  if (Req.message_type == "omnibuf.conformance.TestAllTypes") {
    unreal_conformance::FTestAllTypes Stale;
    Stale.F1Uint32 = 555555;
    Stale.F6String = FString(TEXT("stale"));
    Stale.F8SubMsg =
        MakeUnique<unreal_conformance::FAllTypesSubMsg>(unreal_conformance::FAllTypesSubMsg{
            .Id = 123, .Label = FString(TEXT("stale")), .bFlag = true, .Score = -5});
    return RoundTripUnrealStruct(Req, std::move(Stale));
  }

  ipc::ConformanceResponse Resp;
  Resp.skipped = "unsupported message_type in unreal struct tier: " + Req.message_type;
  return Resp;
}

enum class EReadStatus {
  Ok,
  CleanEof,
  Error,
};

EReadStatus ReadExact(int Fd, uint8_t* Dst, size_t Len) {
  size_t Off = 0;
  while (Off < Len) {
    const ssize_t N = ::read(Fd, Dst + Off, Len - Off);
    if (N == 0) {
      return (Off == 0) ? EReadStatus::CleanEof : EReadStatus::Error;
    }
    if (N < 0) {
      if (errno == EINTR) {
        continue;
      }
      return EReadStatus::Error;
    }
    Off += static_cast<size_t>(N);
  }
  return EReadStatus::Ok;
}

bool WriteExact(int Fd, const uint8_t* Src, size_t Len) {
  size_t Off = 0;
  while (Off < Len) {
    const ssize_t N = ::write(Fd, Src + Off, Len - Off);
    if (N < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    if (N == 0) {
      return false;
    }
    Off += static_cast<size_t>(N);
  }
  return true;
}

}  // namespace

int main() {
  std::vector<uint8_t> FrameBuf;
  while (true) {
    uint8_t LenBytes[4];
    const EReadStatus St = ReadExact(STDIN_FILENO, LenBytes, 4);
    if (St == EReadStatus::CleanEof) {
      break;
    }
    if (St != EReadStatus::Ok) {
      std::fprintf(stderr, "conformance_unreal: failed reading frame header\n");
      return 1;
    }

    const uint32_t FrameLen = omnibuf::read_u32_le(LenBytes);
    if (FrameLen > ipc::kMaxFrameBytes) {
      std::fprintf(stderr, "conformance_unreal: frame length %u exceeds limit\n", FrameLen);
      return 1;
    }

    FrameBuf.resize(FrameLen);
    if (FrameLen > 0 && ReadExact(STDIN_FILENO, FrameBuf.data(), FrameLen) != EReadStatus::Ok) {
      std::fprintf(stderr, "conformance_unreal: truncated frame payload\n");
      return 1;
    }

    ipc::ConformanceRequest Req;
    auto ReqDec = omnibuf::unmarshal(FrameBuf, Req);
    if (!ReqDec) {
      std::fprintf(stderr, "conformance_unreal: invalid ConformanceRequest: %s\n",
                   ReqDec.error().c_str());
      return 1;
    }

    ipc::ConformanceResponse Resp;
    switch (Req.tier) {
      case ipc::kTierBlind:
        Resp = HandleBlind(Req);
        break;
      case ipc::kTierAnnotatedStruct:
        Resp = HandleAnnotatedStructTier(Req);
        break;
      default:
        Resp.skipped = "tier not exercised by unreal runtime adapter";
        break;
    }

    auto OutRes = omnibuf::marshal(Resp);
    if (!OutRes) {
      std::fprintf(stderr, "conformance_unreal: failed encoding ConformanceResponse: %s\n",
                   OutRes.error().c_str());
      return 1;
    }
    const auto& OutPayload = OutRes.value();
    uint8_t OutLen[4];
    omnibuf::write_u32_le(OutLen, static_cast<uint32_t>(OutPayload.size()));
    if (!WriteExact(STDOUT_FILENO, OutLen, 4)) {
      std::fprintf(stderr, "conformance_unreal: failed writing response length\n");
      return 1;
    }
    if (!OutPayload.empty() && !WriteExact(STDOUT_FILENO, OutPayload.data(), OutPayload.size())) {
      std::fprintf(stderr, "conformance_unreal: failed writing response payload\n");
      return 1;
    }
  }
  return 0;
}
