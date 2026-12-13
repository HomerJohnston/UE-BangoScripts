#pragma once

#include "CoreMinimal.h"
#include "BangoNodeDecorator.h"

/**
 * BangoScripts' own rows for a command with entries that has no decorator of its own (Bango::FindNodeDecoratorFor):
 * a row per entry (spec section 7, Commands with entries), in an SBangoEntryDragRow:
 * - its slot number (typed), its ID (faint; it can be selected and copied), and its command (typed, as written);
 * - under them, its condition's box, its `->` label (typed) and its flags (once, show once, tail only, fallback).
 * An entry that isn't drawn in its row (one wired to nodes that aren't one command) says so, with its pin.
 * An Add Entry button is under the rows.
 */
class FBangoSlotEntryRows : public IBangoNodeDecorator
{
public:
	virtual TSharedPtr<SWidget> MakeRowsArea(const FBangoNodeDecoratorContext& Context) override;
	virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext& Context, int32 Entry) const override { return true; }
};
