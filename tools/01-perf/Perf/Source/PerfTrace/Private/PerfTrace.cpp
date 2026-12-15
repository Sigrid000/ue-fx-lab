#include "PerfTrace.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "PerfCore.h"
#include "PerfService.h"
#include "PerfSettings.h"
#include "TraceServices/AnalysisService.h"
#include "TraceServices/ITraceServicesModule.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "TraceServices/Model/AnalysisSession.h"
#include "TraceServices/Model/Bookmarks.h"
#include "TraceServices/Model/Diagnostics.h"
#include "TraceServices/Model/Frames.h"
#include "TraceServices/Model/Log.h"
#include "TraceServices/Model/Threads.h"
#include "TraceServices/Model/TimingProfiler.h"
#include "perf/analyzer.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>

namespace {

constexpr int32 GEvidencePerFrame = 32;
constexpr int32 GSampleCap = 64;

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

std::atomic<bool>& AnalysisInFlight()
{
    static std::atomic<bool> Flag{false};
    return Flag;
}

bool AcquireAnalysis()
{
    bool Expected = false;
    return AnalysisInFlight().compare_exchange_strong(Expected, true);
}

zl::perf::AnalyzerConfig MakeConfig()
{
    const UPerfSettings* Settings = GetDefault<UPerfSettings>();
    zl::perf::AnalyzerConfig Config;
    Config.target_frame_ms = Settings->TargetFrameMs;
    Config.hitch_warning_ms = Settings->HitchWarningMs;
    Config.hitch_high_ms = Settings->HitchHighMs;
    Config.hitch_critical_ms = Settings->HitchCriticalMs;
    Config.max_hotspots = static_cast<std::size_t>(FMath::Max(1, Settings->MaxHotspots));
    return Config;
}

struct FTimerInfo
{
    std::string Name;
    bool bIdle = false;
    bool bSpecial = false;
    zl::perf::Domain Special = zl::perf::Domain::Other;
};

struct FTimerAccum
{
    zl::perf::Domain Domain = zl::perf::Domain::Other;
    uint64 Count = 0;
    double InclusiveMs = 0.0;
    double ExclusiveMs = 0.0;
    double MaxMs = 0.0;
    TArray<double> Samples;
};

struct FTimelineRef
{
    uint32 Index = 0;
    zl::perf::Domain Domain = zl::perf::Domain::Other;
};

struct FKeptScope
{
    double OverlapMs = 0.0;
    uint32 TimerId = 0;
    double StartMs = 0.0;
    double EndMs = 0.0;
    uint32 Depth = 0;
    zl::perf::Domain Domain = zl::perf::Domain::Other;
};

void NoteSample(FTimerAccum& Accum, const double Ms)
{
    if (Accum.Samples.Num() < GSampleCap) {
        Accum.Samples.Add(Ms);
        return;
    }
    const uint64 Slot = (Accum.Count * 0x9E3779B97F4A7C15ull) % static_cast<uint64>(Accum.Count);
    if (Slot < static_cast<uint64>(GSampleCap)) Accum.Samples[static_cast<int32>(Slot)] = Ms;
}

void KeepScope(TArray<FKeptScope>& Bag, FKeptScope Item)
{
    if (Bag.Num() < GEvidencePerFrame) {
        Bag.Add(MoveTemp(Item));
        return;
    }
    int32 MinIndex = 0;
    for (int32 Index = 1; Index < Bag.Num(); ++Index) {
        if (Bag[Index].OverlapMs < Bag[MinIndex].OverlapMs) MinIndex = Index;
    }
    if (Item.OverlapMs > Bag[MinIndex].OverlapMs) Bag[MinIndex] = MoveTemp(Item);
}

// Enter/leave walks one scope at a time. The range callback buffers a whole depth-0 tree first,
// which is how a multi-million-scope trace was being copied onto the game thread.
template <typename OnClose>
void ForEachClosedScope(const TraceServices::ITimingProfilerProvider::Timeline& Timeline, const double StartSec, const double EndSec, OnClose&& OnCloseFn)
{
    struct FOpen
    {
        uint32 TimerId = 0;
        double StartSec = 0.0;
        double ChildSec = 0.0;
    };
    TArray<FOpen> Stack;
    Stack.Reserve(48);
    Timeline.EnumerateEvents(StartSec, EndSec, [&](const bool bEnter, const double Time, const TraceServices::FTimingProfilerEvent& Event) -> TraceServices::EEventEnumerate {
        if (bEnter) {
            Stack.Add({Event.TimerIndex, Time, 0.0});
            return TraceServices::EEventEnumerate::Continue;
        }
        if (Stack.Num() == 0) return TraceServices::EEventEnumerate::Continue;
        const FOpen Done = Stack.Last();
        Stack.Pop(EAllowShrinking::No);
        if (!FMath::IsFinite(Time) || !FMath::IsFinite(Done.StartSec)) return TraceServices::EEventEnumerate::Continue;
        const double Duration = FMath::Max(0.0, Time - Done.StartSec);
        const double Exclusive = FMath::Max(0.0, Duration - Done.ChildSec);
        if (Stack.Num() > 0) Stack.Last().ChildSec += Duration;
        OnCloseFn(Done.TimerId, Done.StartSec, Time, Exclusive, static_cast<uint32>(Stack.Num()));
        return TraceServices::EEventEnumerate::Continue;
    });
}

bool FillHeader(const TraceServices::IAnalysisSession& Session, const FString& TracePath, zl::perf::Session& OutSession, FString& OutError)
{
    OutSession = {};
    OutSession.name = ToUtf8(FPaths::GetBaseFilename(TracePath));
    OutSession.source = ToUtf8(TracePath);
    OutSession.duration_ms = Session.GetDurationSeconds() * 1000.0;

    if (const TraceServices::IDiagnosticsProvider* DiagnosticsProvider = TraceServices::ReadDiagnosticsProvider(Session)) {
        if (DiagnosticsProvider->IsSessionInfoAvailable()) {
            const TraceServices::FSessionInfo& Info = DiagnosticsProvider->GetSessionInfo();
            OutSession.platform = ToUtf8(Info.Platform);
            OutSession.build_id = ToUtf8(Info.BuildVersion);
            if (Info.Changelist != 0) OutSession.build_id += " CL" + std::to_string(Info.Changelist);
            if (!Info.ProjectName.IsEmpty()) OutSession.scenario = ToUtf8(Info.ProjectName);
        }
    }

    const TraceServices::IFrameProvider& FrameProvider = TraceServices::ReadFrameProvider(Session);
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
        if (!FMath::IsFinite(Frame.StartTime) || !FMath::IsFinite(Frame.EndTime) || Frame.EndTime <= Frame.StartTime) return;
        OutSession.frames.push_back({Frame.Index, Frame.StartTime * 1000.0, Frame.EndTime * 1000.0});
    });
    const double SessionEndSec = Session.GetDurationSeconds();
    double WindowStartSec = 0.0;
    double WindowEndSec = SessionEndSec;
    if (const TraceServices::IBookmarkProvider* Bookmarks = Session.ReadProvider<TraceServices::IBookmarkProvider>(TraceServices::GetBookmarkProviderName())) {
        Bookmarks->EnumerateBookmarks(0.0, SessionEndSec, [&](const TraceServices::FBookmark& Bookmark) {
            if (!Bookmark.Text) return;
            if (FCString::Stristr(Bookmark.Text, TEXT("PerfCaptureStart"))) WindowStartSec = Bookmark.Time;
            else if (WindowStartSec > 0.0 && FCString::Stristr(Bookmark.Text, TEXT("PerfCaptureEnd"))) WindowEndSec = Bookmark.Time;
        });
    }
    if (WindowStartSec <= 0.0) {
        if (const TraceServices::ILogProvider* Logs = Session.ReadProvider<TraceServices::ILogProvider>(TraceServices::GetLogProviderName())) {
            double Started = -1.0;
            double Stopped = -1.0;
            Logs->EnumerateMessagesByIndex(0, Logs->GetMessageCount(), [&](const TraceServices::FLogMessageInfo& Message) {
                if (!Message.Message) return;
                if (FCString::Stristr(Message.Message, TEXT("Trace started"))) Started = Message.Time;
                else if (Started >= 0.0 && FCString::Stristr(Message.Message, TEXT("Tracing stopped"))) Stopped = Message.Time;
            });
            if (Started >= 0.0) {
                WindowStartSec = Started;
                if (Stopped > Started) WindowEndSec = Stopped;
            }
        }
    }
    OutSession.window_start_ms = WindowStartSec * 1000.0;
    OutSession.window_end_ms = FMath::Max(WindowEndSec, WindowStartSec) * 1000.0;
    {
        const int32 RawFrames = static_cast<int32>(OutSession.frames.size());
        if (OutSession.window_end_ms > OutSession.window_start_ms) {
            std::vector<zl::perf::FrameSample> InWindow;
            InWindow.reserve(OutSession.frames.size());
            for (const zl::perf::FrameSample& Frame : OutSession.frames) {
                if (Frame.end_ms < OutSession.window_start_ms || Frame.start_ms > OutSession.window_end_ms) continue;
                InWindow.push_back(Frame);
            }
            if (!InWindow.empty()) OutSession.frames = std::move(InWindow);
        }
        std::vector<zl::perf::FrameSample> Coalesced = zl::perf::Analyzer::coalesce_frames(OutSession.frames, OutSession.window_end_ms - OutSession.window_start_ms);
        if (!Coalesced.empty()) OutSession.frames = std::move(Coalesced);
        UE_LOG(LogPerf, Display, TEXT("Perf: frames %d -> %d, window %.0f-%.0f ms (session %.0f ms)"),
               RawFrames, static_cast<int32>(OutSession.frames.size()), OutSession.window_start_ms, OutSession.window_end_ms, OutSession.duration_ms);
    }
    if (OutSession.frames.empty()) {
        OutError = TEXT("The trace was parsed, but no frame provider data was found. Ensure the Frame trace channel is enabled.");
        return false;
    }
    return true;
}

