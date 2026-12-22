#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APaddlePlayerController;

class SPaddleControlsMenu : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleControlsMenu) {}
        SLATE_ARGUMENT(APaddlePlayerController*, Player)
    SLATE_END_ARGS()

    void Construct(const FArguments& Arguments);
    bool SupportsKeyboardFocus() const override { return true; }
    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    FReply OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;

private:
    void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnPreviewMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    // One scroll list per column: Controls and Camera have two columns each.
    static constexpr int32 ListCount = 8;
    TMap<int32, int32> RowList;
    TSharedPtr<class SScrollBox> Lists[ListCount];
    TMap<int32, TSharedRef<SWidget>> Rows;
    int32 LastRow = INDEX_NONE;
    float Fade = 0.f;
    FSlateBrush Preview;

    TSharedRef<SWidget> MakeTab(const TCHAR* Title, int32 Section);
    TSharedRef<SWidget> MakeTable(int32 First, int32 Last, int32 List, const TCHAR* Heading = nullptr);
    TSharedRef<SWidget> MakeColumns(int32 First, int32 Split, int32 Last, int32 Section, const TCHAR* Left = nullptr, const TCHAR* Right = nullptr);
    TSharedRef<SWidget> MakeDeviceChips();
    TSharedRef<SWidget> MakeRow(int32 Row);
    TSharedRef<SWidget> MakeAction(const TCHAR* Title, int32 Row);
    TSharedRef<SWidget> MakeDetails();
    FText GetValue(int32 Row) const;
    FText GetSlotText(int32 Row, bool bBackup) const;
    FText GetStatus() const;

    TWeakObjectPtr<APaddlePlayerController> Player;
};

class SPaddleHome : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleHome) {}
        SLATE_ARGUMENT(APaddlePlayerController*, Player)
    SLATE_END_ARGS()

    void Construct(const FArguments& Arguments);
    bool SupportsKeyboardFocus() const override { return true; }
    FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;
    FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
    int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;

private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    TArray<FSlateBrush> Thumbnails;
    FSlateBrush CourtPreview;
    void LoadThumbnails();
    int32 HitCourt(const FGeometry& G, const FPointerEvent& E) const;
    int32 PaintCourt(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer) const;
    int32 Hit(const FGeometry& Geometry, const FPointerEvent& Event) const;
    int32 Pressed = INDEX_NONE;
    int32 Hovered = INDEX_NONE;
    float ReturnFade = 0.f;
    int32 PreviousPage = INDEX_NONE;
    float PageFade = 0.f;
    FString SeasonHint;
    void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
};
