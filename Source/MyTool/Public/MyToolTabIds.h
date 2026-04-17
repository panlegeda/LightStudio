// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include "Tools/Modes.h"

namespace MyTool::EditorModes
{
	/** Must match FEditorModeRegistry::RegisterMode id (EditorMode.<ID> in commands). */
	inline const FEditorModeID LightTemplate(TEXT("MyTool.LightTemplate"));
}