TSharedPtr<TraceServices::IAnalysisService> LoadAnalysisService(FString& OutError)
{
    ITraceServicesModule& TraceModule = FModuleManager::LoadModuleChecked<ITraceServicesModule>(TEXT("TraceServices"));
    TSharedPtr<TraceServices::IAnalysisService> AnalysisService = TraceModule.GetAnalysisService();
    if (!AnalysisService) AnalysisService = TraceModule.CreateAnalysisService();
    if (!AnalysisService) OutError = TEXT("TraceServices analysis service is unavailable.");
    return AnalysisService;
}

// StartAnalysis runs module hooks (ChaosVD asserts it is on the game thread). The file itself is parsed on TraceAnalysis.
TSharedPtr<const TraceServices::IAnalysisSession> StartTrace(const FString& TracePath, FString& OutError)
{
    if (!IsInGameThread()) {
        OutError = TEXT("Trace session startup must run on the game thread.");
        return nullptr;
    }
    if (!FPaths::FileExists(TracePath)) {
        OutError = FString::Printf(TEXT("Trace file does not exist: %s"), *TracePath);
        return nullptr;
    }
    TSharedPtr<TraceServices::IAnalysisService> AnalysisService = LoadAnalysisService(OutError);
    if (!AnalysisService) return nullptr;
    TSharedPtr<const TraceServices::IAnalysisSession> Session = AnalysisService->StartAnalysis(*TracePath);
    if (!Session) OutError = TEXT("TraceServices failed to start analysis of the .utrace file.");
    return Session;
}

