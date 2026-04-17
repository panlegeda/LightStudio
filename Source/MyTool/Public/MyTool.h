// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "GameFramework/Actor.h"
#include "UObject/WeakObjectPtr.h"
#include "Delegates/Delegate.h"

class FToolBarBuilder;
class FMenuBuilder;
class SLightTemplateBrowser;

class FMyToolModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
	
	/** This function will be bound to Command (by default it will bring up plugin window) */
	void PluginButtonClicked();

	void ToggleLightTemplatePanel();

	void SetLightTemplateBrowserWidget(TSharedPtr<SLightTemplateBrowser> InWidget);

	FString GetActiveLightTemplateFolder() const { return ActiveLightTemplateFolder; }

	/** Called from the mode toolkit UI when a template row is activated. */
	void OnLightTemplateClicked(FString TemplateFolderName);

private:

	void RegisterMenus();

	TSharedRef<class SDockTab> OnSpawnPluginTab(const class FSpawnTabArgs& SpawnTabArgs);
	void UnloadActiveLightTemplate();
	void UnloadDuplicatedLightTemplateActors();
	bool LoadLightTemplateByDuplicatingActors(class UWorld* DestWorld, const FString& ProjectUmapPath);
	bool LoadLightTemplate(const FString& TemplateFolderName);

	void CancelLightTemplateHttpRequest();
	void StartLightTemplateDownloadThenLoad(const FString& TemplateFolderName);
	void HandleLightTemplateHttpResult(const FString& TemplateFolderName, FHttpResponsePtr Response, bool bConnectedSuccessfully);
	void HandleObjectModified(UObject* Object);

private:
	TSharedPtr<class FUICommandList> PluginCommands;

	TSharedPtr<SLightTemplateBrowser> LightTemplateBrowserWidget;
	FString ActiveLightTemplateFolder;
	FName ActiveLoadedStreamingPackage = NAME_None;
	FString ActiveLightTemplateMountPoint;
	FString ActiveLightTemplateMountContentPath;
	FDelegateHandle ObjectModifiedDelegateHandle;
	bool bHasShownTemplateReadonlyWarning = false;

	/** 包名与持久关卡冲突时复制到场景中的 Actor（卸载时删除） */
	TArray<TWeakObjectPtr<AActor>> ActiveLightTemplateDuplicatedActors;

	TSharedPtr<IHttpRequest> LightTemplateHttpRequest;
};
