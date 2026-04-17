// Copyright Epic Games, Inc. All Rights Reserved.

#include "FLightTemplateEdMode.h"
#include "FLightTemplateModeToolkit.h"
#include "EditorModeManager.h"
#include "Toolkits/BaseToolkit.h"
#include "Tools/UEdMode.h"

void FLightTemplateEdMode::Enter()
{
	FEdMode::Enter();

	if (!Toolkit.IsValid())
	{
		Toolkit = MakeShared<FLightTemplateModeToolkit>();
	}

	if (Toolkit.IsValid())
	{
		if (FEditorModeTools* ModeTools = GetModeManager())
		{
			if (TSharedPtr<IToolkitHost> Host = ModeTools->GetToolkitHost())
			{
				Toolkit->Init(Host, TWeakObjectPtr<UEdMode>());
			}
		}
	}
}

void FLightTemplateEdMode::Exit()
{
	Toolkit.Reset();
	FEdMode::Exit();
}