bool ReduceTrace(const TraceServices::IAnalysisSession& Session, const FString& TracePath, const zl::perf::AnalyzerConfig& Config, FString& OutError)
{
    const double Started = FPlatformTime::Seconds();
    zl::perf::Session OutSession;
    zl::perf::TraceSummary Summary;
    std::vector<zl::perf::FrameDiagnosis> Worst;
    std::vector<zl::perf::TimelineEvent> Evidence;

    {
        TraceServices::FAnalysisSessionReadScope ReadScope(Session);
        if (!FillHeader(Session, TracePath, OutSession, OutError)) return false;

        const TraceServices::ITimingProfilerProvider* TimingProvider = TraceServices::ReadTimingProfilerProvider(Session);
        TArray<FTimerInfo> Timers;
        TArray<FTimerAccum> Accums;
        TArray<FTimelineRef> Timelines;
        uint64 ScopeCount = 0;

        if (TimingProvider) {
            {
                const TraceServices::ITimingProfilerTimerReader& Reader = TimingProvider->GetTimerReader();
                Timers.Reserve(static_cast<int32>(Reader.GetTimerCount()));
                for (uint32 TimerId = 0; TimerId < Reader.GetTimerCount(); ++TimerId) {
                    FTimerInfo& Info = Timers.AddDefaulted_GetRef();
                    const TraceServices::FTimingProfilerTimer* Timer = Reader.GetTimer(TimerId);
                    Info.Name = ToUtf8(Timer && Timer->Name ? FString(Timer->Name) : FString::Printf(TEXT("Timer_%u"), TimerId));
                    Info.bIdle = zl::perf::Analyzer::is_pacing_idle_scope(Info.Name);
                    const zl::perf::Domain Special = zl::perf::Analyzer::classify_scope(zl::perf::Domain::Other, Info.Name);
                    Info.bSpecial = Special != zl::perf::Domain::Other;
                    Info.Special = Special;
                }
            }
            Accums.SetNum(Timers.Num());

            const double WindowStartSec = OutSession.window_start_ms / 1000.0;
            const double WindowEndSec = OutSession.window_end_ms > OutSession.window_start_ms ? OutSession.window_end_ms / 1000.0 : Session.GetDurationSeconds();
            const TraceServices::IThreadProvider& ThreadProvider = TraceServices::ReadThreadProvider(Session);
            TSet<uint32> SeenTimelines;
            auto AccumulateTimeline = [&](const uint32 TimelineIndex, const zl::perf::Domain ThreadDomain) {
                if (SeenTimelines.Contains(TimelineIndex)) return;
                SeenTimelines.Add(TimelineIndex);
                Timelines.Add({TimelineIndex, ThreadDomain});
                TimingProvider->ReadTimeline(TimelineIndex, [&](const TraceServices::ITimingProfilerProvider::Timeline& Timeline) {
                    ForEachClosedScope(Timeline, WindowStartSec, WindowEndSec, [&](const uint32 TimerId, const double StartSec, const double EndSec, const double ExclusiveSec, const uint32) {
                        ++ScopeCount;
                        if ((ScopeCount & ((1ull << 20) - 1ull)) == 0ull) {
                            UE_LOG(LogPerf, Display, TEXT("Perf: reduced %llu scopes so far"), ScopeCount);
                        }
                        if (TimerId >= static_cast<uint32>(Timers.Num())) return;
                        const double ClampedStartSec = FMath::Max(StartSec, WindowStartSec);
                        const double ClampedEndSec = FMath::Min(EndSec, WindowEndSec);
                        if (ClampedEndSec <= ClampedStartSec) return;
                        const FTimerInfo& Info = Timers[TimerId];
                        const double FullSec = FMath::Max(EndSec - StartSec, 1e-9);
                        const double Fraction = FMath::Clamp((ClampedEndSec - ClampedStartSec) / FullSec, 0.0, 1.0);
                        const double StartMs = ClampedStartSec * 1000.0;
                        const double EndMs = ClampedEndSec * 1000.0;
                        const double DurationMs = (ClampedEndSec - ClampedStartSec) * 1000.0;
                        const double ExclusiveMs = FMath::Max(0.0, ExclusiveSec * 1000.0 * Fraction);
                        if (Info.bIdle && ThreadDomain == zl::perf::Domain::GameThread) {
                            Summary.game_thread_idle.push_back({StartMs, EndMs, ExclusiveMs});
                            return;
                        }
                        if (Info.bIdle) return;
                        if (ThreadDomain != zl::perf::Domain::GameThread && zl::perf::Analyzer::is_threadpool_wait_scope(Info.Name)) return;
                        FTimerAccum& Accum = Accums[TimerId];
                        ++Accum.Count;
                        Accum.InclusiveMs += DurationMs;
                        Accum.ExclusiveMs += ExclusiveMs;
                        Accum.MaxMs = FMath::Max(Accum.MaxMs, DurationMs);
                        NoteSample(Accum, DurationMs);
                        if (Info.bSpecial) Accum.Domain = Info.Special;
                        else Accum.Domain = ThreadDomain;
                    });
                });
            };

            ThreadProvider.EnumerateThreads([&](const TraceServices::FThreadInfo& Thread) {
                uint32 TimelineIndex = 0;
                if (!TimingProvider->GetCpuThreadTimelineIndex(Thread.Id, TimelineIndex)) return;
                const FString ThreadName = Thread.Name ? FString(Thread.Name) : FString::Printf(TEXT("Thread_%u"), Thread.Id);
                AccumulateTimeline(TimelineIndex, DomainForThread(ThreadName));
            });
            TimingProvider->EnumerateGpuQueues([&](const TraceServices::FGpuQueueInfo& Queue) {
                AccumulateTimeline(Queue.TimelineIndex, zl::perf::Domain::GPU);
            });

            Summary.scopes.reserve(static_cast<std::size_t>(Timers.Num()));
            for (int32 TimerId = 0; TimerId < Timers.Num(); ++TimerId) {
                const FTimerAccum& Accum = Accums[TimerId];
                if (Accum.Count == 0) continue;
                std::vector<double> Samples;
                Samples.reserve(static_cast<std::size_t>(Accum.Samples.Num()));
                for (const double Sample : Accum.Samples) Samples.push_back(Sample);
                zl::perf::ScopeRollup Rollup;
                Rollup.name = Timers[TimerId].Name;
                Rollup.domain = Timers[TimerId].bSpecial ? Timers[TimerId].Special : Accum.Domain;
                Rollup.occurrences = Accum.Count;
                Rollup.inclusive_ms = Accum.InclusiveMs;
                Rollup.exclusive_ms = Accum.ExclusiveMs;
                Rollup.max_ms = Accum.MaxMs;
                Rollup.p95_ms = zl::perf::Analyzer::distribution(Samples).p95;
                Summary.scopes.push_back(std::move(Rollup));
            }

            std::vector<zl::perf::FrameLoad> Ranked = zl::perf::Analyzer::frame_loads(OutSession.frames, Summary.game_thread_idle);
            const std::size_t WorstCount = std::min(Config.worst_frame_count, Ranked.size());
            if (WorstCount == 0) {
                Ranked.clear();
            } else {
                std::partial_sort(Ranked.begin(), Ranked.begin() + static_cast<std::ptrdiff_t>(WorstCount), Ranked.end(),
                                  [](const zl::perf::FrameLoad& A, const zl::perf::FrameLoad& B) { return A.busy_ms > B.busy_ms; });
                Ranked.resize(WorstCount);
            }
            const int32 WorstNum = static_cast<int32>(Ranked.size());
            Worst.reserve(Ranked.size());
            TArray<TArray<FKeptScope>> Bags;
            Bags.SetNum(WorstNum);
            for (const zl::perf::FrameLoad& Load : Ranked) {
                zl::perf::FrameDiagnosis Diagnosis;
                Diagnosis.frame_index = Load.index;
                Diagnosis.wall_ms = Load.wall_ms;
                Diagnosis.frame_ms = Load.busy_ms;
                Worst.push_back(std::move(Diagnosis));
            }
            UE_LOG(LogPerf, Display, TEXT("Perf: %llu scopes, %d idle spans, diagnosing %d frames"),
                   ScopeCount, static_cast<int32>(Summary.game_thread_idle.size()), WorstNum);

            for (int32 FrameIdx = 0; FrameIdx < WorstNum; ++FrameIdx) {
                const zl::perf::FrameLoad& Load = Ranked[FrameIdx];
                const double StartSec = Load.start_ms / 1000.0;
                const double EndSec = Load.end_ms / 1000.0;
                for (const FTimelineRef& Ref : Timelines) {
                    TimingProvider->ReadTimeline(Ref.Index, [&](const TraceServices::ITimingProfilerProvider::Timeline& Timeline) {
                        ForEachClosedScope(Timeline, StartSec, EndSec, [&](const uint32 TimerId, const double StartSecScope, const double EndSecScope, const double, const uint32 Depth) {
                            if (TimerId >= static_cast<uint32>(Timers.Num()) || Timers[TimerId].bIdle) return;
                            if (Ref.Domain != zl::perf::Domain::GameThread && zl::perf::Analyzer::is_threadpool_wait_scope(Timers[TimerId].Name)) return;
                            const double StartMs = StartSecScope * 1000.0;
                            const double EndMs = EndSecScope * 1000.0;
                            const double Overlap = zl::perf::Analyzer::overlap_ms(Load.start_ms, Load.end_ms, StartMs, EndMs);
                            if (Overlap <= 0.0) return;
                            const FTimerInfo& Info = Timers[TimerId];
                            const zl::perf::Domain ScopeDomain = Info.bSpecial ? Info.Special : Ref.Domain;
                            if (Depth == 0 || Info.bSpecial) Worst[FrameIdx].domain_ms[ScopeDomain] += Overlap;
                            KeepScope(Bags[FrameIdx], {Overlap, TimerId, StartMs, EndMs, Depth, ScopeDomain});
                        });
                    });
                }
            }

            uint64 NextId = 1;
            for (int32 FrameIdx = 0; FrameIdx < Bags.Num(); ++FrameIdx) {
                for (const FKeptScope& Kept : Bags[FrameIdx]) {
                    if (Kept.TimerId >= static_cast<uint32>(Timers.Num())) continue;
                    const uint64 Id = NextId++;
                    zl::perf::TimelineEvent Event;
                    Event.id = Id;
                    Event.name = Timers[Kept.TimerId].Name;
                    Event.domain = Kept.Domain;
                    Event.start_ms = Kept.StartMs;
                    Event.end_ms = Kept.EndMs;
                    Event.depth = Kept.Depth;
                    Evidence.push_back(std::move(Event));
                    Worst[FrameIdx].event_ids.push_back(Id);
                }
            }
        }
    }

    zl::perf::Report Report = zl::perf::Analyzer(Config).analyze_summary(OutSession, Summary, std::move(Worst), Evidence);
    FPerfService::Get().SetLastReport(std::move(Report));
    UE_LOG(LogPerf, Display, TEXT("Perf: analysis finished in %.2fs (%d frames, %d hotspots)"),
           FPlatformTime::Seconds() - Started, static_cast<int32>(OutSession.frames.size()), static_cast<int32>(Summary.scopes.size()));
    return true;
}

