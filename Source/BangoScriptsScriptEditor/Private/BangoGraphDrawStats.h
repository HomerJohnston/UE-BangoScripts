#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"

/**
 * What drawing the graph costs, for the console variable Bango.Graph.LogDrawStats (1: a line in the log each second):
 * frames a second, the nodes drawn (and how many from a cached image), how often cached images were drawn again and
 * laid out, and the time a frame spent ticking nodes, drawing them, and drawing the wires. Counted only while it's on.
 */
struct FBangoGraphDrawStats
{
	static FBangoGraphDrawStats& Get();
	/** Whether Bango.Graph.LogDrawStats is on. */
	static bool IsOn();

	int32 NodesDrawn = 0;
	int32 CachedNodesDrawn = 0;
	/** A cached image drawn again (all its node's widgets painted), and its widgets laid out. */
	int32 ImageRedraws = 0;
	int32 ImageLayouts = 0;
	double NodeTickSeconds = 0.0;
	double NodeDrawSeconds = 0.0;
	double WireSeconds = 0.0;

	/** Once a frame the graph is drawn (from the wire drawer): logs and starts again once a second has passed. */
	void EndFrame();

private:
	int32 Frames = 0;
	double Since = 0.0;
};

/** Adds the time it lives to Total, while the stats are on. */
struct FBangoGraphDrawTimer
{
	explicit FBangoGraphDrawTimer(double& InTotal)
		: Total(InTotal)
		, Start(FBangoGraphDrawStats::IsOn() ? FPlatformTime::Seconds() : 0.0)
	{
	}
	~FBangoGraphDrawTimer()
	{
		if (Start > 0.0)
		{
			Total += FPlatformTime::Seconds() - Start;
		}
	}

private:
	double& Total;
	double Start;
};
