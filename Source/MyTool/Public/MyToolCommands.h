// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Framework/Commands/Commands.h"
#include "MyToolStyle.h"

class FMyToolCommands : public TCommands<FMyToolCommands>
{
public:

	FMyToolCommands()
		: TCommands<FMyToolCommands>(TEXT("MyTool"), NSLOCTEXT("Contexts", "MyTool", "MyTool Plugin"), NAME_None, FMyToolStyle::GetStyleSetName())
	{
	}

	// TCommands<> interface
	virtual void RegisterCommands() override;

public:
	TSharedPtr< FUICommandInfo > OpenPluginWindow;
	TSharedPtr< FUICommandInfo > ToggleLightTemplateBrowser;
};