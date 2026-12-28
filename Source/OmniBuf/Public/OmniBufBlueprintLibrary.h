// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0
//
// Blueprint-callable OmniBuf inspection, validation, and JSON transcoding library.
// Core logic lives in omnibuf::unreal::FBlueprintCodecCore so headless CMake tests
// execute the exact same implementation as Unreal Engine Blueprint nodes.

#pragma once

#include <span>
#include <string>
#include <vector>

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OmniBufModule.h"
#include "OmniBufUnrealAdapters.h"

#if OMNIBUF_UNREAL_ENGINE
#include "OmniBufBlueprintLibrary.generated.h"
#endif

namespace omnibuf::unreal {

class OMNIBUF_API FBlueprintCodecCore {
 public:
  [[nodiscard]] static Result<std::string> DecodeBlindToUtf8Json(std::span<const uint8_t> Packet,
                                                                 DecodeOptions Opts = {});

  [[nodiscard]] static Result<std::vector<uint8_t>> EncodeUtf8JsonToOmniBuf(
      std::string_view JsonUtf8, bool bSelfDescribing = false);

  [[nodiscard]] static Result<void> ValidatePacket(std::span<const uint8_t> Packet,
                                                   DecodeOptions Opts = {});

  [[nodiscard]] static Result<SchemaMeta> InspectSchemaMeta(std::span<const uint8_t> Packet,
                                                            DecodeOptions Opts = {});
};

}  // namespace omnibuf::unreal

UCLASS()
class OMNIBUF_API UOmniBufBlueprintLibrary : public UBlueprintFunctionLibrary {
  GENERATED_BODY()

 public:
  // Decodes any OmniBuf binary packet without a schema into canonical RFC 8259 JSON.
  UFUNCTION(BlueprintCallable, Category = "OmniBuf")
  static bool DecodeBlindToJson(const TArray<uint8>& Packet, FString& OutJson, FString& OutError);

  // Parses a JSON object and encodes it into an OmniBuf binary packet.
  // Keys matching "field_N" map directly to field number N; named keys receive deterministic
  // field numbers in sorted order and emit Field #0 SchemaMeta when bSelfDescribing is true.
  UFUNCTION(BlueprintCallable, Category = "OmniBuf")
  static bool EncodeJsonToOmniBuf(const FString& JsonText, TArray<uint8>& OutPacket,
                                  FString& OutError, bool bSelfDescribing = false);

  // Validates packet framing, varints, wire types, container depths, UTF-8, and Field #0 metadata.
  UFUNCTION(BlueprintCallable, Category = "OmniBuf")
  static bool ValidateOmniBufPacket(const TArray<uint8>& Packet, FString& OutError);

  // Extracts Field #0 self-describing type name and field number -> field name map.
  UFUNCTION(BlueprintCallable, Category = "OmniBuf")
  static bool InspectFieldNames(const TArray<uint8>& Packet, TMap<int32, FString>& OutFieldNames,
                                FString& OutTypeName, FString& OutError);
};
