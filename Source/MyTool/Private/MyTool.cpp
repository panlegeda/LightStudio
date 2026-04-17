// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyTool.h"
#include "MyToolStyle.h"
#include "MyToolCommands.h"
#include "MyToolTabIds.h"
#include "SLightTemplateBrowser.h"
#include "EditorLevelUtils.h"
#include "Engine/Brush.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPhysicsVolume.h"
#include "GameFramework/WorldSettings.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "LevelEditor.h"
#include "EditorModeRegistry.h"
#include "FLightTemplateEdMode.h"
#include "LevelUtils.h"
#include "EditorModeManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserMenuContexts.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Async/Async.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ObjectTools.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"
#include "UnrealClient.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "ToolMenus.h"
#include "AssetToolsModule.h"

static const FName MyToolTabName("MyTool");

#define LOCTEXT_NAMESPACE "FMyToolModule"

namespace
{
	FString GetLightTemplateRootDir()
	{
		return FString(TEXT("C:/LightTemplates/"));
	}

	FString SanitizeMountSegment(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT(":"), TEXT("_"));
		Out.ReplaceInline(TEXT("/"), TEXT("_"));
		Out.ReplaceInline(TEXT("\\"), TEXT("_"));
		Out.ReplaceInline(TEXT("*"), TEXT("_"));
		Out.ReplaceInline(TEXT("?"), TEXT("_"));
		Out.ReplaceInline(TEXT("\""), TEXT("_"));
		Out.ReplaceInline(TEXT("<"), TEXT("_"));
		Out.ReplaceInline(TEXT(">"), TEXT("_"));
		Out.ReplaceInline(TEXT("|"), TEXT("_"));
		return Out;
	}

	FString GetLightTemplateContentDir(const FString& TemplateFolderName)
	{
		return FPaths::Combine(GetLightTemplateRootDir(), TemplateFolderName, TEXT("Content"));
	}

	FString BuildTemplateMountPoint(const FString& TemplateFolderName)
	{
		return FString::Printf(TEXT("/LightTemplates/%s/"), *SanitizeMountSegment(TemplateFolderName));
	}

	FString GetLightTemplateDownloadBaseUrl()
	{
		FString Url;
		GConfig->GetString(TEXT("MyTool.LightTemplate"), TEXT("DownloadBaseUrl"), Url, GEngineIni);
		return Url.TrimStartAndEnd();
	}

	bool ExpandLightTemplateZipWindows(const FString& ZipPath, const FString& DestDir)
	{
		IFileManager::Get().MakeDirectory(*DestDir, true);

		const FString EscapedZip = ZipPath.Replace(TEXT("'"), TEXT("''"));
		const FString EscapedDest = DestDir.Replace(TEXT("'"), TEXT("''"));
		const FString PsArgs = FString::Printf(
			TEXT("-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath '%s' -DestinationPath '%s' -Force\""),
			*EscapedZip,
			*EscapedDest);

		int32 ReturnCode = 0;
		FString StdOut;
		FString StdErr;
		const bool bLaunched = FPlatformProcess::ExecProcess(TEXT("powershell.exe"), *PsArgs, &ReturnCode, &StdOut, &StdErr);
		return bLaunched && ReturnCode == 0;
	}
}

