// Copyright Epic Games, Inc. All Rights Reserved.

#include "FLightTemplateModeToolkit.h"
#include "MyTool.h"
#include "MyToolTabIds.h"
#include "SLightTemplateBrowser.h"
#include "EditorModeManager.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "FLightTemplateModeToolkit"

void FLightTemplateModeToolkit::Init(const TSharedPtr<IToolkitHost>& InitToolkitHost, TWeakObjectPtr<UEdMode> InOwningMode)
{
	FModeToolkit::Init(InitToolkitHost, InOwningMode);
}

FName FLightTemplateModeToolkit::GetToolkitFName() const
{
	return FName(TEXT("MyTool.LightTemplateModeToolkit"));
}

FText FLightTemplateModeToolkit::GetBaseToolkitName() const
{
	return LOCTEXT("ToolkitBaseName", "灯光模板");
}

FEdMode* FLightTemplateModeToolkit::GetEditorMode() const
{
	if (!IsHosted())
	{
		return nullptr;
	}
	return GetEditorModeManager().GetActiveMode(MyTool::EditorModes::LightTemplate);
}

TSharedPtr<SWidget> FLightTemplateModeToolkit::GetInlineContent() const
{
	if (!BrowserInstance.IsValid())
	{
		BrowserInstance = SNew(SLightTemplateBrowser)
			.OnItemClicked(FOnLightTemplateItemClicked::CreateLambda([](FString TemplateFolderName)
			{
				FMyToolModule& Mod = FModuleManager::LoadModuleChecked<FMyToolModule>(TEXT("MyTool"));
				Mod.OnLightTemplateClicked(TemplateFolderName);
			}))
			.ActiveTemplateId_Lambda([]()
			{
				if (const FMyToolModule* Mod = FModuleManager::GetModulePtr<FMyToolModule>(TEXT("MyTool")))
				{
					return Mod->GetActiveLightTemplateFolder();
				}
				return FString();
			});

		if (FMyToolModule* Mod = FModuleManager::GetModulePtr<FMyToolModule>(TEXT("MyTool")))
		{
			Mod->SetLightTemplateBrowserWidget(BrowserInstance);
		}
	}

	return BrowserInstance;
}

#undef LOCTEXT_NAMESPACE
