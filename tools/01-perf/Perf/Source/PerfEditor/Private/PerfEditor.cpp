#include "Modules/ModuleManager.h"
#include "SPerfDashboard.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Framework/Docking/TabManager.h"

namespace {
const FName PerfTabName(TEXT("Perf"));

class FPerfEditorModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        // Live Coding / 重复加载时先清掉旧注册，否则 Tools 里会刷出两个同名项。
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
        if (FGlobalTabmanager::Get()->HasTabSpawner(PerfTabName)) {
            FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PerfTabName);
        }

        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(PerfTabName,
            FOnSpawnTab::CreateRaw(this, &FPerfEditorModule::SpawnTab))
            .SetDisplayName(FText::FromString(TEXT("Perf")))
            .SetTooltipText(FText::FromString(TEXT("Analyze Unreal Insights traces and performance regressions.")));

        UToolMenus::RegisterStartupCallback(
            FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FPerfEditorModule::RegisterMenus));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
        if (FGlobalTabmanager::Get()->HasTabSpawner(PerfTabName)) {
            FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PerfTabName);
        }
    }

private:
    TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
    {
        (void)Args;
        return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SPerfDashboard)];
    }

    void RegisterMenus()
    {
        // 先按 Owner 清掉本模块上次加的菜单，再添加一次，避免叠两个 Perf。
        UToolMenus::UnregisterOwner(this);

        FToolMenuOwnerScoped Owner(this);
        if (UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"))) {
            FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Programming"));
            Section.AddMenuEntry(
                TEXT("OpenPerf"),
                FText::FromString(TEXT("Perf")),
                FText::FromString(TEXT("Open the performance intelligence dashboard.")),
                FSlateIcon(),
                FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(PerfTabName); }))
            );
        }
    }
};
}

IMPLEMENT_MODULE(FPerfEditorModule, PerfEditor)