class FPerfTraceModule final : public IPerfTraceModule
{
public:
    bool ReadTrace(const FString& TracePath, zl::perf::Session& OutSession, FString& OutError) override
    {
        if (!AcquireAnalysis()) {
            OutError = TEXT("An analysis is already running.");
            return false;
        }
        TSharedPtr<const TraceServices::IAnalysisSession> Session = StartTrace(TracePath, OutError);
        if (!Session) {
            AnalysisInFlight().store(false);
            return false;
        }
        Session->Wait();
        bool bOk = false;
        {
            TraceServices::FAnalysisSessionReadScope ReadScope(*Session);
            bOk = FillHeader(*Session, TracePath, OutSession, OutError);
        }
        AnalysisInFlight().store(false);
        return bOk;
    }

    bool AnalyzeTrace(const FString& TracePath, FString& OutError) override
    {
        if (!AcquireAnalysis()) {
            OutError = TEXT("An analysis is already running.");
            return false;
        }
        UE_LOG(LogPerf, Display, TEXT("Perf: reading %s"), *FPaths::GetCleanFilename(TracePath));
        TSharedPtr<const TraceServices::IAnalysisSession> Session = StartTrace(TracePath, OutError);
        if (!Session) {
            AnalysisInFlight().store(false);
            return false;
        }
        Session->Wait();
        const zl::perf::AnalyzerConfig Config = MakeConfig();
        const bool bOk = ReduceTrace(*Session, TracePath, Config, OutError);
        Session.Reset();
        AnalysisInFlight().store(false);
        return bOk;
    }

