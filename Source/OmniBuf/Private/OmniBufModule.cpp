// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#include "OmniBufModule.h"

DEFINE_LOG_CATEGORY(LogOmniBuf);

void FOmniBufModule::StartupModule() {
  UE_LOG(LogOmniBuf, Log, TEXT("OmniBuf runtime module initialized (C++20, Spec v1 DRAFT-1)."));
}

void FOmniBufModule::ShutdownModule() {
  UE_LOG(LogOmniBuf, Log, TEXT("OmniBuf runtime module shut down."));
}

IMPLEMENT_MODULE(FOmniBufModule, OmniBuf)
