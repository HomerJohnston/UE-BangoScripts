#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BangoContainers.h"
#include "BangoActorRegistry.generated.h"

class AActor;
class APawn;
class UActorComponent;
class UWorld;
class FBangoValue;

/**
 * The entity name another plugin gives Object, an actor with no Bango ID name (UBangoActorRegistry::AddEntityNamer),
 * or none: a dialogue system's character, `@hojo` (names are the same whatever their case: `hojo` is `HoJo`).
 */
using FBangoEntityNamer = TFunction<FName(const UObject& Object)>;

/** One of a level's entity names, as the editor sees them (UBangoActorRegistry::GatherLevelEntityNames). */
struct FBangoLevelEntityName
{
	FName Name;
	const AActor* Actor = nullptr;
	/** Which plugin gives it ("Yap character"); none for a Bango ID component's name. */
	FName Source;
};

/** A name another plugin offers the editor (UBangoActorRegistry::AddEntityNameLister): `hojo`, "Yap character HoJo". */
struct FBangoEntityNameInfo
{
	FName Name;
	FText Description;
};
using FBangoEntityNameLister = TFunction<void(TArray<FBangoEntityNameInfo>& Out)>;

/**
 * Maps entity names to actors and actor components for one game world (spec section 4, Bango IDs and Entity IDs).
 *
 * Scripts name an actor with an entity literal: `@john Speak("Hi");`. Bango IDs are their own namespace:
 * they don't create globals, so they can't clash with them. Any other actor, and any actor component, gets an entity
 * name of its own the first time it becomes an entity (GetOrMakeEntityID): a Level ID for an actor placed in a level,
 * an Automatic ID for one spawned while playing or a component added while playing, and a Component ID (its actor's
 * ID and its name) for a component made by its actor's class, Blueprint or level (Bango::EBangoEntityIDKind).
 *
 * Entity values only store the name, an FName (the same whatever its case). They are resolved through
 * FindEntity() each time they're used, so saved scripts never hold pointers.
 */
