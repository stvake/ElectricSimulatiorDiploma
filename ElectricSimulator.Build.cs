// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class ElectricSimulator : ModuleRules
{
	public ElectricSimulator(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
			{ "Core", "CoreUObject", "Engine", "InputCore", "HeadMountedDisplay", "UMG",
			  "Slate", "SlateCore"   // required for NativePaint / FSlateDrawElement in the plot widget
			}
		);
		PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "../ThirdParty"));
	}
}