namespace MyTool::LightingTemplate
{
	static FString SanitizeForFolderName(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT(":"), TEXT("_"));
		Out.ReplaceInline(TEXT("/"), TEXT("_"));
		Out.ReplaceInline(TEXT("\\"), TEXT("_"));
		Out.ReplaceInline(TEXT("*"), TEXT("_"));
		Out.ReplaceInline(TEXT("?"), TEXT("_"));
		Out.ReplaceInline(TEXT("\""), TEXT("_"));
		Out.ReplaceInline(TEXT("<"), TEXT("_"));
		Out.ReplaceInline(TEXT(">"), TEXT("_"));
		Out.ReplaceInline(TEXT("|"), TEXT("_"));
		return Out;
	}

	static bool TryGetPackageFilenameForCopy(const FName& PackageName, FString& OutFilename)
	{
		const FString LongName = PackageName.ToString();

		// Try map first, then asset.
		FString MapFilename;
		if (FPackageName::TryConvertLongPackageNameToFilename(LongName, MapFilename, FPackageName::GetMapPackageExtension()) && IFileManager::Get().FileExists(*MapFilename))
		{
			OutFilename = MoveTemp(MapFilename);
			return true;
		}

		FString AssetFilename;
		if (FPackageName::TryConvertLongPackageNameToFilename(LongName, AssetFilename, FPackageName::GetAssetPackageExtension()) && IFileManager::Get().FileExists(*AssetFilename))
		{
			OutFilename = MoveTemp(AssetFilename);
			return true;
		}

		return false;
	}

	static void CopySidecarIfExists(const FString& SrcBaseNoExt, const FString& DstBaseNoExt, const TCHAR* Ext)
	{
		const FString Src = SrcBaseNoExt + Ext;
		if (!IFileManager::Get().FileExists(*Src))
		{
			return;
		}
		const FString Dst = DstBaseNoExt + Ext;
		IFileManager::Get().Copy(*Dst, *Src, /*bReplaceExisting*/ true, /*bEvenIfReadOnly*/ true);
	}

	static bool CopyPackageToTemplateContent(const FString& SrcAbs, const FString& ProjectContentAbs, const FString& TemplateContentAbs)
	{
		// Robustly derive relative path under Project/Content (handles / vs \ and trailing slashes).
		FString SrcNorm = FPaths::ConvertRelativePathToFull(SrcAbs);
		FString ProjectContentNorm = FPaths::ConvertRelativePathToFull(ProjectContentAbs);
		FString TemplateContentNorm = FPaths::ConvertRelativePathToFull(TemplateContentAbs);
		FPaths::NormalizeFilename(SrcNorm);
		FPaths::NormalizeFilename(ProjectContentNorm);
		FPaths::NormalizeFilename(TemplateContentNorm);

		// Only copy assets that live under this project's Content folder.
		if (!SrcNorm.StartsWith(ProjectContentNorm, ESearchCase::IgnoreCase))
		{
			return false;
		}

		FString Rel = SrcNorm;
		FPaths::MakePathRelativeTo(Rel, *ProjectContentNorm);
		const FString DstAbs = FPaths::Combine(TemplateContentNorm, Rel);

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(DstAbs), /*Tree*/ true);
		IFileManager::Get().Copy(*DstAbs, *SrcAbs, /*bReplaceExisting*/ true, /*bEvenIfReadOnly*/ true);

		// Copy sidecars (.uexp/.ubulk) if present.
		const FString SrcNoExt = FPaths::ChangeExtension(SrcAbs, TEXT(""));
		const FString DstNoExt = FPaths::ChangeExtension(DstAbs, TEXT(""));
		CopySidecarIfExists(SrcNoExt, DstNoExt, TEXT("uexp"));
		CopySidecarIfExists(SrcNoExt, DstNoExt, TEXT("ubulk"));
		return true;
	}

	static void CollectPackageDependenciesRecursive(IAssetRegistry& AssetRegistry, const FName& RootPackage, TSet<FName>& InOutPackages)
	{
		TArray<FName> Stack;
		Stack.Add(RootPackage);

		using namespace UE::AssetRegistry;
		// UE 5.5: FDependencyQuery is configured via EDependencyQuery flags or left default.
		// Default query returns all dependencies for the given category (includes hard + soft).
		const FDependencyQuery HardAndSoftQuery;

		while (Stack.Num() > 0)
		{
			const FName Current = Stack.Pop(EAllowShrinking::No);
			if (InOutPackages.Contains(Current))
			{
				continue;
			}

			InOutPackages.Add(Current);

			TArray<FName> Deps;
			// Migration-style: collect package dependencies, include hard + soft.
			AssetRegistry.GetDependencies(Current, Deps, EDependencyCategory::Package, HardAndSoftQuery);

			for (const FName& Dep : Deps)
			{
				if (!InOutPackages.Contains(Dep))
				{
					Stack.Add(Dep);
				}
			}
		}
	}

	static bool UploadWorldAsLightingTemplate(const FAssetData& WorldAsset)
	{
		if (!WorldAsset.IsValid() || !WorldAsset.IsInstanceOf<UWorld>())
		{
			return false;
		}

		// Template folder name = map asset name.
		const FString TemplateName = SanitizeForFolderName(WorldAsset.AssetName.ToString());
		const FString TemplateRootAbs = FString(TEXT("C:/LightTemplates/")) / TemplateName;
		const FString TemplateContentAbs = TemplateRootAbs / TEXT("Content");
		const FString PreviewAbs = TemplateRootAbs / TEXT("preview.png");

		// Ensure destination structure exists and overwrite previous Content.
		IFileManager::Get().MakeDirectory(*TemplateRootAbs, /*Tree*/ true);
		IFileManager::Get().DeleteDirectory(*TemplateContentAbs, /*RequireExists*/ false, /*Tree*/ true);
		IFileManager::Get().MakeDirectory(*TemplateContentAbs, /*Tree*/ true);
		IFileManager::Get().Delete(*PreviewAbs, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);

		// Strongly suggest saving the world package before migrating.
 		if (UPackage* Pkg = WorldAsset.GetPackage())
		{
			TArray<UPackage*> PackagesToSave;
			PackagesToSave.Add(Pkg);
			FEditorFileUtils::PromptForCheckoutAndSave(PackagesToSave, /*bCheckDirty*/ true, /*bPromptToSave*/ false);
		}

		FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		IAssetRegistry& AssetRegistry = ARM.Get();

		// Collect root package + dependencies.
		const FName RootPackage = WorldAsset.PackageName;
		TSet<FName> Packages;
		CollectPackageDependenciesRecursive(AssetRegistry, RootPackage, Packages);

		const FString ProjectContentAbs = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());

		int32 CopiedCount = 0;
		for (const FName& PkgName : Packages)
		{
			FString SrcAbs;
			if (!TryGetPackageFilenameForCopy(PkgName, SrcAbs))
			{
				continue;
			}

			if (CopyPackageToTemplateContent(SrcAbs, ProjectContentAbs, TemplateContentAbs))
			{
				++CopiedCount;
			}
		}

		// Request a viewport screenshot of the current editor view.
		FScreenshotRequest::RequestScreenshot(PreviewAbs, /*bShowUI*/ false, /*bAddFilenameSuffix*/ false);
		if (GEditor)
		{
			GEditor->RedrawAllViewports(/*bInvalidateHitProxies*/ false);
		}

		return CopiedCount > 0;
	}

	static bool SaveWorldAsLocalCopy(const FAssetData& WorldAsset, FString& OutObjectPath)
	{
		OutObjectPath.Reset();
		if (!WorldAsset.IsValid() || !WorldAsset.IsInstanceOf<UWorld>())
		{
			return false;
		}

		UObject* SourceAsset = WorldAsset.GetAsset();
		if (!SourceAsset)
		{
			return false;
		}

		const FString DestPath = TEXT("/Game/LocalLightTemplates");
		FString NewName = FString::Printf(TEXT("%s_Local"), *WorldAsset.AssetName.ToString());
		FString PackageName = DestPath / NewName;
		int32 Index = 1;
		while (FPackageName::DoesPackageExist(PackageName))
		{
			NewName = FString::Printf(TEXT("%s_Local_%d"), *WorldAsset.AssetName.ToString(), Index++);
			PackageName = DestPath / NewName;
		}

		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
		if (UObject* Duplicated = AssetTools.Get().DuplicateAsset(NewName, DestPath, SourceAsset))
		{
			OutObjectPath = Duplicated->GetPathName();
			return true;
		}
		return false;
	}
}

void FMyToolModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module
	
	FMyToolStyle::Initialize();
	FMyToolStyle::ReloadTextures();

	FMyToolCommands::Register();
	
	PluginCommands = MakeShareable(new FUICommandList);

	PluginCommands->MapAction(
		FMyToolCommands::Get().OpenPluginWindow,
		FExecuteAction::CreateRaw(this, &FMyToolModule::PluginButtonClicked),
		FCanExecuteAction());

	PluginCommands->MapAction(
		FMyToolCommands::Get().ToggleLightTemplateBrowser,
		FExecuteAction::CreateRaw(this, &FMyToolModule::ToggleLightTemplatePanel),
		FCanExecuteAction());

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FMyToolModule::RegisterMenus));

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(MyToolTabName, FOnSpawnTab::CreateRaw(this, &FMyToolModule::OnSpawnPluginTab))
		.SetDisplayName(LOCTEXT("FMyToolTabTitle", "MyTool"))
		.SetMenuType(ETabSpawnerMenuType::Hidden);

	// Light-template UI is registered by FLightTemplateModeToolkit on the level editor tab manager (left mode sidebar).

	// Puts "灯光模板" in the mode dropdown (选择/地形/植物...).
	FEditorModeRegistry::Get().RegisterMode<FLightTemplateEdMode>(
		MyTool::EditorModes::LightTemplate,
		LOCTEXT("MyToolLightTemplateModeName", "灯光模板"),
		FSlateIcon(FMyToolStyle::GetStyleSetName(), "MyTool.OpenPluginWindow"),
		true,
		100000);

	ObjectModifiedDelegateHandle = FCoreUObjectDelegates::OnObjectModified.AddRaw(this, &FMyToolModule::HandleObjectModified);
}

void FMyToolModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.

	CancelLightTemplateHttpRequest();

	if (ObjectModifiedDelegateHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectModified.Remove(ObjectModifiedDelegateHandle);
		ObjectModifiedDelegateHandle.Reset();
	}

	FEditorModeRegistry::Get().UnregisterMode(MyTool::EditorModes::LightTemplate);

	UnloadActiveLightTemplate();
	LightTemplateBrowserWidget.Reset();

	UToolMenus::UnRegisterStartupCallback(this);

	UToolMenus::UnregisterOwner(this);

	FMyToolStyle::Shutdown();

	FMyToolCommands::Unregister();

	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(MyToolTabName);
}

TSharedRef<SDockTab> FMyToolModule::OnSpawnPluginTab(const FSpawnTabArgs& SpawnTabArgs)
{
	FText WidgetText = FText::Format(
		LOCTEXT("WindowWidgetText", "Add code to {0} in {1} to override this window's contents"),
		FText::FromString(TEXT("FMyToolModule::OnSpawnPluginTab")),
		FText::FromString(TEXT("MyTool.cpp"))
		);

	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			// Put your tab content here!
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(WidgetText)
			]
		];
}

void FMyToolModule::PluginButtonClicked()
{
	FGlobalTabmanager::Get()->TryInvokeTab(MyToolTabName);
}

void FMyToolModule::RegisterMenus()
{
	// Owner will be used for cleanup in call to UToolMenus::UnregisterOwner
	FToolMenuOwnerScoped OwnerScoped(this);

	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
		{
			FToolMenuSection& Section = Menu->FindOrAddSection("WindowLayout");
			Section.AddMenuEntryWithCommandList(FMyToolCommands::Get().OpenPluginWindow, PluginCommands);
		}
	}

	// Toolbar order: PlayToolBar (play + platform) -> User -> SettingsToolbar.
	// Extend the User toolbar to place controls between platform and settings gear.
	{
		UToolMenu* UserToolBar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.User");
		{
			FToolMenuSection& Section = UserToolBar->FindOrAddSection("MyTestTool");
			FToolMenuEntry& Entry = Section.AddEntry(FToolMenuEntry::InitToolBarButton(FMyToolCommands::Get().OpenPluginWindow));
			Entry.SetCommandList(PluginCommands);
		}
	}

	// Content Browser: right click on World (Level/.umap) asset
	{
		if (UToolMenu* WorldAssetMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.World"))
		{
			WorldAssetMenu->AddDynamicSection("MyTool_LightingTemplate", FNewToolMenuDelegate::CreateLambda([](UToolMenu* ToolMenu)
			{
				if (!ToolMenu)
				{
					return;
				}

				UContentBrowserAssetContextMenuContext* Ctx = ToolMenu->Context.FindContext<UContentBrowserAssetContextMenuContext>();
				if (!Ctx || Ctx->SelectedAssets.Num() != 1)
				{
					return;
				}

				const FAssetData& WorldAsset = Ctx->SelectedAssets[0];
				if (!WorldAsset.IsValid() || !WorldAsset.IsInstanceOf<UWorld>())
				{
					return;
				}

				FToolMenuSection& Section = ToolMenu->FindOrAddSection("MyToolLightingTemplate");
				Section.AddMenuEntry(
					"MyTool_UploadLightingTemplate",
					LOCTEXT("MyTool_UploadLightingTemplate_Label", "上传灯光模板"),
					LOCTEXT("MyTool_UploadLightingTemplate_Tooltip", "将该关卡(UMAP)按迁移方式复制到 C:\\LightTemplates\\<模板名>\\Content，并截取当前视口为 preview.png"),
					FSlateIcon(FMyToolStyle::GetStyleSetName(), "MyTool.OpenPluginWindow"),
					FToolUIActionChoice(FUIAction(
						FExecuteAction::CreateLambda([WorldAsset]()
						{
							MyTool::LightingTemplate::UploadWorldAsLightingTemplate(WorldAsset);
						})
					))
				);

				Section.AddMenuEntry(
					"MyTool_SaveLightingTemplateAsLocalCopy",
					LOCTEXT("MyTool_SaveLightingTemplateAsLocalCopy_Label", "保存为本地副本"),
					LOCTEXT("MyTool_SaveLightingTemplateAsLocalCopy_Tooltip", "将该灯光模板另存为 /Game/LocalLightTemplates 下的可编辑副本，避免误改公共模板。"),
					FSlateIcon(FMyToolStyle::GetStyleSetName(), "MyTool.OpenPluginWindow"),
					FToolUIActionChoice(FUIAction(
						FExecuteAction::CreateLambda([WorldAsset]()
						{
							FString NewPath;
							const bool bOk = MyTool::LightingTemplate::SaveWorldAsLocalCopy(WorldAsset, NewPath);
							FNotificationInfo Info(bOk
								? FText::Format(LOCTEXT("MyTool_SaveLocalCopyOk", "本地副本已创建：{0}"), FText::FromString(NewPath))
								: LOCTEXT("MyTool_SaveLocalCopyFail", "保存本地副本失败，请查看 Output Log。"));
							Info.bFireAndForget = true;
							Info.ExpireDuration = bOk ? 5.f : 6.f;
							FSlateNotificationManager::Get().AddNotification(Info);
						})
					))
				);
			}));
		}
	}
}

