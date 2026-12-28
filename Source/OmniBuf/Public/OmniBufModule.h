// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#if defined(__UNREAL__) || defined(UE_BUILD_DEVELOPMENT) || defined(UE_BUILD_DEBUG) || \
    defined(UE_BUILD_TEST) || defined(WITH_EDITOR) ||                                  \
    (defined(UE_BUILD_SHIPPING) && (UE_BUILD_SHIPPING != 0))
#define OMNIBUF_UNREAL_ENGINE 1
#else
#define OMNIBUF_UNREAL_ENGINE 0
#endif

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogOmniBuf, Log, All);

class OMNIBUF_API FOmniBufModule : public IModuleInterface {
 public:
  void StartupModule() override;
  void ShutdownModule() override;
};
