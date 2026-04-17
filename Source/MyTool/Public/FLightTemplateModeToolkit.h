// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/BaseToolkit.h"

class SLightTemplateBrowser;

/** UE 5.5+: FModeToolkit::RegisterTabSpawners is final — use GetInlineContent + GetEditorMode instead. */
class FLightTemplateModeToolkit : public FModeToolkit
{
public:
	virtual void Init(const TSharedPtr<IToolkitHost>& InitToolkitHost, TWeakObjectPtr<UEdMode> InOwningMode) override;

	virtual FName GetToolkitFName() const override;
	virtual FText GetBaseToolkitName() const override;

	virtual FEdMode* GetEditorMode() const override;
	virtual TSharedPtr<SWidget> GetInlineContent() const override;
	virtual bool HasIntegratedToolPalettes() const override { return false; }

private:
	mutable TSharedPtr<SLightTemplateBrowser> BrowserInstance;
};