void FMyToolModule::ToggleLightTemplatePanel()
{
	FEditorModeTools& ModeTools = GLevelEditorModeTools();
	const FEditorModeID ModeID = MyTool::EditorModes::LightTemplate;
	if (ModeTools.IsModeActive(ModeID))
	{
		ModeTools.DeactivateMode(ModeID);
	}
	else
	{
		ModeTools.ActivateMode(ModeID);
	}
}

void FMyToolModule::SetLightTemplateBrowserWidget(TSharedPtr<SLightTemplateBrowser> InWidget)
{
	LightTemplateBrowserWidget = InWidget;
}

void FMyToolModule::OnLightTemplateClicked(FString TemplateFolderName)
{
	if (ActiveLightTemplateFolder == TemplateFolderName)
	{
		CancelLightTemplateHttpRequest();
		UnloadActiveLightTemplate();
		ActiveLightTemplateFolder.Empty();
	}
	else
	{
		CancelLightTemplateHttpRequest();
		UnloadActiveLightTemplate();
		ActiveLightTemplateFolder = TemplateFolderName;

		const FString BaseUrl = GetLightTemplateDownloadBaseUrl();
		if (!BaseUrl.IsEmpty())
		{
			StartLightTemplateDownloadThenLoad(TemplateFolderName);
		}
		else
		{
			if (!LoadLightTemplate(TemplateFolderName))
			{
				FNotificationInfo Info(FText::Format(
					LOCTEXT("LightTplLoadFail", "灯光模板「{0}」加载失败，请查看 Output Log 中 LoadLightTemplate 的提示。"),
					FText::FromString(TemplateFolderName)));
				Info.bFireAndForget = true;
				Info.ExpireDuration = 6.f;
				FSlateNotificationManager::Get().AddNotification(Info);
			}
		}
	}

	if (LightTemplateBrowserWidget.IsValid())
	{
		LightTemplateBrowserWidget->Refresh();
	}
}

void FMyToolModule::CancelLightTemplateHttpRequest()
{
	if (LightTemplateHttpRequest.IsValid())
	{
		LightTemplateHttpRequest->CancelRequest();
		LightTemplateHttpRequest.Reset();
	}
}

