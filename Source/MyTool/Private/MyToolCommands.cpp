// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyToolCommands.h"

#define LOCTEXT_NAMESPACE "FMyToolModule"

void FMyToolCommands::RegisterCommands()
{
	UI_COMMAND(OpenPluginWindow, "MyTool", "Bring up MyTool window", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(ToggleLightTemplateBrowser, "灯光模板", "打开灯光模板面板（C:\\LightTemplates）", EUserInterfaceActionType::Button, FInputChord());
}

#undef LOCTEXT_NAMESPACE