    void AnalyzeTraceAsync(const FString& TracePath, TFunction<void(bool, FString)> Completion) override
    {
        if (!IsInGameThread()) {
            AsyncTask(ENamedThreads::GameThread, [TracePath, Completion = MoveTemp(Completion)]() mutable {
                IPerfTraceModule::Get().AnalyzeTraceAsync(TracePath, MoveTemp(Completion));
            });
            return;
        }

        if (!AcquireAnalysis()) {
            if (Completion) Completion(false, TEXT("An analysis is already running."));
            return;
        }

        UE_LOG(LogPerf, Display, TEXT("Perf: reading %s on a background thread"), *FPaths::GetCleanFilename(TracePath));
        FString Error;
        TSharedPtr<const TraceServices::IAnalysisSession> Session = StartTrace(TracePath, Error);
        if (!Session) {
            AnalysisInFlight().store(false);
            if (Completion) Completion(false, MoveTemp(Error));
            return;
        }

        // GThreadPool / task-graph workers are the engine's pool, not a pool this plugin creates.
        // StartAnalysis has already returned; Wait() only joins the TraceAnalysis thread.
        const zl::perf::AnalyzerConfig Config = MakeConfig();
        AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [Session = MoveTemp(Session), TracePath, Config, Completion = MoveTemp(Completion)]() mutable {
            Session->Wait();
            FString WorkerError;
            const bool bOk = ReduceTrace(*Session, TracePath, Config, WorkerError);
            // Release the session on the game thread. Provider teardown is part of session startup's contract.
            AsyncTask(ENamedThreads::GameThread, [Session = MoveTemp(Session), bOk, WorkerError = MoveTemp(WorkerError), Completion = MoveTemp(Completion)]() mutable {
                Session.Reset();
                AnalysisInFlight().store(false);
                if (Completion) Completion(bOk, MoveTemp(WorkerError));
            });
        });
    }

    bool StartCapture(const FString& FileName, const FString& Channels, FString& OutError) override
    {
        if (!GEngine) {
            OutError = TEXT("GEngine is not available; capture can only start in a running editor/game process.");
            return false;
        }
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
        TRACE_BOOKMARK(TEXT("PerfCaptureStart"));
        return true;
    }

    void StopCapture() override
    {
        if (!GEngine) return;
        TRACE_BOOKMARK(TEXT("PerfCaptureEnd"));
        GEngine->Exec(nullptr, TEXT("Trace.Stop"));
    }
};

} // namespace

IMPLEMENT_MODULE(FPerfTraceModule, PerfTrace)