void FMyToolModule::StartLightTemplateDownloadThenLoad(const FString& TemplateFolderName)
{
	CancelLightTemplateHttpRequest();

	FString Base = GetLightTemplateDownloadBaseUrl();
	if (Base.IsEmpty())
	{
		if (!LoadLightTemplate(TemplateFolderName))
		{
			FNotificationInfo Info(FText::Format(
				LOCTEXT("LightTplLoadFailSync", "灯光模板「{0}」加载失败，请查看 Output Log。"),
				FText::FromString(TemplateFolderName)));
			Info.bFireAndForget = true;
			Info.ExpireDuration = 6.f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
		if (LightTemplateBrowserWidget.IsValid())
		{
			LightTemplateBrowserWidget->Refresh();
		}
		return;
	}

	if (!Base.EndsWith(TEXT("/")))
	{
		Base += TEXT("/");
	}
	const FString Url = Base + TemplateFolderName + TEXT(".zip");

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(600.f);

	LightTemplateHttpRequest = Req;

	Req->OnProcessRequestComplete().BindLambda(
		[this, TemplateFolderName](FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			AsyncTask(ENamedThreads::GameThread, [this, TemplateFolderName, Response, bConnectedSuccessfully]()
			{
				HandleLightTemplateHttpResult(TemplateFolderName, Response, bConnectedSuccessfully);
			});
		});

	Req->ProcessRequest();
}

void FMyToolModule::HandleLightTemplateHttpResult(const FString& TemplateFolderName, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
	LightTemplateHttpRequest.Reset();

	if (ActiveLightTemplateFolder != TemplateFolderName)
	{
		return;
	}

	const FString TemplateRoot = FPaths::Combine(GetLightTemplateRootDir(), TemplateFolderName);
	const FString ZipPath = TemplateRoot / TEXT("_download.zip");

	const bool bHttpOk = bConnectedSuccessfully && Response.IsValid() && Response->GetResponseCode() >= 200 && Response->GetResponseCode() < 300;
	if (bHttpOk)
	{
		const TArray<uint8>& Body = Response->GetContent();
		if (Body.Num() > 0)
		{
			IFileManager::Get().MakeDirectory(*TemplateRoot, true);
			if (FFileHelper::SaveArrayToFile(Body, *ZipPath))
			{
				ExpandLightTemplateZipWindows(ZipPath, TemplateRoot);
			}
		}
	}

	IFileManager::Get().Delete(*ZipPath, false, true, true);

	if (!LoadLightTemplate(TemplateFolderName))
	{
		FNotificationInfo Info(FText::Format(
			LOCTEXT("LightTplLoadFailHttp", "灯光模板「{0}」下载或加载失败，请查看 Output Log。"),
			FText::FromString(TemplateFolderName)));
		Info.bFireAndForget = true;
		Info.ExpireDuration = 6.f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	if (LightTemplateBrowserWidget.IsValid())
	{
		LightTemplateBrowserWidget->Refresh();
	}
}

void FMyToolModule::UnloadDuplicatedLightTemplateActors()
{
	if (!GEditor)
	{
		ActiveLightTemplateDuplicatedActors.Empty();
		return;
	}

	if (UEditorActorSubsystem* EAS = GEditor->GetEditorSubsystem<UEditorActorSubsystem>())
	{
		for (int32 i = ActiveLightTemplateDuplicatedActors.Num() - 1; i >= 0; --i)
		{
			if (AActor* A = ActiveLightTemplateDuplicatedActors[i].Get())
			{
				EAS->DestroyActor(A);
			}
		}
	}
	ActiveLightTemplateDuplicatedActors.Empty();
}

void FMyToolModule::UnloadActiveLightTemplate()
{
	UnloadDuplicatedLightTemplateActors();

	if (GEditor && !ActiveLoadedStreamingPackage.IsNone())
	{
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (!World)
		{
			ActiveLoadedStreamingPackage = NAME_None;
		}
		else if (ULevelStreaming* Streaming = FLevelUtils::FindStreamingLevel(World, ActiveLoadedStreamingPackage))
		{
			if (ULevel* Loaded = Streaming->GetLoadedLevel())
			{
				UEditorLevelUtils::RemoveLevelFromWorld(Loaded, true, true);
			}
		}
	}

	ActiveLoadedStreamingPackage = NAME_None;
	if (!ActiveLightTemplateMountPoint.IsEmpty())
	{
		FPackageName::UnRegisterMountPoint(ActiveLightTemplateMountPoint, ActiveLightTemplateMountContentPath);
		ActiveLightTemplateMountPoint.Empty();
		ActiveLightTemplateMountContentPath.Empty();
	}
	bHasShownTemplateReadonlyWarning = false;
}

bool FMyToolModule::LoadLightTemplateByDuplicatingActors(UWorld* DestWorld, const FString& ProjectUmapPath)
{
	if (!GEditor || !DestWorld)
	{
		return false;
	}

	UnloadDuplicatedLightTemplateActors();

	UPackage* Pkg = LoadPackage(nullptr, *ProjectUmapPath, LOAD_None);
	if (!Pkg)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplateByDuplicatingActors: LoadPackage 失败 %s"), *ProjectUmapPath);
		return false;
	}

	UWorld* SrcWorld = UWorld::FindWorldInPackage(Pkg);
	if (!SrcWorld || !SrcWorld->PersistentLevel)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplateByDuplicatingActors: 包中无 UWorld %s"), *ProjectUmapPath);
		return false;
	}

	UEditorActorSubsystem* EAS = GEditor->GetEditorSubsystem<UEditorActorSubsystem>();
	if (!EAS)
	{
		return false;
	}

	TArray<AActor*> ToDup;
	for (AActor* A : SrcWorld->PersistentLevel->Actors)
	{
		if (!IsValid(A))
		{
			continue;
		}
		if (Cast<AWorldSettings>(A))
		{
			continue;
		}
		if (Cast<ADefaultPhysicsVolume>(A))
		{
			continue;
		}
		if (Cast<ABrush>(A))
		{
			continue;
		}
		ToDup.Add(A);
	}

	if (ToDup.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplateByDuplicatingActors: 模板关卡无可用 Actor"));
		return false;
	}

	const TArray<AActor*> NewActors = EAS->DuplicateActors(ToDup, DestWorld, FVector::ZeroVector);
	for (AActor* NewA : NewActors)
	{
		if (IsValid(NewA))
		{
			ActiveLightTemplateDuplicatedActors.Add(NewA);
		}
	}

	ActiveLoadedStreamingPackage = NAME_None;

	if (UUnrealEdEngine* UnrealEd = Cast<UUnrealEdEngine>(GEditor))
	{
		UnrealEd->UpdateVolumeActorVisibility(nullptr);
	}
	GEditor->RedrawAllViewports(true);
	FEditorDelegates::RefreshLevelBrowser.Broadcast();

	FNotificationInfo Info(LOCTEXT("LightTplDupPath", "模板与当前打开的关卡是同一 .umap 包，无法作为子关卡添加；已将其中 Actor 复制到当前关卡（关卡列表仍只有持久关卡属正常）。"));
	Info.bFireAndForget = true;
	Info.ExpireDuration = 8.f;
	FSlateNotificationManager::Get().AddNotification(Info);

	return NewActors.Num() > 0;
}

