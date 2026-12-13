#include "BangoGraphDrawStats.h"

#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogBangoGraphDraw, Log, All);

static TAutoConsoleVariable<int32> CVarBangoGraphLogDrawStats(
	TEXT("Bango.Graph.LogDrawStats"),
	0,
	TEXT("1: log what drawing the Bango graph costs, once a second (frames a second, nodes drawn, cached images drawn again, and the time a frame spends on nodes and wires)."));

FBangoGraphDrawStats& FBangoGraphDrawStats::Get()
{
	static FBangoGraphDrawStats Stats;
	return Stats;
}

bool FBangoGraphDrawStats::IsOn()
{
	return CVarBangoGraphLogDrawStats.GetValueOnAnyThread() != 0;
}

void FBangoGraphDrawStats::EndFrame()
{
	if (!IsOn())
	{
		Since = 0.0;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Since <= 0.0)
	{
		*this = FBangoGraphDrawStats(); // just turned on: what was counted before isn't a whole second's
		Since = Now;
		return;
	}
	++Frames;
	const double Elapsed = Now - Since;
	if (Elapsed < 1.0)
	{
		return;
	}
	const double PerFrame = 1.0 / (double)Frames;
	UE_LOG(LogBangoGraphDraw, Log,
		TEXT("%.1f fps (%.2f ms a frame) | nodes drawn %.0f, from a cached image %.0f | images drawn again %.2f a frame, laid out %.2f a frame | a frame: nodes' tick %.3f ms, nodes' draw %.3f ms, wires %.3f ms"),
		(double)Frames / Elapsed, 1000.0 * Elapsed * PerFrame,
		(double)NodesDrawn * PerFrame, (double)CachedNodesDrawn * PerFrame,
		(double)ImageRedraws * PerFrame, (double)ImageLayouts * PerFrame,
		1000.0 * NodeTickSeconds * PerFrame, 1000.0 * NodeDrawSeconds * PerFrame, 1000.0 * WireSeconds * PerFrame);
	*this = FBangoGraphDrawStats();
	Since = Now;
}
