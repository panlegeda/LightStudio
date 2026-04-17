// Copyright Epic Games, Inc. All Rights Reserved.

#include "SLightTemplateBrowser.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "InputCoreTypes.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Layout/Visibility.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	static const TCHAR* GLightTemplatesRoot = TEXT("C:/LightTemplates");

	/** 每个选项卡片的固定宽度（随面板变宽时 SWrapBox 自动换行） */
	static constexpr float GTileWidth = 168.f;
	static constexpr float GThumbHeight = 94.f;
}

#define LOCTEXT_NAMESPACE "SLightTemplateBrowser"

void SLightTemplateBrowser::Construct(const FArguments& InArgs)
{
	OnItemClicked = InArgs._OnItemClicked;
	ActiveTemplateId = InArgs._ActiveTemplateId;
	RebuildContent();
}

void SLightTemplateBrowser::Refresh()
{
	RebuildContent();
}

void SLightTemplateBrowser::RebuildContent()
{
	BrushCache.Reset();
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			BuildScrollContent()
		]
	];
}

TSharedRef<SWidget> SLightTemplateBrowser::BuildScrollContent()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	const FString Root = GLightTemplatesRoot;
	if (!FPaths::DirectoryExists(Root))
	{
		Column->AddSlot().AutoHeight().Padding(8.f)
		[
			SNew(STextBlock)
			.Text(FText::Format(LOCTEXT("MissingRoot", "未找到目录: {0}"), FText::FromString(Root)))
			.AutoWrapText(true)
		];
		return Column;
	}

	struct FTemplateEntry
	{
		FString FolderName;
		FString PreviewPath;
	};

	TArray<FTemplateEntry> Entries;

	IFileManager::Get().IterateDirectory(*Root, [&](const TCHAR* Path, bool bIsDirectory) -> bool
	{
		if (!bIsDirectory)
		{
			return true;
		}

		const FString FullPath(Path);
		const FString FolderName = FPaths::GetBaseFilename(FullPath);
		if (FolderName.IsEmpty() || FolderName == TEXT(".") || FolderName == TEXT(".."))
		{
			return true;
		}

		const FString PreviewPath = FPaths::Combine(FullPath, TEXT("preview.png"));
		if (!FPaths::FileExists(PreviewPath))
		{
			return true;
		}

		FTemplateEntry E;
		E.FolderName = FolderName;
		E.PreviewPath = FPaths::ConvertRelativePathToFull(PreviewPath);
		Entries.Add(MoveTemp(E));
		return true;
	});

	Entries.Sort([](const FTemplateEntry& A, const FTemplateEntry& B)
	{
		return A.FolderName < B.FolderName;
	});

	if (Entries.Num() == 0)
	{
		Column->AddSlot().AutoHeight().Padding(8.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoTemplates", "C:\\LightTemplates 下没有包含 preview.png 的模板文件夹"))
			.AutoWrapText(true)
		];
		return Column;
	}

	const FString ActiveId = ActiveTemplateId.IsBound() ? ActiveTemplateId.Get() : FString();

	TSharedRef<SWrapBox> WrapBox = SNew(SWrapBox)
		.UseAllottedSize(true)
		.InnerSlotPadding(FVector2D(6.f, 6.f));

	for (const FTemplateEntry& E : Entries)
	{
		const bool bSelected = !ActiveId.IsEmpty() && ActiveId == E.FolderName;

		TSharedPtr<FSlateDynamicImageBrush> Brush;
		TArray<uint8> RawFile;
		if (FFileHelper::LoadFileToArray(RawFile, *E.PreviewPath))
		{
			IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
			TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
			if (ImageWrapper.IsValid() && ImageWrapper->SetCompressed(RawFile.GetData(), RawFile.Num()))
			{
				TArray64<uint8> Uncompressed64;
				if (ImageWrapper->GetRaw(Uncompressed64) && Uncompressed64.Num() > 0)
				{
					const int32 W = ImageWrapper->GetWidth();
					const int32 H = ImageWrapper->GetHeight();
					if (W > 0 && H > 0)
					{
						TArray<uint8> Uncompressed8;
						Uncompressed8.SetNumUninitialized(static_cast<int32>(Uncompressed64.Num()));
						FMemory::Memcpy(Uncompressed8.GetData(), Uncompressed64.GetData(), Uncompressed64.Num());

						Brush = FSlateDynamicImageBrush::CreateWithImageData(
							FName(*E.PreviewPath),
							FVector2D(static_cast<float>(W), static_cast<float>(H)),
							Uncompressed8,
							FLinearColor::White);

						if (Brush.IsValid())
						{
							BrushCache.Add(Brush);
						}
					}
				}
			}
		}

		const FLinearColor BorderColor = bSelected
			? FLinearColor(1.f, 0.92f, 0.2f, 1.f)
			: FLinearColor(0.12f, 0.12f, 0.12f, 1.f);

		WrapBox->AddSlot()
		[
			SNew(SBox)
			.WidthOverride(GTileWidth)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(FMargin(6.f))
				.BorderBackgroundColor(BorderColor)
				.Cursor(EMouseCursor::Hand)
				.OnMouseButtonDown_Lambda([this, FolderName = E.FolderName](const FGeometry&, const FPointerEvent& MouseEvent)
				{
					if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
					{
						OnItemClicked.ExecuteIfBound(FolderName);
						return FReply::Handled();
					}
					return FReply::Unhandled();
				})
				[
					SNew(SBox)
					.Visibility(EVisibility::HitTestInvisible)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						.HAlign(HAlign_Center)
						[
							SNew(SBox)
							.WidthOverride(GTileWidth - 12.f)
							.HeightOverride(GThumbHeight)
							[
								Brush.IsValid()
								? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()))
								: StaticCastSharedRef<SWidget>(
									SNew(STextBlock)
									.Text(LOCTEXT("NoThumb", "无法加载预览图"))
									.Justification(ETextJustify::Center)
								)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
						.HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(E.FolderName))
							.Font(FAppStyle::GetFontStyle("NormalFont"))
							.AutoWrapText(true)
							.Justification(ETextJustify::Center)
						]
					]
				]
			]
		];
	}

	Column->AddSlot().AutoHeight().Padding(4.f)
	[
		WrapBox
	];

	return Column;
}

#undef LOCTEXT_NAMESPACE