bool FMyToolModule::LoadLightTemplate(const FString& TemplateFolderName)
{
	if (!GEditor)
	{
		return false;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		return false;
	}

	// 直接挂载模板目录，避免把资源拷贝进项目 Content 导致污染与冲突。
	const FString TemplateContentAbs = FPaths::ConvertRelativePathToFull(GetLightTemplateContentDir(TemplateFolderName));
	if (!FPaths::DirectoryExists(TemplateContentAbs))
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplate: 未找到目录 %s"), *TemplateContentAbs);
		return false;
	}

	const FString MountPoint = BuildTemplateMountPoint(TemplateFolderName);
	const FString MountAbs = TemplateContentAbs / TEXT("");
	if (!FPackageName::MountPointExists(MountPoint))
	{
		FPackageName::RegisterMountPoint(MountPoint, MountAbs);
	}
	ActiveLightTemplateMountPoint = MountPoint;
	ActiveLightTemplateMountContentPath = MountAbs;
	bHasShownTemplateReadonlyWarning = false;

	TArray<FString> Umaps;
	IFileManager::Get().FindFilesRecursive(Umaps, *TemplateContentAbs, TEXT("*.umap"), true, false, true);
	if (Umaps.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplate: 模板下没有 umap: %s"), *TemplateContentAbs);
		return false;
	}

	FString UmapPath = Umaps[0];
	for (const FString& P : Umaps)
	{
		if (FPaths::GetBaseFilename(P) == TemplateFolderName)
		{
			UmapPath = P;
			break;
		}
	}

	if (FPaths::IsRelative(UmapPath))
	{
		UmapPath = FPaths::Combine(TemplateContentAbs, UmapPath);
	}
	UmapPath = FPaths::ConvertRelativePathToFull(UmapPath);

	FString SrcRoot = TemplateContentAbs;
	FPaths::NormalizeDirectoryName(SrcRoot);

	FString RelToContent = UmapPath;
	// MakePathRelativeTo 会对第二参数取 GetPath()；若传入的是「…\Content」目录，会变成「…\上一层」，
	// 导致相对路径永远算错。传入「Content 下的占位文件名」，GetPath 才等于 TemplateContent 根目录。
	const FString AnchorUnderContent = FPaths::Combine(SrcRoot, TEXT("_LightTemplatePathAnchor.txt"));
	if (!FPaths::MakePathRelativeTo(RelToContent, *AnchorUnderContent))
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplate: 无法计算相对路径 (umap=%s, anchor=%s)"), *UmapPath, *AnchorUnderContent);
		return false;
	}

	const FString RelNoExt = FPaths::ChangeExtension(RelToContent, TEXT(""));
	FString LongPackageName = MountPoint + RelNoExt;
	FPaths::NormalizeFilename(LongPackageName);

	// 若模板关卡包名与当前持久关卡相同，AddLevelToWorld 会拒绝（不能把持久关卡再加成子关卡）。
	const FName PersistentPkg = World->PersistentLevel->GetOutermost()->GetFName();
	const FName TargetPkg(*LongPackageName);
	if (TargetPkg == PersistentPkg)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplate: 模板包名与当前持久关卡相同 (%s)，改为复制 Actor"), *LongPackageName);
		return LoadLightTemplateByDuplicatingActors(World, LongPackageName);
	}

	UnloadDuplicatedLightTemplateActors();

	// 与编辑器「关卡」窗口默认一致，优先 Dynamic；失败再试 AlwaysLoaded。
	ULevelStreaming* Streaming = UEditorLevelUtils::AddLevelToWorld(World, *LongPackageName, ULevelStreamingDynamic::StaticClass());
	if (!Streaming)
	{
		Streaming = UEditorLevelUtils::AddLevelToWorld(World, *LongPackageName, ULevelStreamingAlwaysLoaded::StaticClass());
	}
	if (!Streaming)
	{
		UE_LOG(LogTemp, Warning, TEXT("LoadLightTemplate: AddLevelToWorld(Dynamic/AlwaysLoaded) 均失败 %s"), *LongPackageName);
		return false;
	}

	World->FlushLevelStreaming();

	if (Streaming->GetLoadedLevel())
	{
		Streaming->SetShouldBeVisible(true);
	}

	if (World->PersistentLevel && World->SetCurrentLevel(World->PersistentLevel))
	{
		FEditorDelegates::NewCurrentLevel.Broadcast();
	}

	if (UUnrealEdEngine* UnrealEd = Cast<UUnrealEdEngine>(GEditor))
	{
		UnrealEd->UpdateVolumeActorVisibility(nullptr);
	}
	GEditor->RedrawAllViewports(true);

	FEditorDelegates::RefreshLevelBrowser.Broadcast();

	ActiveLoadedStreamingPackage = Streaming->GetWorldAssetPackageFName();
	return !ActiveLoadedStreamingPackage.IsNone();
}

void FMyToolModule::HandleObjectModified(UObject* Object)
{
	if (!Object || ActiveLightTemplateMountPoint.IsEmpty())
	{
		return;
	}

	UPackage* Package = Object->GetOutermost();
	if (!Package)
	{
		return;
	}

	const FString PackageName = Package->GetName();
	if (!PackageName.StartsWith(ActiveLightTemplateMountPoint, ESearchCase::IgnoreCase))
	{
		return;
	}

	// 防止公共模板包被保存：检测到修改就清除脏标记并提醒用户另存本地副本。
	Package->SetDirtyFlag(false);
	if (!bHasShownTemplateReadonlyWarning)
	{
		bHasShownTemplateReadonlyWarning = true;
		FNotificationInfo Info(LOCTEXT("LightTplReadonlyWarn", "公共灯光模板为只读：已阻止保存到公共路径，请使用“保存为本地副本”后再编辑。"));
		Info.bFireAndForget = true;
		Info.ExpireDuration = 7.f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FMyToolModule, MyTool)