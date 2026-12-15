#include "PerfTrace.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Misc/Paths.h"
#include "PerfService.h"
#include "TraceServices/AnalysisService.h"
#include "TraceServices/ITraceServicesModule.h"
#include "TraceServices/Model/AnalysisSession.h"
#include "TraceServices/Model/Diagnostics.h"
#include "TraceServices/Model/Frames.h"
#include "TraceServices/Model/Threads.h"
#include "TraceServices/Model/TimingProfiler.h"

namespace {

zl::perf::Domain DomainForThread(const FString& ThreadName)
{
    if (ThreadName.Contains(TEXT("GameThread"), ESearchCase::IgnoreCase)) return zl::perf::Domain::GameThread;
    if (ThreadName.Contains(TEXT("RenderThread"), ESearchCase::IgnoreCase)) return zl::perf::Domain::RenderThread;
    if (ThreadName.Contains(TEXT("RHIThread"), ESearchCase::IgnoreCase)) return zl::perf::Domain::RHIThread;
    if (ThreadName.Contains(TEXT("AsyncLoading"), ESearchCase::IgnoreCase)) return zl::perf::Domain::Loading;
    if (ThreadName.Contains(TEXT("Task"), ESearchCase::IgnoreCase) || ThreadName.Contains(TEXT("Worker"), ESearchCase::IgnoreCase)) return zl::perf::Domain::Task;
    return zl::perf::Domain::Other;
}

std::string ToUtf8(const FString& Value)
{
    FTCHARToUTF8 Conv(*Value);
    return std::string(Conv.Get(), static_cast<std::size_t>(Conv.Length()));
}

class FPerfTraceModule final : public IPerfTraceModule
{
public:
    bool ReadTrace(const FString& TracePath, zl::perf::Session& OutSession, FString& OutError) override
    {
        if (!FPaths::FileExists(TracePath)) {
            OutError = FString::Printf(TEXT("Trace file does not exist: %s"), *TracePath);
            return false;
        }

        ITraceServicesModule& TraceModule = FModuleManager::LoadModuleChecked<ITraceServicesModule>(TEXT("TraceServices"));
        TSharedPtr<TraceServices::IAnalysisService> AnalysisService = TraceModule.GetAnalysisService();
        if (!AnalysisService) AnalysisService = TraceModule.CreateAnalysisService();
        if (!AnalysisService) {
            OutError = TEXT("TraceServices analysis service is unavailable.");
            return false;
        }

        TSharedPtr<const TraceServices::IAnalysisSession> Session = AnalysisService->Analyze(*TracePath);
        if (!Session) {
            OutError = TEXT("TraceServices failed to analyze the .utrace file.");
            return false;
        }

        // All IAnalysisSession reads (GetDurationSeconds, ReadProvider, Enumerate*, …) require an
        // active FAnalysisSessionReadScope. Creating it after the first read asserts with
        // "Trying to read from session outside of a ReadScope".
        TraceServices::FAnalysisSessionReadScope ReadScope(*Session);

        OutSession = {};
        OutSession.name = ToUtf8(FPaths::GetBaseFilename(TracePath));
        OutSession.source = ToUtf8(TracePath);
        OutSession.duration_ms = Session->GetDurationSeconds() * 1000.0;

        // Use official TraceServices helpers — guessing provider FNames often returns nullptr
        // (empty hotspots / empty worst-frame domains) even when the .utrace has CPU/GPU data.
        if (const TraceServices::IDiagnosticsProvider* DiagnosticsProvider = TraceServices::ReadDiagnosticsProvider(*Session)) {
            if (DiagnosticsProvider->IsSessionInfoAvailable()) {
                const TraceServices::FSessionInfo& Info = DiagnosticsProvider->GetSessionInfo();
                OutSession.platform = ToUtf8(Info.Platform);
                OutSession.build_id = ToUtf8(Info.BuildVersion);
                if (Info.Changelist != 0) {
                    OutSession.build_id += " CL" + std::to_string(Info.Changelist);
                }
                if (!Info.ProjectName.IsEmpty()) OutSession.scenario = ToUtf8(Info.ProjectName);
            }
        }

        const TraceServices::IFrameProvider& FrameProvider = TraceServices::ReadFrameProvider(*Session);
        {
            // ETraceFrameType lives in global scope (MiscTrace.h), not TraceServices::
            ETraceFrameType SelectedType = TraceFrameType_Game;
            uint64 FrameCount = FrameProvider.GetFrameCount(SelectedType);
            if (FrameCount == 0) {
                const ETraceFrameType Alternate = TraceFrameType_Rendering;
                if (FrameProvider.GetFrameCount(Alternate) > 0) {
                    SelectedType = Alternate;
                    FrameCount = FrameProvider.GetFrameCount(Alternate);
                }
            }
            FrameProvider.EnumerateFrames(SelectedType, uint64(0), FrameCount, [&](const TraceServices::FFrame& Frame) {
                // Incomplete frames keep EndTime = +inf until EndFrame (see TraceServices Frames.cpp).
                // Including them makes average/max/worst-frame report "inf ms".
                if (!FMath::IsFinite(Frame.StartTime) || !FMath::IsFinite(Frame.EndTime) || Frame.EndTime <= Frame.StartTime) {
                    return;
                }
                OutSession.frames.push_back({Frame.Index, Frame.StartTime * 1000.0, Frame.EndTime * 1000.0});
            });
        }

        const TraceServices::IThreadProvider& ThreadProvider = TraceServices::ReadThreadProvider(*Session);
        const TraceServices::ITimingProfilerProvider* TimingProvider = TraceServices::ReadTimingProfilerProvider(*Session);

        if (TimingProvider) {
            TMap<uint32, FString> TimerNames;
            TimingProvider->ReadTimers([&](const TraceServices::ITimingProfilerTimerReader& Reader) {
                for (uint32 TimerId = 0; TimerId < Reader.GetTimerCount(); ++TimerId) {
                    if (const TraceServices::FTimingProfilerTimer* Timer = Reader.GetTimer(TimerId)) {
                        TimerNames.Add(TimerId, Timer->Name ? FString(Timer->Name) : FString::Printf(TEXT("Timer_%u"), TimerId));
                    }
                }
            });

            uint64 NextEventId = 1;
            ThreadProvider.EnumerateThreads([&](const TraceServices::FThreadInfo& Thread) {
                uint32 TimelineIndex = 0;
                if (!TimingProvider->GetCpuThreadTimelineIndex(Thread.Id, TimelineIndex)) return;
                const FString ThreadName = Thread.Name ? FString(Thread.Name) : FString::Printf(TEXT("Thread_%u"), Thread.Id);
                const zl::perf::Domain Domain = DomainForThread(ThreadName);
                TimingProvider->ReadTimeline(TimelineIndex, [&](const TraceServices::ITimingProfilerProvider::Timeline& Timeline) {
                    Timeline.EnumerateEvents(0.0, Session->GetDurationSeconds(),
                        [&](double Start, double End, uint32 Depth, const TraceServices::FTimingProfilerEvent& Event) {
                            const FString* TimerName = TimerNames.Find(Event.TimerIndex);
                            const FString Name = TimerName ? *TimerName : FString::Printf(TEXT("Timer_%u"), Event.TimerIndex);
                            OutSession.events.push_back({NextEventId++, ToUtf8(Name), Domain, Thread.Id, ToUtf8(ThreadName),
                                                        Start * 1000.0, End * 1000.0, Depth});
                            return TraceServices::EEventEnumerate::Continue;
                        });
                });
            });

            TimingProvider->EnumerateGpuQueues([&](const TraceServices::FGpuQueueInfo& Queue) {
                TimingProvider->ReadTimeline(Queue.TimelineIndex, [&](const TraceServices::ITimingProfilerProvider::Timeline& Timeline) {
                    Timeline.EnumerateEvents(0.0, Session->GetDurationSeconds(),
                        [&](double Start, double End, uint32 Depth, const TraceServices::FTimingProfilerEvent& Event) {
                            const FString* TimerName = TimerNames.Find(Event.TimerIndex);
                            const FString Name = TimerName ? *TimerName : FString::Printf(TEXT("GPU_Timer_%u"), Event.TimerIndex);
                            const FString QueueName = Queue.Name ? FString(Queue.Name) : TEXT("GPU");
                            OutSession.events.push_back({NextEventId++, ToUtf8(Name), zl::perf::Domain::GPU,
                                                        0x80000000u | Queue.Id, ToUtf8(QueueName), Start * 1000.0, End * 1000.0, Depth});
                            return TraceServices::EEventEnumerate::Continue;
                        });
                });
            });
        }

        if (OutSession.frames.empty()) {
            OutError = TEXT("The trace was parsed, but no frame provider data was found. Ensure the Frame trace channel is enabled.");
            return false;
        }
        return true;
    }