UCLASS()
class BANGOSCRIPTS_API UBangoActorRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The registry for WorldContext's world, or nullptr. */
	static UBangoActorRegistry* Get(const UObject* WorldContext);

	/**
	 * Registers Name for Actor: a Bango ID component's name, or the Automatic ID it holds. Fails if the name isn't one
	 * of those, or is already used by another live actor. An actor can have several (an old ID keeps working); the one
	 * GetOrMakeEntityID gives is its Bango ID name if it has one. An actor that already had a Level or Automatic ID
	 * and is then given a Bango ID name is an error, logged, but both work, and the name is used from then on.
	 */
	bool Register(FName Name, AActor* Actor, FString& OutError);

	/** Removes Name, if it is registered to Object. Entity values naming it stay; using them afterwards fails to find it. */
	void Unregister(FName Name, const UObject* Object);

	/**
	 * Registers Name for Actor on behalf of another plugin (spec section 4, Names from other plugins): a dialogue
	 * system's character, so the actor is `@Santa` with no Bango ID component. Source says which plugin, for messages
	 * ("Yap character"). The same checks as a Bango ID name: it can be written after `@`, and no other live actor has
	 * it, whichever registered it (the error names both actors and both sources). Call it before any BeginPlay (a
	 * component's InitializeComponent), as Bango ID components register. The actor's Bango ID name, if it has one, is
	 * still its entity name (GetOrMakeEntityID), and Name finds it too. A name the actor already has as its Bango ID
	 * name is left as it is (true).
	 */
	bool RegisterPluginName(FName Name, AActor* Actor, FName Source, FString& OutError);

	/** Removes Name, if Source registered it for Actor (RegisterPluginName), as Unregister does. */
	void UnregisterPluginName(FName Name, const AActor* Actor, FName Source);

	/**
	 * The actor or actor component an entity name stands for, or nullptr. Names are FNames, the same whatever their
	 * case (`hojo` is `HoJo`). The `player` entity's name (Bango::GetPlayerEntityName) finds the first local player's
	 * pawn. An entity value's FBangoValue::GetEntity is the name to give it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bango")
	UObject* FindEntity(FName Name) const;

	/** FindEntity, if it's an actor (nullptr for a component). */
	UFUNCTION(BlueprintCallable, Category = "Bango")
	AActor* FindActor(FName Name) const;

	/**
	 * The entity name scripts use for Object, an actor or an actor component, made now if it has none.
	 * - An actor: its Bango ID name; else a name a plugin registered for it (RegisterPluginName), or one a namer gives
	 *   it (registered then); else `player` for the player's pawn; else, for one placed in a level, its Level ID; else,
	 *   for one spawned while playing, a new Automatic ID, kept on a Bango ID component added to it (so a save system
	 *   that saves its components keeps it).
	 * - A component: the ID it keeps, if it's an IBangoEntity that has one; else, for one whose name is the same each
	 *   time (made by its actor's class, Blueprint or level), a Component ID: its actor's ID (made now if need be) and
	 *   its name; else (added while playing), a new Automatic ID, kept on it if it's an IBangoEntity.
	 * None (OutError) for null, anything else (only actors and actor components can be entities), one that isn't in
	 * this world, or an actor whose Bango ID component's name couldn't be registered (invalid, or another actor's).
	 */
	FName GetOrMakeEntityID(const UObject* Object, FString& OutError);

	/** The first local player's pawn (what a script's `player` is), or nullptr if there's none right now. */
	UFUNCTION(BlueprintCallable, Category = "Bango")
	APawn* GetPlayerPawn() const;

	/**
	 * A number that goes up whenever a name is added or removed. While it's the same, an actor's entity name is the
	 * same too (but for the player's pawn, which can become another actor without anything changing here).
	 */
	uint64 GetVersion() const { return Version; }

	/**
	 * Entity names other plugins give (spec section 4, Names from other plugins). All of them are asked in the order
	 * they were added; call these on the game thread, from a module's startup, and remove them at its shutdown.
	 *
	 * A namer is asked by GetOrMakeEntityID for an actor with no Bango ID name and no name a plugin registered, before
	 * `player`, a Level ID or an Automatic ID: the first name it gives that could be written after `@`, and that no other
	 * live actor has, is registered for the actor (as RegisterPluginName, from Source) and is its entity name. Its
	 * components' Component IDs start with it. In the editor, GatherLevelEntityNames asks it for each actor too.
	 */
	static FDelegateHandle AddEntityNamer(FName Source, FBangoEntityNamer Namer);
	static void RemoveEntityNamer(FDelegateHandle Handle);

	/** A lister gives the editor names to offer after `@` (completion, the graph's name picker), with what each is. */
	static FDelegateHandle AddEntityNameLister(FBangoEntityNameLister Lister);
	static void RemoveEntityNameLister(FDelegateHandle Handle);
	/** Every lister's names that could be written after `@`, each once (the first lister's description), sorted. */
	static void GetListedEntityNames(TArray<FBangoEntityNameInfo>& OutNames);

	/**
	 * The entity names of World's actors, for the editor (completion, the name picker, labels, duplicate warnings):
	 * each actor's Bango ID component's name, or, for an actor without one, the first name a namer gives it (with
	 * its source). In the order the actors are found; a name used twice is there twice.
	 */
	static void GatherLevelEntityNames(const UWorld& World, TArray<FBangoLevelEntityName>& OutNames);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	FName GetOrMakeActorID(const AActor* Actor, FString& OutError);
	FName GetOrMakeComponentID(const UActorComponent* Component, FString& OutError);
	/** A Level ID's actor, found by its path in this world (with this world's Play in Editor prefix), or null. */
	AActor* FindLevelActor(const FString& Path) const;
	/**
	 * Adds Name for Object, and makes it Object's entity name if it has none, or it's a Bango ID name over another
	 * kind. Const for FindEntity, which remembers what it finds.
	 */
	void Add(FName Name, UObject* Object) const;
	/** Whether Name is registered to a live object other than Object. */
	bool IsTakenByAnother(FName Name, const UObject* Object) const;
	/** The namers' name for Actor (GetOrMakeActorID), or none, and which namer gave it. */
	FName NameByPlugins(const AActor& Actor, FName& OutSource) const;
	/** How a registered name is described in messages: its plugin's source, else "Bango ID". */
	FString DescribeSource(FName Name) const;
	/** Removes Name from all the maps. */
	void Remove(FName Name);

	// Mutable: FindEntity remembers the Level and Component IDs it finds.
	mutable TMap<FName, TWeakObjectPtr<UObject>> Objects;
	/** Each actor's and component's entity name (GetOrMakeEntityID). */
	mutable TMap<TWeakObjectPtr<const UObject>, FName> EntityIDs;
	/** The plugin that registered each name it did (RegisterPluginName, a namer); Bango's own names aren't here. */
	TMap<FName, FName> PluginSources;
	/** GetVersion's. Mutable as the maps are. */
	mutable uint64 Version = 1;
};

namespace Bango
{
	/**
	 * The entity value for Actor, for passing to scripts (UBangoActorRegistry::GetOrMakeEntityID), or nil if Actor is
	 * null. Any actor in a game world can be one. Fails only for an actor whose Bango ID component's name couldn't be
	 * registered (invalid or duplicate), or one outside a game world.
	 */
	BANGOSCRIPTS_API bool ActorToEntity(const AActor* Actor, FBangoValue& OutValue, FString& OutError);

	/**
	 * The entity value for Object, an actor or an actor component (UBangoActorRegistry::GetOrMakeEntityID), or nil if
	 * Object is null. Fails for anything else, or one outside a game world.
	 */
	BANGOSCRIPTS_API bool ObjectToEntity(const UObject* Object, FBangoValue& OutValue, FString& OutError);

	/**
	 * Registers an IBangoEntity component's ID now (making one if it has none), so it's found by it before anything
	 * asks for it: call it in its InitializeComponent (with bWantsInitializeComponent set), which runs before any
	 * actor's BeginPlay; its own BeginPlay can be too late for a script another actor's BeginPlay starts. Does
	 * nothing outside a game world. Logs an error if it can't be.
	 */
	BANGOSCRIPTS_API void RegisterEntity(const UObject* Object);
}
