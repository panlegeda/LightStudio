// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "EdMode.h"

/** Level editor mode: appears in the mode dropdown and hosts the light-template panel in the level-editor mode sidebar. */
class FLightTemplateEdMode : public FEdMode
{
public:
	virtual bool UsesToolkits() const override { return true; }

	virtual void Enter() override;
	virtual void Exit() override;
};
