// Copyright OmniBuf Contributors. All Rights Reserved.
// SPDX-License-Identifier: Apache-2.0

using System.IO;
using UnrealBuildTool;

public class OmniBuf : ModuleRules
{
	public OmniBuf(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bEnableExceptions = true;

		string ThirdPartyIncludeDir = Path.Combine(ModuleDirectory, "ThirdParty", "omnibuf", "include");
		PublicIncludePaths.Add(ThirdPartyIncludeDir);

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine"
			}
		);
	}
}
