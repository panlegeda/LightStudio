// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/SCompoundWidget.h"

DECLARE_DELEGATE_OneParam(FOnLightTemplateItemClicked, FString /*TemplateFolderName*/);

class SLightTemplateBrowser : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLightTemplateBrowser) {}
		SLATE_EVENT(FOnLightTemplateItemClicked, OnItemClicked)
		SLATE_ATTRIBUTE(FString, ActiveTemplateId)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Rebuild list from C:\\LightTemplates */
	void Refresh();

private:
	void RebuildContent();

	TSharedRef<SWidget> BuildScrollContent();

	FOnLightTemplateItemClicked OnItemClicked;
	TAttribute<FString> ActiveTemplateId;

	/** Keeps dynamic brushes alive for SImage */
	TArray<TSharedPtr<FSlateDynamicImageBrush>> BrushCache;
};
