// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

class IModuleInterface {
 public:
  virtual ~IModuleInterface() = default;
  virtual void StartupModule() {}
  virtual void ShutdownModule() {}
};

#ifndef IMPLEMENT_MODULE
#define IMPLEMENT_MODULE(ModuleImplClass, ModuleName)
#endif