    bool AnalyzeTrace(const FString& TracePath, FString& OutError) override
    {
        zl::perf::Session Session;
        if (!ReadTrace(TracePath, Session, OutError)) return false;
        FPerfService::Get().SetLastReport(FPerfService::Get().Analyze(Session));
        return true;
    }

    void AnalyzeTraceAsync(const FString& TracePath, TFunction<void(bool, FString)> Completion) override
    {
        // TraceServices::Analyze (and ChaosVD / AudioInsights session hooks) MUST run on the
        // game thread. Doing this on ThreadPool triggers IsInGameThread ensures / crashes with
        // "Trying to read from session outside of a ReadScope".
        AsyncTask(ENamedThreads::GameThread, [TracePath, Completion = MoveTemp(Completion)]() mutable {
            FString Error;
            const bool bSuccess = IPerfTraceModule::Get().AnalyzeTrace(TracePath, Error);
            if (Completion) Completion(bSuccess, MoveTemp(Error));
        });
    }

    bool StartCapture(const FString& FileName, const FString& Channels, FString& OutError) override
    {
        if (!GEngine) {
            OutError = TEXT("GEngine is not available; capture can only start in a running editor/game process.");
            return false;
        }
        // Trace.File fails if Saved/Profiling/<name>.utrace already exists; callers should pass a unique name.
        const FString SafeName = FileName.IsEmpty() ? TEXT("PerfCapture") : FileName;
        const FString FullPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Profiling"), SafeName + TEXT(".utrace"));
        if (FPaths::FileExists(FullPath)) {
            OutError = FString::Printf(
                TEXT("Trace file already exists: %s. Use a new timestamped name or delete/rename the old file."),
                *FullPath);
            return false;
        }
        const FString Command = FString::Printf(TEXT("Trace.File \"%s\" %s"), *SafeName, *Channels);
        if (!GEngine->Exec(nullptr, *Command)) {
            OutError = FString::Printf(TEXT("Failed to exec: %s"), *Command);
            return false;
        }
        return true;
    }

    void StopCapture() override
    {
        if (GEngine) GEngine->Exec(nullptr, TEXT("Trace.Stop"));
    }
};

} // namespace

IMPLEMENT_MODULE(FPerfTraceModule, PerfTrace)
